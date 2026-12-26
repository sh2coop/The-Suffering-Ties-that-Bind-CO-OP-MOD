// Tests: the joined player's picture without a joined player.
//
// In an online game the renderer makes a second picture from every frame, the one the joined player's PC shows
// (gpu::g_friend, gpu/backend.h). S2_FRIEND_DUMP=<folder> has it made in any game, with no link to another PC:
//   S2_FRIEND_SIZE=<width>x<height>   its size (1280x720)
//   S2_FRIEND_EVERY=<n>               every n-th picture is written to the folder (60), as
//                                     friend_<number>_<layout>.bmp: layout 0 one picture for both players, 1 Player
//                                     2's own view (two stacked views), 2 two views side by side
// The log has a line for each picture written, with how long it took from the frame's present to this code, and one
// every ten seconds with how many were made and how many the renderer left out.
// With S2_COOP_STACK=1 (coop.cpp) a split screen game on one PC is drawn as an online game's host draws it.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "core/log.h"
#include "gpu/backend.h"

namespace game_view {
void SetFriendShape(float aspect);  // view.cpp
}
namespace game_frienddump {
namespace {
std::string g_folder;
uint32_t g_every = 60;
std::atomic<uint32_t> g_count{0}, g_written{0};
std::atomic<uint64_t> g_wait_us{0}, g_wait_most{0};

void Sink(const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t pitch, uint64_t made_us, uint32_t views, uint32_t) {
    using Clock = std::chrono::steady_clock;
    uint64_t now = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count());
    uint64_t wait = now > made_us ? now - made_us : 0;
    g_wait_us += wait;
    if (wait > g_wait_most.load()) g_wait_most = wait;
    uint32_t n = g_count++;
    if (n % g_every) return;
    char name[64];
    std::snprintf(name, sizeof name, "friend_%05u_%u.bmp", n, views);
    std::string path = (std::filesystem::path(g_folder) / name).string();
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    // a 32-bit picture, top row first (a negative height)
    uint8_t head[54] = {'B', 'M'};
    uint32_t bytes = w * h * 4, size = 54 + bytes, offset = 54, info = 40, planes_bits = 1 | (32u << 16);
    int32_t width = int32_t(w), height = -int32_t(h);
    std::memcpy(head + 2, &size, 4), std::memcpy(head + 10, &offset, 4), std::memcpy(head + 14, &info, 4);
    std::memcpy(head + 18, &width, 4), std::memcpy(head + 22, &height, 4), std::memcpy(head + 26, &planes_bits, 4);
    std::memcpy(head + 34, &bytes, 4);
    std::fwrite(head, 1, sizeof head, f);
    for (uint32_t y = 0; y < h; y++) std::fwrite(bgra + size_t(y) * pitch, 1, size_t(w) * 4, f);
    std::fclose(f);
    g_written++;
    LOGI("friend dump: picture %u (%u x %u, layout %u) written, %.1f ms after its frame's present", n, w, h, views, double(wait) / 1000.0);
}
}  // namespace

// once a frame, on the game's thread
void Step() {
    static int state = 0;  // 0 not looked yet, 1 on, 2 off
    if (state == 2) return;
    if (!state) {
        const char* folder = std::getenv("S2_FRIEND_DUMP");
        if (!folder || !*folder) {
            state = 2;
            return;
        }
        state = 1;
        g_folder = folder;
        std::error_code ec;
        std::filesystem::create_directories(g_folder, ec);
        uint32_t w = 1280, h = 720;
        if (const char* v = std::getenv("S2_FRIEND_SIZE")) std::sscanf(v, "%ux%u", &w, &h);
        if (const char* v = std::getenv("S2_FRIEND_EVERY")) g_every = std::max(1, std::atoi(v));
        gpu::g_friend.width = w, gpu::g_friend.height = h;
        gpu::g_friend.sink = Sink;
        gpu::g_friend.on = true;
        game_view::SetFriendShape(h ? float(w) / float(h) : 0.0f);
        LOGI("friend dump: the joined player's picture is made at %u x %u, every %u-th written to %s", w, h, g_every, g_folder.c_str());
    }
    static auto last = std::chrono::steady_clock::now();
    static uint32_t made_before = 0, dropped_before = 0;
    auto now = std::chrono::steady_clock::now();
    if (now - last < std::chrono::seconds(10)) return;
    last = now;
    uint32_t made = gpu::g_friend.made.load(), dropped = gpu::g_friend.dropped.load(), n = made - made_before;
    uint64_t wait = g_wait_us.exchange(0), most = g_wait_most.exchange(0);
    LOGI("friend dump: %u pictures in ten seconds (%u left out by the renderer), on average %.1f ms after the present, at most %.1f ms; %u written in all", n,
         dropped - dropped_before, n ? double(wait) / double(n) / 1000.0 : 0.0, double(most) / 1000.0, g_written.load());
    made_before = made, dropped_before = dropped;
}
}  // namespace game_frienddump
