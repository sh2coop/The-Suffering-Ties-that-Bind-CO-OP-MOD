// Tests: a guard on the game's heap. S2_HEAP_GUARD=<number of blocks kept after they are given back> (4000 for 1).
//
// The game's memory comes from one routine (RtlAllocateHeap, 0x228C23: heap, flags, bytes; a block starts 16 bytes
// after its header, and the header's last 8 bytes are a free block's two list words), goes back through another
// (RtlFreeHeap, 0x22939E: heap, flags, block) and is made longer by a third (RtlReAllocateHeap, 0x229592: heap,
// flags, block, bytes). A write past a block's end, or into a block that has been given back, damages the heap's own
// lists, and the game stops much later in whatever asks for memory next: the crash of 2026-11-29 in a test of the
// creature form was RtlAllocateHeap taking a free block whose two list words were both zero, while a view was drawn.
// With the guard on:
//   - every block is asked for 16 bytes longer, and those bytes hold a mark (0xC5);
//   - a block that is given back is not freed yet: what it holds is noted and it is kept until N more have been
//     given back (its contents are left as they are, as the game's own heap leaves them: the game reads from
//     blocks it has given back, and a test that filled them with a mark stopped in the level's loading.
//     S2_HEAP_FILL=<frame> fills them with 0xDD from that frame on, to find such reads, and the writes that write
//     what was there already);
//   - once a frame every mark is looked at, and the 8 bytes before every block (nothing writes there while a block
//     is in use). What has changed is written to the log with the block's size, the code addresses on the stack
//     when it was asked for and when it was given back, and the bytes found; then the mark is put right again.
// The blocks the game got before its first frame of play are guarded too: the hooks are in from the start.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "app/app.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace game_frames { uint64_t Count(); }  // hooks.cpp: frames the game has finished
namespace game_record { void Mark(const std::string& why); }

namespace {
constexpr uint32_t kTail = 16;
constexpr uint8_t kTailMark = 0xC5, kFreedMark = 0xDD;
constexpr uint32_t kFree = 0x22939E;

struct Block {
    uint32_t size = 0, heap = 0;  // the bytes the game asked for
    uint32_t before[2] = {};      // the 8 bytes before the block, as they were when it was handed out
    uint32_t who[6] = {};         // code addresses on the stack when it was asked for
    uint64_t frame = 0;
};
struct Freed {
    uint32_t at = 0;
    Block block;
    uint32_t who[6] = {};   // ... when it was given back
    uint32_t head[4] = {};  // its first words (an object's method table says what it was)
    uint64_t frame = 0;
    std::vector<uint8_t> kept;  // what it held when it was given back (with the mark after its end)
    bool moved = false;         // the heap freed it itself when it moved the block (its list words before it are the heap's)
};
std::mutex g_lock;
std::unordered_map<uint32_t, Block> g_blocks;
std::deque<Freed> g_freed;
std::deque<Freed> g_moved;  // blocks the heap freed itself when it moved them to make them longer: watched while they lie free
uint64_t g_freed_bytes = 0, g_checked_frame = ~0ull;
int g_reports = 0;
thread_local int t_inside = 0;  // the guard's own calls into the heap pass through

int Keep() {
    static const int keep = [] {
        const char* v = std::getenv("S2_HEAP_GUARD");
        if (std::getenv("S2_HEAP_RECORD") && std::atoi(std::getenv("S2_HEAP_RECORD"))) v = nullptr;  // (the record leaves the heap as it is: no guard with it)
        int n = v ? std::atoi(v) : 0;
        if (v) LOGR("heap guard: on, the last %d blocks given back are kept and watched", n > 1 ? n : 4000);
        return v ? (n > 1 ? n : 4000) : 0;
    }();
    return keep;
}
// code addresses on the stack, nearest first, without the heap's and the C library's own
void Callers(X86Context& ctx, uint32_t* out) {
    int n = 0;
    for (uint32_t i = 0; i < 400 && n < 6; i++) {
        uint32_t at = ctx.esp + i * 4;
        if (!mem::IsCommitted(at)) break;
        uint32_t v = kernel::R32(at);
        if (v < 0x11000 || v >= 0x24A000 || (v >= 0x227000 && v < 0x22A000)) continue;
        out[n++] = v;
    }
}
std::string Who(const uint32_t* who) {
    std::string s;
    char one[16];
    for (int i = 0; i < 6 && who[i]; i++) std::snprintf(one, sizeof one, "%s%06X", i ? " " : "", who[i]), s += one;
    return s.empty() ? "?" : s;
}
std::string Bytes(uint32_t at, uint32_t n) {
    std::string s;
    char one[8];
    for (uint32_t i = 0; i < n; i++) std::snprintf(one, sizeof one, "%02X%s", unsigned(*static_cast<const uint8_t*>(kernel::HostPtr(at + i))), (i & 3) == 3 ? " " : ""), s += one;
    return s;
}
// the first byte of [at, at + n) that is not the mark, or n
uint32_t FirstOther(uint32_t at, uint32_t n, uint8_t mark) {
    const uint8_t* p = static_cast<const uint8_t*>(kernel::HostPtr(at));
    uint64_t all;
    std::memset(&all, mark, 8);
    uint32_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t v;
        std::memcpy(&v, p + i, 8);
        if (v != all) break;
    }
    for (; i < n; i++)
        if (p[i] != mark) return i;
    return n;
}
void Said(const std::string& line) {
    if (g_reports++ > 60) return;
    LOGR("%s", line.c_str());
    if (g_reports <= 6) game_record::Mark("test: the heap guard found a write where none belongs (see the log)");
}
// a block in use: the mark after its end, and the 8 bytes before it
void CheckLive(uint32_t at, Block& b, const char* when) {
    if (!mem::Spans(at - 16, b.size + kTail + 15)) return;
    uint32_t bad = FirstOther(at + b.size, kTail, kTailMark);
    char line[700];
    if (bad < kTail) {
        std::snprintf(line, sizeof line,
                      "heap guard: frame %llu, %s: WRITTEN PAST THE END of block %08X (%u bytes, asked for at frame %llu from %s): %u bytes past its end, the 16 after it are now %s",
                      (unsigned long long)game_frames::Count(), when, at, b.size, (unsigned long long)b.frame, Who(b.who).c_str(), bad, Bytes(at + b.size, kTail).c_str());
        Said(line);
        std::memset(kernel::HostPtr(at + b.size), kTailMark, kTail);
    }
    uint32_t now[2] = {kernel::R32(at - 8), kernel::R32(at - 4)};
    if (now[0] != b.before[0] || now[1] != b.before[1]) {
        std::snprintf(line, sizeof line,
                      "heap guard: frame %llu, %s: WRITTEN BEFORE THE START of block %08X (%u bytes, asked for at frame %llu from %s): the 8 bytes before it were %08X %08X and are %08X %08X; "
                      "the block begins %s",
                      (unsigned long long)game_frames::Count(), when, at, b.size, (unsigned long long)b.frame, Who(b.who).c_str(), b.before[0], b.before[1], now[0], now[1],
                      Bytes(at, b.size < 16 ? b.size : 16).c_str());
        Said(line);
        b.before[0] = now[0], b.before[1] = now[1];
    }
}
// a block that was given back and is kept: it holds what it held then
void CheckFreed(Freed& f, const char* when) {
    uint32_t n = f.block.size + kTail;
    if (!mem::Spans(f.at - 16, n + 15) || f.kept.size() != n) return;
    const uint8_t* now_at = static_cast<const uint8_t*>(kernel::HostPtr(f.at));
    char line[900];
    if (std::memcmp(now_at, f.kept.data(), n) != 0) {
        uint32_t bad = 0, last = 0;
        while (bad < n && now_at[bad] == f.kept[bad]) bad++;
        for (uint32_t i = bad; i < n; i++)
            if (now_at[i] != f.kept[i]) last = i;
        uint32_t from = bad & ~3u, show = last + 1 - from < 32 ? last + 1 - from : 32;
        std::string was;
        char one[8];
        for (uint32_t i = 0; i < show; i++) std::snprintf(one, sizeof one, "%02X%s", unsigned(f.kept[from + i]), (i & 3) == 3 ? " " : ""), was += one;
        std::snprintf(line, sizeof line,
                      "heap guard: frame %llu, %s: WRITTEN AFTER IT WAS GIVEN BACK: block %08X (%u bytes; asked for at frame %llu from %s; given back at frame %llu from %s; it began "
                      "%08X %08X %08X %08X): bytes +%X to +%X have changed; from +%X it was %s and is %s",
                      (unsigned long long)game_frames::Count(), when, f.at, f.block.size, (unsigned long long)f.block.frame, Who(f.block.who).c_str(), (unsigned long long)f.frame,
                      Who(f.who).c_str(), f.head[0], f.head[1], f.head[2], f.head[3], bad, last, from, was.c_str(), Bytes(f.at + from, show).c_str());
        Said(line);
        std::memcpy(f.kept.data(), now_at, n);
        {   // whose that place is now, by the guard's books
            std::string owner = "no block of the guard's lies there now";
            for (const auto& [at, b] : g_blocks) {
                if (at - 16 >= f.at + n || at + b.size + kTail <= f.at) continue;
                char one[200];
                std::snprintf(one, sizeof one, "the place is in use: block %08X (%u bytes, asked for at frame %llu from %s)", at, b.size, (unsigned long long)b.frame, Who(b.who).c_str());
                owner = one;
                break;
            }
            for (const Freed& q : g_freed) {
                if (&q == &f || q.at - 16 >= f.at + n || q.at + q.block.size + kTail <= f.at) continue;
                char one[200];
                std::snprintf(one, sizeof one, "the place was handed out again and given back: block %08X (%u bytes, asked for at frame %llu from %s)", q.at, q.block.size,
                              (unsigned long long)q.block.frame, Who(q.block.who).c_str());
                owner = one;
                break;
            }
            if (g_reports <= 60) LOGR("heap guard:   %s", owner.c_str());
            // ... and by the heap's own: from the nearest block in use before it, header by header (a header: the
            // block's length in 16s at +0, the one before it at +2, bit 0 of +5 = in use)
            uint32_t from = 0;
            for (const auto& [at, b] : g_blocks)
                if (at < f.at && at > from) from = at;
            if (from && g_reports <= 60) {
                std::string walk;
                uint32_t entry = from - 16;
                for (int step = 0; step < 400 && mem::Spans(entry, 15); step++) {
                    uint32_t units = kernel::R16(entry), flags = *static_cast<const uint8_t*>(kernel::HostPtr(entry + 5));
                    if (!units) {
                        walk += " (a header with no length at " + std::to_string(entry) + ")";
                        break;
                    }
                    if (entry + units * 16 > f.at - 16) {
                        char one[160];
                        std::snprintf(one, sizeof one, " header %08X: %u bytes with its header, %s (flags %02X, before it %u bytes); next header %08X: %u bytes, flags %02X", entry,
                                      units * 16, flags & 1 ? "IN USE" : "free", flags, unsigned(kernel::R16(entry + 2)) * 16, entry + units * 16,
                                      mem::Spans(entry + units * 16, 15) ? unsigned(kernel::R16(entry + units * 16)) * 16 : 0,
                                      mem::Spans(entry + units * 16, 15) ? unsigned(*static_cast<const uint8_t*>(kernel::HostPtr(entry + units * 16 + 5))) : 0);
                        walk += one;
                        if (entry + units * 16 > f.at + n) break;
                    }
                    entry += units * 16;
                }
                LOGR("heap guard:   the heap's own headers there (from the block in use at %08X):%s", from, walk.c_str());
            }
            // ... what lies round it now, and who points there: the blocks in use and the game's own data (0x35C000 to
            // 0x4C2000) that hold an address from 0x200 before the place to its end
            // (S2_HEAP_WHO=<code address in hex>: only for blocks that were asked for from there, so that the few
            // looks go to the kind of block that is wanted)
            static const uint32_t only = std::getenv("S2_HEAP_WHO") ? uint32_t(std::strtoul(std::getenv("S2_HEAP_WHO"), nullptr, 16)) : 0;
            static int looked = 0;
            bool wanted = !only;
            for (int i = 0; i < 6 && only; i++) wanted = wanted || f.block.who[i] == only;
            if (wanted && looked++ < 10) {
                uint32_t lo = f.at - 0x80, hi = f.at + 0xC0;
                for (uint32_t row = lo; row < hi && mem::Spans(row, 31); row += 32) {
                    char text[200];
                    int k = std::snprintf(text, sizeof text, "heap guard:   %08X:", row);
                    for (uint32_t i = 0; i < 32; i += 4) k += std::snprintf(text + k, sizeof text - size_t(k), " %08X", kernel::R32(row + i));
                    LOGR("%s", text);
                }
                uint32_t want_lo = only ? f.at : f.at - 0x200, want_hi = f.at + n;
                int found = 0;
                auto scan = [&](uint32_t base, uint32_t bytes, const char* what, const Block* b) {
                    if (bytes < 4 || !mem::Spans(base, bytes - 1)) return;
                    const uint8_t* p = static_cast<const uint8_t*>(kernel::HostPtr(base));
                    for (uint32_t i = 0; i + 4 <= bytes && found < 40; i++) {
                        uint32_t v;
                        std::memcpy(&v, p + i, 4);
                        if (v < want_lo || v >= want_hi) continue;
                        found++;
                        if (b)
                            LOGR("heap guard:   %08X is held at +%X of block %08X (%u bytes, begins %08X %08X, asked for at frame %llu from %s)", v, i, base, b->size, kernel::R32(base),
                                 b->size >= 8 ? kernel::R32(base + 4) : 0, (unsigned long long)b->frame, Who(b->who).c_str());
                        else
                            LOGR("heap guard:   %08X is held at %08X (%s)", v, base + i, what);
                    }
                };
                for (const auto& [at, b] : g_blocks) scan(at, b.size, "", &b);
                scan(0x35C000, 0x166000, "the game's own data", nullptr);
                if (!found) LOGR("heap guard:   nothing in use holds an address of that place");
            }
        }
    }
    uint32_t now[2] = {kernel::R32(f.at - 8), kernel::R32(f.at - 4)};
    if (!f.moved && (now[0] != f.block.before[0] || now[1] != f.block.before[1])) {
        std::snprintf(line, sizeof line,
                      "heap guard: frame %llu, %s: WRITTEN BEFORE THE START of a block that was given back: block %08X (%u bytes; asked for at frame %llu from %s; given back at frame "
                      "%llu from %s; it began %08X %08X %08X %08X): the 8 bytes before it were %08X %08X and are %08X %08X",
                      (unsigned long long)game_frames::Count(), when, f.at, f.block.size, (unsigned long long)f.block.frame, Who(f.block.who).c_str(), (unsigned long long)f.frame,
                      Who(f.who).c_str(), f.head[0], f.head[1], f.head[2], f.head[3], f.block.before[0], f.block.before[1], now[0], now[1]);
        Said(line);
        f.block.before[0] = now[0], f.block.before[1] = now[1];
    }
}
// S2_HEAP_WHO=<code address>: the moved blocks that were asked for from there are looked at at every call into the
// heap, not once a frame: the call that first finds one changed is the first after the write (g_lock held).
void CloseWatch(X86Context& ctx, const char* call) {
    static const uint32_t only = std::getenv("S2_HEAP_WHO") ? uint32_t(std::strtoul(std::getenv("S2_HEAP_WHO"), nullptr, 16)) : 0;
    static int said = 0;
    if (!only || said > 40) return;
    {
        static uint32_t seen = 0;
        uint32_t now = mem::Decommits();
        if (now != seen) seen = now, g_moved.clear();
    }
    for (Freed& f : g_moved) {
        bool wanted = false;
        for (int i = 0; i < 6; i++) wanted = wanted || f.block.who[i] == only;
        uint32_t n = f.block.size;
        if (!wanted || f.kept.size() < n || !n || !mem::Spans(f.at, n - 1)) continue;
        const uint8_t* now_at = static_cast<const uint8_t*>(kernel::HostPtr(f.at));
        if (std::memcmp(now_at, f.kept.data(), n) == 0) continue;
        uint32_t bad = 0;
        while (bad < n && now_at[bad] == f.kept[bad]) bad++;
        uint32_t who[6] = {};
        Callers(ctx, who);
        said++;
        LOGR("heap guard: frame %llu: CLOSE WATCH: moved block %08X (%u bytes, moved at frame %llu) has changed from +%X on (now %s); noticed at a call into the heap (%s) from %s, the "
             "header before the place reads %s",
             (unsigned long long)game_frames::Count(), f.at, n, (unsigned long long)f.frame, bad, Bytes(f.at + (bad & ~3u), 16).c_str(), call, Who(who).c_str(), Bytes(f.at - 16, 16).c_str());
        std::memcpy(f.kept.data(), now_at, n);
    }
}
// once a frame, on the first call into the heap of a new frame (g_lock held)
void Step() {
    {   // Pages have been decommitted: the heap does that with free blocks of a page and more, and what comes back
        // is empty. The moved blocks' old places are free memory: none of them is watched any longer.
        static uint32_t seen = 0;
        uint32_t now = mem::Decommits();
        if (now != seen) seen = now, g_moved.clear();
    }
    uint64_t frame = game_frames::Count();
    if (frame == g_checked_frame) return;
    g_checked_frame = frame;
    auto t0 = std::chrono::steady_clock::now();
    for (auto& [at, b] : g_blocks) CheckLive(at, b, "the frame's check");
    // (a long keep is looked at in sixteen turns, a sixteenth each frame, and its newest 4000 blocks every frame)
    {
        size_t n = g_freed.size(), turn = size_t(frame % 16);
        bool all = n <= 20000;
        for (size_t i = 0; i < n; i++)
            if (all || i + 4000 >= n || i % 16 == turn) CheckFreed(g_freed[i], "the frame's check");
    }
    for (Freed& f : g_moved) CheckFreed(f, "the frame's check of a block that was moved");
    if (frame % 600 == 0) {
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        LOGI("heap guard: %zu blocks in use and %zu given back (%.1f MB) are watched; this frame's check took %.2f ms; %d reports so far", g_blocks.size(), g_freed.size(),
             double(g_freed_bytes) / 1048576.0, ms, g_reports);
    }
}

// A block has been handed out at [at, at + bytes): what was watched there as a moved block's old place is the heap's
// to give away again (g_lock held).
void Taken(uint32_t at, uint32_t bytes) {
    // (with the 16 bytes of its header before it, and what the heap writes after its end when it cuts the block out
    // of a longer free one: the header of the free piece that is left, 16 bytes at the next multiple of 16)
    for (auto it = g_moved.begin(); it != g_moved.end();)
        it = it->at < at + bytes + 48 && at - 16 < it->at + it->block.size + kTail ? g_moved.erase(it) : std::next(it);
}
// A block of the guard's is given back: kept and filled (g_lock held). What falls out of the keep goes to `out`, to be
// freed for good by the caller.
void Quarantine(X86Context& ctx, uint32_t at, const Block& block, const char* how, std::vector<Freed>& out) {
    Freed f;
    f.at = at, f.block = block, f.frame = game_frames::Count();
    CheckLive(at, f.block, how);
    Callers(ctx, f.who);
    for (uint32_t i = 0; i < 4 && i * 4 + 4 <= f.block.size; i++) f.head[i] = kernel::R32(at + i * 4);
    // (S2_HEAP_FILL=<frame>: from that frame on a block that is given back is filled with 0xDD. A write through a
    // pointer to something that is gone that writes what was there already, the same colour or zeros over zeros, changes
    // nothing in a kept block and is not seen; over the mark it is. From a frame on, because the level's loading reads
    // from blocks it has given back.)
    static const uint64_t fill_from = std::getenv("S2_HEAP_FILL") ? uint64_t(std::atoll(std::getenv("S2_HEAP_FILL"))) : 0;
    bool fill = fill_from && game_frames::Count() >= fill_from;
    if (fill) std::memset(kernel::HostPtr(at), kFreedMark, f.block.size);
    const uint8_t* held = static_cast<const uint8_t*>(kernel::HostPtr(at));
    f.kept.assign(held, held + f.block.size + kTail);
    g_freed_bytes += f.block.size + kTail;
    g_freed.push_back(std::move(f));
    // (S2_HEAP_KEEP_MB=<megabytes>: how much the kept blocks may hold together, 96 without it. With a keep that is
    // longer than a test, nothing the game gives back is handed out again in it: every write through a pointer to a
    // block that is gone, and every write past a block's end into the next one, then meets a watched block.)
    static const uint64_t most = (std::getenv("S2_HEAP_KEEP_MB") ? uint64_t(std::atoi(std::getenv("S2_HEAP_KEEP_MB"))) : 96u) << 20;
    while (g_freed.size() > size_t(Keep()) || g_freed_bytes > most) {
        CheckFreed(g_freed.front(), "as it is freed for good");
        g_freed_bytes -= g_freed.front().block.size + kTail;
        out.push_back(g_freed.front());
        g_freed.pop_front();
    }
}
void FreeForGood(X86Context& ctx, const std::vector<Freed>& out) {
    for (const Freed& f : out) {
        t_inside++;
        kernel::CallGuest(ctx, kFree, {f.block.heap, 0, f.at});
        t_inside--;
    }
}
}  // namespace

// What the guard knows of an address, for a test's own checks: 1 the start of a block in use, 2 inside one, 3 inside a
// block that was given back and is kept (a pointer to something that is gone), 0 nothing (or the guard is off).
namespace game_heap {
int Knows(uint32_t at, std::string* what) {
    if (!Keep() || !at) return 0;
    std::lock_guard<std::mutex> hold(g_lock);
    auto it = g_blocks.find(at);
    char line[320];
    if (it != g_blocks.end()) {
        if (what) std::snprintf(line, sizeof line, "a block in use (%u bytes, asked for at frame %llu from %s)", it->second.size, (unsigned long long)it->second.frame, Who(it->second.who).c_str()), *what = line;
        return 1;
    }
    for (auto f = g_freed.rbegin(); f != g_freed.rend(); ++f) {
        if (at < f->at || at >= f->at + f->block.size + kTail) continue;
        if (what)
            std::snprintf(line, sizeof line, "+%X of a block that was GIVEN BACK (%08X, %u bytes; asked for at frame %llu from %s; given back at frame %llu from %s; it began %08X %08X)",
                          at - f->at, f->at, f->block.size, (unsigned long long)f->block.frame, Who(f->block.who).c_str(), (unsigned long long)f->frame, Who(f->who).c_str(), f->head[0],
                          f->head[1]),
                *what = line;
        return 3;
    }
    for (const auto& [base, b] : g_blocks) {
        if (at < base || at >= base + b.size) continue;
        if (what) std::snprintf(line, sizeof line, "+%X of a block in use (%08X, %u bytes, asked for at frame %llu from %s)", at - base, base, b.size, (unsigned long long)b.frame, Who(b.who).c_str()), *what = line;
        return 2;
    }
    return 0;
}
bool On() { return Keep() != 0; }
}  // namespace game_heap

// =====================================================================================================================
// The record. S2_HEAP_RECORD=1 (or =<n>: free memory is also compared at every n-th call into the heap).
//
// The guard above changes the heap: every block is longer, what is given back is not handed out again. The crash it
// was made for did not come back under it in a hundred tries, and with the heap as the game has it there were two
// crashes in about as many. So this one leaves the heap exactly as it is and writes down what it does:
//   - every block asked for, given back and made longer, with the frame, the thread and the code that asked, in a
//     ring of the last three million (written beside a crash report as <dump>.heap-history.bin; tools\heaphist.py
//     reads it);
//   - what a block held when it was given back. As long as the heap has not handed that memory out again nothing may
//     write there, and it is compared once a frame: a write through a pointer to something that is gone shows within
//     a frame, with who had the block and who gave it back. (What the heap itself writes into free memory is
//     allowed for: the header of a block that is cut out of a free one and the header of what is left over lie in
//     the range that is dropped when memory is handed out; where pages are decommitted, what was watched a page to
//     either side is dropped.)
//   - once a frame the heap's own books are read through, every block of every segment and every free list (as
//     tools\heapwalk.py does on a crash report's memory): a damaged header or list is found in the frame it is
//     damaged in, not when the heap falls over it.
// A finding is written to the log, and the first three get a crash report's files while the game runs on: the dump
// (every thread's stack at that moment), the game's memory and the history.
// The books are kept under the heap's own lock (its critical section at heap +0x580, taken before the heap's own
// routine is called), so they and the heap move together, whichever thread calls.
namespace rec {
constexpr uint32_t kEnterSlot = 0x337708, kLeaveSlot = 0x337700;  // the heap's own imports: RtlEnter/LeaveCriticalSection
constexpr uint32_t kRing = 3000000;
constexpr uint64_t kMostGone = 512ull << 20;

struct Event {  // 48 bytes; kind: 1 asked for, 2 given back, 3 made longer (other = where it was), 4 a finding (at = where)
    uint32_t at, size, other, frame, ms;
    uint16_t thread;
    uint8_t kind, flags;
    uint32_t who[6];
};
static_assert(sizeof(Event) == 48, "the history file's entries are 48 bytes");
struct Live {
    uint32_t size = 0, heap = 0, frame = 0;
    uint16_t thread = 0;
    uint32_t who[6] = {};
};
struct Gone {
    Live from;
    uint32_t who[6] = {};
    uint32_t frame = 0;
    uint16_t thread = 0;
    std::vector<uint8_t> kept;
};
std::mutex g_books;  // (taken after the heap's lock, never before it)
Event* g_ring = nullptr;
std::atomic<uint64_t> g_events{0};
std::unordered_map<uint32_t, Live> g_live;
std::map<uint32_t, Gone> g_gone;
uint64_t g_gone_bytes = 0, g_calls = 0;
std::unordered_map<uint32_t, uint64_t> g_checked;  // heap -> the frame it was last read through in
uint32_t g_decommits_seen = 0;
int g_findings = 0, g_reports_written = 0;
bool g_full_said = false;
const auto g_start = std::chrono::steady_clock::now();

void WriteHistory(const wchar_t* dump);
int On() {
    static const int on = [] {
        const char* v = std::getenv("S2_HEAP_RECORD");
        int n = v ? std::atoi(v) : 0;
        if (n) {
            g_ring = static_cast<Event*>(VirtualAlloc(nullptr, size_t(kRing) * sizeof(Event), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
            if (!g_ring) n = 0;
            else app::g_after_dump = WriteHistory;
            LOGR("heap record: %s", n ? "on: the heap is left as it is; every call is written down, free memory is watched, the heap's books are read through once a frame"
                                      : "no memory for the history, off");
        }
        return n;
    }();
    return on;
}
uint16_t ThreadNow() {
    kernel::Thread* t = kernel::Current();
    return t ? uint16_t(t->id) : 0;
}
// (g_books held)
void Note(uint8_t kind, uint32_t at, uint32_t size, uint32_t other, const uint32_t* who) {
    Event& e = g_ring[g_events.load(std::memory_order_relaxed) % kRing];
    e.at = at, e.size = size, e.other = other, e.frame = uint32_t(game_frames::Count());
    e.ms = uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_start).count());
    e.thread = ThreadNow(), e.kind = kind, e.flags = 0;
    for (int i = 0; i < 6; i++) e.who[i] = who ? who[i] : 0;
    g_events.fetch_add(1, std::memory_order_relaxed);
}
// The history beside a report's dump. Called from the crash report too: no memory is asked for, no lock taken.
void WriteHistory(const wchar_t* dump) {
    if (!g_ring) return;
    static wchar_t path[1024];
    size_t n = std::wcslen(dump);
    if (n + 32 >= 1024) return;
    std::wmemcpy(path, dump, n);
    std::wmemcpy(path + n, L".heap-history.bin", 18);
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD done = 0;
    uint64_t count = g_events.load();
    uint32_t head[2] = {uint32_t(sizeof(Event)), kRing};
    WriteFile(f, "S2HEAP1\0", 8, &done, nullptr);
    WriteFile(f, head, 8, &done, nullptr);
    WriteFile(f, &count, 8, &done, nullptr);
    uint64_t bytes = (count < kRing ? count : kRing) * sizeof(Event);
    const uint8_t* p = reinterpret_cast<const uint8_t*>(g_ring);
    for (uint64_t o = 0; o < bytes;) {
        DWORD part = DWORD(bytes - o < (16u << 20) ? bytes - o : (16u << 20));
        if (!WriteFile(f, p + o, part, &done, nullptr)) break;
        o += part;
    }
    CloseHandle(f);
}
std::string Hex(const uint8_t* p, uint32_t n) {
    std::string s;
    char one[8];
    for (uint32_t i = 0; i < n; i++) std::snprintf(one, sizeof one, "%02X%s", unsigned(p[i]), (i & 3) == 3 ? " " : ""), s += one;
    return s;
}
std::string HexAt(uint32_t at, uint32_t n) { return Hex(static_cast<const uint8_t*>(kernel::HostPtr(at)), n); }
unsigned ByteAt(uint32_t at) { return unsigned(*static_cast<const uint8_t*>(kernel::HostPtr(at))); }
// what is not committed in a segment (its list at +0x38: next, address, bytes)
int Gaps(uint32_t seg, uint32_t gaps[][2], int most) {
    int n = 0;
    for (uint32_t u = kernel::R32(seg + 0x38); u && n < most && mem::Spans(u, 15); u = kernel::R32(u)) gaps[n][0] = kernel::R32(u + 4), gaps[n][1] = kernel::R32(u + 8), n++;
    return n;
}
// which of the heap's blocks holds an address now, with the blocks beside it (the heap's lock held)
std::string BlockAt(uint32_t heap, uint32_t addr) {
    if (!mem::Spans(heap, 0x5FF) || kernel::R32(heap + 0x10) != 0xEEFFEEFF) return "no heap";
    for (int s = 0; s < 64; s++) {
        uint32_t seg = kernel::R32(heap + 0x60 + s * 4);
        if (!seg || !mem::Spans(seg, 0x4F)) continue;
        uint32_t first = kernel::R32(seg + 0x28), end = kernel::R32(seg + 0x2C);
        if (addr < first || addr >= end) continue;
        uint32_t gaps[128][2];
        int ngaps = Gaps(seg, gaps, 128);
        uint32_t e = first, last[2] = {0, 0};
        for (int guard = 0; e < end && guard < 4000000; guard++) {
            bool gap = false;
            for (int g = 0; g < ngaps; g++)
                if (gaps[g][0] == e) {
                    if (addr >= e && addr < e + gaps[g][1]) return "memory that is not committed";
                    e += gaps[g][1], gap = true;
                    break;
                }
            if (gap) continue;
            if (!mem::IsCommitted(e)) return "the walk there reached memory that is not committed";
            uint32_t units = kernel::R16(e), flags = ByteAt(e + 5);
            if (!units) return "the walk there met a header with no length";
            if (addr < e + units * 16) {
                char line[400];
                uint32_t next = e + units * 16;
                bool more = next < end && mem::IsCommitted(next);
                std::snprintf(line, sizeof line,
                              "+%X from the header of the heap's block %08X (%u bytes with its header, %s, flags %02X, header %s); before it %08X and %08X, after it %08X (%u bytes, %s)", addr - e,
                              e, units * 16, flags & 1 ? "IN USE" : "free", flags, HexAt(e, 16).c_str(), last[1], last[0], next, more ? unsigned(kernel::R16(next)) * 16 : 0,
                              more ? (ByteAt(next + 5) & 1 ? "IN USE" : "free") : "the end");
                return line;
            }
            last[1] = last[0], last[0] = e;
            if (flags & 0x10) {
                uint32_t next = e + units * 16;
                bool found = false;
                for (int g = 0; g < ngaps; g++)
                    if (gaps[g][0] == next) e = next + gaps[g][1], found = true;
                if (!found) break;
                continue;
            }
            e += units * 16;
        }
    }
    return "no block of the heap";
}
// a finding: the log and the session record (g_books and the heap's lock held)
void Found(uint32_t where, const std::string& line) {
    g_findings++;
    Note(4, where, 0, 0, nullptr);
    if (g_findings > 80) return;
    LOGR("%s", line.c_str());
    if (g_findings <= 6) game_record::Mark("test: the heap record found something (see the log)");
}
// ... and for the first three a crash report's files, while the game runs on
void Report() {
    if (g_reports_written >= 3) return;
    wchar_t tag[32];
    swprintf(tag, 32, L".heap%d", ++g_reports_written);
    auto path = app::WriteDumpNow(tag);
    LOGR("heap record: a report's files are written (%ls): the dump with every thread's stack, the game's memory, the history of the heap", path.filename().c_str());
}
// A block that was given back and whose memory the heap has not handed out again: is it as it was? Bytes from
// skip_lo to skip_hi (guest addresses) are not compared. True when something was found. (g_books held)
bool Compare(uint32_t at, Gone& g, const char* when, uint32_t skip_lo = 0, uint32_t skip_hi = 0) {
    uint32_t n = g.from.size;
    if (!n || g.kept.size() != n || !mem::Spans(at, n - 1)) return false;
    const uint8_t* now = static_cast<const uint8_t*>(kernel::HostPtr(at));
    if (std::memcmp(now, g.kept.data(), n) == 0) return false;
    uint32_t first = n, last = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (now[i] == g.kept[i]) continue;
        if (at + i >= skip_lo && at + i < skip_hi) continue;
        if (first == n) first = i;
        last = i;
    }
    if (first == n) return false;
    uint32_t from = first & ~3u, show = last + 1 - from < 48 ? last + 1 - from : 48;
    char line[1300];
    std::snprintf(line, sizeof line,
                  "heap record: frame %llu, %s: WRITTEN WHILE FREE: bytes +%X to +%X of the block %08X (%u bytes; asked for at frame %u by thread %X from %s; given back at frame %u by "
                  "thread %X from %s; it began %s). From +%X it was %s and is %s. The place is now %s",
                  (unsigned long long)game_frames::Count(), when, first, last, at, n, g.from.frame, unsigned(g.from.thread), Who(g.from.who).c_str(), g.frame, unsigned(g.thread),
                  Who(g.who).c_str(), Hex(g.kept.data(), n < 16 ? n : 16).c_str(), from, Hex(g.kept.data() + from, show).c_str(), Hex(now + from, show).c_str(),
                  BlockAt(g.from.heap, at + first).c_str());
    Found(at + first, line);
    std::memcpy(g.kept.data(), now, n);
    return true;
}
// the first of the watched blocks that reaches into [lo, ...)
std::map<uint32_t, Gone>::iterator FirstFrom(uint32_t lo) {
    auto it = g_gone.lower_bound(lo);
    if (it != g_gone.begin()) {
        auto before = std::prev(it);
        if (before->first + before->second.from.size > lo) it = before;
    }
    return it;
}
// Memory from at - 16 to at + bytes + 48 is the heap's to write again (a block handed out there: its header, and
// the header of what is left of the free block it was cut from). What was watched there is looked at a last time,
// outside that range, and dropped. True when the last look found something. (g_books held)
bool Taken(uint32_t at, uint32_t bytes) {
    uint32_t lo = at - 16, hi = at + bytes + 48;
    bool found = false;
    for (auto it = FirstFrom(lo); it != g_gone.end() && it->first < hi;) {
        found = Compare(it->first, it->second, "as its memory is handed out again", lo, hi) || found;
        g_gone_bytes -= it->second.from.size;
        it = g_gone.erase(it);
    }
    return found;
}
// pages have been decommitted: what was watched there and a page to either side is gone (g_books held)
void Decommitted() {
    uint32_t now = mem::Decommits();
    for (; g_decommits_seen != now; g_decommits_seen++) {
        uint32_t va = 0, size = 0;
        if (!mem::DecommitNumber(g_decommits_seen, va, size)) {  // (too many at once to know where: all of it)
            g_gone.clear(), g_gone_bytes = 0, g_decommits_seen = now;
            return;
        }
        uint32_t lo = va - mem::kPage, hi = va + size + mem::kPage;
        for (auto it = FirstFrom(lo); it != g_gone.end() && it->first < hi;) {
            g_gone_bytes -= it->second.from.size;
            it = g_gone.erase(it);
        }
    }
}
// a block has been given back: what it holds now is kept and watched (g_books held; after the heap's own routine)
void Watch(uint32_t at, const Live& from, const uint32_t* who) {
    if (!from.size || from.size > (16u << 20) || !mem::Spans(at, from.size - 1)) return;
    if (g_gone_bytes + from.size > kMostGone) {
        if (!g_full_said) g_full_said = true, LOGR("heap record: %llu MB of free memory are watched, no more is taken on", (unsigned long long)(g_gone_bytes >> 20));
        return;
    }
    auto old = g_gone.find(at);
    if (old != g_gone.end()) g_gone_bytes -= old->second.from.size, g_gone.erase(old);
    Gone g;
    g.from = from, g.frame = uint32_t(game_frames::Count()), g.thread = ThreadNow();
    for (int i = 0; i < 6; i++) g.who[i] = who[i];
    const uint8_t* p = static_cast<const uint8_t*>(kernel::HostPtr(at));
    g.kept.assign(p, p + from.size);
    g_gone_bytes += from.size;
    g_gone.emplace(at, std::move(g));
}
// The heap's own books, read through: every block of every segment, every free list. What does not fit goes to
// `bad` (the first few). (the heap's lock held)
void Walk(uint32_t heap, std::vector<std::string>& bad, uint32_t& used, uint32_t& free_count) {
    used = free_count = 0;
    if (!mem::Spans(heap, 0x5FF) || kernel::R32(heap + 0x10) != 0xEEFFEEFF) return;
    static std::vector<uint32_t> free_blocks;
    static std::vector<uint8_t> listed;
    free_blocks.clear();
    char line[400];
    auto say = [&](const char* text) {
        if (bad.size() < 10) bad.push_back(text);
    };
    for (int s = 0; s < 64; s++) {
        uint32_t seg = kernel::R32(heap + 0x60 + s * 4);
        if (!seg) continue;
        if (!mem::Spans(seg, 0x4F) || kernel::R32(seg + 0x10) != 0xFFEEFFEE) {
            std::snprintf(line, sizeof line, "segment %d at %08X: its record is damaged or gone", s, seg), say(line);
            continue;
        }
        uint32_t first = kernel::R32(seg + 0x28), end = kernel::R32(seg + 0x2C);
        uint32_t gaps[128][2];
        int ngaps = Gaps(seg, gaps, 128);
        uint32_t e = first, last = 0;
        int before = -1;
        for (int guard = 0; e < end && guard < 4000000; guard++) {
            bool gap = false;
            for (int g = 0; g < ngaps; g++)
                if (gaps[g][0] == e) {
                    e += gaps[g][1], before = -1, gap = true;
                    break;
                }
            if (gap) continue;
            if (!mem::IsCommitted(e)) {
                std::snprintf(line, sizeof line, "segment %d: after block %08X the walk reaches %08X, which is not committed", s, last, e), say(line);
                break;
            }
            uint32_t units = kernel::R16(e), prev = kernel::R16(e + 2), segn = ByteAt(e + 4), flags = ByteAt(e + 5);
            if (!units) {
                std::snprintf(line, sizeof line, "segment %d: a header with no length at %08X (%s), after block %08X", s, e, HexAt(e, 16).c_str(), last), say(line);
                break;
            }
            if (before >= 0 && int(prev) != before) {
                std::snprintf(line, sizeof line, "segment %d: block %08X (header %s) says the block before it has %X units; that block, %08X, has %X", s, e, HexAt(e, 16).c_str(), prev, last,
                              unsigned(before)),
                    say(line);
            }
            if (int(segn) != s) std::snprintf(line, sizeof line, "segment %d: block %08X (header %s) says segment %u", s, e, HexAt(e, 16).c_str(), segn), say(line);
            if (flags & 1) used++;
            else free_blocks.push_back(e);
            last = e, before = int(units);
            if (flags & 0x10) {
                uint32_t next = e + units * 16;
                bool found = false;
                for (int g = 0; g < ngaps; g++)
                    if (gaps[g][0] == next) e = next + gaps[g][1], before = -1, found = true;
                if (found) continue;
                if (next != end) {
                    std::snprintf(line, sizeof line, "segment %d: block %08X is marked the last before a gap, and neither a gap nor the end follows at %08X", s, e, next), say(line);
                    e = next;
                    continue;
                }
                break;
            }
            e += units * 16;
        }
    }
    std::sort(free_blocks.begin(), free_blocks.end());
    listed.assign(free_blocks.size(), 0);
    free_count = uint32_t(free_blocks.size());
    for (uint32_t i = 0; i < 128; i++) {
        uint32_t head = heap + 0x180 + i * 8, back = head, e = kernel::R32(head);
        for (int k = 0; e != head && k < 400000; k++) {
            uint32_t hdr = e - 8;
            if (e < 0x10000 || !mem::IsCommitted(hdr) || !mem::IsCommitted(hdr + 15)) {
                std::snprintf(line, sizeof line, "free list %u: the link at %08X leads to %08X, which is no memory of the heap's", i, back, e), say(line);
                break;
            }
            auto it = std::lower_bound(free_blocks.begin(), free_blocks.end(), hdr);
            if (it == free_blocks.end() || *it != hdr) {
                std::snprintf(line, sizeof line, "free list %u: %08X is in the list (reached from %08X) and no free block begins there (the 16 bytes there: %s)", i, hdr, back,
                              HexAt(hdr, 16).c_str()),
                    say(line);
            } else {
                listed[size_t(it - free_blocks.begin())] = 1;
                uint32_t units = kernel::R16(hdr);
                if ((i && units != i) || (!i && units < 128)) std::snprintf(line, sizeof line, "free list %u: block %08X has %X units", i, hdr, units), say(line);
            }
            if (kernel::R32(e + 4) != back) {
                std::snprintf(line, sizeof line, "free list %u: block %08X points back to %08X and was reached from %08X (its header: %s)", i, hdr, kernel::R32(e + 4), back,
                              HexAt(hdr, 16).c_str()),
                    say(line);
            }
            back = e, e = kernel::R32(e);
        }
    }
    for (size_t i = 0; i < free_blocks.size(); i++)
        if (!listed[i]) {
            uint32_t e = free_blocks[i];
            std::snprintf(line, sizeof line, "block %08X is free and in no free list (its header: %s)", e, HexAt(e, 16).c_str()), say(line);
        }
}
// after every call into the heap (g_books and the heap's lock held)
void Step(uint32_t heap, bool found) {
    g_calls++;
    uint64_t frame = game_frames::Count();
    auto checked = g_checked.find(heap);
    bool new_frame = checked == g_checked.end() || checked->second != frame;
    bool look = new_frame || (On() > 1 && g_calls % uint64_t(On()) == 0);
    if (look) {
        auto t0 = std::chrono::steady_clock::now();
        for (auto& [at, g] : g_gone)
            if (g.from.heap == heap) found = Compare(at, g, new_frame ? "the frame's look" : "a look between two calls") || found;
        if (new_frame) {
            g_checked[heap] = frame;
            static std::vector<std::string> bad;
            static std::string last_bad;
            bad.clear();
            uint32_t used = 0, free_count = 0;
            Walk(heap, bad, used, free_count);
            if (!bad.empty() && bad[0] != last_bad) {  // (the same damage is said once)
                last_bad = bad[0];
                for (const std::string& b : bad) {
                    char line[700];
                    std::snprintf(line, sizeof line, "heap record: frame %llu: THE HEAP'S OWN BOOKS DO NOT FIT: %s", (unsigned long long)frame, b.c_str());
                    Found(0, line);
                }
                found = true;
            }
            if (frame % 600 == 0) {
                double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                LOGI("heap record: heap %08X: %u blocks in use, %u free; %zu blocks that were given back are watched (%.1f MB); %llu calls written down; this frame's look took %.2f ms; %d "
                     "findings",
                     heap, used, free_count, g_gone.size(), double(g_gone_bytes) / 1048576.0, (unsigned long long)g_events.load(), ms, g_findings);
            }
        }
    }
    if (found) Report();
}
// the heap's own lock, for as long as the books are written
struct Hold {
    X86Context& ctx;
    uint32_t cs = 0;
    Hold(X86Context& c, uint32_t heap) : ctx(c) {
        if (mem::Spans(heap, 0x5FF) && kernel::R32(heap + 0x10) == 0xEEFFEEFF) cs = kernel::R32(heap + 0x580);
        if (cs) kernel::CallGuest(ctx, kernel::R32(kEnterSlot), {cs});
    }
    ~Hold() {
        if (cs) kernel::CallGuest(ctx, kernel::R32(kLeaveSlot), {cs});
    }
};
}  // namespace rec

// RtlAllocateHeap (heap, flags, bytes)
X86_EXTERN_FUNC(__imp__sub_00228C23);
X86_FUNC(sub_00228C23) {
    uint32_t heap = kernel::R32(ctx.esp + 4), size = kernel::R32(ctx.esp + 12);
    if (rec::On() && !t_inside) {
        uint32_t who[6] = {};
        Callers(ctx, who);
        rec::Hold hold(ctx, heap);
        __imp__sub_00228C23(ctx, base);
        uint32_t at = ctx.eax;
        std::lock_guard<std::mutex> books(rec::g_books);
        rec::Decommitted();
        bool found = false;
        if (at) {
            found = rec::Taken(at, size);
            rec::Live l;
            l.size = size, l.heap = heap, l.frame = uint32_t(game_frames::Count()), l.thread = rec::ThreadNow();
            for (int i = 0; i < 6; i++) l.who[i] = who[i];
            rec::g_live[at] = l;
        }
        rec::Note(1, at, size, 0, who);
        rec::Step(heap, found);
        return;
    }
    if (!Keep() || t_inside || size > 0x40000000) {  // (the last: a request that cannot be met anyway)
        __imp__sub_00228C23(ctx, base);
        if (Keep() && ctx.eax) {
            std::lock_guard<std::mutex> hold(g_lock);
            Taken(ctx.eax, size);
        }
        return;
    }
    Block b;
    b.size = size, b.heap = heap, b.frame = game_frames::Count();
    Callers(ctx, b.who);
    {
        std::lock_guard<std::mutex> hold(g_lock);
        CloseWatch(ctx, "a block is asked for");
    }
    kernel::W32(ctx.esp + 12, size + kTail);
    t_inside++;
    __imp__sub_00228C23(ctx, base);
    t_inside--;
    uint32_t at = ctx.eax;
    std::lock_guard<std::mutex> hold(g_lock);
    if (at && mem::Spans(at - 16, size + kTail + 15)) {
        Taken(at, size + kTail);
        std::memset(kernel::HostPtr(at + size), kTailMark, kTail);
        b.before[0] = kernel::R32(at - 8), b.before[1] = kernel::R32(at - 4);
        g_blocks[at] = b;
    }
    Step();
}

// RtlFreeHeap (heap, flags, block)
X86_EXTERN_FUNC(__imp__sub_0022939E);
X86_FUNC(sub_0022939E) {
    int keep = Keep();
    uint32_t at = kernel::R32(ctx.esp + 12);
    if (rec::On() && !t_inside) {
        uint32_t heap = kernel::R32(ctx.esp + 4);
        uint32_t who[6] = {};
        Callers(ctx, who);
        rec::Hold hold(ctx, heap);
        rec::Live from;
        bool known = false, twice = false;
        {
            std::lock_guard<std::mutex> books(rec::g_books);
            auto it = rec::g_live.find(at);
            if (it != rec::g_live.end()) from = it->second, known = true, rec::g_live.erase(it);
            else twice = at && rec::g_gone.count(at);
        }
        __imp__sub_0022939E(ctx, base);
        bool freed = (ctx.eax & 0xFF) != 0;
        std::lock_guard<std::mutex> books(rec::g_books);
        bool found = false;
        if (twice) {  // (given back, not handed out since, and given back again)
            const rec::Gone& g = rec::g_gone[at];
            char line[600];
            std::snprintf(line, sizeof line,
                          "heap record: frame %llu: GIVEN BACK TWICE: block %08X (%u bytes, asked for at frame %u from %s) was given back at frame %u by thread %X from %s and is given back "
                          "again by thread %X from %s (the heap %s it)",
                          (unsigned long long)game_frames::Count(), at, g.from.size, g.from.frame, Who(g.from.who).c_str(), g.frame, unsigned(g.thread), Who(g.who).c_str(),
                          unsigned(rec::ThreadNow()), Who(who).c_str(), freed ? "TOOK" : "refused");
            rec::Found(at, line);
            found = true;
        }
        // (the block is watched first and the decommits looked at after: when giving it back made the heap decommit
        // pages, the header of the piece left over lies on a page's edge, which may be inside this very block)
        if (known && freed) rec::Watch(at, from, who);
        rec::Decommitted();
        rec::Note(2, at, known ? from.size : 0, freed ? 0 : 1, who);
        rec::Step(heap, found);
        return;
    }
    if (!keep || t_inside || !at) {
        __imp__sub_0022939E(ctx, base);
        return;
    }
    std::vector<Freed> out;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        CloseWatch(ctx, "a block is given back");
        auto it = g_blocks.find(at);
        if (it == g_blocks.end()) {  // (not one of the guard's)
            out.clear();
            at = 0;
        } else {
            Block block = it->second;
            g_blocks.erase(it);
            Quarantine(ctx, at, block, "as it is given back", out);
        }
        Step();
    }
    if (!at) {
        __imp__sub_0022939E(ctx, base);
        return;
    }
    FreeForGood(ctx, out);
    kernel::Return(ctx, 1, 3);
}

// RtlSizeHeap (heap, flags, block): a guarded block is as long as the game asked for (the C library's table of exit
// routines doubles by what this says, and wrote into the mark)
X86_EXTERN_FUNC(__imp__sub_00228281);
X86_FUNC(sub_00228281) {
    uint32_t at = kernel::R32(ctx.esp + 12);
    __imp__sub_00228281(ctx, base);
    if (!Keep() || t_inside || rec::On()) return;
    std::lock_guard<std::mutex> hold(g_lock);
    auto it = g_blocks.find(at);
    if (it != g_blocks.end() && ctx.eax != 0xFFFFFFFF) ctx.eax = it->second.size;
}

// RtlReAllocateHeap (heap, flags, block, bytes). The heap's own routine is asked to make the block longer where it
// lies (its flag 0x10: in place or not at all). When it cannot, the guard moves the block itself: a new block, the
// old one's contents, and the old block into the keep like any block that is given back. A pointer into the old
// block that is written through afterwards (a list that grew while somebody held one of its entries) is the
// commonest mistake there is, and the heap's own move frees the old block at once, where nothing can watch it.
// (A first guard moved every block that was made longer: the game stopped at start-up. It counts on a block that
// grows staying where it is there, so in place comes first, as the heap itself has it.)
X86_EXTERN_FUNC(__imp__sub_00229592);
X86_FUNC(sub_00229592) {
    uint32_t heap = kernel::R32(ctx.esp + 4), flags = kernel::R32(ctx.esp + 8), at = kernel::R32(ctx.esp + 12), size = kernel::R32(ctx.esp + 16);
    if (rec::On() && !t_inside) {
        uint32_t who[6] = {};
        Callers(ctx, who);
        rec::Hold hold(ctx, heap);
        rec::Live old;
        bool known = false;
        std::string gone;  // (the block is not in use: it was given back, and by whom)
        {
            std::lock_guard<std::mutex> books(rec::g_books);
            auto it = rec::g_live.find(at);
            if (it != rec::g_live.end()) old = it->second, known = true;
            else if (at) {
                auto g = rec::g_gone.find(at);
                char line[400];
                if (g != rec::g_gone.end())
                    std::snprintf(line, sizeof line, "it was given back at frame %u by thread %X from %s (%u bytes, asked for at frame %u by thread %X from %s)", g->second.frame,
                                  unsigned(g->second.thread), Who(g->second.who).c_str(), g->second.from.size, g->second.from.frame, unsigned(g->second.from.thread),
                                  Who(g->second.from.who).c_str());
                else
                    std::snprintf(line, sizeof line, "the record has no block in use there");
                gone = line;
            }
        }
        __imp__sub_00229592(ctx, base);
        uint32_t now = ctx.eax;
        std::lock_guard<std::mutex> books(rec::g_books);
        bool found = false;
        if (!gone.empty()) {  // (the heap does not check: it "makes longer" what lies there. The crash of the creature runs was this.)
            char line[700];
            std::snprintf(line, sizeof line, "heap record: frame %llu: MADE LONGER AFTER IT WAS GIVEN BACK: thread %X asks for block %08X to be made %u bytes long from %s; %s; the heap %s",
                          (unsigned long long)game_frames::Count(), unsigned(rec::ThreadNow()), at, size, Who(who).c_str(), gone.c_str(), now ? "did it" : "refused");
            rec::Found(at, line);
            found = true;
        }
        if (now) {
            found = rec::Taken(now, size);
            rec::Live l;
            l.size = size, l.heap = heap, l.frame = uint32_t(game_frames::Count()), l.thread = rec::ThreadNow();
            for (int i = 0; i < 6; i++) l.who[i] = who[i];
            if (now != at) {  // (the heap moved it: a new block, the old one given back)
                rec::g_live.erase(at);
                if (known) rec::Watch(at, old, who);
            }
            rec::g_live[now] = l;
        }
        rec::Decommitted();
        rec::Note(3, now, size, at, who);
        rec::Step(heap, found);
        return;
    }
    if (!Keep() || t_inside || !at || size > 0x40000000) {
        __imp__sub_00229592(ctx, base);
        if (Keep() && ctx.eax) {
            std::lock_guard<std::mutex> hold(g_lock);
            Taken(ctx.eax, size);
        }
        return;
    }
    Block old;
    bool ours = false;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        CloseWatch(ctx, "a block is made longer");
        auto it = g_blocks.find(at);
        if (it != g_blocks.end()) {
            ours = true;
            old = it->second;
            CheckLive(at, old, "as it is made longer");
        }
    }
    if (!ours) {
        __imp__sub_00229592(ctx, base);
        if (ctx.eax) {
            std::lock_guard<std::mutex> hold(g_lock);
            Taken(ctx.eax, size);
        }
        return;
    }
    Block b;
    b.size = size, b.heap = heap, b.frame = game_frames::Count();
    Callers(ctx, b.who);
    // in place, with room for the mark
    t_inside++;
    uint32_t now = kernel::CallGuest(ctx, 0x229592, {heap, flags | 0x10, at, size + kTail});
    t_inside--;
    if (now) {
        std::lock_guard<std::mutex> hold(g_lock);
        g_blocks.erase(at);
        if (mem::Spans(now - 16, size + kTail + 15)) {
            Taken(now, size + kTail);
            std::memset(kernel::HostPtr(now + size), kTailMark, kTail);
            b.before[0] = kernel::R32(now - 8), b.before[1] = kernel::R32(now - 4);
            g_blocks[now] = b;
        }
        Step();
        kernel::Return(ctx, now, 4);
        return;
    }
    // it has to move: a new block (its flags as asked: 8 has the heap fill it with zeros first), the old contents,
    // and the old block into the keep
    t_inside++;
    uint32_t moved = kernel::CallGuest(ctx, 0x228C23, {heap, flags & ~0x10u, size + kTail});
    t_inside--;
    if (!moved || !mem::Spans(moved - 16, size + kTail + 15)) {  // (no memory: the old block stands, as with the heap's own)
        kernel::Return(ctx, 0, 4);
        return;
    }
    std::memcpy(kernel::HostPtr(moved), kernel::HostPtr(at), old.size < size ? old.size : size);
    std::vector<Freed> out;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        Taken(moved, size + kTail);
        std::memset(kernel::HostPtr(moved + size), kTailMark, kTail);
        b.before[0] = kernel::R32(moved - 8), b.before[1] = kernel::R32(moved - 4);
        g_blocks[moved] = b;
        g_blocks.erase(at);
        Quarantine(ctx, at, old, "as it is moved to be made longer", out);
        Step();
    }
    FreeForGood(ctx, out);
    kernel::Return(ctx, moved, 4);
}
