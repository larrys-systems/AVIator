// The two pieces of machine code first person needs inside the game, and the numbers they work with. They live in a page
// of their own that is never freed, so they never call into the plugin, which can be reloaded at any time.
// See pilot_camera.h, and tests/view_test.cpp, which runs them.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace view {

// What the game's component is asked for: a view, or none.
constexpr int32_t kNone = -1, kOutside = 0, kFirst = 2;
// What to ask for again once first person is over, from what was asked for before it. The outside view is never worth
// keeping: it is only what a reload left behind, and it keeps the game from its own first person, which the phone needs.
inline int32_t afterwards(int32_t before) {
    return before == kOutside ? kNone : before;
}

// One picture's camera, as far as we know it: axes, place (its last number says which 32 m tile), field of view.
struct alignas(16) Frame {
    float right[4], forward[4], up[4], place[4], unknown[4], fov;
};
static_assert(offsetof(Frame, place) == 0x30 && offsetof(Frame, fov) == 0x50);

// What the second piece reads, and what it saw. Plain numbers, shared with the game's threads.
struct Wanted {
    uint32_t on = 0;
    float fov = 0;                                     // degrees, top to bottom
    float from = 0, to = 0;                            // only cameras the game gives a field of view between these
    float right[4] = {}, forward[4] = {}, up[4] = {};  // metres, three times the same number and a 0
    uint64_t heli = 0;                                 // the entity: +0x40 its axes, +0x70 its place
    uint32_t count = 0, last = 0;                      // cameras it moved so far; the newest place in Done
    float still[4] = {};                               // how much of the game's own eye is taken away, 0..1
    float tile[4] = {32, 32, 0, 0};
    float seen[4] = {};  // where the game had the eye, along the helicopter's axes: right, forward, up
    float reach = 9;     // square metres. What is further from the helicopter isn't its pilot's eye, see reachFor

    // eye: where it is held. add: how far you moved it. still: 1 held there, 0 goes along with the head.
    void set(const float* eye, double addRight, double addForward, double addUp, double hold) {
        for (int i = 0; i < 3; ++i) {
            right[i] = float(eye[0] * hold + addRight);
            forward[i] = float(eye[1] * hold + addForward);
            up[i] = float(eye[2] * hold + addUp);
            still[i] = float(hold);
        }
    }
    // Never a number the game uses itself. The game keeps it for later pictures, whose eye is a new one, so it only says
    // that this is the pilot's view, not that the eye was moved already. That is what Done is for.
    static float mark(double degrees) { return float(degrees) + 0.0137f; }
};
static_assert(offsetof(Wanted, right) == 0x10 && offsetof(Wanted, heli) == 0x40 && offsetof(Wanted, count) == 0x48 &&
              offsetof(Wanted, still) == 0x50 && offsetof(Wanted, tile) == 0x60 && offsetof(Wanted, seen) == 0x70 &&
              offsetof(Wanted, reach) == 0x80);

// How far from the middle of the helicopter the pilot's eye may be, squared. pilot: how far away the pilot sits, metres.
// In a Cargobob that is more than the 3 m that do for a small one.
inline float reachFor(double pilot) {
    const double most = std::isfinite(pilot) && pilot > 1 && pilot < 30 ? pilot + 2 : 3;
    return float(most * most);
}

// The places it wrote last. A camera that is in one of them is a copy and isn't moved a second time.
struct alignas(16) Done {
    float at[8][4] = {};
};
constexpr size_t kDoneAfter = 0x200;  // from the start of Wanted

// Where the pilot's eye is on average. The game hangs its view on the head, and that sways by some 5 cm in a helicopter.
class Eye {
public:
    float at[3] = {};
    bool known() const { return seconds_ > 0; }
    bool done() const { return seconds_ >= 5; }  // a few breaths. Then it stays, or it would sway along slowly
    void tick(const float* seen, double dt) {
        if (done() || !(dt > 0) || !(dt < 0.5)) return;
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(seen[i])) return;
        seconds_ += dt;
        for (int i = 0; i < 3; ++i) at[i] += float((seen[i] - at[i]) * dt / seconds_);
    }

private:
    double seconds_ = 0;
};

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
// and puts the eye where it is wanted in the helicopter: place += axes * (right, forward, up) - still * (place - heli).
// The game has moved both for the same picture by then, so nothing trembles. rax, xmm1, xmm2, xmm4 and xmm5 are free
// there.
constexpr size_t kShiftSize = 321;
inline void writeShift(uint8_t* to, uint64_t wanted, uint64_t back) {
    // clang-format off
    static constexpr uint8_t code[] = {
        0x48, 0xB8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // mov rax, wanted
        0x83, 0x38, 0x00,  // cmp [rax], 0
        0x0F, 0x84, 0x1B, 0x01, 0x00, 0x00,  // je store
        0xC5, 0xF8, 0x2E, 0x40, 0x04,  // vucomiss xmm0, [rax + 4]
        0x74, 0x16,  // je ours
        0xC5, 0xF8, 0x2E, 0x40, 0x08,  // vucomiss xmm0, [rax + 8]
        0x0F, 0x82, 0x09, 0x01, 0x00, 0x00,  // jb store
        0xC5, 0xF8, 0x2E, 0x40, 0x0C,  // vucomiss xmm0, [rax + 0xc]
        0x0F, 0x87, 0xFE, 0x00, 0x00, 0x00,  // ja store
        0x52,  // ours: push rdx
        0x48, 0x8B, 0x50, 0x40,  // mov rdx, [rax + 0x40]
        0x48, 0x85, 0xD2,  // test rdx, rdx
        0x0F, 0x84, 0xEF, 0x00, 0x00, 0x00,  // je done
        0xC5, 0xF8, 0x10, 0x49, 0x30,  // vmovups xmm1, [rcx + 0x30]
        0xBA, 0x70, 0x00, 0x00, 0x00,  // mov edx, 0x70
        0xC5, 0xF1, 0xEF, 0xA4, 0x10, 0x00, 0x02, 0x00, 0x00,  // again: vpxor xmm4, xmm1, [rax + rdx + 0x200]
        0xC4, 0xE2, 0x79, 0x17, 0xE4,  // vptest xmm4, xmm4
        0x0F, 0x84, 0xCC, 0x00, 0x00, 0x00,  // je copy
        0x83, 0xEA, 0x10,  // sub edx, 0x10
        0x79, 0xE7,  // jns again
        0x48, 0x8B, 0x50, 0x40,  // mov rdx, [rax + 0x40]
        0xC5, 0xF0, 0x5C, 0x4A, 0x70,  // vsubps xmm1, xmm1, [rdx + 0x70]
        0xC5, 0xD8, 0x57, 0xE4,  // vxorps xmm4, xmm4, xmm4
        0xC4, 0xE3, 0x71, 0x0C, 0xCC, 0x08,  // vblendps xmm1, xmm1, xmm4, 8
        0xC4, 0xE2, 0x79, 0x23, 0x51, 0x3C,  // vpmovsxwd xmm2, [rcx + 0x3c]
        0xC4, 0xE2, 0x79, 0x23, 0x62, 0x7C,  // vpmovsxwd xmm4, [rdx + 0x7c]
        0xC5, 0xE9, 0xFA, 0xD4,  // vpsubd xmm2, xmm2, xmm4
        0xC5, 0xF8, 0x5B, 0xD2,  // vcvtdq2ps xmm2, xmm2
        0xC5, 0xE8, 0x59, 0x50, 0x60,  // vmulps xmm2, xmm2, [rax + 0x60]
        0xC5, 0xF0, 0x58, 0xCA,  // vaddps xmm1, xmm1, xmm2
        0xC4, 0xE3, 0x71, 0x40, 0xD1, 0x71,  // vdpps xmm2, xmm1, xmm1, 0x71
        0xC5, 0xF8, 0x2E, 0x90, 0x80, 0x00, 0x00, 0x00,  // vucomiss xmm2, [rax + 0x80]
        0x0F, 0x87, 0x88, 0x00, 0x00, 0x00,  // ja done
        0x0F, 0x8A, 0x82, 0x00, 0x00, 0x00,  // jp done
        0xC4, 0xE3, 0x71, 0x40, 0x52, 0x40, 0x71,  // vdpps xmm2, xmm1, [rdx + 0x40], 0x71
        0xC4, 0xE3, 0x71, 0x40, 0x62, 0x50, 0x72,  // vdpps xmm4, xmm1, [rdx + 0x50], 0x72
        0xC4, 0xE3, 0x71, 0x40, 0x6A, 0x60, 0x74,  // vdpps xmm5, xmm1, [rdx + 0x60], 0x74
        0xC5, 0xE8, 0x56, 0xD4,  // vorps xmm2, xmm2, xmm4
        0xC5, 0xE8, 0x56, 0xD5,  // vorps xmm2, xmm2, xmm5
        0xC5, 0xF8, 0x11, 0x50, 0x70,  // vmovups [rax + 0x70], xmm2
        0xFF, 0x40, 0x48,  // inc [rax + 0x48]
        0xC5, 0xF0, 0x59, 0x48, 0x50,  // vmulps xmm1, xmm1, [rax + 0x50]
        0xC5, 0xF8, 0x10, 0x50, 0x10,  // vmovups xmm2, [rax + 0x10]
        0xC5, 0xE8, 0x59, 0x52, 0x40,  // vmulps xmm2, xmm2, [rdx + 0x40]
        0xC5, 0xF8, 0x10, 0x60, 0x20,  // vmovups xmm4, [rax + 0x20]
        0xC5, 0xD8, 0x59, 0x62, 0x50,  // vmulps xmm4, xmm4, [rdx + 0x50]
        0xC5, 0xE8, 0x58, 0xD4,  // vaddps xmm2, xmm2, xmm4
        0xC5, 0xF8, 0x10, 0x60, 0x30,  // vmovups xmm4, [rax + 0x30]
        0xC5, 0xD8, 0x59, 0x62, 0x60,  // vmulps xmm4, xmm4, [rdx + 0x60]
        0xC5, 0xE8, 0x58, 0xD4,  // vaddps xmm2, xmm2, xmm4
        0xC5, 0xE8, 0x5C, 0xD1,  // vsubps xmm2, xmm2, xmm1
        0xC5, 0xF8, 0x10, 0x61, 0x30,  // vmovups xmm4, [rcx + 0x30]
        0xC5, 0xE8, 0x58, 0xD4,  // vaddps xmm2, xmm2, xmm4
        0xC4, 0xE3, 0x69, 0x0C, 0xD4, 0x08,  // vblendps xmm2, xmm2, xmm4, 8
        0xC5, 0xF8, 0x11, 0x51, 0x30,  // vmovups [rcx + 0x30], xmm2
        0x8B, 0x50, 0x4C,  // mov edx, [rax + 0x4c]
        0x83, 0xC2, 0x10,  // add edx, 0x10
        0x83, 0xE2, 0x70,  // and edx, 0x70
        0x89, 0x50, 0x4C,  // mov [rax + 0x4c], edx
        0xC5, 0xF8, 0x11, 0x94, 0x10, 0x00, 0x02, 0x00, 0x00,  // vmovups [rax + rdx + 0x200], xmm2
        0xC5, 0xFA, 0x10, 0x40, 0x04,  // copy: vmovss xmm0, [rax + 4]
        0x5A,  // done: pop rdx
        0xC5, 0xFA, 0x11, 0x41, 0x50,  // store: vmovss [rcx + 0x50], xmm0, as the game did here
        0xFF, 0x25, 0x00, 0x00, 0x00, 0x00,  // jmp [rip]
    };
    // clang-format on
    static_assert(sizeof code + 8 == kShiftSize);
    std::memcpy(to, code, sizeof code);
    std::memcpy(to + 2, &wanted, sizeof wanted);
    std::memcpy(to + sizeof code, &back, sizeof back);
}

}  // namespace view
