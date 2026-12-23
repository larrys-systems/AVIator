// Finds the aircraft around you in the game's own list of vehicles. It only reads, and calls nothing in the game: no
// native lists aircraft, and the "nearby vehicles" one is full of cars.
//
// memory.h knows the layout. It still has to prove itself on every flight: your own helicopter must be in the list,
// where the natives say it is. Until then, and on any other build, there is no traffic.
#pragma once
#include <unordered_map>
#include "advisors/traffic.h"
#include "game/memory.h"

class Airspace {
public:
    bool works = false;
    int vehicles = 0, aircraft = 0;
    double offset = -1;  // how far your own helicopter was from where it should be

    void init(uint32_t build, void* base) { image_ = memory::imageOf(build, base); }
    bool supported() const { return image_ != 0; }
    void reset() {
        works = false;
        misses_ = 0;
        next_ = 0;
        craft_.clear();
    }

    // The others, not you. Whole list twice a second, positions of the aircraft every time.
    const std::vector<traffic::Seen>& read(fl::V3 me, uint64_t myKey, DWORD now) {
        out_.clear();
        if (!image_) return out_;
        if (int(now - next_) >= 0 || !next_) {
            next_ = (now + 500) | 1;
            sweep(now);
        }
        bool self = false;
        for (const Craft& c : craft_) {
            uint8_t b[memory::kPlaceSize];
            if (!memory::read(c.at + memory::kPlace, b, sizeof b)) continue;
            const fl::V3 p = memory::place(b);
            if (!fl::finite(p)) continue;
            const double d = fl::len(p - me);
            if (c.key == myKey && d < 15) {
                if (!self) offset = d;
                self = true;
                continue;
            }
            out_.push_back({c.id, p, c.size});
        }
        misses_ = self ? 0 : misses_ + 1;
        if (self)
            works = true;
        else if (misses_ > 60)  // about 2 s
            works = false;
        if (!works) out_.clear();
        return out_;
    }

private:
    struct Craft {
        uint64_t at, key;
        int id;
        double size;
    };
    uint64_t image_ = 0;
    DWORD next_ = 0, forget_ = 0;
    int misses_ = 0;
    memory::Entities all_;
    std::vector<Craft> craft_;
    std::vector<traffic::Seen> out_;
    std::unordered_map<uint64_t, uint64_t> keys_;  // archetype to model key

    static double span(uint64_t key) {  // half its span in metres, 0: not an aircraft
        static constexpr struct {
            uint64_t key;
            double size;
        } kAircraft[] = {
            {0x964E35F77D2E6F77ull, 5},   // buzzard
            {0x27169B29EB40B641ull, 12},  // cargobob
            {0x7261F9EAA39B720Eull, 6},   // maverick
            {0x58FC7079F9A30ABAull, 6},   // polmav
            {0xA71A14DE62ABC578ull, 6},   // seasparrow
            {0x1B71D2901009EB57ull, 6},   // supervolito
            {0x82DB2B6C2C21A79Aull, 6},   // swift
            {0x8BE72B3190F3264Eull, 8},   // valkyrie
            {0xD1AC77F0E14DBC67ull, 7},   // volatus
            {0xA10BB1F7EDA7D841ull, 9},   // 216cstreamer
            {0xAFBE251620DAF34Dull, 8},   // dodo
            {0xA44599A225B944EEull, 7},   // duster
            {0x01707A893E970344ull, 7},   // duster2
            {0xA63BAA8E11CBBCFFull, 10},  // dzy200
            {0x82626DC593D0A997ull, 8},   // dzy80
            {0x719E595BD68E4625ull, 25},  // jet
            {0xC4B9356855245200ull, 25},  // jet2
            {0xF9C61F0E90752BEDull, 6},   // mallard
            {0x67A1CBFE0ADDFD54ull, 7},   // mammatus
            {0xE083106878133705ull, 10},  // nimbus
            {0xA12D0ADFB58E0BC1ull, 9},   // shamal
            {0x6C0088BE0B1440A1ull, 8},   // lazer
        };
        for (const auto& e : kAircraft)
            if (e.key == key) return e.size;
        return 0;
    }
    void sweep(DWORD now) {
        craft_.clear();
        vehicles = aircraft = 0;
        if (!all_.load(image_)) return;
        if (int(now - forget_) >= 0 || !forget_) {  // models come and go
            forget_ = (now + 15000) | 1;
            keys_.clear();
        }
        for (uint32_t i = 0; i < all_.size(); ++i) {
            const uint8_t* e = all_.vehicle(i);
            if (!e) continue;
            ++vehicles;
            const uint64_t type = memory::archetype(e);
            auto k = keys_.find(type);
            if (k == keys_.end()) {
                uint64_t key = 0;
                memory::modelKey(type, key);
                k = keys_.emplace(type, key).first;
            }
            if (const double s = span(k->second)) {
                ++aircraft;
                craft_.push_back({all_.address(i), k->second, all_.id(i), s});
            }
        }
    }
};
