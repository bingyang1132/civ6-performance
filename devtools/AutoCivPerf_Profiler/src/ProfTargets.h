// Target description shared by the generated table, the plugin and the offline tests.
#pragma once
#include <cstddef>
#include <cstdint>

namespace acp {

enum AcpMode : int { kModeTimed = 0, kModeCount = 1 };
enum AcpSig : int { kSigGeneric = 0, kSigPath = 1 };

enum AcpFlags : int {
    kFlagPlayerArg0 = 1,   // arg0 is GameCore::Player::Instance*: sets the thread's player context
    kFlagFlushPoint = 2,   // Game::Processor::Update: flush after the outermost frame if a turn ended
    kFlagTurnEnd = 4,      // Game::Processor::EndTurn: marks the turn end, reads the turn number
    kFlagLuaNameA1 = 8,    // const char* event name in arg1 (Lua::Utility::CallHook)
    kFlagLuaNameA2 = 16,   // const char* event name in arg2 (Lua::Utility::SendLuaEvent)
    kFlagDeferred = 32,    // installed on the first flush-point call (after every plugin's OnLoad) and only
                           // if the entry bytes are still original: never takes an address another plugin hooks
};

struct TargetDef {
    int id;
    const char* label;
    const char* group;
    uintptr_t rva;
    int mode;
    int flags;
    int sig;
    const unsigned char* prologue;
    size_t prologueLen;
};

}  // namespace acp
