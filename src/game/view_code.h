// The two pieces of machine code first person needs inside the game, and the numbers they work with. They live in a page
// of their own that is never freed, so they never call into the plugin, which can be reloaded at any time.
// See pilot_camera.h, and tests/view_test.cpp, which runs them.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace view {

// One picture's camera, as far as we know it: axes, place (its last number says which 32 m tile), field of view.
struct alignas(16) Frame {
    float right[4], forward[4], up[4], place[4], unknown[4], fov;
};
static_assert(offsetof(Frame, place) == 0x30 && offsetof(Frame, fov) == 0x50);

// What the second piece reads. Plain numbers: the plugin writes them, the game's threads read them.
struct Wanted {
    uint32_t on = 0;
    float fov = 0;                                     // degrees, top to bottom
    float from = 0, to = 0;                            // only cameras the game gives a field of view between these
    float right[4] = {}, forward[4] = {}, up[4] = {};  // metres, three times the same number and a 0
    void eye(double r, double f, double u) {
        for (int i = 0; i < 3; ++i) right[i] = float(r), forward[i] = float(f), up[i] = float(u);
    }
    // Never a number the game uses itself: a camera that has it was done already and is only being copied on.
    static float mark(double degrees) { return float(degrees) + 0.0137f; }
};
static_assert(offsetof(Wanted, right) == 0x10 && offsetof(Wanted, up) == 0x30);

// Notes the camera object the game passes along (rcx), then goes on to where the call was meant to go.
constexpr size_t kCatchSize = 0x48, kCaught = 0x40;  // kCaught: where it is noted
inline void writeCatch(uint8_t* to, uint64_t target) {
    static constexpr uint8_t code[] = {0x48, 0x89, 0x0D, 0x39, 0x00, 0x00, 0x00,  // mov [rip+39h], rcx
                                       0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};       // jmp [rip]
    std::memset(to, 0, kCatchSize);
    std::memcpy(to, code, sizeof code);
    std::memcpy(to + sizeof code, &target, sizeof target);
}

// Where the game copies a camera (rcx: the copy, xmm0: its field of view, about to be stored), sets the field of view
// and moves the eye along the camera's own axes. rax, xmm1 and xmm2 are free there.
constexpr size_t kShiftSize = 117;
inline void writeShift(uint8_t* to, uint64_t wanted, uint64_t back) {
    static constexpr uint8_t code[] = {
        0x48, 0xB8, 0,    0,    0,    0,    0,    0,    0,    0,     // mov rax, wanted
        0x83, 0x38, 0x00, 0x74, 0x53,                                // off? store
        0xC5, 0xF8, 0x2E, 0x40, 0x04, 0x74, 0x4C,                    // done already? store
        0xC5, 0xF8, 0x2E, 0x40, 0x08, 0x72, 0x45,                    // below from? store
        0xC5, 0xF8, 0x2E, 0x40, 0x0C, 0x77, 0x3E,                    // above to? store
        0xC5, 0xFA, 0x10, 0x40, 0x04,                                // xmm0 = fov
        0xC5, 0xF8, 0x10, 0x48, 0x10, 0xC5, 0xF0, 0x59, 0x09,        // xmm1 = right * the camera's right
        0xC5, 0xF8, 0x10, 0x50, 0x20, 0xC5, 0xE8, 0x59, 0x51, 0x10,  // + forward
        0xC5, 0xF0, 0x58, 0xCA,                                      //
        0xC5, 0xF8, 0x10, 0x50, 0x30, 0xC5, 0xE8, 0x59, 0x51, 0x20,  // + up
        0xC5, 0xF0, 0x58, 0xCA,                                      //
        0xC5, 0xF8, 0x28, 0x51, 0x30, 0xC5, 0xF0, 0x58, 0xCA,        // + place
        0xC4, 0xE3, 0x71, 0x0C, 0xCA, 0x08,                          // but its tile stays as it is
        0xC5, 0xF8, 0x29, 0x49, 0x30,                                //
        0xC5, 0xFA, 0x11, 0x41, 0x50,                                // store: what the game did here
        0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};                         // jmp [rip]
    static_assert(sizeof code + 8 == kShiftSize);
    std::memcpy(to, code, sizeof code);
    std::memcpy(to + 2, &wanted, sizeof wanted);
    std::memcpy(to + sizeof code, &back, sizeof back);
}

}  // namespace view
