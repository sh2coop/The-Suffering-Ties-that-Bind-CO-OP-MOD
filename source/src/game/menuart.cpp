// The main menu's background in the owner's own picture (2026-12-04: the title sign with "CO-OP" on it).
//
// The main menu's background is a movie of the game's (Share\Interface.vdu): a still picture of 640 x 448, the
// title sign on ropes, over which red streaks flash every few seconds. The game decodes each of its pictures into a
// YUY2 texture of 1024 x 512 (the picture in the top left), and the renderer turns that into colour
// (sdk/runtime/gpu/texture.cpp DecodeLevel, local change: gpu::g_movie_picture). Here each decoded movie picture is
// looked at: when it is the menu's background (its green channel in 16 x 12 blocks matches the menu's, allowing for
// a brightness scale, see kMenu), the owner's picture is put in its place. The movie is not quite still: red streaks
// flash over it, and now and then an interlude of about a second and a half (a blur, fire, a white flash) plays.
// What the movie adds to its own still (light and red) is laid over the owner's picture, so those go on.
//
// The picture: textures\menu\main_menu_background.png beside the exe (any size, made 640 x 448 here; the game shows
// the movie at that size). Without the file the menu is the game's own. Test switch S2_MENU_ART=0: the game's own.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "gpu/texture.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "third_party/stb_image.h"
#define STBI_WRITE_NO_STDIO
#include "third_party/stb_image_write.h"  // (built in record.cpp, without its file functions)

namespace fs = std::filesystem;

namespace game_menuart {
namespace {
constexpr int kW = 640, kH = 448;           // the menu movie's picture
constexpr int kCols = 16, kRows = 12;       // blocks of 40 x 37 pixels (the bottom 4 rows are not looked at)
constexpr int kBlockW = 40, kBlockH = 37;
// the menu movie's still picture (its 990th decoded picture in the owner's run of 2026-12-01): the mean of the
// green channel in each block, row by row
constexpr uint8_t kMenu[kRows * kCols] = {
    8, 12, 4, 5, 32, 0, 1, 6, 11, 12, 12, 5, 2, 6, 10, 13,
    9, 9, 6, 6, 39, 6, 7, 30, 32, 46, 19, 17, 3, 5, 11, 21,
    15, 27, 14, 7, 13, 37, 9, 12, 7, 14, 28, 31, 40, 30, 7, 17,
    0, 3, 111, 116, 97, 98, 131, 147, 171, 172, 146, 103, 142, 65, 26, 1,
    4, 6, 94, 54, 31, 34, 47, 55, 71, 35, 27, 27, 54, 58, 21, 3,
    4, 4, 79, 76, 76, 70, 62, 63, 45, 50, 56, 63, 64, 66, 14, 2,
    4, 16, 35, 33, 27, 19, 10, 14, 24, 20, 14, 21, 15, 31, 8, 7,
    8, 38, 3, 7, 17, 12, 7, 8, 14, 13, 26, 15, 18, 34, 13, 13,
    3, 13, 28, 11, 26, 21, 15, 23, 28, 29, 27, 12, 11, 12, 14, 2,
    4, 41, 48, 89, 106, 106, 100, 125, 110, 104, 106, 115, 108, 102, 75, 12,
    53, 88, 109, 110, 122, 118, 128, 127, 124, 121, 118, 115, 101, 98, 71, 38,
    25, 41, 50, 48, 52, 59, 57, 59, 55, 52, 49, 59, 36, 34, 25, 17,
};
// a picture is the menu's when this share of its blocks is within kNear of the menu's (scaled by its brightness).
// Measured on the owner's dumped pictures: the menu 100 (84 to 96 while a streak flashes), the logo movies 16 to 34
constexpr float kShare = 0.6f, kStay = 0.45f, kNear = 14.f;
constexpr auto kInterlude = std::chrono::seconds(3);

std::vector<uint8_t> g_art;     // the owner's picture, 640 x 448, BGRA

// the green channel's block means of a decoded picture (a sample of 8 x 8 points per block)
void Blocks(const uint8_t* bgra, uint32_t w, float* out) {
    for (int by = 0; by < kRows; by++)
        for (int bx = 0; bx < kCols; bx++) {
            int sum = 0;
            for (int j = 0; j < 8; j++)
                for (int i = 0; i < 8; i++) {
                    int x = bx * kBlockW + 2 + i * 5, y = by * kBlockH + 2 + j * 4;
                    sum += bgra[(size_t(y) * w + x) * 4 + 1];
                }
            out[by * kCols + bx] = sum / 64.f;
        }
}

// how near the picture is to the menu's still: the brightness scale at which it is nearest (k) and the number of
// blocks within kNear of the still at that scale
void Nearness(const uint8_t* bgra, uint32_t w, float& k, int& near) {
    float b[kRows * kCols];
    Blocks(bgra, w, b);
    double num = 0, den = 0;
    for (int i = 0; i < kRows * kCols; i++) num += double(b[i]) * kMenu[i], den += double(kMenu[i]) * kMenu[i];
    k = float(num / den);
    near = 0;
    for (int i = 0; i < kRows * kCols; i++) near += std::fabs(b[i] - k * kMenu[i]) < kNear;
}

using Clock = std::chrono::steady_clock;
std::mutex g_lock;
bool g_in_menu = false;            // the menu's movie is playing (its still was seen not long ago)
Clock::time_point g_seen;          // when its still was last seen
int g_off_count = 0;               // pictures since then that were not the still (an interlude)
std::vector<uint8_t> g_still;      // the movie's own still as decoded in this run (BGRA, 640 x 448), once seen clean

std::vector<uint8_t> g_diff;       // the shipped form of the owner's picture: its difference from the still (RGBA)

// the owner's picture from the still this run decoded and the shipped difference: each colour is the still's plus
// twice the difference's minus 256 (the difference file holds (picture - still + 256) / 2)
void MakeFromDifference() {
    g_art.assign(size_t(kW) * kH * 4, 255);
    for (size_t i = 0; i < size_t(kW) * kH; i++)
        for (int c = 0; c < 3; c++) {
            int d = int(g_diff[i * 4 + (2 - c)]) * 2 - 256;   // (the difference is RGBA, the still and the picture BGRA)
            g_art[i * 4 + c] = uint8_t(std::clamp(int(g_still[i * 4 + c]) + d, 0, 255));
        }
    LOGI("menu art: the owner's picture made from the movie's still and the shipped difference");
}

void Picture(uint8_t* bgra, uint32_t w, uint32_t h) {
    if (w < uint32_t(kW) || h < uint32_t(kH)) return;
    std::lock_guard<std::mutex> lock(g_lock);
    float k;
    int near;
    Nearness(bgra, w, k, near);
    const bool dark = k < 0.3f;    // near black (a fade): a picture that dark matches any picture at a small scale
    const bool still = !dark && k < 1.4f && near >= int((g_in_menu ? kStay : kShare) * kRows * kCols);
    const auto now = Clock::now();
    if (still) {
        if (!g_in_menu) LOGI("menu art: the main menu's movie gets the owner's picture (brightness %.2f, %d of %d blocks near)", k, near, kRows * kCols);
        if (g_in_menu && g_off_count) LOGI("menu art: the movie's still again after %d other pictures (an interlude)", g_off_count);
        g_in_menu = true, g_seen = now, g_off_count = 0;
        // the still as this run decodes it, taken from a picture at full brightness that is near it everywhere
        if (g_still.empty() && near == kRows * kCols && std::fabs(k - 1.f) < 0.03f) {
            g_still.resize(size_t(kW) * kH * 4);
            for (int y = 0; y < kH; y++) std::memcpy(&g_still[size_t(y) * kW * 4], bgra + size_t(y) * w * 4, size_t(kW) * 4);
            LOGI("menu art: the movie's still kept (its flashes and interludes are laid over the owner's picture)");
            if (const char* dump = std::getenv("S2_MENU_STILL_DUMP")) {   // (tools\menudiff.py makes the difference from it)
                std::vector<uint8_t> rgb(size_t(kW) * kH * 3);
                for (size_t i = 0; i < size_t(kW) * kH; i++) rgb[i * 3] = g_still[i * 4 + 2], rgb[i * 3 + 1] = g_still[i * 4 + 1], rgb[i * 3 + 2] = g_still[i * 4];
                std::ofstream out(dump, std::ios::binary);
                auto put = [](void* f, void* data, int size) { static_cast<std::ofstream*>(f)->write(static_cast<const char*>(data), size); };
                bool ok = out && stbi_write_png_to_func(put, &out, kW, kH, 3, rgb.data(), kW * 3);
                LOGI("menu art: the still written to %s (%s)", dump, ok ? "done" : "failed");
            }
            if (!g_diff.empty()) MakeFromDifference();
        }
    } else if (g_in_menu) {
        // the movie's interludes (a blur, fire and a white flash for about a second and a half, the owner's runs of
        // 2026-12-04) are not the still: the menu is still on while the still was seen less than kInterlude ago and
        // the picture is not a fade to black (the menu going away)
        if (dark || now - g_seen > kInterlude) {
            LOGI("menu art: the main menu's movie is over (%s; brightness %.2f, %d of %d blocks near)",
                 dark ? "a fade to black" : "no still for 3 s", k, near, kRows * kCols);
            g_in_menu = false;
            return;
        }
        g_off_count++;
    } else {
        return;
    }
    // the owner's picture, with what the movie adds to its own still laid over it: light (fire, flashes) and red
    // (the streaks). What the movie takes away (its blur, its darker pictures) is not shown: under it is the old sign
    if (g_art.empty()) return;   // (the shipped difference: the picture is made from the first clean still)
    const float scale = still ? std::clamp(k, 0.3f, 1.f) : 1.f;
    int lit = 0;
    for (int y = 0; y < kH; y++) {
        uint8_t* row = bgra + size_t(y) * w * 4;
        const uint8_t* art = g_art.data() + size_t(y) * kW * 4;
        const uint8_t* ref = g_still.empty() ? nullptr : g_still.data() + size_t(y) * kW * 4;
        for (int x = 0; x < kW; x++) {
            uint8_t* o = row + x * 4;
            int add[3] = {0, 0, 0};
            if (ref) {
                for (int c = 0; c < 3; c++) add[c] = std::max(0, int(o[c]) - int(std::lround(ref[x * 4 + c] * scale)) - 10);
            } else {   // before the still is kept: the red streaks only
                int red = std::max(0, int(o[2]) - std::max(o[1], o[0]) - 8);
                add[2] = int(red * 1.2f);
            }
            lit += add[0] + add[1] + add[2] > 60;
            for (int c = 0; c < 3; c++) o[c] = uint8_t(std::min(255L, std::lround(art[x * 4 + c] * scale) + add[c]));
        }
    }
    static std::atomic<int> told{0};  // the first few pictures with much laid over, in the log
    if (lit > 4000 && told.fetch_add(1) < 6) LOGI("menu art: the movie's light laid over the picture (%d pixels, %s)", lit, still ? "on the still" : "an interlude");
}

// a PNG beside the exe, RGBA, or nothing
std::vector<uint8_t> LoadPng(const fs::path& file, int& w, int& h) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    int n = 0;
    uint8_t* px = stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &n, 4);
    if (!px) return {};
    std::vector<uint8_t> out(px, px + size_t(w) * h * 4);
    stbi_image_free(px);
    return out;
}
}  // namespace

// The picture comes in one of two forms, in textures\menu beside the exe:
//   main_menu_background.png   the owner's picture itself (any size, made 640 x 448 here): on his own PC
//   main_menu_difference.png   what is shipped: 640 x 448, (picture - the movie's still + 256) / 2 in each colour. The
//                              game's own pixels are not in it; the picture is made from the still the game decodes
//                              (tools\menudiff.py makes it from the picture and a still written with S2_MENU_STILL_DUMP)
void Install() {
    const char* e = std::getenv("S2_MENU_ART");
    if (e && *e == '0') { LOGI("menu art: off (S2_MENU_ART=0)"); return; }
    const fs::path dir = app::ExeDir() / "textures" / "menu";
    int w = 0, h = 0;
    std::vector<uint8_t> px = LoadPng(dir / "main_menu_background.png", w, h);
    if (px.empty()) {
        g_diff = LoadPng(dir / "main_menu_difference.png", w, h);
        if (g_diff.empty() || w != kW || h != kH) {
            g_diff.clear();
            LOGI("menu art: no picture in textures\\menu: the game's own menu");
            return;
        }
        gpu::g_movie_picture = Picture;
        LOGI("menu art: textures\\menu\\main_menu_difference.png: the main menu's background is made from it and the movie's still");
        return;
    }
    // made 640 x 448: each pixel the mean of the source pixels it covers (RGBA in, BGRA out)
    g_art.assign(size_t(kW) * kH * 4, 0);
    for (int y = 0; y < kH; y++)
        for (int x = 0; x < kW; x++) {
            int x0 = x * w / kW, x1 = std::max(x0 + 1, (x + 1) * w / kW);
            int y0 = y * h / kH, y1 = std::max(y0 + 1, (y + 1) * h / kH);
            int sum[3] = {}, count = 0;
            for (int sy = y0; sy < y1; sy++)
                for (int sx = x0; sx < x1; sx++, count++)
                    for (int c = 0; c < 3; c++) sum[c] += px[(size_t(sy) * w + sx) * 4 + c];
            uint8_t* o = &g_art[(size_t(y) * kW + x) * 4];
            o[0] = uint8_t(sum[2] / count), o[1] = uint8_t(sum[1] / count), o[2] = uint8_t(sum[0] / count), o[3] = 255;
        }
    gpu::g_movie_picture = Picture;
    LOGI("menu art: textures\\menu\\main_menu_background.png (%d x %d) is the main menu's background", w, h);
}
}  // namespace game_menuart