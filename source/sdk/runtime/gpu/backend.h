#pragma once
#include <atomic>
#include <vector>
#include <mutex>
#include <cstdint>
#include <memory>

#include "gpu/state.h"

namespace gpu {

// D3DCLEAR flags as the XDK defines them
enum : uint32_t {
    kClearTarget = 0xF0,  // ARGB channels
    kClearZ = 0x01,
    kClearStencil = 0x02,
};

class Backend {
public:
    virtual ~Backend() = default;
    // the title's back buffer size, the output window may differ
    virtual bool Init(uint32_t width, uint32_t height) = 0;
    // rects: count D3DRECTs (4 x int32), null for the whole viewport
    virtual void Clear(const State& s, uint32_t count, const uint8_t* rects, uint32_t flags, uint32_t color, float z,
                       uint32_t stencil) = 0;
    // indices: the title's 16 bit indices, null for non indexed draws, then start is the first vertex
    virtual void Draw(const State& s, uint32_t prim, uint32_t start, uint32_t count, const uint8_t* indices) = 0;
    virtual void Copy(const Surface& src, const Surface& dst, uint32_t count, uint32_t src_rects_va,
                      uint32_t dst_points_va) = 0;
    virtual void Present(const Surface& front) = 0;
    // the CPU is about to touch this resource's memory: write GPU results back first
    // [local change, The Suffering: Ties That Bind] what: the resource's SurfaceKey (gpu/texture.h), 0 when not known.
    // A render target is read back only into the surface it was made for: the title may have let that one go and
    // put another resource at its address.
    virtual void Sync(uint32_t data_va, uint32_t what) = 0;
    // a lock that does not wait for the GPU (NOOVERWRITE): a result a frame or two old is what the console gives too
    virtual void SyncLate(uint32_t data_va) = 0;
    // SyncLate in two for the render thread: DeliverLate (any thread) writes the newest finished copy to guest memory,
    // false when there is none recent; RecordLate (in order with the draws) starts a copy for a later lock
    virtual bool DeliverLate(uint32_t) { return false; }
    virtual void RecordLate(uint32_t) {}
    // [local change, The Suffering: Ties That Bind] the target as it is at this point of the frame, for the stream
    // sink (see g_stream_snapshot); in order with the draws
    virtual void StreamSnapshot(uint32_t /*data_va*/) {}
    virtual void Flush() = 0;
    virtual void SetGamma(const uint8_t* ramp /*3 x 256*/) = 0;
    // visibility tests: draws count passing pixels while simple[kMCountEnable / 4] is set, ClearReport zeroes the
    // count, GetReport writes it to a 16 byte report once the GPU is past those draws; without them it stays pending
    virtual void ClearReport() {}
    virtual void GetReport(uint32_t /*report*/) {}

    // the XDK's fences and busy checks against the render thread; a backend that draws at once is never behind
    virtual uint32_t Fence() { return ++fence_; }
    virtual bool FencePending(uint32_t) { return false; }
    virtual void WaitFence(uint32_t) {}
    virtual bool Busy(uint32_t /*resource*/) { return false; }
    virtual void WaitResource(uint32_t /*resource*/) {}
    // until the GPU has drawn present number n, counted from 0; any thread
    virtual void WaitGpuFrame(uint64_t /*n*/) {}

private:
    uint32_t fence_ = 0;
};

std::unique_ptr<Backend> CreateBackend();
// the same backend driven from a thread of its own: calls return once recorded
std::unique_ptr<Backend> CreateThreadedBackend(std::unique_ptr<Backend> inner);

// perf diagnostic: the title's thread recording for the render thread, and waiting on it
inline std::atomic<uint64_t> g_perf_capture_ns{0}, g_perf_wait_ns{0}, g_perf_waits{0};
inline std::atomic<uint64_t> g_perf_wait_kind_ns[6];  // read-back, resource, fence, flush, copy, next frame
inline std::atomic<uint64_t> g_perf_sync_late{0}, g_perf_sync_block{0};  // read-backs the title waited for, by cause

// F3: save the next frame, every draw and target, under diag::CaptureDir
inline std::atomic<bool> g_capture{false};

// frame streaming: when set, each present hands the previous frame's pixels (BGRA, guest size, rows pitch bytes
// apart) to the sink, read back asynchronously through the late-lock ring; the pointer is only valid in the call
using StreamSink = void (*)(const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t pitch);
inline std::atomic<StreamSink> g_stream{nullptr};
// [local change, The Suffering: Ties That Bind] The sink can be given a picture from inside the frame in place of
// the finished one: a title that draws a second view first and its own over it (the second player's view of an
// online game, never shown here) calls SnapshotForStream() between the two. While g_stream_snapshot is set, each
// present hands the sink the newest finished snapshot and the finished frame is not read back.
inline std::atomic<bool> g_stream_snapshot{false};
void SnapshotForStream();  // the render target bound now (xdk/d3d8.cpp); the title's thread
// [local change, The Suffering: Ties That Bind] How many rows a snapshot has: 0 the console frame's own (480), else
// that many, never more than the host's target has; the width follows the target's shape. (The joined player's
// picture was the console's 640 x 480 whatever the size of his window: "he should be playing at the resolution he
// has the window at", 2026-11-26.)
inline std::atomic<uint32_t> g_stream_snapshot_rows{0};

// a picture shown in place of the title's frame (an online co-op joiner sees the host's game): BGRA, rows w * 4
// bytes apart, valid until the next call; null to show the title's own frame
using PresentOverride = const uint8_t* (*)(uint32_t& w, uint32_t& h);
inline std::atomic<PresentOverride> g_present_override{nullptr};
// [local change, The Suffering: Ties That Bind] The override's picture has changed only when this number has: the
// backend keeps its texture of it meanwhile. 0: a new texture at every present (as it was, and fine for a small
// picture; one of 1920 x 1440 is 11 MB to copy and upload).
inline std::atomic<uint32_t> g_present_override_serial{0};

// the finished picture's brightness, 1 as drawn, 0 black: a title fades the screen with it (skipping a cut-scene)
inline std::atomic<float> g_fade{1.0f};

// split screen, set by the title around each half: draws made with the whole screen's viewport offset (the 2D HUD,
// where the title centres each half's world itself) move down dy pixels and clip to the scissor given (game thread)
struct HudSplit {
    bool on = false;
    float dx = 0, dy = 0;        // the HUD's draws, placed in screen pixels by their programs, move by this
    uint32_t scissor[4] = {};    // x0, y0, x1, y1: the pass's half
    float view_dx = 0, view_dy = 0;  // a view of its own (the radar) moved into the pass's half: its draws go by this
                                     // (set with its viewport constants, cleared by the next view's)
};
inline HudSplit g_hud_split;
// [local change, The Suffering: Ties That Bind] A title's 2D (menus, HUD, text, movies) is laid out for a 4:3
// picture. When the frame is shown in another shape the title sets this (game thread): draws of ready-made screen
// positions that belong to that layer are squeezed about the middle of the picture, by sx across (a wider
// picture) or sy down (a narrower one), so the layer keeps its shape. Which draws those are: xdk/d3d8.cpp.
// Two views in one frame (g_views, below): while the title draws the layer for one of them it sets half (1 the
// first view, 2 the second). The layer, laid out for the whole 640 x 480 frame, then goes into that view's
// rectangle, squeezed by the view's sx across about its middle or by its sy down so it keeps its shape. A piece
// squeezed down stays with the edge it belongs to: the top third of the layout with the top, the bottom third
// with the bottom, the rest about the middle.
struct Flat2D {
    bool on = false;
    float sx = 1, sy = 1;
    int half = 0;  // (where each half is in the frame, and how the layout is squeezed in it: g_views)
    // The title is drawing the layer over a view in the middle of the frame, among the world's draws (the picture
    // sent to a joined player is taken there): these ready-made draws are the layer's all the same, squeezed like
    // it, except one that covers the whole picture.
    bool layer_now = false;
    // A draw that covers the whole picture is left where it is (a fade, a flash over the screen). With cover set
    // while half is, such a draw goes into that half instead and covers it: one player's own flash, in his view.
    bool cover = false;
};
inline Flat2D g_flat2d;
// [local change, The Suffering: Ties That Bind] Two views in one frame (set by the title, game thread). Each view's
// rectangle as shares of the frame's width and height, and how the 4:3 layout is squeezed in it (across for a wider
// view, down for a narrower one). Two layouts:
//   - side by side (a split screen on one monitor): the left and the right half, shown as one picture;
//   - stacked (an online game, the second player on another PC): the upper and the lower half, each a whole
//     picture of its own. The upper is shown in this window, the lower is made into the joined player's picture
//     (g_friend); nothing is one picture across both.
struct Views {
    float rect[2][4] = {{0, 0, 0.5f, 1}, {0.5f, 0, 0.5f, 1}};  // x, y, width, height
    float sx[2] = {1, 1}, sy[2] = {1, 1};
    bool stacked = false;
};
inline Views g_views;
// ... and how the frame being drawn is laid out, set by the title on its own thread while it draws the frame and
// taken by the frame's present, so that a frame is never shown by the rule of the frame before or after it (a
// frame the title says nothing for is one picture): 0 one picture, 1 two views stacked, 2 two views side by side.
inline std::atomic<uint32_t> g_frame_layout{0};
inline uint32_t g_frame_layout_now = 0;  // ... of the frame being presented (the presenting thread's own)
// [local change, The Suffering: Ties That Bind] Two views in one frame, and the title draws something over the
// whole finished frame that belongs to one view only (the creature form's coloured picture, a pass over the frame
// after both views are in it). While this is 1 or 2 (set by the title, game thread) every draw is clipped to that
// view's rectangle of its own target (g_views); 3: to nothing (it is for a view that is not in this frame).
inline int g_clip_half = 0;
// [local change, The Suffering: Ties That Bind] Even letter spacing (xdk/d3d8.cpp LetterShift): the title raises
// g_letter_string when it begins and ends a string and holds g_letter_now while it draws one of its letters.
inline uint32_t g_letter_string = 0;
inline bool g_letter_now = false;
inline bool g_letter_spacing = true;  // the title's switch (off: letters where the title puts them)
inline std::vector<uint16_t> g_letter_text;  // the string's characters, where the title gives them (spaces: LetterPlan)
inline int g_letter_pass = 0;  // 0 as drawn, 1 the string's letters noted and not drawn, 2 drawn where LetterPlan puts them
void LetterBegin();  // xdk/d3d8.cpp
void LetterPlan();
// [local change, The Suffering: Ties That Bind] tests: the title asks for the ready-made draws of the frame being
// drawn to be logged (xdk/d3d8.cpp Trace2D); counted down at each present
inline std::atomic<int> g_trace_2d{0};
// the halves side by side (left, right) rather than top and bottom: the divider's direction
inline std::atomic<bool> g_split_vertical{false};

// split screen: the title sets it to 2 each frame it draws the two halves, a present counts it down; while it is above
// 0 the frame gets a dark bar across the middle, where the halves meet
inline std::atomic<int> g_split_divider{0};
// [local change, The Suffering: Ties That Bind] Two views side by side: the second player's health, 0 to 1, shown
// as a bar at the top left of the right view, where the left view has the title's own health bar (below 0: no
// bar). The title sets it each frame it draws the two views; it is shown while the divider is.
inline std::atomic<float> g_second_health{-1.0f};
// ... and the partner's health for each player (decided 2026-11-24: each player sees his partner's health, marked as
// the partner's; Player 2's bar is blue): a thin bar under the player's own. g_first_health is Player 1's, for the
// thin bar in Player 2's view.
inline std::atomic<float> g_first_health{-1.0f};
// ... and the second player's insanity meter, 0 to 1 (below 0: none), under his health bar in his half (the owner,
// 2026-11-28: "player 2 cant see his rage bar"; the title's own meter shows Player 1's)
inline std::atomic<float> g_second_meter{-1.0f};
// The title's own health bar art, for those bars: the part of its HUD texture (256 x 256, DXT5) that holds the bar's
// strips, columns 0 to 99 and rows 208 to 255, decoded when the game uploads that texture. Rows 0 to 47: as the
// title has it (red); rows 48 to 95: the same with red and blue swapped (Player 2's). In it the filled strip is
// rows 3 to 15 and the empty bar rows 32 to 47, both columns 0 to 97. Nothing of it is in the program: it comes from
// the player's own disc image at run time. Until it has been seen the bars are plain rectangles.
// [local change, The Suffering: Ties That Bind] A title's say on a draw's texture pack variant (State::variant): asked
// for every draw the game makes, with the game's registers at the draw call (its stack tells who is drawing).
} // namespace gpu
struct X86Context;
namespace gpu {
inline uint32_t (*g_draw_variant)(X86Context& ctx, const State& s) = nullptr;
// [local change, The Suffering: Ties That Bind] ... and, set by that hook for the draw it is asked about, a texture pack
// image for stage 0 by its key (State::force_image; the hook's draw only, cleared after it)
inline uint64_t g_draw_force_image = 0;
constexpr uint32_t kHudArtW = 100, kHudArtH = 48;
// ... and, below those two, the insanity meter's strips (rows 152 to 211 of the same texture: its glow when full,
// 155 to 178; its empty strip, 183 to 195; its filling strip, 197 to 209), for Player 2's meter (2026-11-28: "the
// rage bar should look like player 1's rage bar for player 2")
constexpr uint32_t kHudMeterTop = 152, kHudMeterH = 60;
struct HudArt {
    std::mutex lock;
    std::vector<uint8_t> bgra;       // kHudArtW x (2 kHudArtH + kHudMeterH), four bytes a texel
    std::atomic<uint32_t> ready{0};  // counts up each time it is taken anew
};
inline HudArt g_hud_art;
// ... and a small arrow above the partner's head, in the title's orange, drawn over the finished frame so that it
// shows through walls (no name tags). For each view (0: Player 1's, the left half or the whole frame; 1: Player
// 2's, the right half) the point it hangs over, as a share of that view across and down; x below 0: none.
struct PartnerArrow {
    std::atomic<float> x{-1.0f}, y{-1.0f};
};
inline PartnerArrow g_partner_arrow[2];
// where the title's picture is in the window (left, top, width, height in back buffer pixels), for a title that
// draws over it in the ImGui layer (GameInfo::ui)
inline std::atomic<float> g_picture[4] = {};

// [local change, The Suffering: Ties That Bind] The joined player's picture: an online game's second view, never
// shown in this window. While `on`, each present makes a picture of width x height pixels from the frame: with
// two views stacked the lower view fills it; a frame that is one picture is put into it whole, with bars where
// the shapes differ. The view's own layer (ViewLayer, below) is drawn over it, and the sink gets it as BGRA rows
// on a thread of the backend's as soon as the GPU has finished it (not a present later). `made_us` is the
// steady clock at the present, in microseconds; `views` is the frame's layout (g_frame_layout); `tag` is a number
// of the title's own for the frame (what `tag` held when the title presented it: the newest of the joined player's
// controller reports the frame was made with, so that his PC can tell how long his stick takes to show).
struct FriendPicture {
    using Sink = void (*)(const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t pitch, uint64_t made_us, uint32_t views, uint32_t tag);
    std::atomic<bool> on{false};
    std::atomic<uint32_t> width{0}, height{0};
    std::atomic<Sink> sink{nullptr};
    std::atomic<uint32_t> made{0}, dropped{0};  // pictures handed to the sink, and left out because it was still busy
    std::atomic<uint32_t> tag{0};
    // what the frame has for it: the rows and columns of the part the picture is made from (a picture with more
    // rows than that is no sharper), written at each present
    std::atomic<uint32_t> source_w{0}, source_h{0};
};
inline FriendPicture g_friend;
inline uint32_t g_friend_tag_now = 0;  // ... the tag of the frame being presented (the presenting thread's own)
// ... and on the joined player's own PC: the picture that came from the host is shown in the window, in the title's
// frame's place (his own game stays behind it), fitted by its own shape and through this PC's own brightness. The
// source is asked at each present: the newest picture as BGRA rows `pitch` bytes apart, kept until the next call,
// and a number that changes when the picture does (the backend keeps its copy meanwhile); null: the title's own
// frame is shown.
struct JoinPicture {
    using Source = const uint8_t* (*)(uint32_t& w, uint32_t& h, uint32_t& pitch, uint32_t& serial);
    std::atomic<Source> source{nullptr};
};
inline JoinPicture g_join;

}  // namespace gpu
struct ImDrawList;
namespace gpu {
// [local change, The Suffering: Ties That Bind] A view's own layer over the finished picture (the partner's health
// bar, the second player's own bar and ammunition, the arrow above the partner's head), for the title's
// GameInfo::ui: where it is drawn and how the title's 640 x 480 layout lies in the view there, in that list's
// pixels. Set by the backend for the duration of the call. With two views side by side both are in the window;
// stacked, the first view is the window's picture and the second the joined player's (no list while none is made).
struct ViewLayer {
    ImDrawList* list = nullptr;          // null: this view has no layer now
    float xa = 0, xb = 0, ya = 0, yb = 0;  // layout to pixels: x = xa + xb * lx, y = ya + yb * ly (the top's rows)
    float x = 0, y = 0, w = 0, h = 0;    // the view's rectangle
    float rows = 0;                      // the height of the picture the view is in (line widths and sizes go by it)
    float X(float lx) const { return xa + xb * lx; }
    float Y(float ly) const { return ya + yb * ly; }
};
inline ViewLayer g_view_layer[2];

}  // namespace gpu
