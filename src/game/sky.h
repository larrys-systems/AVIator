// The game's weather, once a second. What this build doesn't know stays at "nothing".
#pragma once
#include "game/vicehook.h"

namespace game {

struct Sky {
    double wind = -1, rain = 0, snow = 0, hour = 12;
    void read(DWORD now) {
        if (int(now - next_) < 0) return;
        next_ = now + 1000;
        static const bool w = nativeExists(GET_WIND_SPEED), r = nativeExists(GET_RAIN_LEVEL),
                          s = nativeExists(GET_SNOW_LEVEL), h = nativeExists(GET_CLOCK_HOURS);
        const auto level = [](uint64_t id) {
            const float v = call<float>(id);
            return std::isfinite(v) ? fl::clamp(v, 0, 1) : 0;
        };
        const float speed = w ? call<float>(GET_WIND_SPEED) : -1;
        wind = std::isfinite(speed) ? speed : -1;
        rain = r ? level(GET_RAIN_LEVEL) : 0;
        snow = s ? level(GET_SNOW_LEVEL) : 0;
        hour = h ? call<int>(GET_CLOCK_HOURS) : 12;
        if (std::fabs(wind - toldWind_) > 2 || std::fabs(rain - toldRain_) > 0.3 || std::fabs(snow - toldSnow_) > 0.3) {
            toldWind_ = wind;
            toldRain_ = rain;
            toldSnow_ = snow;
            log("weather: the game says wind %.2f, rain %.2f, snow %.2f, %.0f o'clock", wind, rain, snow, hour);
        }
    }

private:
    DWORD next_ = 0;
    double toldWind_ = -99, toldRain_ = 0, toldSnow_ = 0;
};

}  // namespace game
