// Two of the game's threads in the same unlocked code at once: the crash of the creature test runs (2026-11-29).
//
// The game keeps the controller rumble effects that are running in a list (the object at [0x384BC8], which is also
// its input manager: the next effect's number at +0, the list at +4, room for so many at +8, so many in it at +0xC;
// an entry is 0x40 bytes). A sound that has a rumble effect adds one when it starts (0x1FCDC0 calls 0x1CDB20) and
// stops, moves and tunes it by its number (0x1CDBC0, 0x1CDCA0, 0x1CDC40, 0x1CDC70, 0x1CDCE0, 0x1CDD10, 0x1CDD40);
// the input manager's update plays the list every frame (0x1CDD80); pause and level end go through 0x1CE100 and
// 0x1CE0D0. None of it takes a lock.
//
// Sounds are started by two threads. The main thread starts them as the game asks. A sound whose data is not in
// memory yet waits, and the file thread starts it itself when the data is in (its job's end, 0x217658, calls the
// resource's "my data is here", which calls every waiter: 0x1FC090, the sound's 0x1FDDC0, 0x1FCDC0). On the console
// that thread has the higher priority and the one processor: nothing else runs until it waits again. On a PC both
// threads run at the same moment. In the test (the creature's first attack after a load, whose sounds were not
// loaded yet) both added a rumble effect in the same instant while the list was full, 20 of 20. Both made it longer
// (0x178B60: realloc of the pointer at +4): the main thread's realloc moved the list and gave the old memory back,
// and the file thread's realloc, called with the old pointer it had read a moment before, made that given-back
// memory "longer" in place and stored its address as the list. The list then lay in memory the heap had already
// handed to something else, its 21st entry over the next block's header, and the heap fell over that header at the
// next free beside it (twice in 110 runs by itself, with the address of 1.0 or of two small numbers in the report).
// The heap record caught it with every call of both threads written down (xbox\NOTES.md, 2026-11-29).
//
// The cure is not here: the title's threads take turns (sdk\runtime\kernel\gate.h), so the file thread's work never
// falls into the main thread's, as on the console. Here are
//   - the witness: every routine of the rumble list notes that a thread is inside it, and says so in the log when a
//     second thread comes in meanwhile ("threads: two threads are in the rumble list's code at once"). With turns
//     that line must never appear; in a player's log it would say that the old fault can still happen.
//   - a test's way to bring the fault out at will: S2_TEST_RUMBLE_GAP=<milliseconds> holds a thread that is about
//     to make the list longer for that long, between its reading of the list's pointer and its realloc (the hook of
//     0x229EB0, when called from 0x178B93 for 0x1CDB41). Without turns the other thread's own add falls into that
//     gap whenever it comes within those milliseconds, which is the fault itself; with turns the other thread waits.
//     (Keep it under the gate's 30 ms.)
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <thread>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace game_frames { uint64_t Count(); }

namespace game_threadrace {
namespace {
std::atomic<int> g_inside{0};            // threads inside the rumble list's routines
std::atomic<uint32_t> g_who{0};          // the last thread that came in from outside
std::atomic<const char*> g_what{""};     // ... and into which routine
std::atomic<uint64_t> g_overlaps{0};
thread_local int t_depth = 0;

uint32_t Me() {
    kernel::Thread* t = kernel::Current();
    return t ? t->id : 0;
}
struct Inside {
    Inside(const char* what) {
        if (t_depth++ != 0) return;  // (one routine of the list calls another: the thread is inside once)
        uint32_t me = Me(), other = g_who.load();
        const char* other_what = g_what.load();
        if (g_inside.fetch_add(1) > 0 && other != me) {
            uint64_t n = ++g_overlaps;
            if (n <= 20 || n % 1000 == 0)
                LOGR("threads: two threads are in the rumble list's code at once: thread %X comes into \"%s\" while thread %X is in \"%s\" (frame %llu; %llu times so far)", me, what,
                     other, other_what, static_cast<unsigned long long>(game_frames::Count()), static_cast<unsigned long long>(n));
        }
        g_who = me, g_what = what;
    }
    ~Inside() {
        if (--t_depth == 0) g_inside.fetch_sub(1);
    }
};
}  // namespace
uint64_t RumbleOverlaps() { return g_overlaps.load(); }
}  // namespace game_threadrace

#define RUMBLE_ROUTINE(address, what)                  \
    X86_EXTERN_FUNC(__imp__sub_##address);             \
    X86_FUNC(sub_##address) {                          \
        game_threadrace::Inside inside(what);          \
        __imp__sub_##address(ctx, base);               \
    }
RUMBLE_ROUTINE(001CDB20, "add an effect")
RUMBLE_ROUTINE(001CDBC0, "stop an effect")
RUMBLE_ROUTINE(001CDC40, "an effect's strength")
RUMBLE_ROUTINE(001CDC70, "an effect's second strength")
RUMBLE_ROUTINE(001CDCA0, "an effect's place")
RUMBLE_ROUTINE(001CDCE0, "an effect's flag")
RUMBLE_ROUTINE(001CDD10, "an effect's place counts")
RUMBLE_ROUTINE(001CDD40, "an effect's reach")
RUMBLE_ROUTINE(001CDD80, "play the list")
RUMBLE_ROUTINE(001CE0D0, "empty the list")
RUMBLE_ROUTINE(001CE100, "pause the list")

// the engine's realloc (block, bytes, flags): a test's gap before the rumble list is made longer
X86_EXTERN_FUNC(__imp__sub_00229EB0);
X86_FUNC(sub_00229EB0) {
    static const int gap_ms = std::getenv("S2_TEST_RUMBLE_GAP") ? std::atoi(std::getenv("S2_TEST_RUMBLE_GAP")) : 0;
    if (gap_ms > 0 && kernel::R32(ctx.esp) == 0x178B93 && mem::Spans(ctx.esp, 0x1F) && kernel::R32(ctx.esp + 0x18) == 0x1CDB41) {
        static std::atomic<int> said{0};
        if (said++ < 40)
            LOGR("test: thread %X is about to make the rumble list longer (its memory at %08X, to %u bytes) and is held for %d ms first (frame %llu)", game_threadrace::Me(),
                 kernel::R32(ctx.esp + 4), kernel::R32(ctx.esp + 8), gap_ms, static_cast<unsigned long long>(game_frames::Count()));
        std::this_thread::sleep_for(std::chrono::milliseconds(gap_ms));
    }
    __imp__sub_00229EB0(ctx, base);
}
