/*
 * OpenGOAL PS4 port: an SDL3 video driver for PS4 homebrew built with ps4-kit.
 *
 * One window, the 1920x1080 VideoOut screen; OpenGL comes from ps4gl (Mesa zink over
 * ps4-kit's RADV, see scripts/console/ps4). This file is OpenGOAL's own: it is not part of SDL
 * and is not meant for SDL upstream. CMakeLists.txt compiles it into SDL3-static on PS4
 * builds, in SDL's private driver slot (SDL_VIDEO_DRIVER_PRIVATE / PRIVATE_bootstrap), so the
 * game's SDL window and GL context code runs unchanged.
 */
#include "SDL_internal.h"

#ifdef SDL_VIDEO_DRIVER_PRIVATE

#include "video/SDL_sysvideo.h"
#include "events/SDL_events_c.h"
#include "events/SDL_keyboard_c.h"
#include "events/SDL_mouse_c.h"

#include "ps4gl.h"

#include <orbis/Pad.h>
#include <orbis/UserService.h>

#define PS4VID_DRIVER_NAME "ps4"
#define PS4_SCREEN_W       1920
#define PS4_SCREEN_H       1080

static int PS4_swap_interval = 1;
static int PS4_pad = -1;                 // scePad handle
static SDL_JoystickID PS4_pad_joystick = 0; // its SDL virtual gamepad

static bool PS4_VideoInit(SDL_VideoDevice *_this)
{
    SDL_DisplayMode mode;
    SDL_zero(mode);
    mode.format = SDL_PIXELFORMAT_ARGB8888;
    mode.w = PS4_SCREEN_W;
    mode.h = PS4_SCREEN_H;
    mode.refresh_rate = 60.0f;
    if (SDL_AddBasicVideoDisplay(&mode) == 0) {
        return false;
    }
    SDL_AddKeyboard(SDL_DEFAULT_KEYBOARD_ID, NULL);
    SDL_AddMouse(SDL_DEFAULT_MOUSE_ID, NULL);
    return true;
}

static void PS4_VideoQuit(SDL_VideoDevice *_this)
{
    if (PS4_pad_joystick) {
        SDL_DetachVirtualJoystick(PS4_pad_joystick);
        PS4_pad_joystick = 0;
    }
    if (PS4_pad >= 0) {
        scePadClose(PS4_pad);
        PS4_pad = -1;
    }
    ps4gl_shutdown();
}

// --- controller -----------------------------------------------------------
// The DualShock 4 of the user who started the app, read with scePad and handed to SDL as a
// virtual gamepad: SDL has no PS4 joystick driver, and the game reads its pad through SDL's
// gamepad API. Buttons and axes are numbered as SDL_GamepadButton and SDL_GamepadAxis, so
// SDL's automatic mapping for virtual gamepads maps them one to one.

#define PS4_PAD_BUTTONS (SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1)

static int PS4_pad_user = -1;
static int PS4_pad_retry = 0;

static void PS4_OpenPad(void)
{
    if (PS4_pad_retry-- > 0) {
        return;
    }
    PS4_pad_retry = 120; // about two seconds between tries
    if (PS4_pad_user < 0) {
        sceUserServiceInitialize(NULL);
        scePadInit();
        int user = -1;
        if (sceUserServiceGetInitialUser(&user) != 0 || user < 0) {
            SDL_Log("ps4: no initial user for the controller");
            return;
        }
        PS4_pad_user = user;
    }
    int pad = scePadOpen(PS4_pad_user, ORBIS_PAD_PORT_TYPE_STANDARD, 0, NULL);
    if (pad < 0) {
        SDL_Log("ps4: scePadOpen(user %d) failed: 0x%08x", PS4_pad_user, (unsigned)pad);
        return;
    }
    PS4_pad = pad;
    SDL_Log("ps4: controller opened, handle %d", pad);
}

static Sint16 PS4_StickAxis(Uint8 v)
{
    int a = ((int)v - 128) * 257;
    return (Sint16)(a < -32768 ? -32768 : a > 32767 ? 32767 : a);
}

static void PS4_UpdatePad(void)
{
    if (PS4_pad < 0) {
        PS4_OpenPad();
        if (PS4_pad < 0) {
            return;
        }
    }
    if (!PS4_pad_joystick) {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = PS4_PAD_BUTTONS;
        desc.name = "PS4 Controller";
        PS4_pad_joystick = SDL_AttachVirtualJoystick(&desc);
        if (!PS4_pad_joystick) {
            SDL_Log("ps4: SDL_AttachVirtualJoystick failed: %s", SDL_GetError());
            return;
        }
    }
    SDL_Joystick *joystick = SDL_GetJoystickFromID(PS4_pad_joystick);
    if (!joystick) {
        return; // not opened by the game (yet)
    }

    // ScePadData is larger in newer SDKs than OrbisPadData says: room to spare.
    union {
        OrbisPadData data;
        Uint8 bytes[256];
    } pad;
    SDL_zero(pad);
    if (scePadReadState(PS4_pad, &pad.data) < 0) {
        return;
    }
    const Uint32 b = pad.data.buttons;
    static const struct {
        Uint32 ps4;
        SDL_GamepadButton sdl;
    } buttons[] = {
        { ORBIS_PAD_BUTTON_CROSS, SDL_GAMEPAD_BUTTON_SOUTH },
        { ORBIS_PAD_BUTTON_CIRCLE, SDL_GAMEPAD_BUTTON_EAST },
        { ORBIS_PAD_BUTTON_SQUARE, SDL_GAMEPAD_BUTTON_WEST },
        { ORBIS_PAD_BUTTON_TRIANGLE, SDL_GAMEPAD_BUTTON_NORTH },
        // the touchpad opens the options menu (Start on the PS2), Options is the PS2's Select
        { ORBIS_PAD_BUTTON_TOUCH_PAD, SDL_GAMEPAD_BUTTON_START },
        { ORBIS_PAD_BUTTON_OPTIONS, SDL_GAMEPAD_BUTTON_BACK },
        { ORBIS_PAD_BUTTON_L3, SDL_GAMEPAD_BUTTON_LEFT_STICK },
        { ORBIS_PAD_BUTTON_R3, SDL_GAMEPAD_BUTTON_RIGHT_STICK },
        { ORBIS_PAD_BUTTON_L1, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER },
        { ORBIS_PAD_BUTTON_R1, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER },
        { ORBIS_PAD_BUTTON_UP, SDL_GAMEPAD_BUTTON_DPAD_UP },
        { ORBIS_PAD_BUTTON_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN },
        { ORBIS_PAD_BUTTON_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT },
        { ORBIS_PAD_BUTTON_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT },
    };
    for (size_t i = 0; i < SDL_arraysize(buttons); ++i) {
        SDL_SetJoystickVirtualButton(joystick, buttons[i].sdl, (b & buttons[i].ps4) != 0);
    }
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, PS4_StickAxis(pad.data.leftStick.x));
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, PS4_StickAxis(pad.data.leftStick.y));
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTX, PS4_StickAxis(pad.data.rightStick.x));
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTY, PS4_StickAxis(pad.data.rightStick.y));
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
                               (Sint16)(pad.data.analogButtons.l2 * 32767 / 255));
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
                               (Sint16)(pad.data.analogButtons.r2 * 32767 / 255));
}

static void PS4_PumpEvents(SDL_VideoDevice *_this)
{
    // SDL updates the joysticks right after this, which applies what PS4_UpdatePad set.
    if (SDL_WasInit(SDL_INIT_JOYSTICK)) {
        PS4_UpdatePad();
    }
}

static bool PS4_CreateWindow(SDL_VideoDevice *_this, SDL_Window *window, SDL_PropertiesID create_props)
{
    // There is only the screen: every window covers it.
    window->x = 0;
    window->y = 0;
    window->w = window->floating.w = window->windowed.w = window->pending.w = PS4_SCREEN_W;
    window->h = window->floating.h = window->windowed.h = window->pending.h = PS4_SCREEN_H;
    SDL_SetMouseFocus(window);
    SDL_SetKeyboardFocus(window);
    return true;
}

static void PS4_SetWindowSize(SDL_VideoDevice *_this, SDL_Window *window)
{
    // The screen is fixed; report its size back.
    SDL_SendWindowEvent(window, SDL_EVENT_WINDOW_RESIZED, PS4_SCREEN_W, PS4_SCREEN_H);
}

static bool PS4_SetWindowPosition(SDL_VideoDevice *_this, SDL_Window *window)
{
    SDL_SendWindowEvent(window, SDL_EVENT_WINDOW_MOVED, 0, 0);
    return true;
}

static SDL_FullscreenResult PS4_SetWindowFullscreen(SDL_VideoDevice *_this, SDL_Window *window,
                                                    SDL_VideoDisplay *display, SDL_FullscreenOp fullscreen)
{
    return SDL_FULLSCREEN_SUCCEEDED;
}

static void PS4_DestroyWindow(SDL_VideoDevice *_this, SDL_Window *window)
{
}

// --- OpenGL ---------------------------------------------------------------

static bool PS4_GL_LoadLibrary(SDL_VideoDevice *_this, const char *path)
{
    if (ps4gl_init() != 0) {
        return SDL_SetError("ps4gl: %s", ps4gl_error());
    }
    _this->gl_config.driver_loaded = 1;
    return true;
}

static void PS4_GL_UnloadLibrary(SDL_VideoDevice *_this)
{
}

static SDL_FunctionPointer PS4_GL_GetProcAddress(SDL_VideoDevice *_this, const char *proc)
{
    return (SDL_FunctionPointer)ps4gl_get_proc_address(proc);
}

static SDL_GLContext PS4_GL_CreateContext(SDL_VideoDevice *_this, SDL_Window *window)
{
    struct ps4gl_config config;
    SDL_zero(config);
    config.major = _this->gl_config.major_version;
    config.minor = _this->gl_config.minor_version;
    config.core_profile = (_this->gl_config.profile_mask & SDL_GL_CONTEXT_PROFILE_CORE) != 0;
    config.forward_compatible = (_this->gl_config.flags & SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG) != 0;
    config.debug = (_this->gl_config.flags & SDL_GL_CONTEXT_DEBUG_FLAG) != 0;
    config.depth_bits = _this->gl_config.depth_size;
    config.stencil_bits = _this->gl_config.stencil_size;
    config.samples = _this->gl_config.multisamplesamples;

    struct ps4gl_context *share = _this->gl_config.share_with_current_context ? ps4gl_get_current() : NULL;
    struct ps4gl_context *ctx = ps4gl_create_context(&config, share);
    if (!ctx) {
        SDL_SetError("ps4gl: %s", ps4gl_error());
        return NULL;
    }
    if (ps4gl_make_current(ctx) != 0) {
        SDL_SetError("ps4gl: %s", ps4gl_error());
        ps4gl_destroy_context(ctx);
        return NULL;
    }
    ps4gl_set_swap_interval(PS4_swap_interval);
    return (SDL_GLContext)ctx;
}

static bool PS4_GL_MakeCurrent(SDL_VideoDevice *_this, SDL_Window *window, SDL_GLContext context)
{
    if (ps4gl_make_current(window ? (struct ps4gl_context *)context : NULL) != 0) {
        return SDL_SetError("ps4gl: %s", ps4gl_error());
    }
    return true;
}

static bool PS4_GL_SetSwapInterval(SDL_VideoDevice *_this, int interval)
{
    // Adaptive vsync (-1) isn't offered by the PS4 swapchain: treat it as vsync.
    PS4_swap_interval = interval != 0 ? 1 : 0;
    ps4gl_set_swap_interval(PS4_swap_interval);
    return true;
}

static bool PS4_GL_GetSwapInterval(SDL_VideoDevice *_this, int *interval)
{
    *interval = PS4_swap_interval;
    return true;
}

static bool PS4_GL_SwapWindow(SDL_VideoDevice *_this, SDL_Window *window)
{
    ps4gl_swap_buffers();
    return true;
}

static bool PS4_GL_DestroyContext(SDL_VideoDevice *_this, SDL_GLContext context)
{
    ps4gl_destroy_context((struct ps4gl_context *)context);
    return true;
}

// --- bootstrap ------------------------------------------------------------

static void PS4_DeleteDevice(SDL_VideoDevice *device)
{
    SDL_free(device);
}

static SDL_VideoDevice *PS4_CreateDevice(void)
{
    SDL_VideoDevice *device = (SDL_VideoDevice *)SDL_calloc(1, sizeof(SDL_VideoDevice));
    if (!device) {
        return NULL;
    }

    device->VideoInit = PS4_VideoInit;
    device->VideoQuit = PS4_VideoQuit;
    device->PumpEvents = PS4_PumpEvents;
    device->CreateSDLWindow = PS4_CreateWindow;
    device->SetWindowSize = PS4_SetWindowSize;
    device->SetWindowPosition = PS4_SetWindowPosition;
    device->SetWindowFullscreen = PS4_SetWindowFullscreen;
    device->DestroyWindow = PS4_DestroyWindow;

    device->GL_LoadLibrary = PS4_GL_LoadLibrary;
    device->GL_UnloadLibrary = PS4_GL_UnloadLibrary;
    device->GL_GetProcAddress = PS4_GL_GetProcAddress;
    device->GL_CreateContext = PS4_GL_CreateContext;
    device->GL_MakeCurrent = PS4_GL_MakeCurrent;
    device->GL_SetSwapInterval = PS4_GL_SetSwapInterval;
    device->GL_GetSwapInterval = PS4_GL_GetSwapInterval;
    device->GL_SwapWindow = PS4_GL_SwapWindow;
    device->GL_DestroyContext = PS4_GL_DestroyContext;

    device->free = PS4_DeleteDevice;
    return device;
}

VideoBootStrap PRIVATE_bootstrap = {
    PS4VID_DRIVER_NAME, "PS4 video driver (VideoOut + ps4gl)",
    PS4_CreateDevice,
    NULL, // no ShowMessageBox implementation
    false
};

#endif // SDL_VIDEO_DRIVER_PRIVATE
