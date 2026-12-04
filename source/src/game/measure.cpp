// Measurements for the frame-rate work: the same controller script must move Torque the same way in the same time
// at 60 frames a second and at 120 (walking and turning speed, the height and length of a jump, how fast he falls).
//
// S2_MEASURE=1 writes Player 1's place and the way he faces to the log twenty times a second by the wall clock,
// with the count of frames and the game's own frame time:
//     measure: t 20.150 frame 1209 dt 0.01667 pos 110.25 88.00 237.50 yaw -93.0 carried 243
// tools\measure.py compares two runs' lines over the windows of scripts\measure.txt.
#include <algorithm>
#include <array>
#include <chrono>
#include <map>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "core/log.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace game_coop {
extern uint32_t g_player_object;  // coop.cpp: Player 1's engine object, found again each frame (0: no level in play)
extern uint32_t g_player;         // ... and the Player itself
uint32_t ClassOf(uint32_t object);
}

namespace game_measure {
namespace {
constexpr uint32_t kMatrix = 0x14, kPosition = 0x44;  // an engine object's matrix and place
constexpr uint32_t kTimer = 0x384B78;                 // the game's timer object: its first float is the frame's time

// the clock starts with the process, as the controller script's does (pad.cpp): a line's time is the script's time
const std::chrono::steady_clock::time_point g_start = std::chrono::steady_clock::now();

float ReadF(uint32_t at) {
    float f;
    std::memcpy(&f, kernel::HostPtr(at), 4);
    return f;
}
}  // namespace

// once a frame (hooks.cpp)
void Frame() {
    static const bool on = std::getenv("S2_MEASURE") != nullptr;
    if (!on) return;
    static uint64_t frames = 0;
    static double next = 0;
    frames++;
    double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
    uint32_t object = game_coop::g_player_object;
    if (t < next || !object || !mem::Spans(object, 0x110)) return;
    next = std::floor(t * 20.0 + 1.0) / 20.0;
    uint32_t timer = kernel::R32(kTimer);
    float yaw = std::atan2(ReadF(object + kMatrix + 0x20), ReadF(object + kMatrix + 0x28)) * 57.29578f;
    // what he carries, all counts added up (a Player's inventory at +0x128: entries of 12 bytes at [+0], their
    // number at +8, a count at +8 of each): it goes down when a weapon is loaded again, so the times of its steps
    // are the times of the reloads while he fires
    uint32_t player = game_coop::g_player, carried = 0;
    if (player && mem::Spans(player, 0x134)) {
        uint32_t list = kernel::R32(player + 0x128), n = kernel::R32(player + 0x130);
        for (uint32_t i = 0; list && i < n && i < 64; i++) carried += kernel::R32(list + i * 12 + 8);
    }
    LOGI("measure: t %.3f frame %llu dt %.5f pos %.3f %.3f %.3f yaw %.1f carried %u", t, static_cast<unsigned long long>(frames),
         timer ? ReadF(timer) : 0.0f, ReadF(object + kPosition), ReadF(object + kPosition + 4), ReadF(object + kPosition + 8), yaw, carried);
}

// S2_TEST_FRAMESCAN=<frame>[,<frames>[,<times>]] (tests, the frame-rate work): finds the game's frame counters
// anywhere in its memory. At that frame (counted from the start) the whole of the game's memory is copied; <frames>
// frames later (30 if not given) every dword that went up or down by exactly that many is written to the log, with
// the object it lies in (the nearest object of the handle table below it): "framescan: 0x... +30 in object ... of
// class ... at +0x..". A counter that goes up once a frame comes round twice as fast at 120 frames a second.
// <times> repeats the scan that many times, a second apart (the addresses seen in every scan are the counters).
void Scan() {
    static const char* v = std::getenv("S2_TEST_FRAMESCAN");
    if (!v) return;
    static uint64_t frame = 0;
    static const uint64_t at = uint64_t(std::atoll(v));
    static const char* c1 = std::strchr(v, ',');
    static const uint32_t gap = c1 ? uint32_t(std::atoi(c1 + 1)) : 30;
    static const char* c2 = c1 ? std::strchr(c1 + 1, ',') : nullptr;
    static int times = c2 ? std::atoi(c2 + 1) : 1;
    static uint64_t next = at;
    static std::vector<uint8_t> copy;
    static std::vector<uint32_t> pages;
    constexpr uint32_t kLow = 0x10000, kHigh = 0x08000000, kPage = 0x1000;
    frame++;
    if (times <= 0) return;
    if (frame == next) {
        copy.clear(), pages.clear();
        for (uint32_t p = kLow; p < kHigh; p += kPage) {
            if (!mem::IsCommitted(p)) continue;
            pages.push_back(p);
            const uint8_t* h = static_cast<const uint8_t*>(kernel::HostPtr(p));
            copy.insert(copy.end(), h, h + kPage);
        }
        LOGI("framescan: copied %zu pages of the game's memory at frame %llu", pages.size(), static_cast<unsigned long long>(frame));
        return;
    }
    if (frame != next + gap || copy.empty()) return;
    // the objects, to say whose a counter is
    constexpr uint32_t kObjectManager = 0x394678;
    std::vector<std::pair<uint32_t, uint32_t>> objects;  // address, handle
    uint32_t table = kernel::R32(kObjectManager + 0x0C), entries = std::min<uint32_t>(kernel::R32(kObjectManager + 0x14), 0x4000);
    for (uint32_t h = 1; table && h < entries && mem::IsCommitted(table + h * 6 + 4); h++) {
        uint32_t o = kernel::R32(table + h * 6);
        if (o >= 0x400000 && mem::IsCommitted(o) && mem::Spans(o, 0x110) && kernel::R16(o + 0xE6) == h) objects.push_back({o, h});
    }
    std::sort(objects.begin(), objects.end());
    uint32_t found = 0;
    for (size_t i = 0; i < pages.size(); i++) {
        uint32_t p = pages[i];
        if (!mem::IsCommitted(p)) continue;
        const uint8_t* now = static_cast<const uint8_t*>(kernel::HostPtr(p));
        const uint8_t* was = copy.data() + i * kPage;
        for (uint32_t o = 0; o < kPage; o += 4) {
            int32_t a, b;
            std::memcpy(&a, was + o, 4), std::memcpy(&b, now + o, 4);
            int64_t d = int64_t(b) - int64_t(a);
            if (d != int64_t(gap) && d != -int64_t(gap)) continue;
            uint32_t addr = p + o;
            auto it = std::upper_bound(objects.begin(), objects.end(), std::make_pair(addr, 0xFFFFFFFFu));
            char whose[96] = "";
            if (it != objects.begin()) {
                --it;
                if (addr - it->first < 0x2000)
                    std::snprintf(whose, sizeof whose, " in object %08X (handle %X) of class %08X at +0x%X", it->first, it->second, game_coop::ClassOf(it->first), addr - it->first);
            }
            if (found++ < 400) LOGI("framescan: 0x%08X %+lld (%d to %d)%s", addr, static_cast<long long>(d), a, b, whose);
        }
    }
    LOGI("framescan: %u dwords changed by exactly %u frames", found, gap);
    copy.clear(), copy.shrink_to_fit();
    times--;
    next += gap + 60;
}

// S2_MEASURE_OBJECTS=1 (tests, the frame-rate work): every object of the level, ten times a second of the GAME's
// time (the sum of its frame times since the level came in), so that a run at 60 and one at 120 frames a second
// can be laid side by side by game time: "mo <game time> <handle> <class> <x> <y> <z>" for each object that moved
// more than a millimetre since the sample before (or is new), "mo+ <game time> <handle> <class>" for a new one, "mo- ..." for one that ended.
// tools\objectrate.py compares two runs.
void Objects() {
    static const bool on = std::getenv("S2_MEASURE_OBJECTS") != nullptr;
    if (!on) return;
    constexpr uint32_t kObjectManager = 0x394678;
    static uint32_t level = 0;
    static double game_time = 0, next = 0;
    static std::map<uint32_t, std::array<float, 5>> seen;  // handle: x y z, round parity, class
    uint32_t object = game_coop::g_player_object;
    if (!object) return;
    if (object != level) level = object, game_time = 0, next = 0, seen.clear(), LOGI("mo level: Player 1 is %08X", object);
    uint32_t timer = kernel::R32(kTimer);
    if (timer) game_time += ReadF(timer);
    if (game_time < next) return;
    next = std::floor(game_time * 10.0 + 1.0) / 10.0;
    uint32_t table = kernel::R32(kObjectManager + 0x0C);
    uint32_t entries = std::min<uint32_t>(kernel::R32(kObjectManager + 0x14), 0x4000);
    static float round = 0;
    round = round == 0 ? 1.0f : 0.0f;
    for (uint32_t h = 1; table && h < entries && mem::IsCommitted(table + h * 6 + 4); h++) {
        uint32_t o = kernel::R32(table + h * 6);
        if (o < 0x400000 || !mem::IsCommitted(o) || !mem::Spans(o, 0x110) || int32_t(kernel::R32(o + 8)) < 0) continue;
        if (kernel::R16(o + 0xE6) != h) continue;
        float at[3] = {ReadF(o + kPosition), ReadF(o + kPosition + 4), ReadF(o + kPosition + 8)};
        auto it = seen.find(h);
        bool fresh = it == seen.end();
        float d = fresh ? 1.0f : std::fabs(at[0] - it->second[0]) + std::fabs(at[1] - it->second[1]) + std::fabs(at[2] - it->second[2]);
        uint32_t cls = game_coop::ClassOf(o);
        if (fresh) {
            it = seen.emplace(h, std::array<float, 5>{}).first;
            std::memcpy(&it->second[4], &cls, 4);
            LOGI("mo+ %.2f %X %08X", game_time, h, cls);
        }
        it->second[3] = round;
        if (d < 0.001f) continue;
        it->second[0] = at[0], it->second[1] = at[1], it->second[2] = at[2];
        LOGI("mo %.2f %X %08X %.3f %.3f %.3f", game_time, h, cls, at[0], at[1], at[2]);
    }
    for (auto it = seen.begin(); it != seen.end();) {
        if (it->second[3] == round) { ++it; continue; }
        uint32_t cls;
        std::memcpy(&cls, &it->second[4], 4);
        LOGI("mo- %.2f %X %08X", game_time, it->first, cls);
        it = seen.erase(it);
    }
}
}  // namespace game_measure
