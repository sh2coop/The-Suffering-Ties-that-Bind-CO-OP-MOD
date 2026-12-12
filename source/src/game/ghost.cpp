// A test's Player 1 that walks a route a person walked (tests only: S2_TEST_GHOST=<route file>[@<seconds>][+<route
// file>...]).
//
// Written for the computer partner of version 95 (taken out on 2026-12-12), kept for tests that need a Player 1
// who goes where a person goes: through doorways, up stairs, off a balcony, over a ledge, up a ladder. Random buttons (tools\monkey.py) do not
// leave the room they start in. The session record has every frame of a real session (coop.cpp DetailFrame: Player
// 1's place, facing, state and what he uses), and tools\route.py turns a stretch of it into a route file: fifteen rows
// a second of
//     seconds  x y z  facing  state (+BC, hex)  class of what he uses (hex, 0 none)  views (S split, O a scene, p paused)
// Here Player 1 is walked along such a route by his own controller: the left stick toward where the route is a
// quarter of a second from now, the right stick until he faces as the person did, A where the person's jump began,
// the use button where he used something (he is first put exactly where the person stood: a door, a ledge or a
// ladder says yes only from the right spot), the stick up or down on a ladder. So Player 1 really walks, falls,
// climbs and opens: his states are the game's own. When he is left more than 2 m from the route for long (something
// in his way that was not in the person's) he is put back on it, and that is counted. A route begins when Player 1
// stands within 1.5 m of its first place (a save loaded, a checkpoint, the level's start); "@<seconds>" has him put
// that far into it at once. Its clock stands still while the game is paused or a scene plays, and the rows the
// person spent in a scene or in the pause menu are passed over. With several routes, the next waits for its first
// place once the one before is over. A "ghost:" line every ten seconds says how near the route he is.
#include <algorithm>
#include <cctype>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "kernel/gate.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace game_coop {
extern uint32_t g_player, g_player_object;
extern bool g_one_view, g_paused_now, g_stopped_now;
extern std::atomic<bool> g_teleport2;  // coop.cpp: put Player 2 beside Player 1
uint32_t ClassOf(uint32_t object);
uint32_t Named(uint32_t player, uint32_t at);

namespace {
constexpr uint32_t kMatrix = 0x14, kPosition = 0x44, kGameCamera = 0x3947A8;
constexpr uint32_t kPlayerStop = 0x2ED90, kPlayerTeleport = 0x2F060;  // (coop.cpp: the game's own "put a Player here")
constexpr uint32_t kLedge = 0xEC32498A;
constexpr float kDeg = 3.14159265f / 180.0f;

struct Row {
    float t, x, y, z, facing;
    uint32_t state, use;
    bool held;  // the person was in a scene or the game was paused
};
struct Route {
    std::string name;
    std::vector<Row> rows;
    float from = 0;  // "@<seconds>": where in it Player 1 is put when it begins
};
std::vector<Route> g_routes;
bool g_loaded = false;

std::mutex g_lock;
input::Pad g_pad;
bool g_driving = false;

double Now() {
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}
float ReadF(uint32_t at) {
    float f;
    std::memcpy(&f, kernel::HostPtr(at), 4);
    return f;
}
FILE* Open(const std::string& path) {  // as it is, or from the game's folder or one of the folders above it (the project's)
    namespace fs = std::filesystem;
    if (FILE* f = std::fopen(path.c_str(), "r")) return f;
    fs::path dir = app::ExeDir();
    for (int i = 0; i < 5; i++, dir = dir.parent_path())
        if (FILE* f = std::fopen((dir / path).string().c_str(), "r")) return f;
    return nullptr;
}
bool Load() {
    if (g_loaded) return !g_routes.empty();
    g_loaded = true;
    const char* v = std::getenv("S2_TEST_GHOST");
    std::string all = v ? v : "";
    for (size_t at = 0; at < all.size();) {
        size_t e = all.find('+', at);
        if (e == std::string::npos) e = all.size();
        Route r;
        r.name = all.substr(at, e - at);
        at = e + 1;
        if (size_t c = r.name.rfind('@'); c != std::string::npos) {
            r.from = float(std::atof(r.name.c_str() + c + 1));
            r.name.resize(c);
        }
        FILE* f = Open(r.name);
        if (!f) {
            LOGR("ghost: the route file %s cannot be read", r.name.c_str());
            continue;
        }
        char line[256];
        while (std::fgets(line, sizeof line, f)) {
            Row w{};
            char views[16] = "";
            if (line[0] == '#' || std::sscanf(line, "%f %f %f %f %f %x %x %15s", &w.t, &w.x, &w.y, &w.z, &w.facing, &w.state, &w.use, views) < 7) continue;
            w.held = views[0] == 'O' || std::strchr(views, 'p') || std::strchr(views, 'm');
            r.rows.push_back(w);
        }
        std::fclose(f);
        if (r.rows.size() < 2) continue;
        LOGR("ghost: route %zu: %zu rows, %.0f s, from %.1f %.1f %.1f (%s, begun %.0f s into it)", g_routes.size() + 1, r.rows.size(), r.rows.back().t, r.rows[0].x, r.rows[0].y,
             r.rows[0].z, r.name.c_str(), r.from);
        g_routes.push_back(std::move(r));
    }
    return !g_routes.empty();
}

struct State {
    size_t route = 0;
    bool started = false;
    uint32_t body = 0;       // Player 1's object when the route began
    double te = 0, last = 0;  // the route's clock, and when it was last moved on
    size_t at = 0;           // the row the clock is in
    double a_until = 0, x_until = 0, behind_since = -1, said_at = 0, held_since = -1, crouch_at = -10;
    float crouch_was[3] = {0, 0, 0};
    bool crouch_have = false;
    double err_sum = 0;
    float err_most = 0;
    uint64_t err_n = 0;
    int puts = 0, uses = 0, jumps = 0, failed = 0;
    double jump_until = 0;   // a jump of the person's: the button until then, or until the jump has begun
    bool jump_on = false;
    // a thing the person used, which Player 1 is trying to get: its class (0: none), the route's row, since when,
    // the last press and how many, and whether he has been put on the person's spot for it
    uint32_t use = 0;
    size_t use_row = 0;
    double use_since = 0, use_tap = -10, use_put_at = -10;
    int use_taps = 0;
    bool use_put = false;
} g_state;

void Place(const Route& r, double te, float out[3], float* facing = nullptr) {  // where the route is at that second
    size_t i = g_state.at;
    while (i + 1 < r.rows.size() && r.rows[i + 1].t <= te) i++;
    const Row& a = r.rows[i];
    const Row& b = r.rows[std::min(i + 1, r.rows.size() - 1)];
    float k = b.t > a.t ? std::clamp(float((te - a.t) / (b.t - a.t)), 0.0f, 1.0f) : 0.0f;
    out[0] = a.x + (b.x - a.x) * k, out[1] = a.y + (b.y - a.y) * k, out[2] = a.z + (b.z - a.z) * k;
    if (facing) *facing = a.facing;
}

// Player 1 is put there, facing that way (as the test aid S2_TEST_PUT does it)
void Put(X86Context& ctx, const float at[3], float facing) {
    float m[16] = {}, old[16];
    float a = facing * kDeg, fx = std::sin(a), fz = std::cos(a);
    std::memcpy(old, kernel::HostPtr(g_player_object + kMatrix), 64);
    float rx = old[5] * old[10] - old[6] * old[9], rz = old[4] * old[9] - old[5] * old[8];
    float sign = rx * old[0] + rz * old[2] < 0 ? -1.0f : 1.0f;  // (the right vector keeps the hand of the matrix he has)
    m[8] = fx, m[9] = 0, m[10] = fz;
    m[0] = sign * fz, m[1] = 0, m[2] = -sign * fx;
    m[4] = 0, m[5] = 1, m[6] = 0;
    m[12] = at[0], m[13] = at[1], m[14] = at[2], m[15] = 1;
    m[3] = old[3], m[7] = old[7], m[11] = old[11];
    static uint32_t matrix = mem::AllocSystem(64);
    std::memcpy(kernel::HostPtr(matrix), m, 64);
    uint32_t ecx = ctx.ecx;
    ctx.ecx = g_player;
    kernel::CallGuest(ctx, kPlayerStop, {});
    ctx.ecx = g_player;
    kernel::CallGuest(ctx, kPlayerTeleport, {matrix});
    ctx.ecx = ecx;
}
}  // namespace

// Tests: S2_TEST_PEACE=1: the level's creatures are taken out of it as they appear (ended, as the game ends one that
// has died and faded). A route's Player 1 does not fight as the person did, so the creatures the person killed would
// take hold of him and keep him from his route; with this the walk is the person's walk.
static void Peace(X86Context& ctx) {
    static const bool wanted = std::getenv("S2_TEST_PEACE") != nullptr;
    static const bool people = wanted && std::atoi(std::getenv("S2_TEST_PEACE")) >= 2;  // (=2: the level's people too)
    static uint64_t frame = 0;
    static int ended = 0;
    if (!wanted || ++frame % 6 || !g_player_object) return;
    // Not while a level is being put together. Its loader (0x1B29D8) makes the level's objects in two passes, with
    // pictures of the loading screen (and so this routine) between them, and it looks every object up by its handle
    // in the second pass without asking whether it is still there: an object ended in between stops the game
    // (run c1_streets_clean: 0x1B2B7C calls 0x208540 with no object, 60 ms after eight creatures were taken out in
    // the frame Player 1 was made). So only once Player 1 has been the same Player for 5 s.
    static uint32_t who = 0;
    static double since = 0;
    if (who != g_player_object) who = g_player_object, since = Now();
    if (Now() - since < 5.0) return;
    uint32_t table = kernel::R32(0x394678 + 0x0C), entries = std::min<uint32_t>(kernel::R32(0x394678 + 0x14), 0x4000);
    uint32_t ecx = ctx.ecx;
    for (uint32_t i = 0; table && i < entries && mem::IsCommitted(table + i * 6 + 4); i++) {
        uint32_t o = kernel::R32(table + i * 6);
        if (o < 0x400000 || !mem::IsCommitted(o) || !mem::Spans(o, 0x114) || int32_t(kernel::R32(o + 8)) < 0) continue;
        switch (ClassOf(o)) {
            case 0x4E28364F:  // Slayer
            case 0x127243E5:  // Mainliner
            case 0x285A9A1F:  // Burrower
            case 0x137B74CF:  // InfernaBurrower
            case 0x26EB0742:  // Wretch
            case 0xDB1BE225:  // CartWheeler
            case 0xE2EBCB51:  // Fester
                break;
            case 0x0E15C87E:  // Unspeakable NPC: the people of a level, friend and foe
                if (!people) continue;
                break;
            default:
                continue;
        }
        ctx.ecx = o;
        kernel::CallGuest(ctx, 0x1849B0, {});  // (coop.cpp kObjectEnd: this = engine object)
        if (++ended <= 40 || ended % 50 == 0) LOGR("ghost: peace: a creature is taken out of the level (%d so far)", ended);
    }
    ctx.ecx = ecx;
}

// tests: the second of the route Player 1 is being walked along (-1: none), for aids that go by the route's clock
double GhostRouteSeconds() { return g_state.started ? double(g_state.te) : -1.0; }

// once a frame, from coop.cpp's Frame
void GhostFrame(X86Context& ctx) {
    Peace(ctx);
    static const bool wanted = std::getenv("S2_TEST_GHOST") != nullptr;
    if (!wanted || !Load()) return;
    State& s = g_state;
    double now = Now();
    input::Pad p;
    auto hand_over = [&](bool driving) {
        std::lock_guard<std::mutex> lock(g_lock);
        g_pad = p;
        g_driving = driving;
    };
    if (!g_player || !g_player_object || !mem::Spans(g_player_object, 0x114) || s.route >= g_routes.size()) {
        hand_over(false);
        return;
    }
    const Route& r = g_routes[s.route];
    auto over = [&](const char* why) {
        LOGR("ghost: route %zu is over after %.0f s of it (%s): Player 1 was %.2f m from it on average, %.2f m at most, put back %d times; %d uses (%d of them he did not get), %d jumps", s.route + 1,
             s.te, why, s.err_n ? s.err_sum / double(s.err_n) : 0.0, s.err_most, s.puts, s.uses, s.failed, s.jumps);
        State next;
        next.route = s.route + 1;
        s = next;
        hand_over(false);
    };
    float me[3];
    for (int i = 0; i < 3; i++) me[i] = ReadF(g_player_object + kPosition + i * 4);
    bool held = g_one_view || g_paused_now || g_stopped_now;
    if (!s.started) {
        const Row& w = r.rows[0];
        float d = std::sqrt((me[0] - w.x) * (me[0] - w.x) + (me[1] - w.y) * (me[1] - w.y) + (me[2] - w.z) * (me[2] - w.z));
        if (d > 1.5f || held) {
            hand_over(false);
            return;
        }
        s.started = true, s.body = g_player_object, s.te = 0, s.last = now, s.at = 0, s.said_at = now;
        LOGR("ghost: Player 1 is %.2f m from the first place of route %zu: it begins", d, s.route + 1);
        if (r.from > 0) {
            float at[3], facing;
            s.te = std::min(r.from, r.rows.back().t - 1.0f);
            while (s.at + 1 < r.rows.size() && r.rows[s.at + 1].t <= s.te) s.at++;
            Place(r, s.te, at, &facing);
            Put(ctx, at, facing);
            for (int i = 0; i < 3; i++) me[i] = at[i];
            LOGR("ghost: Player 1 is put %.0f s into the route, at %.2f %.2f %.2f", s.te, at[0], at[1], at[2]);
            if (std::getenv("S2_TEST_GHOST_PAIR")) g_teleport2 = true;  // (and Player 2 with him)
        }
    }
    if (s.body != g_player_object) {
        over("Player 1 was made anew: a load or another part of the level");
        return;
    }
    double dt = std::clamp(now - s.last, 0.0, 0.1);
    s.last = now;
    // The rows the person spent in a scene or in the pause menu: the clock waits there while this game plays its own
    // scene, and passes over them once it does not (a second is given for the scene to begin).
    if (r.rows[s.at].held) {
        if (s.held_since < 0) s.held_since = now;
        if (!held && now - s.held_since > 1.0) {
            size_t to = s.at;
            while (to + 1 < r.rows.size() && r.rows[to].held) to++;
            LOGR("ghost: %.1f s: the person's %.0f s in a scene or the pause menu are passed over", s.te, r.rows[to].t - r.rows[s.at].t);
            s.at = to, s.te = r.rows[to].t, s.held_since = -1;
        }
    } else {
        s.held_since = -1;
        if (!held && !s.use) s.te += dt;  // (the clock waits while he is trying to get a thing the person used)
    }
    uint32_t using_now = Named(g_player, 0x33E), using_class = using_now ? ClassOf(using_now) : 0;
    // what the person did on the rows the clock has passed
    while (s.at + 1 < r.rows.size() && r.rows[s.at + 1].t <= s.te) {
        const Row& a = r.rows[s.at];
        const Row& b = r.rows[s.at + 1];
        s.at++;
        if ((b.state & 0x100) && !(a.state & 0x100)) {  // (state 8, Jump, begins)
            s.jump_until = now + 0.6, s.jump_on = false, s.jumps++;
            // A jump that takes hold of a ledge was a running jump: he is left to run into it as he is, when he is
            // about where the person was. (A put stops him dead, and a jump from a stand does not reach the ledge:
            // up to run c3 he was put here, never got hold of the ledge, and was lifted onto it by the next put.)
            for (size_t k = s.at; k < r.rows.size() && r.rows[k].t < b.t + 1.5f; k++)
                if (r.rows[k].use == kLedge) {
                    const float off = std::sqrt((me[0] - b.x) * (me[0] - b.x) + (me[2] - b.z) * (me[2] - b.z));
                    if (off > 0.6f) {
                        float at[3] = {b.x, b.y, b.z};
                        Put(ctx, at, b.facing);
                        for (int i = 0; i < 3; i++) me[i] = at[i];
                    }
                    LOGR("ghost: %.1f s: the person's jump onto a ledge (from %.2f %.2f %.2f facing %.0f): Player 1 is %.2f m from there%s, and jumps", b.t, b.x, b.y, b.z, b.facing, off,
                         off > 0.6f ? ": he is put there, so it is a jump from a stand" : "");
                    break;
                }
        }
        if (b.use && b.use != a.use) {
            s.uses++;
            if (using_class == b.use) {
                LOGR("ghost: %.1f s: the person used an object of class %08X here, and Player 1 is using one", b.t, b.use);
            } else {
                // The person's press. On the ground Player 1 is put where the game had the person as his use began,
                // facing as he faced. Out of a jump (a ledge) he is left in the air, where the person pressed. Then
                // the button for a moment every 0.3 s until he has the thing (below), and the clock waits.
                const bool in_air = (a.state & 0x300) != 0;
                s.use = b.use, s.use_row = s.at, s.use_since = now, s.use_tap = -10, s.use_taps = 0, s.use_put = !in_air, s.use_put_at = now;
                if (!in_air) {
                    float at[3] = {b.x, b.y, b.z};
                    Put(ctx, at, b.facing);
                    for (int i = 0; i < 3; i++) me[i] = at[i];
                }
                LOGR("ghost: %.1f s: the person used an object of class %08X here%s: Player 1 %s (%.2f %.2f %.2f facing %.0f), and presses %s until he has it", b.t, b.use,
                     in_air ? " out of a jump" : "", in_air ? "is left in the air; the person was at" : "is put where the person was", b.x, b.y, b.z, b.facing, b.use == kLedge ? "A" : "X");
                break;
            }
        }
    }
    if (s.use) {  // he is trying to get a thing the person used
        const Row& b = r.rows[s.use_row];
        const uint32_t st = kernel::R32(g_player + 0xBC);
        const bool ledge = s.use == kLedge;
        if (using_class == s.use) {
            LOGR("ghost: %.1f s: Player 1 has the object of class %08X the person used, %.2f s and %d presses after he came to it (he is at %.2f %.2f %.2f)", b.t, s.use,
                 now - s.use_since, s.use_taps, me[0], me[1], me[2]);
            s.use = 0;
        } else if (now - s.use_since > 3.5) {
            LOGR("ghost: %.1f s: Player 1 did not get the object of class %08X the person used: %d presses in 3.5 s (he is at %.2f %.2f %.2f, states %08X)", b.t, s.use, s.use_taps, me[0],
                 me[1], me[2], st);
            s.use = 0, s.failed++;
        } else {
            // Out of a jump: by the game's table of states (0x371220) a use, Interact 21, may not begin while Jump 8
            // or Fall 9 is on, so the button is for when he has come down, below the ledge. Only if that has not
            // given him the ledge after a second and a half is he put where the game had the person as his use began.
            if (!s.use_put && now - s.use_since > 1.5) {
                float at[3] = {b.x, b.y, b.z};
                Put(ctx, at, b.facing);
                for (int i = 0; i < 3; i++) me[i] = at[i];
                s.use_put = true, s.use_put_at = now;
                LOGR("ghost: %.1f s: the ledge did not take him where his jump came down (%d presses): Player 1 is put at %.2f %.2f %.2f facing %.0f and presses A there", b.t, s.use_taps,
                     b.x, b.y, b.z, b.facing);
            }
            // (not in the air; and after such a put he is given a moment to stand)
            const bool ready = !(st & 0x300) && (!ledge || !s.use_put || now - s.use_put_at > 0.4);
            if (ready && now - s.use_tap > 0.3) s.use_tap = now, s.use_taps++;
        }
    }
    if (s.at + 1 >= r.rows.size()) {
        over("its end");
        return;
    }
    float here[3], ahead[3], facing = 0;
    Place(r, s.te, here, &facing);
    Place(r, s.te + 0.25, ahead);
    float err = std::sqrt((me[0] - here[0]) * (me[0] - here[0]) + (me[1] - here[1]) * (me[1] - here[1]) + (me[2] - here[2]) * (me[2] - here[2]));
    bool busy = using_class != 0 || s.use != 0;  // (on a door, a ledge, a ladder: the game moves him)
    if (!held && !r.rows[s.at].held) {
        s.err_sum += err, s.err_n++, s.err_most = std::max(s.err_most, err);
        // left behind: something is in his way that was not in the person's
        if (err > 2.0f && !busy) {
            if (s.behind_since < 0) s.behind_since = now;
        } else s.behind_since = -1;
        if (err > 6.0f || (s.behind_since >= 0 && now - s.behind_since > 0.7)) {
            Put(ctx, here, facing);
            s.puts++, s.behind_since = -1;
            LOGR("ghost: %.1f s: Player 1 was %.1f m from the route: put back on it (%d times so far)", s.te, err, s.puts);
            // (S2_TEST_GHOST_PAIR=1: Player 2 goes with him. A put is this test's doing, not something a player
            // does, and a partner left behind by one says nothing about its following.)
            // (S2_TEST_GHOST_PAIR=2: only at the route's "@" put, so that what the partner does by itself after it
            // is not undone by the test.)
            static const bool pair = std::getenv("S2_TEST_GHOST_PAIR") && std::atoi(std::getenv("S2_TEST_GHOST_PAIR")) == 1;
            if (pair) g_teleport2 = true;
            for (int i = 0; i < 3; i++) me[i] = here[i];
        }
    }
    // his controller
    p.connected = true;
    uint32_t cam = kernel::R32(kGameCamera);
    bool ladder = (kernel::R32(g_player + 0xBC) >> 26 & 1) != 0;
    if (!held && ladder) {
        float up[3];
        Place(r, s.te + 0.5, up);
        p.ly = up[1] > me[1] + 0.1f ? 32767 : up[1] < me[1] - 0.1f ? -32767 : 0;
    } else if (!held && cam && mem::Spans(cam, 0x114)) {
        float bx = ReadF(cam + kMatrix + 0x20), bz = ReadF(cam + kMatrix + 0x28);  // (a camera's third row points back)
        float fx = -bx, fz = -bz, f = std::sqrt(fx * fx + fz * fz);
        if (f > 1e-3f) {
            fx /= f, fz /= f;
            float rx = -fz, rz = fx;  // the view's right
            float dx = ahead[0] - me[0], dz = ahead[2] - me[2], d = std::sqrt(dx * dx + dz * dz);
            // (the game knows two speeds: the stick up to 0.7 of its way walks, 1.6 m/s, from 0.85 it runs, 5.6 m/s,
            // and under 0.3 it does nothing: companion.cpp, the calibration. The route a quarter second from now is
            // 1.4 m off when the person ran and 0.4 m when he walked. Over an edge the person dropped from, the place
            // is right below: he keeps walking until he is over it.)
            bool below = std::fabs(ahead[1] - me[1]) > 1.0f;
            if (d > (below ? 0.03f : 0.12f)) {
                float speed = d > 0.8f ? 1.0f : 0.6f;
                float side = (dx * rx + dz * rz) / d, on = (dx * fx + dz * fz) / d;
                p.lx = int16_t(std::clamp(side * speed, -1.0f, 1.0f) * 32767.0f);
                p.ly = int16_t(std::clamp(on * speed, -1.0f, 1.0f) * 32767.0f);
            }
            // he looks where the person looked (the route's facing is his body's third row, which points back too)
            float a = facing * kDeg, lx = -std::sin(a), lz = -std::cos(a);
            float turn = std::atan2(lx * rx + lz * rz, lx * fx + lz * fz);
            if (std::fabs(turn) > 6.0f * kDeg) {
                float k = 0.42f + 0.58f * std::min(1.0f, std::fabs(turn) / (60.0f * kDeg));
                p.rx = int16_t((turn < 0 ? -k : k) * 32767.0f);
            }
        }
    }
    if (now < s.a_until) p.analog[0] = 255;
    if (now < s.jump_until) {
        // a jump of the person's: the button until the jump has begun, and a moment more. (Not while he is landing:
        // by the table of states a jump may not begin then, and the game wants the button to go down, not to be down.)
        const uint32_t st = kernel::R32(g_player + 0xBC);
        if ((st & 0x100) && !s.jump_on) s.jump_on = true, s.jump_until = std::min(s.jump_until, now + 0.15);
        if (s.jump_on || !(st & 0x1000)) p.analog[0] = 255;
    }
    if (now < s.x_until) p.analog[2] = 255;
    if (s.use && now - s.use_tap < 0.15) p.analog[s.use == kLedge ? 0 : 2] = 255;  // (a ledge is taken with the jump button)
    {   // S2_TEST_GHOST_CROUCH=<from>-<to>[,<from>-<to>...]: between those seconds of the route he crouches (a route
        // does not record it). The game's Crouch is on while the left stick's button is held (xbox\NOTES.md,
        // "Crouching"), so it is held for the whole of each span.
        static const std::vector<std::pair<float, float>> spans = [] {
            std::vector<std::pair<float, float>> v;
            const char* e = std::getenv("S2_TEST_GHOST_CROUCH");
            for (const char* q = e; q && *q;) {
                float a = 0, b = 0;
                if (std::sscanf(q, "%f-%f", &a, &b) == 2 && b > a) v.push_back({a, b});
                q = std::strchr(q, ',');
                if (q) q++;
            }
            return v;
        }();
        bool want = false;
        for (const auto& sp : spans) want = want || (s.te >= sp.first && s.te < sp.second);
        if (want && !held) p.buttons |= 64;
        if (!spans.empty() && now - s.crouch_at > 1.0) {
            const uint32_t states = kernel::R32(g_player + 0xC0) & 0xC;
            float went = 0;
            for (int i = 0; i < 3; i++) went += (me[i] - s.crouch_was[i]) * (me[i] - s.crouch_was[i]);
            went = s.crouch_have ? std::sqrt(went) / float(now - s.crouch_at) : 0.0f;
            if (want || states)
                LOGR("ghost: %.1f s: the left stick's button is %s; Player 1's crouch states are %X; he goes %.2f m/s", s.te, want && !held ? "held" : "not held", states, went);
            s.crouch_at = now, s.crouch_have = true;
            for (int i = 0; i < 3; i++) s.crouch_was[i] = me[i];
        }
    }
    if (now - s.said_at >= 10.0) {
        s.said_at = now;
        LOGR("ghost: %.0f s of %.0f on route %zu; Player 1 is %.2f m from it (%.2f on average, %.2f at most); put back %d times", s.te, r.rows.back().t, s.route + 1, err,
             s.err_n ? s.err_sum / double(s.err_n) : 0.0, s.err_most, s.puts);
    }
    hand_over(true);
}

// Controller 1 as the game polls it (pad.cpp): the route's presses take the sticks, A, X and the left stick's button
// (the crouch) while a route is walked
void GhostPad(input::Pad& p) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (!g_driving) return;
    p.lx = g_pad.lx, p.ly = g_pad.ly, p.rx = g_pad.rx, p.ry = g_pad.ry;
    if (g_pad.analog[0]) p.analog[0] = 255;
    if (g_pad.analog[2]) p.analog[2] = 255;
    p.buttons |= g_pad.buttons & 64;
}
}  // namespace game_coop
