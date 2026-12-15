// Code checks that justify the two data reads the profiler makes (turn number, player id).
// Pure byte comparisons on already prologue-verified functions; shared with the offline tests.
#pragma once
#include <cstdint>
#include <cstring>

namespace acp {

constexpr uintptr_t kRvaEndTurn = 0x49900;          // GameCore::Game::Processor::EndTurn
constexpr uintptr_t kRvaPlayerUpdate = 0x5e2d0;     // GameCore::Player::Processor::Update
constexpr uintptr_t kRvaCurrentGame = 0xb8aa68;     // GameCore::Context::Globals::ms_pkCurrentGame
constexpr size_t kOffGameTurn = 0xc0;               // EndTurn formats "Game Turn Ended: %i" from [game+0xc0]
constexpr size_t kOffPlayerId = 0xd8;               // Update formats "player=%d" from [player+0xd8]

// EndTurn+0x71: 48 8B 05 disp32   mov rax,[rip+disp32]   ; operand must be image+kRvaCurrentGame
// EndTurn+0x7f: 8B 90 C0 00 00 00 mov edx,[rax+0xc0]
// Returns the address of ms_pkCurrentGame or 0.
inline uintptr_t VerifyTurnRead(const unsigned char* endTurn, uintptr_t imageBase) {
    static const unsigned char kMovRip[] = { 0x48, 0x8B, 0x05 };
    static const unsigned char kTurnRead[] = { 0x8B, 0x90, 0xC0, 0x00, 0x00, 0x00 };
    if (!endTurn || memcmp(endTurn + 0x71, kMovRip, 3) != 0 || memcmp(endTurn + 0x7f, kTurnRead, 6) != 0) return 0;
    int32_t disp = 0;
    memcpy(&disp, endTurn + 0x74, 4);
    const uintptr_t operand = reinterpret_cast<uintptr_t>(endTurn + 0x71) + 7 + static_cast<intptr_t>(disp);
    return operand == imageBase + kRvaCurrentGame ? operand : 0;
}

// Player::Processor::Update+0xd3: 44 8B 83 D8 00 00 00  mov r8d,[rbx+0xd8]
// Player::Processor::Update+0x10f: 8B 83 D8 00 00 00    mov eax,[rbx+0xd8]
inline bool VerifyPlayerIdRead(const unsigned char* upd) {
    static const unsigned char kId1[] = { 0x44, 0x8B, 0x83, 0xD8, 0x00, 0x00, 0x00 };
    static const unsigned char kId2[] = { 0x8B, 0x83, 0xD8, 0x00, 0x00, 0x00 };
    return upd && memcmp(upd + 0xd3, kId1, 7) == 0 && memcmp(upd + 0x10f, kId2, 6) == 0;
}

}  // namespace acp
