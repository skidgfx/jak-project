/*!
 * @file discord_rpc_stub.cpp
 * Replacement for the discord-rpc library, for platforms without Discord.
 */

#include "discord_rpc.h"

extern "C" {
void Discord_Initialize(const char*, DiscordEventHandlers*, int, const char*) {}
void Discord_Shutdown() {}
void Discord_RunCallbacks() {}
void Discord_UpdatePresence(const DiscordRichPresence*) {}
void Discord_ClearPresence() {}
void Discord_Respond(const char*, int) {}
void Discord_UpdateHandlers(DiscordEventHandlers*) {}
}
