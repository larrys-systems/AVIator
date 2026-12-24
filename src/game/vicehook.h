// Everything AVIator uses from ViceHook (0.3.2 and newer): calling the game's native functions, drawing, the log.
#pragma once
#include <windows.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "flight/flight.h"

#define VICEHOOK_API extern "C" __declspec(dllimport)
VICEHOOK_API void scriptRegister(HMODULE, void (*)());
VICEHOOK_API void scriptUnregister(HMODULE);
VICEHOOK_API void scriptWait(DWORD);
VICEHOOK_API void nativeInit(uint64_t);
VICEHOOK_API void nativePush64(uint64_t);
VICEHOOK_API uint64_t* nativeCall();
VICEHOOK_API BOOL nativeExists(uint64_t);
typedef void (*KeyboardHandler)(DWORD, WORD, BYTE, BOOL, BOOL, BOOL, BOOL);
VICEHOOK_API void keyboardHandlerRegister(KeyboardHandler);
VICEHOOK_API void keyboardHandlerUnregister(KeyboardHandler);
VICEHOOK_API void drawRect(float, float, float, float, uint32_t);
VICEHOOK_API void drawText(const char*, float, float, float, uint32_t, int);
VICEHOOK_API int createTexture(const char*);  // a picture file, UTF-8. Its number, -1 if there is no such file
VICEHOOK_API void drawImage(int, float, float, float, float, float);  // number, x, y, w, h, alpha 0..1
VICEHOOK_API void showNotification(const char*);
VICEHOOK_API void logLine(const char*);
VICEHOOK_API void blockGameInput(uint32_t);
VICEHOOK_API uint32_t getGameVersion();
VICEHOOK_API void* getGameBase();
#undef VICEHOOK_API

namespace game {

struct Ent {  // the game's handle of an entity
    uint64_t a = 0, b = 0;
    bool ok() const { return a || b; }
    bool operator==(const Ent& o) const { return a == o.a && b == o.b; }
};
struct Vec {  // x and y share a cell, z has the next one
    float x = 0, y = 0, z = 0, w = 0;
};
inline fl::V3 v3(Vec v) {
    return {v.x, v.y, v.z};
}
inline Vec vec(fl::V3 v) {
    return {float(v.x), float(v.y), float(v.z), 0};
}

template <class T>
void push(T v) {
    uint64_t cells[2] = {0, 0};
    static_assert(sizeof v <= sizeof cells);
    std::memcpy(cells, &v, sizeof v);
    nativePush64(cells[0]);
    if (sizeof v > 8) nativePush64(cells[1]);
}
template <class R, class... A>
R call(uint64_t native, A... args) {
    nativeInit(native);
    (push(args), ...);
    const uint64_t* result = nativeCall();
    R out{};
    if (result) std::memcpy(static_cast<void*>(&out), result, sizeof out);
    return out;
}
template <class... A>
bool yes(uint64_t native, A... args) {
    return (call<uint64_t>(native, args...) & 0xFF) != 0;
}

enum Native : uint64_t {
    PLAYER_PED_ID = 0x6471F11FF69D8A77,
    IS_PED_IN_ANY_VEHICLE = 0xE2DA35F466854298,
    GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FE,
    GET_PED_IN_VEHICLE_SEAT = 0x8F49AC9944BF22DD,
    GET_VEHICLE_NUMBER_OF_PASSENGERS = 0x8832864DA60C0E9A,
    GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS = 0xEA19D1F9563AA0E3,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    GET_FRAME_TIME = 0xEB31C3C7A18DFDD6,
    GET_GAME_TIMER = 0x582C0998B0981713,
    GET_OFFSET_IN_WORLD = 0x4F1ED7B7E7660CD7,
    GET_ENTITY_SPEED_VECTOR = 0x95BE623A0D24F67E,
    HEIGHT_ABOVE_GROUND = 0x5F709C16F2C4A451,
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    GET_IS_BIRD = 0x9ED3B6563CB95AB9,
    GET_PED_NEARBY_PEDS = 0x8173B594DC070A03,  // ped, where to put the array's address, int
    IS_ENTITY_IN_AIR = 0xB68DFF497791C813,
    HAS_COLLIDED = 0x38B06F0020E78AE1,
    IS_ENTITY_FROZEN = 0xA848BFF0F7C2B682,
    IS_ENTITY_DEAD = 0x18AFB44582A4E077,
    IS_VEHICLE_DRIVEABLE = 0xF09D8C864792D64E,
    IS_HELI_PART_BROKEN = 0x573F05454566636A,
    BREAK_OFF_PART = 0x6794003CE830F2E7,  // our name. Entity, bone, bool: gone at once instead of flying off
    SET_VEHICLE_FIXED = 0x562E51A9867EED7D,
    GET_CONTROL_NORMAL = 0xACD84A9C13C36472,
    DISABLE_CONTROL_ACTION = 0xF863094301664992,
    IS_CONTROL_PRESSED = 0x6A8DA5B50C5DE432,
    GET_VEHICLE_ENGINE_HEALTH = 0xBC4DDF7E6F240053,
    SET_VEHICLE_ENGINE_HEALTH = 0x74B9AB107423A466,
    GET_VEHICLE_BODY_HEALTH = 0x81CC3E91BDEEC47A,
    SHAPE_PROBE = 0x5CE1AA79C886F927,
    SHAPE_RESULT = 0xAEF704E212175383,
    IS_WAYPOINT_ACTIVE = 0x3954A11BDFD4E440,
    GET_WAYPOINT_COORDS = 0x3C0878C4D64CF2F8,
    SET_ENTITY_VELOCITY = 0x91692E90E3664484,
    SET_ENTITY_ANGULAR_VELOCITY = 0x6C024422F1CAC1EA,
    GET_WIND_SPEED = 0xFBEEAF5B004818B1,
    GET_RAIN_LEVEL = 0x3ECFDDB46CE4A0B3,
    GET_SNOW_LEVEL = 0xBE41E8F6E1A28D8F,
    GET_CLOCK_HOURS = 0x3D4E6E6637D30DF7,
    SET_VEHICLE_ENGINE_ON = 0x3465D18749B305EB,
    SHAKE_GAMEPLAY_CAM = 0xAFADFAD6264CE4B9,  // joaat of a name, float
    SET_GAMEPLAY_CAM_SHAKE_AMPLITUDE = 0x3B5BB7C7A8F1CA0A,
    STOP_GAMEPLAY_CAM_SHAKING = 0x6F049A061F21BC2D,  // bool: at once
    IS_GAMEPLAY_CAM_SHAKING = 0x5F5B241015B3A0B5,
    SET_CONTROL_SHAKE = 0xECA72F2AB74C7793,  // int, milliseconds, 0..255
    STOP_CONTROL_SHAKE = 0xA1732372C73E95CF,
    IS_USING_KEYBOARD_AND_MOUSE = 0xD81D48E75A8E2B98,
    KEEP_ENGINE_ON = 0x17C5DC7CEAB64580,     // SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED: entity, bool
    START_ENTITY_FIRE = 0x5BB297DD3B238BE7,  // entity, float, int, int
    STOP_ENTITY_FIRE = 0x3BF3E1677C6F8AE2,   // entity, bool, bool
    IS_ENTITY_ON_FIRE = 0x31DA83C1E4283C8E,
    SET_ENTITY_INVINCIBLE = 0x3BD903475A3C78C9,
    GET_ENTITY_CAN_BE_DAMAGED = 0x0D0FFA028A20618C,
    IS_ENTITY_CONSUMED_BY_FIRE = 0x3F29A69C323DACAA,
    GET_VEHICLE_PETROL_TANK_HEALTH = 0x92AF6741E1A564CA,
    SET_VEHICLE_PETROL_TANK_HEALTH = 0x1C4136B3954D6E71,
    DAMAGED_BY_ANY_PED = 0xD2AD278166CB163B,  // HAS_ENTITY_BEEN_..., true until it is cleared
    DAMAGED_BY_ANY_VEHICLE = 0x219A3BDC96A283D9,
    CLEAR_LAST_DAMAGE = 0xB23102F044E65382,       // CLEAR_ENTITY_LAST_DAMAGE_ENTITY
    IS_EXPLOSION_IN_SPHERE = 0x27D3446F29D227B9,  // int, place, float
    GET_ENTITY_MAX_HEALTH = 0x92E8F3C3EA28A89F,   // entity, bool. A whole number
    GET_ENTITY_HEALTH = 0x158C3F087DC97878,       // a whole number
    SET_ENTITY_HEALTH = 0x742054EA53D89812,       // entity, int, entity, bool, bool
    CREATE_CAMERA = 0x15B993B9A8320786,           // joaat of a name, bool. Its number
    DESTROY_CAM = 0x2802AEBAB1981F49,             // camera, bool
    DOES_CAM_EXIST = 0x89B028FBEAC52BA8,
    SET_CAM_ACTIVE = 0x9EC7FF3778D6A435,        // camera, bool
    SET_CAM_COORD = 0x611B6219061182BE,         // camera, place, bool
    SET_CAM_ROT = 0xF52878E69C20597E,           // camera, radians, order, bool
    SET_CAM_FOV = 0x77262BD6D89991A6,           // camera, degrees
    SET_CAM_NEAR_CLIP = 0x8D59EC9B56DBFD7D,     // camera, metres
    ATTACH_CAM_TO_ENTITY = 0x904F5A6D023F2080,  // camera, entity, offset, bool: along the entity's axes
    DETACH_CAM = 0x14AA6AA9FA4BE224,
    RENDER_SCRIPT_CAMS = 0x1B6BD1B0CCD7EE98,  // bool, bool, int, bool, bool, int
    IS_CAM_RENDERING = 0x3AC92C60BBEA0759,
    IS_GAMEPLAY_CAM_RENDERING = 0xB7CB1BED799F158E,
    SET_CAM_CONTROLS_MINI_MAP_HEADING = 0x59FFED67E470C31A,  // camera, bool
    GET_FINAL_RENDERED_CAM_COORD = 0x13D4BE90ACAD1FDA,
    GET_GAMEPLAY_CAM_ROT = 0xA7D6A859FDAD2D4A,               // order. Radians
    GET_ENTITY_BONE_INDEX_BY_NAME = 0x3893EDB145357016,      // entity, joaat of a name
    GET_WORLD_POSITION_OF_ENTITY_BONE = 0xCB97E35A7D305AF1,  // entity, index
    SET_ENTITY_VISIBLE = 0x37B27ED0E86B4B03,                 // entity, bool
};
constexpr uint32_t joaat(const char* s) {  // how the game turns a name into a number
    uint32_t h = 0;
    for (; *s; ++s) {
        h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
enum Control : uint32_t {  // joaat("INPUT_VEH_FLY_...")
    FLY_UP = 0x7232BAB3,
    FLY_DOWN = 0x084DFF95,
    FLY_YAW_L = 0x31589AD1,
    FLY_YAW_R = 0xBD143FC6,
    FLY_ROLL = 0x3C8AB570,
    FLY_PITCH = 0xE67E1E57,
};

// A line in ViceHook.log.
__attribute__((format(gnu_printf, 1, 2))) inline void log(const char* format, ...) {
    char b[400];
    const int n = std::snprintf(b, sizeof b, "[AVIator] ");
    va_list args;
    va_start(args, format);
    std::vsnprintf(b + n, sizeof b - n, format, args);
    va_end(args);
    logLine(b);
}

// Is a time from GetTickCount over? Also right when the counter wraps round.
inline bool due(DWORD now, DWORD at) {
    return int(now - at) >= 0;
}

}  // namespace game
