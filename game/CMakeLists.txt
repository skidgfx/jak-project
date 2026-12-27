# Set a more convenient ARM flag
# match the __aarch64__ source guards
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" OG_PROCESSOR_LOWER)
if (OG_PROCESSOR_LOWER MATCHES "^(arm64|aarch64)$")
    set(ARM64_ARCH TRUE)
    message(STATUS "ARM64 architecture detected (${CMAKE_SYSTEM_PROCESSOR})")
else ()
    set(ARM64_ARCH FALSE)
    message(STATUS "Non-ARM64 architecture detected (${CMAKE_SYSTEM_PROCESSOR})")
endif ()

if (ARM64_ARCH)
    # Add your ARM64-specific configuration or build options here
    set(OG_ASM_FUNCS_FILE kernel/asm_funcs_arm64.s)
    enable_language(ASM)
    set(CMAKE_ASM_SOURCE_FILE_EXTENSIONS ${CMAKE_ASM_SOURCE_FILE_EXTENSIONS} s)
    # pass -arch only to Apple Clang
    if (APPLE)
        set_source_files_properties(${OG_ASM_FUNCS_FILE} PROPERTIES COMPILE_FLAGS "-arch arm64 -g")
    else ()
        set_source_files_properties(${OG_ASM_FUNCS_FILE} PROPERTIES COMPILE_FLAGS "-g")
    endif ()
elseif (OG_ARM32)
    set(OG_ASM_FUNCS_FILE kernel/aot/goal_aot_arm.c kernel/aot/aot_link.cpp
            kernel/aot/aot_mips2c.cpp)
    # GOAL code keeps the EE memory base in r10 and the process pointer in r11.
    set_source_files_properties(kernel/aot/goal_aot_arm.c PROPERTIES COMPILE_OPTIONS
            "-ffixed-r10;-ffixed-r11;-O2;-fno-strict-aliasing")
    # these have functions which are called directly by GOAL and read the process pointer.
    set_source_files_properties(kernel/jak1/kscheme.cpp kernel/jak2/kscheme.cpp
            kernel/jak3/kscheme.cpp kernel/jakx/kscheme.cpp kernel/aot/aot_mips2c.cpp
            PROPERTIES COMPILE_OPTIONS "-ffixed-r11")
else ()
    set(OG_ASM_FUNCS_FILE kernel/asm_funcs_x86_64.asm)
    enable_language(ASM_NASM)
    set(CMAKE_ASM_NASM_SOURCE_FILE_EXTENSIONS ${CMAKE_ASM_NASM_SOURCE_FILE_EXTENSIONS} asm)
    set(CMAKE_ASM_NASM_COMPILE_OBJECT "<CMAKE_ASM_NASM_COMPILER> <INCLUDES> -f ${CMAKE_ASM_NASM_OBJECT_FORMAT} -o <OBJECT> <SOURCE>")
    set_source_files_properties(${OG_ASM_FUNCS_FILE} PROPERTIES COMPILE_FLAGS "-g")
endif ()

set(RUNTIME_SOURCE
        external/discord_jak1.cpp
        external/discord_jak2.cpp
        external/discord_jak3.cpp
        external/discord_jakx.cpp
        external/discord.cpp
        graphics/display.cpp
        graphics/gfx_test.cpp
        graphics/gfx.cpp
        graphics/jak2_texture_remap.cpp
        graphics/jak3_texture_remap.cpp
        graphics/jakx_texture_remap.cpp
        graphics/screenshot.cpp
        graphics/opengl_renderer/background/background_common.cpp
        graphics/opengl_renderer/background/Hfrag.cpp
        graphics/opengl_renderer/background/Shrub.cpp
        graphics/opengl_renderer/background/TFragment.cpp
        graphics/opengl_renderer/background/Tie3.cpp
        graphics/opengl_renderer/BlitDisplays.cpp
        graphics/opengl_renderer/BucketRenderer.cpp
        graphics/opengl_renderer/CollideMeshRenderer.cpp
        graphics/opengl_renderer/debug_gui.cpp
        graphics/opengl_renderer/DepthCue.cpp
        graphics/opengl_renderer/DirectRenderer.cpp
        graphics/opengl_renderer/DirectRenderer2.cpp
        graphics/opengl_renderer/dma_helpers.cpp
        graphics/opengl_renderer/EyeRenderer.cpp
        graphics/opengl_renderer/foreground/Generic2_Build.cpp
        graphics/opengl_renderer/foreground/Generic2_DMA.cpp
        graphics/opengl_renderer/foreground/Generic2_OpenGL.cpp
        graphics/opengl_renderer/foreground/Generic2.cpp
        graphics/opengl_renderer/foreground/Generic2BucketRenderer.cpp
        graphics/opengl_renderer/foreground/Merc2.cpp
        graphics/opengl_renderer/foreground/Merc2BucketRenderer.cpp
        graphics/opengl_renderer/foreground/Shadow2.cpp
        graphics/opengl_renderer/loader/Loader.cpp
        graphics/opengl_renderer/loader/LoaderStages.cpp
        graphics/opengl_renderer/loader/static_strips.cpp
        graphics/opengl_renderer/ocean/CommonOceanRenderer.cpp
        graphics/opengl_renderer/ocean/OceanEnvmap.cpp
        graphics/opengl_renderer/ocean/OceanMid_PS2.cpp
        graphics/opengl_renderer/ocean/OceanMid.cpp
        graphics/opengl_renderer/ocean/OceanMidAndFar.cpp
        graphics/opengl_renderer/ocean/OceanMidWorker.cpp
        graphics/opengl_renderer/ocean/OceanNear_PS2.cpp
        graphics/opengl_renderer/ocean/OceanNear.cpp
        graphics/opengl_renderer/ocean/OceanTexture_PC.cpp
        graphics/opengl_renderer/ocean/OceanTexture.cpp
        graphics/opengl_renderer/opengl_utils.cpp
        graphics/opengl_renderer/MovieRenderer.cpp
        graphics/opengl_renderer/OpenGLRenderer.cpp
        graphics/opengl_renderer/Profiler.cpp
        graphics/opengl_renderer/ProgressRenderer.cpp
        graphics/opengl_renderer/Shader.cpp
        graphics/opengl_renderer/Shadow_PS2.cpp
        graphics/opengl_renderer/RenderWorker.cpp
        graphics/opengl_renderer/ShadowRenderer.cpp
        graphics/opengl_renderer/SkyBlendCPU.cpp
        graphics/opengl_renderer/SkyBlendGPU.cpp
        graphics/opengl_renderer/SkyRenderer.cpp
        graphics/opengl_renderer/SlowTimeEffect.cpp
        graphics/opengl_renderer/sprite/GlowRenderer.cpp
        graphics/opengl_renderer/sprite/Sprite3_Distort.cpp
        graphics/opengl_renderer/sprite/Sprite3_Glow.cpp
        graphics/opengl_renderer/sprite/Sprite3.cpp
        graphics/opengl_renderer/TextureAnimator.cpp
        graphics/opengl_renderer/TextureAnimatorDefs.cpp
        graphics/opengl_renderer/TextureAnimatorDefsJak2.cpp
        graphics/opengl_renderer/TextureAnimatorDefsJak3.cpp
        graphics/opengl_renderer/TextureAnimatorDefsJakX.cpp
        graphics/opengl_renderer/TextureUploadHandler.cpp
        graphics/opengl_renderer/CarTextureRenderer.cpp
        graphics/opengl_renderer/VisDataHandler.cpp
        graphics/opengl_renderer/Warp.cpp
        graphics/pipelines/opengl.cpp
        graphics/sceGraphicsInterface.cpp
        graphics/texture/jak1_tpage_dir.cpp
        graphics/texture/jak2_tpage_dir.cpp
        graphics/texture/jak3_tpage_dir.cpp
        graphics/texture/jakx_tpage_dir.cpp
        graphics/texture/TextureConverter.cpp
        graphics/texture/TexturePool.cpp
        graphics/video/VideoDecoder.cpp
        ${OG_ASM_FUNCS_FILE}
        kernel/common/fileio.cpp
        kernel/common/kboot.cpp
        kernel/common/kdgo.cpp
        kernel/common/kdsnetm.cpp
        kernel/common/klink.cpp
        kernel/common/klisten.cpp
        kernel/common/kmachine.cpp
        kernel/common/kmalloc.cpp
        kernel/common/kmemcard.cpp
        kernel/common/kprint.cpp
        kernel/common/kscheme.cpp
        kernel/common/ksocket.cpp
        kernel/common/ksound.cpp
        kernel/jak1/fileio.cpp
        kernel/jak1/kboot.cpp
        kernel/jak1/kdgo.cpp
        kernel/jak1/klink.cpp
        kernel/jak1/klisten.cpp
        kernel/jak1/kmachine.cpp
        kernel/jak1/kprint.cpp
        kernel/jak1/kscheme.cpp
        kernel/jak1/ksound.cpp
        kernel/jak2/fileio.cpp
        kernel/jak2/kboot.cpp
        kernel/jak2/kdgo.cpp
        kernel/jak2/klink.cpp
        kernel/jak2/klisten.cpp
        kernel/jak2/kmachine.cpp
        kernel/jak2/kmachine_extras.cpp
        kernel/jak2/kmalloc.cpp
        kernel/jak2/kprint.cpp
        kernel/jak2/kscheme.cpp
        kernel/jak2/ksound.cpp
        kernel/jak3/fileio.cpp
        kernel/jak3/kboot.cpp
        kernel/jak3/kdgo.cpp
        kernel/jak3/kdsnetm.cpp
        kernel/jak3/klink.cpp
        kernel/jak3/klisten.cpp
        kernel/jak3/kmachine.cpp
        kernel/jak3/kmachine_extras.cpp
        kernel/jak3/kmalloc.cpp
        kernel/jak3/kmemcard.cpp
        kernel/jak3/kprint.cpp
        kernel/jak3/kscheme.cpp
        kernel/jak3/ksocket.cpp
        kernel/jak3/ksound.cpp
        kernel/jakx/fileio.cpp
        kernel/jakx/kboot.cpp
        kernel/jakx/kdgo.cpp
        kernel/jakx/kdsnetm.cpp
        kernel/jakx/klink.cpp
        kernel/jakx/klisten.cpp
        kernel/jakx/kmachine.cpp
        kernel/jakx/kmachine_extras.cpp
        kernel/jakx/kmalloc.cpp
        kernel/jakx/kfmv.cpp
        kernel/jakx/kmemcard.cpp
        kernel/jakx/knetwork.cpp
        kernel/jakx/kprint.cpp
        kernel/jakx/kscheme.cpp
        kernel/jakx/ksocket.cpp
        kernel/jakx/ksound.cpp
        mips2c/jak1_functions/bones.cpp
        mips2c/jak1_functions/collide_cache.cpp
        mips2c/jak1_functions/collide_edge_grab.cpp
        mips2c/jak1_functions/collide_func.cpp
        mips2c/jak1_functions/collide_mesh.cpp
        mips2c/jak1_functions/collide_probe.cpp
        mips2c/jak1_functions/draw_string.cpp
        mips2c/jak1_functions/generic_effect.cpp
        mips2c/jak1_functions/generic_effect2.cpp
        mips2c/jak1_functions/generic_merc.cpp
        mips2c/jak1_functions/generic_tie.cpp
        mips2c/jak1_functions/joint.cpp
        mips2c/jak1_functions/merc_blend_shape.cpp
        mips2c/jak1_functions/ocean_vu0.cpp
        mips2c/jak1_functions/ocean.cpp
        mips2c/jak1_functions/ripple.cpp
        mips2c/jak1_functions/shadow.cpp
        mips2c/jak1_functions/sky_tng.cpp
        mips2c/jak1_functions/sparticle_launcher.cpp
        mips2c/jak1_functions/sparticle.cpp
        mips2c/jak1_functions/test_func.cpp
        mips2c/jak1_functions/texture.cpp
        mips2c/jak1_functions/tfrag.cpp
        mips2c/jak1_functions/tie_methods.cpp
        mips2c/jak1_functions/time_of_day.cpp
        mips2c/jak2_functions/bones.cpp
        mips2c/jak2_functions/collide_cache.cpp
        mips2c/jak2_functions/collide_edge_grab.cpp
        mips2c/jak2_functions/collide_func.cpp
        mips2c/jak2_functions/collide_hash.cpp
        mips2c/jak2_functions/collide_mesh.cpp
        mips2c/jak2_functions/debug.cpp
        mips2c/jak2_functions/font.cpp
        mips2c/jak2_functions/foreground.cpp
        mips2c/jak2_functions/generic_effect.cpp
        mips2c/jak2_functions/generic_merc.cpp
        mips2c/jak2_functions/joint.cpp
        mips2c/jak2_functions/lights.cpp
        mips2c/jak2_functions/merc_blend_shape.cpp
        mips2c/jak2_functions/nav_control.cpp
        mips2c/jak2_functions/nav_mesh.cpp
        mips2c/jak2_functions/ocean_vu0.cpp
        mips2c/jak2_functions/ocean.cpp
        mips2c/jak2_functions/ripple.cpp
        mips2c/jak2_functions/shadow.cpp
        mips2c/jak2_functions/sky.cpp
        mips2c/jak2_functions/sparticle_launcher.cpp
        mips2c/jak2_functions/sparticle.cpp
        mips2c/jak2_functions/spatial_hash.cpp
        mips2c/jak2_functions/squid.cpp
        mips2c/jak2_functions/texture.cpp
        mips2c/jak2_functions/vortex.cpp
        mips2c/jak3_functions/collide_func.cpp
        mips2c/jak3_functions/debug.cpp
        mips2c/jak3_functions/font.cpp
        mips2c/jak3_functions/foreground.cpp
        mips2c/jak3_functions/generic_effect.cpp
        mips2c/jak3_functions/joint.cpp
        mips2c/jak3_functions/lights.cpp
        mips2c/jak3_functions/sky.cpp
        mips2c/jak3_functions/texture.cpp
        mips2c/jak3_functions/particle_curves.cpp
        mips2c/jak3_functions/cloth.cpp
        mips2c/jak3_functions/collide_cache.cpp
        mips2c/jak3_functions/collide_hash.cpp
        mips2c/jak3_functions/collide_edge_grab.cpp
        mips2c/jak3_functions/collide_mesh.cpp
        mips2c/jak3_functions/spatial_hash.cpp
        mips2c/jak3_functions/sparticle.cpp
        mips2c/jak3_functions/sparticle_launcher.cpp
        mips2c/jak3_functions/nav_control.cpp
        mips2c/jak3_functions/nav_engine.cpp
        mips2c/jak3_functions/merc_blend_shape.cpp
        mips2c/jak3_functions/wvehicle_part.cpp
        mips2c/jak3_functions/ripple.cpp
        mips2c/jak3_functions/shadow.cpp
        mips2c/jak3_functions/ocean.cpp
        mips2c/jak3_functions/ocean_vu0.cpp
        mips2c/jak3_functions/generic_merc.cpp
        mips2c/jakx_functions/collide_func.cpp
        mips2c/jakx_functions/debug.cpp
        mips2c/jakx_functions/font.cpp
        mips2c/jakx_functions/generic_effect.cpp
        mips2c/jakx_functions/joint.cpp
        mips2c/jakx_functions/lights.cpp
        mips2c/jakx_functions/sky.cpp
        mips2c/jakx_functions/texture.cpp
        mips2c/jakx_functions/particle_curves.cpp
        mips2c/jakx_functions/cloth.cpp
        mips2c/jakx_functions/collide_hash.cpp
        mips2c/jakx_functions/spatial_hash.cpp
        mips2c/jakx_functions/sparticle.cpp
        mips2c/jakx_functions/sparticle_launcher.cpp
        mips2c/jakx_functions/nav_control.cpp
        mips2c/jakx_functions/nav_engine.cpp
        mips2c/jakx_functions/merc_blend_shape.cpp
        mips2c/jakx_functions/wvehicle_part.cpp
        mips2c/jakx_functions/ripple.cpp
        mips2c/jakx_functions/shadow.cpp
        mips2c/jakx_functions/ocean.cpp
        mips2c/jakx_functions/generic_merc.cpp
        mips2c/mips2c_table.cpp
        overlord/common/dma.cpp
        overlord/common/fake_iso.cpp
        overlord/common/iso_api.cpp
        overlord/common/iso.cpp
        overlord/common/isocommon.cpp
        overlord/common/989_plugins/plugin_strv.cpp
        overlord/common/overlord.cpp
        overlord/common/sbank.cpp
        overlord/common/soundcommon.cpp
        overlord/common/srpc.cpp
        overlord/common/ssound.cpp
        overlord/jak1/dma.cpp
        overlord/jak1/fake_iso.cpp
        overlord/jak1/iso_api.cpp
        overlord/jak1/iso_queue.cpp
        overlord/jak1/iso.cpp
        overlord/jak1/isocommon.cpp
        overlord/jak1/overlord.cpp
        overlord/jak1/ramdisk.cpp
        overlord/jak1/srpc.cpp
        overlord/jak1/ssound.cpp
        overlord/jak1/stream.cpp
        overlord/jak2/dma.cpp
        overlord/jak2/iso_api.cpp
        overlord/jak2/iso_cd.cpp
        overlord/jak2/iso_queue.cpp
        overlord/jak2/iso.cpp
        overlord/jak2/list.cpp
        overlord/jak2/overlord.cpp
        overlord/jak2/pages.cpp
        overlord/jak2/989_plugins/plugin_strv.cpp
        overlord/jak2/spustreams.cpp
        overlord/jak2/srpc.cpp
        overlord/jak2/ssound.cpp
        overlord/jak2/stream.cpp
        overlord/jak2/streamlfo.cpp
        overlord/jak2/streamlist.cpp
        overlord/jak2/vag.cpp
        overlord/jak3/overlord.cpp
        overlord/jak3/pagemanager.cpp
        overlord/jak3/iso_cd.cpp
        overlord/jak3/dma.cpp
        overlord/jak3/iso.cpp
        overlord/jak3/iso_queue.cpp
        overlord/jak3/srpc.cpp
        overlord/jak3/vag.cpp
        overlord/jak3/ssound.cpp
        overlord/jak3/iso_api.cpp
        overlord/jak3/spustreams.cpp
        overlord/jak3/list.cpp
        overlord/jak3/vblank_handler.cpp
        overlord/jak3/dvd_driver.cpp
        overlord/jak3/basefile.cpp
        overlord/jak3/basefilesystem.cpp
        overlord/jak3/ramdisk.cpp
        overlord/jak3/isocommon.cpp
        overlord/jak3/init.cpp
        overlord/jak3/stream.cpp
        overlord/jak3/sbank.cpp
        overlord/jak3/soundcommon.cpp
        overlord/jak3/streamlist.cpp
        overlord/jak3/989_plugins/plugin_strv.cpp
        overlord/jakx/overlord.cpp
        overlord/jakx/pagemanager.cpp
        overlord/jakx/iso_cd.cpp
        overlord/jakx/dma.cpp
        overlord/jakx/iso.cpp
        overlord/jakx/iso_queue.cpp
        overlord/jakx/srpc.cpp
        overlord/jakx/vag.cpp
        overlord/jakx/ssound.cpp
        overlord/jakx/iso_api.cpp
        overlord/jakx/spustreams.cpp
        overlord/jakx/list.cpp
        overlord/jakx/vblank_handler.cpp
        overlord/jakx/dvd_driver.cpp
        overlord/jakx/basefile.cpp
        overlord/jakx/basefilesystem.cpp
        overlord/jakx/ramdisk.cpp
        overlord/jakx/isocommon.cpp
        overlord/jakx/init.cpp
        overlord/jakx/stream.cpp
        overlord/jakx/sbank.cpp
        overlord/jakx/soundcommon.cpp
        overlord/jakx/streamlist.cpp
        runtime.cpp
        sce/deci2.cpp
        sce/iop.cpp
        sce/libcdvd_ee.cpp
        sce/libdma.cpp
        sce/libgraph.cpp
        sce/libpad.cpp
        sce/libscf.cpp
        sce/sif_ee_memcard.cpp
        sce/sif_ee.cpp
        sce/stubs.cpp
        settings/settings.cpp
        system/background_worker.cpp
        system/Deci2Server.cpp
        system/hid/devices/dualsense_effects.cpp
        system/hid/devices/game_controller.cpp
        system/hid/devices/keyboard.cpp
        system/hid/devices/mouse.cpp
        system/hid/display_manager.cpp
        system/hid/input_bindings.cpp
        system/hid/input_manager.cpp
        system/hid/sdl_util.cpp
        system/IOP_Kernel.cpp
        system/iop_thread.cpp
        system/SystemThread.cpp
        tools/filter_menu/filter_menu.cpp
        tools/subtitle_editor/subtitle_editor_db.cpp
        tools/subtitle_editor/subtitle_editor_repl_client.cpp
        tools/subtitle_editor/subtitle_editor.cpp
)

add_subdirectory(sound)

if (NOT VITA)
    set(GLAD_SOURCE "../third-party/glad/src/glad.c")
endif ()

# we build the runtime as a static library.
add_library(runtime STATIC ${RUNTIME_SOURCE} ${GLAD_SOURCE})

target_link_libraries(runtime common fmt SDL3::SDL3 imgui discord-rpc sound stb_image libco)
if (NOT OG_CONSOLE_BUILD)
    target_link_libraries(runtime libcurl)
endif ()
if (WIN32)
    target_link_libraries(runtime mman)
elseif (NOT OG_CONSOLE_BUILD OR (OG_ARM32 AND CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    # on the consoles, threads and dlopen are in libkernel
    target_link_libraries(runtime pthread dl)
endif ()

option(OG_GLES_SHADERS "Render jak 1 with the shaders for the PS Vita" OFF)
if (OG_GLES_SHADERS OR VITA)
    target_compile_definitions(runtime PUBLIC OG_GLES_SHADERS)
endif ()

if (TARGET ffmpeg)
    target_sources(runtime PRIVATE graphics/video/FFmpegVideoDecoder.cpp)
    target_compile_definitions(runtime PRIVATE OPENGOAL_FFMPEG)
    target_link_libraries(runtime ffmpeg)
endif ()

add_executable(gk main.cpp)
target_link_libraries(gk PRIVATE runtime)
if (OG_ARM32)
    # library of GOAL code compiled through C, see scripts/console/aot.mk
    set(GOAL_AOT_LIBRARY "" CACHE FILEPATH "Library with the compiled GOAL code")
    if (NOT GOAL_AOT_LIBRARY)
        message(FATAL_ERROR "Set GOAL_AOT_LIBRARY to the library built by scripts/console/aot.mk")
    endif ()
    target_link_libraries(runtime ${GOAL_AOT_LIBRARY})
endif ()
if (VITA)
    include("${VITASDK}/share/vita.cmake" REQUIRED)
    set(VITA_SAMPLES ${VITASDK}/share/gcc-arm-vita-eabi/samples/common)
    # vitaGL, built with the options in scripts/console/README.md
    set(VITAGL_DIR "" CACHE PATH "Folder of the vitaGL source code, with libvitaGL.a")
    if (NOT VITAGL_DIR)
        message(FATAL_ERROR "Set VITAGL_DIR to the folder with vitaGL")
    endif ()
    target_include_directories(runtime PUBLIC ${VITAGL_DIR}/source)
    target_sources(runtime PRIVATE system/vita/frame_timer.cpp system/vita/vita_pad.cpp)
    target_sources(gk PRIVATE system/vita/vita_main.cpp system/vita/vita_gl.cpp system/vita/posix_stubs.c ${VITA_SAMPLES}/debugScreen.c)
    target_include_directories(gk PRIVATE ${VITA_SAMPLES})
    target_link_libraries(gk PRIVATE -pthread ${VITAGL_DIR}/libvitaGL.a
            vitashark mathneon SceShaccCgExt taihen_stub SceShaccCg_stub SceKernelDmacMgr_stub SceGxm_stub
            SceCommonDialog_stub SceAppMgr_stub SceDisplay_stub ScePower_stub SceAudio_stub)
    target_link_options(gk PRIVATE -Wl,--wrap=sceClibPrintf -Wl,-T,${CMAKE_CURRENT_SOURCE_DIR}/system/vita/gap.ld)
    # extended memory mode, 365 MB for the program
    set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")
    vita_create_self(eboot.bin gk UNSAFE)
    set(VITA_GAME_DATA "" CACHE PATH "Folder to put in the VPK as data/")
    set(VITA_VPK_FILES FILE ${CMAKE_CURRENT_SOURCE_DIR}/graphics/opengl_renderer/shaders/vita shaders)
    if (VITA_GAME_DATA)
        list(APPEND VITA_VPK_FILES FILE ${VITA_GAME_DATA} data)
    endif ()
    vita_create_vpk(opengoal.vpk "JAKG00001" eboot.bin
            VERSION "00.01" NAME "OpenGOAL Jak 1" ${VITA_VPK_FILES})
endif ()
if (PS4)
    # ps4-kit (included by the top-level CMakeLists.txt): its runtime (heap, stdio locking, file
    # layer, crash log) and eboot.bin packaging; OpenGL through ps4gl.
    include(${CMAKE_SOURCE_DIR}/scripts/console/ps4/ps4gl.cmake)
    ps4gl_link(gk)
    target_sources(gk PRIVATE system/ps4/ps4_diag.cpp system/ps4/ps4_game_data.cpp
                              system/ps4/ps4_launcher.cpp
                              ${CMAKE_SOURCE_DIR}/third-party/qrcodegen/qrcodegen.c)
    # The controller (SDL_ps4video.c, compiled into SDL3-static) and sound (989snd/player.cpp).
    target_link_libraries(gk PRIVATE -lScePad -lSceUserService -lSceAudioOut)
    # ps4_diag.cpp counts the live pthread sync objects (the kernel pool they come from is small).
    foreach (fn pthread_mutex_init pthread_mutex_destroy pthread_cond_init pthread_cond_destroy
                pthread_rwlock_init pthread_rwlock_destroy sem_init sem_destroy)
        target_link_options(gk PRIVATE --wrap=${fn})
    endforeach ()
    target_include_directories(gk PRIVATE ${PS4_KIT_DIR}/runtime)
    ps4_kit_app(gk)
    # ps4-kit's getaddrinfo wrapper calls the C library's: pull that member in, or the plain name
    # stays an import that the eboot tool rejects
    target_link_options(gk PRIVATE --undefined=getaddrinfo)
endif ()
if (TARGET ffmpeg)
    add_custom_command(TARGET gk POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${FFMPEG_RUNTIME_LIBS} $<TARGET_FILE_DIR:gk>)
    if (APPLE)
        set_target_properties(gk PROPERTIES BUILD_RPATH "@loader_path" INSTALL_RPATH "@loader_path")
    elseif (UNIX)
        set_target_properties(gk PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
    endif ()
endif ()
if (WIN32)
    set_target_properties(gk PROPERTIES VS_DPI_AWARE "PerMonitor")
endif ()
