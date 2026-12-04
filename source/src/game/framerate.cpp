// What the game counts in frames, counted at sixty a second (the frame-rate work: "proper 120 fps").
//
// The game's time is the frame's time in seconds (timing.cpp): walking, turning, jumping, firing, enemies, physics,
// scenes and effects follow it and come out the same at 60 and at 120 frames a second (xbox\NOTES.md, "120 frames
// a second"). A few places count FRAMES instead, with the timer's frame count ([0x384B78]+0xAC, one more each
// frame: 0x18F610). At 120 frames a second they come round twice as often. Found by reading every use of the count
// (the rest only ask "was this already done this frame?", which must stay per frame):
//   0x23C70   a Player whose insanity meter is full: a message to himself every 16th frame (count & 15)
//   0x28470   a Player's event 0x186A3 (the hints on the screen and the HUD listen), at most every 10 frames
//   0x2A770   a Player's insanity meter running down: event 0x186A4, at most every 10 frames
//   0x467E0   a Player's event 0x186A5, at most every 10 frames
//   0xEA050   event 0x186A2, at most every 10 frames
// While one of these runs, the frame count it reads is a count that goes up sixty times a second of the game's
// time: one a frame at 60 frames a second (or fewer), so nothing changes there; every other frame at 120.
// S2_FRAME_COUNT_60=0 switches it off (tests: the before picture).
#include <cstdlib>
#include <cstring>

#include "core/log.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace game_framerate {
namespace {
constexpr uint32_t kTimer = 0x384B78, kFrameCount = 0xAC;

bool On() {
    static const bool on = [] {
        const char* e = std::getenv("S2_FRAME_COUNT_60");
        return !(e && e[0] == '0');
    }();
    return on;
}

uint32_t g_count60 = 0;  // the count at sixty a second
double g_owed = 0;       // game time not yet counted
bool g_started = false;

float ReadF(uint32_t at) {
    float f;
    std::memcpy(&f, kernel::HostPtr(at), 4);
    return f;
}

// runs the game's function with the timer's frame count swapped for the count at sixty a second
template <void (*Original)(X86Context&, uint8_t*)>
void AtSixty(X86Context& ctx, uint8_t* base, const char* what) {
    uint32_t timer = kernel::R32(kTimer);
    if (!On() || !timer || !g_started) return Original(ctx, base);
    uint32_t real = kernel::R32(timer + kFrameCount);
    kernel::W32(timer + kFrameCount, g_count60);
    Original(ctx, base);
    // (the count is the game's own again; the function only reads it)
    if (kernel::R32(kTimer) == timer) kernel::W32(timer + kFrameCount, real);
    static int said = 0;
    if (said < 1 && real != g_count60) said++, LOGI("frame rate: %s counts at sixty a second (frame %u, counted %u)", what, real, g_count60);
}
}  // namespace

// the count at sixty a second of the game's time (also for coop.cpp's waits)
uint64_t Count60() { return g_count60; }

// once a frame, after the timer has its frame time (the hook on 0x18F610 below)
void Tick() {
    uint32_t timer = kernel::R32(kTimer);
    if (!timer) return;
    if (!g_started) g_started = true, g_count60 = kernel::R32(timer + kFrameCount);
    constexpr double kSixtieth = 1.0 / 60.0;
    g_owed += double(ReadF(timer));
    // (a frame of a sixtieth or longer counts one, as the game does; a shorter frame waits for the next; a long
    // stall counts one, not a burst, as the game's own count does)
    if (g_owed >= kSixtieth * 0.9) {
        g_count60++;
        g_owed -= kSixtieth;
        if (g_owed > kSixtieth || g_owed < -0.5 * kSixtieth) g_owed = 0;
    }
}
}  // namespace game_framerate

X86_EXTERN_FUNC(__imp__sub_0018F610);
X86_FUNC(sub_0018F610) {
    __imp__sub_0018F610(ctx, base);
    game_framerate::Tick();
}

#define AT_SIXTY(addr, what)                                                       \
    X86_EXTERN_FUNC(__imp__sub_##addr);                                            \
    X86_FUNC(sub_##addr) { game_framerate::AtSixty<__imp__sub_##addr>(ctx, base, what); }
AT_SIXTY(00023C70, "the full insanity meter's message (0x23C70)")
AT_SIXTY(00028470, "event 0x186A3 (0x28470)")
AT_SIXTY(0002A770, "the insanity meter's event 0x186A4 (0x2A770)")
AT_SIXTY(000467E0, "event 0x186A5 (0x467E0)")
AT_SIXTY(000EA050, "event 0x186A2 (0xEA050)")
