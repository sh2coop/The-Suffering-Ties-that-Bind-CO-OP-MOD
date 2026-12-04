// The main menu's entries (2026-12-04, the owner: "Highlight all of them like the selected button, the selected one
// now should have a distinct green hue that is sort of smoky and animated").
//
// The main menu (methods 0x342198) has its entries as buttons among its children (methods 0x340EC0, a text widget
// that can be selected; each has a helper of methods 0x341120 that moves it about a little while it is selected).
// A text widget draws itself in 0x13F740 in its template's colour for its state: property 0x24 when highlighted
// (state 5), 0x23 disabled (3), else 0x22 (idle, 4). Here, while one of the main menu's buttons draws:
//   - an idle one draws as highlighted (its state reads 5 for that call only), so every entry has the bright look;
//   - the selected one draws in a green that breathes (its colour property holds the green for that call only), and
//     its box is handed to the overlay, which lays an animated green smoke round its words (Ui, below).
// Nothing else of the menu changes: the state the game reads for its own work is the real one.
// Test switch S2_MENU_GLOW=0: the game's own look.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include <imgui.h>

#include "core/log.h"
#include "gpu/backend.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

X86_EXTERN_FUNC(__imp__sub_0013F740);

namespace game_menuglow {
namespace {
constexpr uint32_t kMainMenu = 0x342198, kButton = 0x340EC0;
constexpr uint32_t kAlpha = 0x14, kTemplate = 0x0C, kState = 0x24, kX = 0x38, kParent = 0x64, kWidest = 0xA4, kScale = 0xB4;
constexpr uint32_t kIdle = 4, kHighlighted = 5;
constexpr uint32_t kColourHighlighted = 0x24, kAlignAcross = 0x18;
constexpr uint32_t kBright = 0xF8F2C9;  // the main menu's highlighted colour (New Game, Load Game and the rest; \"Co-op\" has its own)

using Clock = std::chrono::steady_clock;
const Clock::time_point g_start = Clock::now();
float Seconds() { return std::chrono::duration<float>(Clock::now() - g_start).count(); }

bool On() {
    static const bool on = [] {
        const char* e = std::getenv("S2_MENU_GLOW");
        return !(e && *e == '0');
    }();
    return on;
}

float ReadF(uint32_t at) {
    float f;
    std::memcpy(&f, kernel::HostPtr(at), 4);
    return f;
}

void WriteF(uint32_t at, float f) { std::memcpy(kernel::HostPtr(at), &f, 4); }

uint32_t ThisCall(X86Context& ctx, uint32_t fn, uint32_t self, std::initializer_list<uint32_t> args) {
    uint32_t ecx = ctx.ecx;
    ctx.ecx = self;
    uint32_t r = kernel::CallGuest(ctx, fn, args);
    ctx.ecx = ecx;
    return r;
}
// a template's property: where its value is (the game's own lookup, as menu.cpp Property)
uint32_t Property(X86Context& ctx, uint32_t handle, uint32_t index) {
    uint32_t object = ThisCall(ctx, 0x113E0, kernel::R32(0x384BA4), {handle});
    if (!object || !mem::Spans(object, 8)) return 0;
    uint32_t bag = kernel::R32(object + 4);
    if (!bag) return 0;
    return ThisCall(ctx, kernel::R32(kernel::R32(bag) + 8), bag, {index, 0xFFFFFFFFu});
}

// the selected entry's words, in 640 x 480 units, for the overlay (game thread writes, the overlay reads)
std::atomic<float> g_words[4] = {};      // left, top, width, height
std::atomic<int64_t> g_seen_ms{-1000000};  // when the selected entry last drew

// the green of the selected entry at time t: it breathes slowly and flickers a little, like a flame behind smoke
uint32_t Green(float t) {
    float breathe = 0.5f + 0.5f * std::sin(t * 2.1f);
    float flicker = 0.5f + 0.5f * std::sin(t * 9.7f + std::sin(t * 3.3f) * 2.0f);
    float k = 0.86f + 0.10f * breathe + 0.04f * flicker;
    int r = int(std::lround((150 + 50 * breathe) * k)), g = int(std::lround(255 * k)), b = int(std::lround((110 + 40 * flicker) * k));
    return uint32_t(std::clamp(r, 0, 255)) << 16 | uint32_t(std::clamp(g, 0, 255)) << 8 | uint32_t(std::clamp(b, 0, 255));
}
}  // namespace

// ---- the overlay: smoke round the selected entry ------------------------------------------------------------------
// Puffs of green smoke rise from the words and fade: each puff a soft disc (rings from wide and faint to small and
// less faint), drifting up and sideways and growing as it goes. They are drawn over the game's picture, faint
// enough that the words read through them; a wide, faint glow lies under the puffs.
void Ui() {
    if (!On()) return;
    int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - g_start).count();
    if (now_ms - g_seen_ms.load() > 120) return;   // the main menu is not up, or no entry is selected
    float left = gpu::g_picture[0].load(), top = gpu::g_picture[1].load(), vw = gpu::g_picture[2].load(), vh = gpu::g_picture[3].load();
    if (vw < 16 || vh < 16) return;
    const gpu::Flat2D& flat = gpu::g_flat2d;
    float sx = flat.on ? flat.sx : 1.f, sy = flat.on ? flat.sy : 1.f;
    auto X = [&](float lx) { return left + vw * (0.5f + (lx / 640.f - 0.5f) * sx); };
    auto Y = [&](float ly) { return top + vh * (0.5f + (ly / 480.f - 0.5f) * sy); };
    float wl = g_words[0].load(), wt = g_words[1].load(), ww = g_words[2].load(), wh = g_words[3].load();
    float x0 = X(wl), x1 = X(wl + ww), y0 = Y(wt), y1 = Y(wt + wh);
    float h = y1 - y0, cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, half = (x1 - x0) / 2;
    float t = Seconds();
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    // the glow under the smoke: a wide soft ellipse, breathing with the words' green
    float breathe = 0.5f + 0.5f * std::sin(t * 2.1f);
    for (int ring = 6; ring >= 1; ring--) {
        float f = ring / 6.f;
        draw->AddEllipseFilled(ImVec2(cx, cy), ImVec2(half * (0.8f + 0.35f * f), h * (0.35f + 0.25f * f)),
                               IM_COL32(70, 200, 60, int((6 + 6 * breathe) * (1.2f - f))), 0.f, 40);
    }
    // the puffs: a fixed set, each on its own cycle (a puff's place across and its drift come from its number)
    constexpr int kPuffs = 26;
    for (int i = 0; i < kPuffs; i++) {
        float seed = float(i) * 12.9898f;
        float r1 = std::fmod(std::sin(seed) * 43758.5453f, 1.f), r2 = std::fmod(std::sin(seed * 1.7f) * 24634.6345f, 1.f);
        r1 = std::fabs(r1), r2 = std::fabs(r2);
        float life = 2.2f + 1.4f * r2;
        float age = std::fmod(t + r1 * life * 3.f, life) / life;          // 0 at its birth, 1 when it is gone
        float across = (r1 * 2.f - 1.f) * half * 0.95f;
        float px = cx + across + std::sin(t * (0.6f + r2) + seed) * h * 0.2f + (r2 - 0.5f) * h * 0.3f * age;
        float py = cy + std::sin(t * (0.9f + r1) + seed * 0.5f) * h * 0.22f - age * h * 0.12f;   // (round the words, never far above them: the owner, 2026-12-04)
        float radius = h * (0.25f + 0.25f * age) * (0.8f + 0.4f * r2);
        float alpha = std::sin(age * 3.14159f);                          // in and out
        alpha *= alpha;
        for (int ring = 4; ring >= 1; ring--) {
            float f = ring / 4.f;
            int a = int(alpha * (14 + 8 * (1 - f)) * (0.7f + 0.3f * breathe));
            if (a <= 0) continue;
            draw->AddCircleFilled(ImVec2(px, py), radius * f, IM_COL32(int(90 + 50 * r2), 215, int(80 + 40 * r1), a), 24);
        }
    }
}

// the main menu's button draws: see the head of this file
void Draw(X86Context& ctx, uint8_t* base) {
    uint32_t w = ctx.ecx;
    uint32_t parent = w && mem::Spans(w, 0xBC) && kernel::R32(w) == kButton ? kernel::R32(w + kParent) : 0;
    if (!On() || !parent || !mem::Spans(parent, 4) || kernel::R32(parent) != kMainMenu) {
        __imp__sub_0013F740(ctx, base);
        return;
    }
    uint32_t state = kernel::R32(w + kState);
    if (state == kIdle) {
        static int traced = 0;
        if (std::getenv("S2_MENU_GLOW_TRACE") && traced < 400) {
            traced++;
            std::string s;
            uint32_t at = kernel::R32(w + 0x68), n = kernel::R32(w + 0x6C);
            for (uint32_t k = 0; at && n < 40 && k < n && mem::IsCommitted(at + k * 2 + 2); k++) s += char(kernel::R16(at + k * 2) & 0x7F);
            LOGI("menu glow trace: %08X '%s' alpha %.3f at %.1f %.1f template %08X", w, s.c_str(), ReadF(w + kAlpha), ReadF(w + kX), ReadF(w + kX + 4), kernel::R32(w + kTemplate));
        }
        // in the other entries' bright colour: "Co-op" (once the online "Friends") has a green of its own for its
        // highlighted state (the console's online green), which made it look half selected
        uint32_t colour = Property(ctx, kernel::R32(w + kTemplate), kColourHighlighted);
        uint32_t was = colour && mem::Spans(colour, 4) ? kernel::R32(colour) : 0;
        if (colour && mem::Spans(colour, 4)) kernel::W32(colour, (was & 0xFF000000u) | kBright);
        kernel::W32(w + kState, kHighlighted);
        ctx.ecx = w;
        __imp__sub_0013F740(ctx, base);
        kernel::W32(w + kState, state);
        if (colour && mem::Spans(colour, 4)) kernel::W32(colour, was);
        return;
    }
    if (state != kHighlighted) {
        __imp__sub_0013F740(ctx, base);
        return;
    }
    uint32_t colour = Property(ctx, kernel::R32(w + kTemplate), kColourHighlighted);
    if (!colour || !mem::Spans(colour, 4)) {
        __imp__sub_0013F740(ctx, base);
        return;
    }
    uint32_t was = kernel::R32(colour);
    static bool told = false;
    if (!told) told = true, LOGI("menu glow: the main menu's entries all draw highlighted (colour %06X), the selected one green and smoky", was & 0xFFFFFF);
    // first a dark green smoke behind the words: the words drawn again and again, faint, a little off their place
    // all round, the offsets turning and swelling slowly (so the dark edge drifts like smoke); then a softer, wider
    // green haze the same way; then the words themselves in the breathing green
    const float t = Seconds();
    const float x = ReadF(w + kX), y = ReadF(w + kX + 4), alpha = ReadF(w + kAlpha);
    // (each call of the draw returns with its own return address taken off the stack: every call but the last starts
    // from the stack as it was)
    const uint32_t esp = ctx.esp;
    if (alpha < 0.5f) {   // (the game draws each entry ten times: nine faint copies round it for a soft edge, then itself)
        kernel::W32(colour, (was & 0xFF000000u) | Green(t));
        ctx.ecx = w;
        __imp__sub_0013F740(ctx, base);
        kernel::W32(colour, was);
        return;
    }
    auto copy = [&](uint32_t rgb, float a, float dx, float dy) {
        ctx.esp = esp;
        kernel::W32(colour, (was & 0xFF000000u) | rgb);
        WriteF(w + kX, x + dx), WriteF(w + kX + 4, y + dy), WriteF(w + kAlpha, alpha * a);
        ctx.ecx = w;
        __imp__sub_0013F740(ctx, base);
    };
    for (int i = 0; i < 10; i++) {   // the haze: wide, faint, mid green
        float ang = t * 0.7f + i * 0.628f, r = 3.2f + 1.4f * std::sin(t * 1.3f + i * 1.9f);
        copy(0x2E8A2A, 0.16f, std::cos(ang) * r * 1.4f, std::sin(ang) * r - 0.8f);
    }
    for (int i = 0; i < 8; i++) {    // the smoke: close, darker, near black green
        float ang = -t * 1.1f + i * 0.785f, r = 1.3f + 0.6f * std::sin(t * 2.3f + i * 2.7f);
        copy(0x0A240A, 0.55f, std::cos(ang) * r, std::sin(ang) * r);
    }
    copy(Green(t), 1.f, 0, 0);
    WriteF(w + kX, x), WriteF(w + kX + 4, y), WriteF(w + kAlpha, alpha);
    kernel::W32(colour, was);
    // where its words are: its box, the words' width (widest line times its scale) placed by its alignment
    float bx = ReadF(w + kX), by = ReadF(w + kX + 4), bw = ReadF(w + kX + 8), bh = ReadF(w + kX + 12);
    float words = std::clamp(ReadF(w + kWidest) * ReadF(w + kScale), 8.f, bw);
    uint32_t align_at = Property(ctx, kernel::R32(w + kTemplate), kAlignAcross);
    uint32_t align = align_at && mem::Spans(align_at, 4) ? kernel::R32(align_at) : 0;
    float lx = align == 2 ? bx + bw - words : align == 1 ? bx + (bw - words) / 2 : bx;
    g_words[0] = lx, g_words[1] = by, g_words[2] = words, g_words[3] = bh;
    g_seen_ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - g_start).count();
    static int placed = 0;
    if (placed++ == 0) LOGI("menu glow: the selected entry's words at %.0f %.0f, %.0f x %.0f (box %.0f %.0f %.0f x %.0f, alignment %u)", lx, by, words, bh, bx, by, bw, bh, align);
}
}  // namespace game_menuglow

X86_FUNC(sub_0013F740) { game_menuglow::Draw(ctx, base); }
