// Picture shape: the game's view follows the shape of the picture it is shown in (the monitor's, by default).
//
// How the game builds a view (read from the code and checked on the running game):
//   - The view object ([0x3934DC], 0xAC bytes, methods at 0x34A110) owns cameras of 0x2C4 bytes each (array at
//     +0x40, count at +0x48, current at +0x4C; methods at 0x34B5F4). +0x54 is the angle a new camera starts with.
//   - A camera keeps d = 0.3125 / tan(angle / 2) at +0x280 (and at +0x274): the distance at which the picture is
//     0.625 wide. Method 1 (0x1BB6D0) sets it from an angle in degrees, method 0 (0x1BAD50: x, y, width, height)
//     works out everything else, among it the picture's height at that distance, +0x258 = shape * 0.3125.
//   - "shape" comes from the display object at camera +0x2C0, method +0x34 = 0x2031D0(width, height):
//         height / width * (widescreen ? 0.75 : 1) / 0.86
//     The 0.86 is the console's: its 640 pixels do not span the whole television picture, so the game draws for a
//     picture 1.147 wide per 1 high on a 4:3 set and 1.529 on a widescreen set.
//   - Its widescreen switch (renderer flag 0x200000 at [0x399624]+0x54) does one more thing: every angle goes
//     through 0x1A6A30, which multiplies it by 4/3.
// So on the console a view of angle a shows, top to bottom, tan = tan(a / 2) * 0.872 on a 4:3 set and
// tan(a * 4/3 / 2) * 0.654 on a widescreen set (a = 48 degrees in play: 42.4 and 44.5 degrees high).
//
// On the PC the frame is shown at exactly the shape asked for, so the 0.86 has to go (with it everything was drawn
// 16 percent too wide) and the shape can be any. The rule here: top to bottom the view is the console's (the 4:3
// one up to 4:3, the widescreen one from 16:9 on, a smooth step between the two), and the width follows the
// picture's shape. A wider monitor shows more at the sides and never less at the top and bottom; a monitor
// narrower than 4:3 keeps the 4:3 width and shows more above and below.
//
// S2_ASPECT=<width/height, such as 2.4> forces a shape (tests). Without it the shape is that of the output: the
// window in windowed mode, the monitor otherwise.
//
// The Display settings' Picture shape chooses another shape (the picture then has bars at the sides or above and
// below). Not in split screen: there the picture always fills the output, the two views share all of it. (The owner,
// 2026-11-27, with 16:9 chosen on a 3840 x 1600 monitor: "theres still black bars where there could be more camera
// space for both players", and then "make sure that splitscreen uses as much space on the screen as possible in all
// resolutions".) In split screen the shape is the game window's own: Borderless puts the window over the whole
// monitor whatever the resolution says (a 1920 x 1080 resolution on a 3840 x 1600 monitor had bars at the sides),
// Windowed is the resolution's size until the player drags its edges, Full screen is the resolution.
//
// An online game (the owner, 2026-12-22: "implement tailscale peer to peer online coop") has two views that are
// each a whole picture of its own: Player 1's in this window, in the shape chosen here as for one player, and
// Player 2's on the joined player's PC, in the shape of his window. The two are stacked in the frame (coop.cpp,
// Rects): each camera then draws for its own picture's shape whatever its rectangle in the frame is, and the frame
// is drawn large enough that each half has a pixel for every pixel of its picture.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "app/app.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "xdk/hle.h"

namespace game_coop {
extern uint32_t g_no_texture;  // coop.cpp: the stand-in texture of Player 2's view camera
uint32_t ViewCamera2();        // ... and that camera (0: none)
}  // namespace game_coop
namespace game_view {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kFourThree = 4.0 / 3.0, kSixteenNine = 16.0 / 9.0;
constexpr double kShape43 = 0.75 / 0.86, kShapeWide = 0.75 * 0.75 / 0.86;  // height per width the console draws for
constexpr double kMaxAngle = 170.0;

double Rad(double deg) { return deg * kPi / 180.0; }
double Deg(double rad) { return rad * 180.0 / kPi; }

// tan of half the width of the view for a game angle (the one it uses on a 4:3 set) in a picture of this shape.
// share: the part of the picture's width one view has (1, or 0.5 for two views side by side).
double HalfWidth(double angle, double aspect, double share = 1.0) {
    double t43 = std::tan(Rad(std::min(angle, kMaxAngle)) / 2);
    double tv43 = t43 * kShape43;
    double tv169 = std::tan(Rad(std::min(angle * kFourThree, kMaxAngle)) / 2) * kShapeWide;
    aspect *= share;
    // A view narrower than 4:3 because it shares the picture: half way between keeping the 4:3 width (everything
    // small) and keeping the 4:3 height (a narrow look ahead).
    if (share < 1.0 && aspect < kFourThree) return tv43 * std::sqrt(kFourThree * aspect);
    if (aspect <= kFourThree) return tv43 * kFourThree;
    if (aspect >= kSixteenNine) return tv169 * aspect;
    double k = std::log(aspect / kFourThree) / std::log(kSixteenNine / kFourThree);
    return tv43 * std::pow(tv169 / tv43, k) * aspect;
}

// the game angle that gives this half width in a picture of this shape (HalfWidth rises with the angle)
double GameAngle(double half_width, double aspect, double share = 1.0) {
    double lo = 0.5, hi = kMaxAngle;
    for (int i = 0; i < 48; i++) {
        double mid = (lo + hi) / 2;
        if (HalfWidth(mid, aspect, share) < half_width) lo = mid;
        else hi = mid;
    }
    return (lo + hi) / 2;
}

// Each view has a shape of its own to draw for: [0] the screen's (Player 1's view camera and every other camera that
// draws on the screen), [1] Player 2's view camera. They are the same but for two stacked views.
std::atomic<float> g_applied[2] = {0, 0};               // the shape the cameras were last set up for
std::atomic<float> g_share{1.0f};                       // the part of the picture's width one view has now
std::atomic<float> g_applied_share[2] = {1.0f, 1.0f};   // ... that the cameras were last set up for
std::atomic<bool> g_stacked{false};                     // two views, each a whole picture of its own
std::atomic<bool> g_applied_stacked{false};
std::atomic<float> g_friend_shape{0};                   // ... and the shape of the second one's picture (0: as the first's)
std::atomic<uint32_t> g_friend_rows{0};                 // ... and the rows that picture has on the joined player's PC (0: none is made)
uint32_t g_shape_camera = 0;                            // the view camera whose rectangle method is running
float Wanted();
float WantedOf(int v);
void Squeezes();
}  // namespace

// co-op: how two views share the frame. Side by side (a split screen: each has half the picture's width) or
// stacked (an online game: each is a whole picture, see the top of the file); `two`: both are drawn now, else one
// view has the whole frame (a scene, a menu). The runtime's 2D layer goes by it from this moment
// (gpu::g_views); the cameras are worked over at the frame's end (Frame).
void SetViews(bool stacked, bool two) {
    g_stacked = stacked;
    g_share = two && !stacked ? 0.5f : 1.0f;
    gpu::Views& views = gpu::g_views;
    views.stacked = stacked;
    for (int v = 0; v < 2; v++) {
        float* r = views.rect[v];
        if (stacked) r[0] = 0.0f, r[1] = 0.5f * float(v), r[2] = 1.0f, r[3] = 0.5f;
        else r[0] = 0.5f * float(v), r[1] = 0.0f, r[2] = 0.5f, r[3] = 1.0f;
    }
    Squeezes();
}
// the shape of the joined player's picture, width / height (0: not known)
void SetFriendShape(float aspect) { g_friend_shape = aspect; }
// ... and the rows it is sent with now (0: none is sent): two stacked views are drawn with at least that many each
void SetFriendRows(uint32_t rows) { g_friend_rows = rows; }

// the Display Settings page's "Picture shape": width * 1000 / height, 0 for the output's own shape (settings.toml)
uint32_t g_shape_setting = 0;
}  // namespace game_view
namespace game_coop {
extern uint32_t g_mode_setting;  // 0 off, 1 split screen (coop.cpp)
}
namespace game_view {

namespace {
float Wanted() {
    static const float forced = [] {
        const char* v = std::getenv("S2_ASPECT");
        return v ? float(std::atof(v)) : 0.0f;
    }();
    float a = forced;
    bool split = game_coop::g_mode_setting == 1;
    if (a <= 0 && g_shape_setting && !split) a = float(g_shape_setting) / 1000.0f;
#ifdef _WIN32
    if (a <= 0 && split) {  // (the window's picture area; not while it is minimized)
        HWND hwnd = static_cast<HWND>(app::Window());
        RECT rc{};
        if (hwnd && !IsIconic(hwnd) && GetClientRect(hwnd, &rc) && rc.right - rc.left >= 64 && rc.bottom - rc.top >= 64)
            a = float(rc.right - rc.left) / float(rc.bottom - rc.top);
    }
#endif
    if (a <= 0) {
        app::Mode m = app::Output();
        a = m.height ? float(m.width) / float(m.height) : float(kSixteenNine);
    }
    return std::clamp(a, 1.0f, 4.0f);
}
// ... of view v: the second of two stacked views is shown in the joined player's window
float WantedOf(int v) {
    float a = Wanted();
    if (v == 1 && g_stacked.load()) {
        float other = g_friend_shape.load();
        if (other > 0) a = std::clamp(other, 1.0f, 4.0f);
    }
    return a;
}
// How the game's 4:3 layout is squeezed in each of two views so that it keeps its shape (gpu::g_views): a view is
// half the picture when the two are side by side, a whole picture of its own shape when they are stacked.
void Squeezes() {
    bool stacked = g_stacked.load();
    for (int v = 0; v < 2; v++) {
        float a = stacked ? WantedOf(v) : Wanted() * 0.5f;
        gpu::g_views.sx[v] = std::min(1.0f, float(kFourThree) / a);
        gpu::g_views.sy[v] = std::min(1.0f, a / float(kFourThree));
    }
}

float ReadF(uint32_t at) {
    float f;
    std::memcpy(&f, kernel::HostPtr(at), 4);
    return f;
}
void WriteF(uint32_t at, float f) { std::memcpy(kernel::HostPtr(at), &f, 4); }
}  // namespace

// The shape of this PC's own picture as its settings and its window have it, whatever the game draws now: what a
// game that has joined another online tells the host its picture is.
float OwnShape() { return Wanted(); }

// How much larger than the output's rows the frame is drawn (app::g_render_boost). The 640 x 480 frame is stretched
// sideways to the picture: large enough that no column is made up (S2_RENDER_BOOST=<factor> sets another factor,
// 1 for none). Two stacked views are each half the frame's rows and all of its columns: twice the rows, so that each
// has as many as its picture, and columns to match; and when the joined player's picture has more rows than this
// PC's own, or is wider, enough for his (four times the output's rows at most: that is sixteen times the pixels).
static float Boost(const float want[2], bool stacked) {
    static const float forced_boost = [] {
        const char* v = std::getenv("S2_RENDER_BOOST");
        return v ? float(std::atof(v)) : 0.0f;
    }();
    if (forced_boost > 0) return forced_boost;
    if (!stacked) return std::max(1.0f, want[0] / float(kFourThree));
    float boost = std::max(2.0f, 0.75f * want[0]);
    float own = app::RenderScale(480) * 480.0f / std::max(0.1f, app::g_render_boost.load());  // the rows of this PC's own picture
    if (uint32_t rows = g_friend_rows.load(); rows && own >= 64.0f) {
        float k = float(rows) / own;
        boost = std::max({boost, 2.0f * k, 0.75f * want[1] * k});
    }
    // (in steps of an eighth: the frame is not made anew for a row or two)
    return std::min(4.0f, std::ceil(boost * 8.0f - 0.01f) / 8.0f);
}

// width / height of the picture view v is shown in (two views side by side: of the picture they share)
float AspectOf(int v) {
    float a = g_applied[v].load();
    return a > 0 ? a : WantedOf(v);
}
// ... the game's frame is shown in
float Aspect() { return AspectOf(0); }

namespace {
// Whose view camera the game's view object has as its current one: 1 Player 2's, else 0. (The view's own methods
// work on the current camera; while Player 2's own methods run it is his, coop.cpp AsSecond.)
int CurrentView() {
    constexpr uint32_t kView = 0x3934DC, kCameras = 0x40, kCurrent = 0x4C, kCameraSize = 0x2C4;
    uint32_t second = game_coop::ViewCamera2(), view = second ? kernel::R32(kView) : 0;
    return view && kernel::R32(view + kCameras) + kernel::R32(view + kCurrent) * kCameraSize == second ? 1 : 0;
}
}  // namespace

// the angle the game should set for one it would use on a 4:3 set, in degrees: for the view whose camera gets it
float Angle(float game_angle) {
    int v = CurrentView();
    return float(Deg(2 * std::atan(HalfWidth(game_angle, AspectOf(v), g_applied_share[v].load()))));
}

// For a view camera that is one of two stacked views: height / width of its own picture, whatever its rectangle in
// the frame. 0 for any other camera (the display's shape call answers from the rectangle).
double StackedShape() {
    constexpr uint32_t kView = 0x3934DC, kCameras = 0x40;
    if (!g_stacked.load() || !g_shape_camera) return 0;
    uint32_t second = game_coop::ViewCamera2(), view = kernel::R32(kView);
    if (second && g_shape_camera == second) return 1.0 / double(AspectOf(1));
    if (second && view && g_shape_camera == kernel::R32(view + kCameras)) return 1.0 / double(AspectOf(0));
    return 0;
}
void ShapeCamera(uint32_t camera) { g_shape_camera = camera; }
uint32_t ShapeCamera() { return g_shape_camera; }

// Once a frame, on the game's thread. The first time, and whenever a view's shape changes (another resolution,
// another window size, another setting, one view or two, the joined player's window), the frame is shown in the new
// shape and the cameras that exist are worked over: their angles were set for the old shape.
void Frame(X86Context& ctx) {
    constexpr uint32_t kView = 0x3934DC, kCameras = 0x40, kCount = 0x48, kStartAngle = 0x54, kCameraSize = 0x2C4;
    constexpr uint32_t kDistance = 0x280, kDistanceToo = 0x274, kX = 0x29C, kY = 0x2A0, kWidth = 0x2A4, kHeight = 0x2A8;
    constexpr double kHalf = 0.3125;
    bool stacked = g_stacked.load(), was_stacked = g_applied_stacked.load();
    float want[2] = {WantedOf(0), WantedOf(1)}, old[2] = {g_applied[0].load(), g_applied[1].load()};
    float share[2], old_share[2] = {g_applied_share[0].load(), g_applied_share[1].load()};
    share[0] = share[1] = g_share.load();
    {   // tests: S2_ZOOM_TRACE=1: a line whenever the first view camera's distance is another than a frame ago
        static const bool trace = std::getenv("S2_ZOOM_TRACE") != nullptr;
        static float before[2] = {0, 0};
        static uint64_t frame = 0;
        frame++;
        uint32_t view = trace ? kernel::R32(kView) : 0, cameras = view ? kernel::R32(view + kCameras) : 0;
        if (cameras) {
            float now[2] = {ReadF(cameras + kDistance), ReadF(cameras + kDistanceToo)};
            if (now[0] != before[0] || now[1] != before[1])
                LOGI("zoom trace: frame %llu: the first view camera's distance is %.4f / %.4f (was %.4f / %.4f); the share applied is %.2f, wanted %.2f",
                     (unsigned long long)frame, now[0], now[1], before[0], before[1], old_share[0], share[0]);
            before[0] = now[0], before[1] = now[1];
        }
    }
    bool changed[2];
    for (int v = 0; v < 2; v++) changed[v] = !(std::fabs(want[v] - old[v]) < 0.002f && share[v] == old_share[v]);
    if (!changed[0] && !changed[1] && stacked == was_stacked) {
        // (the joined player's picture has got more rows, or fewer: the frame follows)
        if (stacked && old[0] > 0) {
            float boost = Boost(want, true);
            if (std::fabs(boost - app::g_render_boost.load()) > 0.01f) {
                LOGI("view: the frame is drawn %.3f times the output's rows now (it was %.3f): the joined player's picture has %u rows", boost, app::g_render_boost.load(), g_friend_rows.load());
                app::g_render_boost = boost;
            }
        }
        return;
    }
    for (int v = 0; v < 2; v++) g_applied[v] = want[v], g_applied_share[v] = share[v];
    g_applied_stacked = stacked;
    app::g_frame_aspect = want[0];
    // the 2D layer (menus, HUD, text, movies) is laid out for a 4:3 picture and keeps that shape, in the middle
    gpu::g_flat2d.sx = std::min(1.0f, float(kFourThree) / want[0]);
    gpu::g_flat2d.sy = std::min(1.0f, want[0] / float(kFourThree));
    gpu::g_flat2d.on = std::fabs(want[0] - float(kFourThree)) > 0.004f;
    // ... and in one of two views, the same for that view's own shape
    Squeezes();
    app::g_render_boost = Boost(want, stacked);  // (how large the frame is drawn)
    uint32_t view = kernel::R32(kView);
    if (old[0] <= 0 || old[1] <= 0 || !view) {
        LOGI("view: picture shape %.3f", want[0]);
        return;
    }
    auto convert = [&](int v, double half_width) { return HalfWidth(GameAngle(half_width, old[v], old_share[v]), want[v], share[v]); };
    float start = ReadF(view + kStartAngle);
    if (changed[0] && start > 1 && start < 179) WriteF(view + kStartAngle, float(Deg(2 * std::atan(convert(0, std::tan(Rad(start) / 2))))));
    uint32_t cameras = kernel::R32(view + kCameras), count = kernel::R32(view + kCount), second = game_coop::ViewCamera2();
    uint32_t ecx = ctx.ecx;
    for (uint32_t i = 0; cameras && i < count && i < 16; i++) {
        uint32_t cam = cameras + i * kCameraSize;
        // a camera that draws into a texture of its own (a monitor's, the theatre's projector in 03b) is not the
        // screen's: its angle is left as the game has it (2026-11-28: it was widened or narrowed again at every
        // change between one view and two, and the doctor on the theatre's screen fell out of its picture)
        uint32_t texture = kernel::R32(cam + 0x04);
        if (i > 0 && texture && texture != game_coop::g_no_texture) continue;
        int v = second && cam == second ? 1 : 0;
        // A camera has two distances: its own (+0x274, set with its angle) and the one in use (+0x280). A scene writes
        // the one in use itself, every frame, in the game's own numbers, and when it ends the game copies the camera's
        // own back over it (traced 2026-11-28 through the theatre scene of 03b, S2_ZOOM_TRACE: the scene's first value
        // is written a frame BEFORE the picture goes to one view, and the copy back comes while it is still one view).
        // So between one view and two (a scene begins or ends; Player 2 comes or goes) the camera's own distance is
        // worked over, and the one in use only while it IS the camera's own. A value a scene has put there is the
        // scene's to change, and one the game has just put back from a copy of its own is right already.
        // (The owner, 2026-11-28, on version 70: "after some cutscenes, player 1's camera gets zoomed in": there both
        // were worked over whatever they held, so a value the game had put back was worked over a second time.
        // Version 71 kept "the angle before the scene" and wrote it back afterwards, but took it a frame after the
        // scene had begun: after the theatre scene Player 1's half came back with the scene's first angle, a look
        // twice as wide as before, 0.3071 where 0.6363 belongs.)
        if (changed[v]) {
            bool views_change = std::fabs(want[v] - old[v]) < 0.002f && share[v] != old_share[v];
            float own = ReadF(cam + kDistanceToo), in_use = ReadF(cam + kDistance);
            bool is_own = own > 1e-4f && std::fabs(in_use - own) <= 1e-4f * std::max(1.0f, own);
            if (own > 1e-4f) WriteF(cam + kDistanceToo, float(kHalf / convert(v, kHalf / own)));
            if (in_use > 1e-4f && (is_own || !views_change || !(own > 1e-4f))) WriteF(cam + kDistance, float(kHalf / convert(v, kHalf / in_use)));
            else if (in_use > 1e-4f) LOGI("view: camera %u: the distance in use (%.4f) is not its own (%.4f): left as it is, a scene's or the game's own copy", i, in_use, own);
        }
        // method 0 (x, y, width, height) works the rest out again from the distance and the shape
        ctx.ecx = cam;
        kernel::CallGuest(ctx, kernel::R32(kernel::R32(cam)),
                          {kernel::R32(cam + kX), kernel::R32(cam + kY), kernel::R32(cam + kWidth), kernel::R32(cam + kHeight)});
    }
    ctx.ecx = ecx;
    if (stacked)
        LOGI("view: picture shape %.3f (was %.3f), two views each a picture of its own (the second's shape %.3f, was %.3f), %u cameras set up again", want[0], old[0],
             want[1], old[1], count);
    else
        LOGI("view: picture shape %.3f (was %.3f), %s, %u cameras set up again", want[0], old[0], share[0] < 1 ? "two views side by side" : "one view", count);
}
}  // namespace game_view

// A view camera's rectangle method (0x1BAD50: this = the camera; x, y, width, height): it asks the display for the
// shape of its picture (below). Which camera is asking is noted meanwhile.
X86_EXTERN_FUNC(__imp__sub_001BAD50);
X86_FUNC(sub_001BAD50) {
    uint32_t before = game_view::ShapeCamera();
    game_view::ShapeCamera(ctx.ecx);
    __imp__sub_001BAD50(ctx, base);
    game_view::ShapeCamera(before);
}

// The display's shape call, 0x2031D0(width, height), see the top of the file. For the whole 640 x 480 frame it
// answers height / width of the picture as shown; a camera with a view of its own shape gets its share of that.
// One of two stacked views is a whole picture of its own: it gets that picture's shape (StackedShape).
X86_FUNC(sub_002031D0) {
    (void)base;
    float w, h;
    std::memcpy(&w, kernel::HostPtr(ctx.esp + 4), 4);
    std::memcpy(&h, kernel::HostPtr(ctx.esp + 8), 4);
    double shape = w > 0 ? double(h) / double(w) * (640.0 / 480.0) / double(game_view::Aspect()) : 1.0;
    if (double own = game_view::StackedShape(); own > 0) shape = own;
    x87_push(ctx, shape);
    kernel::Return(ctx, ctx.eax, 2);
}
