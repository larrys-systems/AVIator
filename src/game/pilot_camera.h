// First person: the game's own, which GTA VI has but doesn't offer, with a field of view and a place of the eye you can
// set. A camera of our own can't do it: scripts miss frames, and in each of them the view would stand still.
//
// Only on build 1.0.2.1, and only if every byte is as expected:
//   - The game keeps the view in a component: +0x98 the view now (0 outside, 2 first person), +0xA8 the one asked for
//     (-1 none; that doesn't switch back, 0 does). To find it, one call that passes it along is sent through our code
//     for a moment. Found by ChuangHoward902 (gta6-fov-wheel) and Kerosene, see THIRD_PARTY.md.
//   - Every camera is copied by one function. Its store of the field of view jumps to our code, see view_code.h. That
//     stays until the game is closed, and does nothing while first person is off.
#pragma once
#include <windows.h>
#include <algorithm>
#include <cwchar>
#include "game/memory.h"
#include "game/vicehook.h"
#include "game/view_code.h"

namespace game {

class PilotCamera {
public:
    struct In {
        double fov = 65, forward = 0, side = 0, up = 0;
        double head = 0;    // how much the view goes along with the head's movements, 0..1
        uint64_t heli = 0;  // the entity
        fl::V3 ahead;       // the helicopter's nose
        double pilot = 0;   // metres from the middle of the helicopter to its pilot
        double dt = 0;
    };

    void init(uint32_t build, void* base) {
        dropOldCamera();
        image_ = memory::imageOf(build, base);
        ready_ = image_ && known();
        if (!ready_) log("first person: not possible in this game version, or another mod has changed the camera");
        if (ready_) takeBack();
    }

    // Every frame, whether it is on or not.
    void settle(DWORD now) {
        if (!restoring_) return;
        int32_t mode = 0;
        if (!isComponent(component_) || !get(kMode, mode)) {
            restoring_ = false;
            return;
        }
        if (mode == kFirst && !due(now, restoreBy_)) return;  // still on its way
        int32_t asked = 0;
        if (get(kAsked, asked) && asked == kOutside) set(kAsked, before_);
        restoring_ = false;
    }

    void tick(const In& in, Ent ped, DWORD now) {
        if (ready_ && !page_ && !page()) {  // not before you use it: until then the game's code stays as it is
            page_ = nullptr;
            ready_ = false;
            log("first person: another mod has changed the camera");
        }
        if (!ready_) {
            if (!told_) showNotification("AVIator: first person doesn't work with this game version");
            told_ = true;
            return;
        }
        if (!find(now)) return;
        int32_t mode = 0, asked = 0;
        if (!get(kMode, mode) || !get(kAsked, asked)) return;
        if (!on_) {
            on_ = true;
            since_ = now;
            checked_ = false;
            if (!restoring_) before_ = view::afterwards(asked);
            restoring_ = false;
        }
        if (asked != kFirst) set(kAsked, kFirst);
        view::Wanted& w = wanted();
        w.fov = view::Wanted::mark(in.fov);
        w.from = 20;
        w.to = 89;  // 90 is what mirrors and light probes have
        w.heli = in.heli;
        w.reach = view::reachFor(in.pilot);
        if (w.on && w.count != count_ && lookingAhead(in)) {  // the head moves the eye when it turns, too
            const bool was = eye_.done();
            eye_.tick(w.seen, in.dt);
            if (!was && eye_.done())
                log("first person: the eye is held at %.3f %.3f %.3f", eye_.at[0], eye_.at[1], eye_.at[2]);
        }
        count_ = w.count;
        w.set(eye_.at, in.side, in.forward, in.up, eye_.known() ? 1 - in.head : 0);
        w.on = mode == kFirst;
        if (!checked_ && now - since_ > 1500) check(in, ped, mode);
    }
    void enter() { eye_ = {}; }  // another seat, or another pilot

    void stop() {
        if (page_) wanted().on = 0;
        if (armed_) disarm();
        if (!on_) return;
        on_ = false;
        int32_t asked = 0;
        if (before_ == kFirst || !isComponent(component_) || !get(kAsked, asked) || asked != kFirst) return;
        set(kAsked, before_ >= 0 ? before_ : kOutside);
        restoring_ = before_ < 0;
        restoreBy_ = GetTickCount() + 2000;
    }
    // The plugin is unloaded: memory only, no native functions. No time to wait for the outside view, so asking for it
    // stays until the plugin is loaded again, see takeBack.
    void unload() { stop(); }

private:
    static constexpr uint64_t kCall = 0x04224457, kSwitch = 0x00AA00F0, kClass = 0x065B7D70, kUpdate = 0x042240E0,
                              kStore = 0x053AFAC5, kFinal = 0x0A02CF40;  // kFinal: the camera on the screen
    static constexpr uint64_t kMode = 0x98, kAsked = 0xA8;
    static constexpr int32_t kNone = view::kNone, kOutside = view::kOutside, kFirst = view::kFirst;
    static constexpr const wchar_t* kPage = L"AVIATOR_VIEW";  // lives as long as the game, unlike the plugin
    static constexpr uint32_t kMagic = 0x33564941;            // "AIV" and which version of the code is in it
    static constexpr size_t kShiftAt = 0x80, kWantedAt = 0x200, kMagicAt = 0x300;
    static_assert(kShiftAt + view::kShiftSize <= kWantedAt && kWantedAt + sizeof(view::Wanted) <= kMagicAt &&
                  kMagicAt + sizeof kMagic <= kWantedAt + view::kDoneAfter);

    uint64_t image_ = 0, component_ = 0;
    uint8_t* page_ = nullptr;
    bool ready_ = false, told_ = false, armed_ = false, on_ = false, restoring_ = false;
    bool checked_ = false;
    view::Eye eye_;
    uint32_t count_ = 0;
    int32_t before_ = kNone;
    DWORD since_ = 0, restoreBy_ = 0, nextLook_ = 0;

    view::Wanted& wanted() { return *reinterpret_cast<view::Wanted*>(page_ + kWantedAt); }
    template <class T>
    bool get(uint64_t at, T& v) const {
        return memory::read(component_ + at, &v, sizeof v);
    }
    bool set(uint64_t at, int32_t v) const { return memory::write(component_ + at, &v, sizeof v); }

    template <size_t N>
    bool same(uint64_t at, const uint8_t (&bytes)[N]) const {
        uint8_t now[N];
        return memory::read(image_ + at, now, N) && !std::memcmp(now, bytes, N);
    }
    bool known() const {
        static constexpr uint8_t call[] = {0x48, 0x89, 0xF1, 0xE8, 0x94, 0xBC, 0x87, 0xFC, 0x48, 0x89, 0xF1};
        static constexpr uint8_t change[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x8B,
                                             0x89, 0xA4, 0x00, 0x00, 0x00, 0x8B, 0x9E, 0xA8, 0x00, 0x00, 0x00};
        static constexpr uint8_t compare[] = {0x83, 0xBE, 0x98, 0x00, 0x00, 0x00, 0x02};
        uint64_t update = 0;
        return same(kCall - 3, call) && same(kSwitch, change) && same(kSwitch + 0x41, compare) &&
               memory::read(image_ + kClass + 5 * 8, &update, 8) && update == image_ + kUpdate;
    }

    // A reload in first person leaves the game asked for the outside view, and then the phone can't have its first person.
    void takeBack() {
        wchar_t b[32] = L"";
        if (!GetEnvironmentVariableW(kPage, b, 32)) return;
        const uint64_t at = std::wcstoull(b, nullptr, 16);
        uint64_t c = 0;
        if (!jumpsTo(at + kShiftAt) || !memory::read(at + view::kCaught, &c, sizeof c) || !isComponent(c)) return;
        component_ = c;
        int32_t asked = 0;
        if (!get(kAsked, asked) || asked != kOutside) return;
        before_ = kNone;
        restoring_ = true;  // settle does it, once the view is outside
        restoreBy_ = GetTickCount() + 2000;
        log("first person: the game was still held outside from before the reload");
    }

    // Our page: the one from before a reload, or a new one within reach of the game's code.
    bool page() {
        wchar_t b[32] = L"";
        uint32_t magic = 0;
        bool ours = false;
        if (GetEnvironmentVariableW(kPage, b, 32)) {
            const uint64_t at = std::wcstoull(b, nullptr, 16);
            if (memory::read(at + kMagicAt, &magic, sizeof magic) && jumpsTo(at + kShiftAt)) {
                page_ = reinterpret_cast<uint8_t*>(at);
                wanted().on = 0;
                if (magic == kMagic) return true;
                ours = (magic & 0xFFFFFF) == (kMagic & 0xFFFFFF);  // from an older plugin: the jump goes to a new page
            }
        }
        static constexpr uint8_t store[] = {0xC5, 0xFA, 0x11, 0x41, 0x50};  // vmovss [rcx+50h], xmm0
        if ((!ours && !same(kStore, store)) || !(page_ = nearby())) return false;
        view::writeCatch(page_, image_ + kSwitch);
        view::writeShift(page_ + kShiftAt, uint64_t(page_ + kWantedAt), image_ + kStore + sizeof store);
        new (page_ + kWantedAt) view::Wanted;
        new (page_ + kWantedAt + view::kDoneAfter) view::Done;
        std::memcpy(page_ + kMagicAt, &kMagic, sizeof kMagic);
        FlushInstructionCache(GetCurrentProcess(), page_, 0x1000);
        if (!hook()) return false;
        std::swprintf(b, 32, L"%llx", (unsigned long long)page_);
        SetEnvironmentVariableW(kPage, b);
        log("first person: ready");
        return true;
    }
    bool jumpsTo(uint64_t to) const {
        uint8_t op = 0;
        int32_t by = 0;
        const uint64_t at = image_ + kStore;
        return memory::read(at, &op, 1) && op == 0xE9 && memory::read(at + 1, &by, 4) && at + 5 + by == to;
    }
    uint8_t* nearby() const {
        const uint64_t at = image_ + kStore, step = 0x10000, reach = 0x70000000;
        for (uint64_t d = step; d < reach; d += step)
            for (const uint64_t a : {(at - d) & ~(step - 1), (at + d) & ~(step - 1)}) {
                MEMORY_BASIC_INFORMATION m;
                if (a > at + reach || !VirtualQuery(reinterpret_cast<void*>(a), &m, sizeof m) || m.State != MEM_FREE)
                    continue;
                if (void* p = VirtualAlloc(reinterpret_cast<void*>(a), 0x1000, MEM_RESERVE | MEM_COMMIT,
                                           PAGE_EXECUTE_READWRITE))
                    return static_cast<uint8_t*>(p);
            }
        return nullptr;
    }
    // Both changes are made in one go: a game thread sees the old code or the new, never half of it.
    bool hook() {
        const uint64_t at = image_ + kStore, block = at & ~uint64_t(15);
        const int32_t by = int32_t(int64_t(uint64_t(page_ + kShiftAt)) - int64_t(at + 5));
        void* p = reinterpret_cast<void*>(block);
        DWORD old = 0;
        if (at + 5 > block + 16 || !VirtualProtect(p, 16, PAGE_EXECUTE_READWRITE, &old)) return false;
        uint64_t was[2], next[2];
        std::memcpy(was, p, 16);
        for (bool done = false; !done;) {
            std::memcpy(next, was, 16);
            auto* b = reinterpret_cast<uint8_t*>(next) + (at - block);
            *b = 0xE9;
            std::memcpy(b + 1, &by, 4);
            __asm__ __volatile__("lock cmpxchg16b %1"
                                 : "=@ccz"(done), "+m"(*static_cast<unsigned __int128*>(p)), "+a"(was[0]), "+d"(was[1])
                                 : "b"(next[0]), "c"(next[1])
                                 : "memory");
        }
        VirtualProtect(p, 16, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 16);
        return true;
    }
    bool callGoes(uint64_t to) const {
        const int32_t by = int32_t(int64_t(to) - int64_t(image_ + kCall + 5));
        void* p = reinterpret_cast<void*>(image_ + kCall + 1);  // on a multiple of 8
        DWORD old = 0;
        if (!VirtualProtect(p, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
        InterlockedExchange(static_cast<volatile LONG*>(p), by);
        VirtualProtect(p, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 4);
        return true;
    }

    // ---- the component ----
    bool isComponent(uint64_t at) const {
        uint64_t its = 0;
        return memory::read(at, &its, sizeof its) && its == image_ + kClass;
    }
    bool arm() {
        static constexpr uint8_t call[] = {0xE8, 0x94, 0xBC, 0x87, 0xFC};
        if (!same(kCall, call)) return false;  // Kerosene is looking for it just now
        *reinterpret_cast<volatile uint64_t*>(page_ + view::kCaught) = 0;
        return armed_ = callGoes(uint64_t(page_));
    }
    void disarm() {
        if (callGoes(image_ + kSwitch)) armed_ = false;
    }
    // The game makes a new one now and then (another character, a loaded game), so it is looked for again.
    bool find(DWORD now) {
        if (component_ && !isComponent(component_)) component_ = 0;
        if (armed_) {
            const uint64_t c = *reinterpret_cast<volatile uint64_t*>(page_ + view::kCaught);
            if (c && isComponent(c)) {
                disarm();
                nextLook_ = now + 5000;
                if (c != component_) {
                    component_ = c;
                    on_ = restoring_ = false;
                }
            }
        } else if (!component_ || due(now, nextLook_))
            arm();
        return component_ != 0;
    }

    bool lookingAhead(const In& in) const {
        float f[3];
        return memory::read(image_ + kFinal + offsetof(view::Frame, forward), f, sizeof f) &&
               fl::dot({f[0], f[1], f[2]}, in.ahead) > 0.85;
    }

    // Does the screen show what was asked for, and is the eye near the pilot?
    void check(const In& in, Ent ped, int32_t mode) {
        checked_ = true;
        uint8_t f[sizeof(view::Frame)] = {};
        if (!memory::read(image_ + kFinal, f, sizeof f)) return;
        float fov = 0;
        std::memcpy(&fov, f + offsetof(view::Frame, fov), sizeof fov);
        const fl::V3 at = memory::place(f + offsetof(view::Frame, place)),
                     me = v3(call<Vec>(GET_OFFSET_IN_WORLD, ped, Vec{}));
        const double off = fl::len(at - me);
        log("first person: view %d (2 is right), %.1f degrees of %.0f, the eye is %.2f m from the pilot's seat", mode,
            fov, in.fov, off);
    }

    // Until 2026-12-24 there was a camera of our own. Reloaded while it was on, it would stay for good.
    static void dropOldCamera() {
        wchar_t b[16] = L"";
        if (!GetEnvironmentVariableW(L"AVIATOR_CAMERA", b, 16)) return;
        SetEnvironmentVariableW(L"AVIATOR_CAMERA", nullptr);
        if (!nativeExists(RENDER_SCRIPT_CAMS) || !nativeExists(DESTROY_CAM) || !nativeExists(SET_ENTITY_VISIBLE))
            return;
        call<uint64_t>(RENDER_SCRIPT_CAMS, 0, 0, 0, 1, 0, 0);
        call<uint64_t>(DESTROY_CAM, int(std::wcstol(b, nullptr, 10)), 0);
        call<uint64_t>(SET_ENTITY_VISIBLE, call<Ent>(PLAYER_PED_ID), 1);
        log("first person: the camera from before the reload is gone");
    }
};

}  // namespace game
