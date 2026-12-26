// controllers through SDL: Xbox, PlayStation and Switch pads read into the console controller's report
#include "core/input.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "app/app.h"
#include "core/log.h"
#include "core/padsource.h"

namespace input {

namespace {

// a controller takes the lowest free port when it is plugged in and keeps it until it is unplugged
std::mutex g_lock;
bool g_sdl = false;
SDL_Gamepad* g_pads[4] = {};
// [local change, The Suffering: Ties That Bind] where each port's controller is (padsource.h): the owner's own come
// before one that Parsec or the like made for a friend far away (the ports below, Arrange and PickFirst)
Source g_source[4] = {};
bool Left(SDL_Gamepad* pad);
const char* ReadThrough(SDL_Gamepad* pad);
bool Remote(int port) { return g_pads[port] && g_source[port] == Source::Remote; }
// (cannot tell: as before; a real controller is not read while a test has its own)
bool Nearby(int port) { return g_pads[port] && g_source[port] != Source::Remote && !Left(g_pads[port]); }
void SwapPorts(int a, int b) {
    std::swap(g_pads[a], g_pads[b]);
    std::swap(g_source[a], g_source[b]);
}
// tests: S2_TEST_REMOTE="2[,3]" takes those test controllers (by their number, S2_TEST_VPADS) for made ones;
// S2_NO_LOCAL_FIRST=1: no controller is put before another for where it is (as version 76)
bool TestRemote(SDL_Gamepad* pad);
bool LocalFirst() {
    static const bool off = std::getenv("S2_NO_LOCAL_FIRST") != nullptr;
    return !off;
}

// [local change, The Suffering: Ties That Bind] A controller that comes back takes the port it had. Two wireless
// controllers that both went to sleep and were woken in the other order came back as each other's player (the test
// of 2026-11-30, S2_TEST_UNPLUG: the first one back took the lowest free port). Each port remembers who left it:
// maker and product numbers, name, serial number and device path. One that comes back goes to the free port that
// knows it best (the same serial number, else the same path, else the same maker, product and name); one that no
// free port knows takes the lowest free port, as before. Two alike in everything cannot be told apart: as before.
// S2_NO_PORT_MEMORY=1: as before (for a before test).
struct Who {
    bool known = false;
    uint16_t vendor = 0, product = 0;
    std::string name, serial, path;
};
Who g_left[4];
Who WhoIs(SDL_JoystickID id) {
    Who w;
    w.known = true;
    w.vendor = SDL_GetJoystickVendorForID(id);
    w.product = SDL_GetJoystickProductForID(id);
    const char* name = SDL_GetGamepadNameForID(id);
    const char* path = SDL_GetGamepadPathForID(id);
    w.name = name ? name : "";
    w.path = path ? path : "";
    return w;
}
int Alike(const Who& left, const Who& now) {
    if (!left.known || left.vendor != now.vendor || left.product != now.product || left.name != now.name) return 0;
    if (!left.serial.empty() && left.serial == now.serial) return 3;
    if (!left.path.empty() && left.path == now.path) return 2;
    return 1;
}

void AddPad(SDL_JoystickID id) {
    for (SDL_Gamepad* pad : g_pads)
        if (pad && SDL_GetGamepadID(pad) == id) return;
    SDL_Gamepad** slot = std::find(std::begin(g_pads), std::end(g_pads), nullptr);
    if (slot == std::end(g_pads)) return;
    static const bool no_memory = std::getenv("S2_NO_PORT_MEMORY") != nullptr;
    if (!no_memory) {
        Who now = WhoIs(id);
        if (SDL_Gamepad* probe = SDL_OpenGamepad(id)) {  // (the serial number is only known of an open one)
            const char* serial = SDL_GetGamepadSerial(probe);
            now.serial = serial ? serial : "";
            SDL_CloseGamepad(probe);
        }
        int best = 0, at = -1;
        for (int i = 0; i < 4; i++) {
            int a = g_pads[i] ? 0 : Alike(g_left[i], now);
            if (a > best) best = a, at = i;
        }
        if (at >= 0 && &g_pads[at] != slot) {
            LOGI("input: the controller that comes in (%s) had port %d before: it takes it again, not the lowest free one (%d)", now.name.c_str(), at + 1,
                 int(slot - g_pads) + 1);
            slot = &g_pads[at];
        }
    }
    *slot = SDL_OpenGamepad(id);
    const char* name = *slot ? SDL_GetGamepadName(*slot) : SDL_GetError();
    LOGI("input: controller %d %s: %s", int(slot - g_pads) + 1, *slot ? "plugged in" : "failed to open", name ? name : "");
    if (!*slot) return;
    std::string why;
    Source& s = g_source[slot - g_pads];
    s = PadSource(SDL_GetGamepadVendor(*slot), SDL_GetGamepadProduct(*slot), &why);
    if (TestRemote(*slot)) {
        s = Source::Remote;
        why = "S2_TEST_REMOTE";
    }
    const char* serial = SDL_GetGamepadSerial(*slot);
    LOGI("input: controller %d: %s (%s; SDL type %d, connection %d, serial %s)", int(slot - g_pads) + 1, SourceName(s), why.c_str(),
         int(SDL_GetGamepadType(*slot)), int(SDL_GetGamepadConnectionState(*slot)), serial ? serial : "none");
    const char* path = SDL_GetGamepadPath(*slot);
    LOGI("input: controller %d is read through %s (path %s)", int(slot - g_pads) + 1, ReadThrough(*slot), path ? path : "none");
}

void RemovePad(SDL_JoystickID id) {
    for (int i = 0; i < 4; i++) {
        if (!g_pads[i] || SDL_GetGamepadID(g_pads[i]) != id) continue;
        {   // who leaves this port (see AddPad)
            Who& w = g_left[i];
            w.known = true;
            w.vendor = SDL_GetGamepadVendor(g_pads[i]);
            w.product = SDL_GetGamepadProduct(g_pads[i]);
            const char* name = SDL_GetGamepadName(g_pads[i]);
            const char* serial = SDL_GetGamepadSerial(g_pads[i]);
            const char* path = SDL_GetGamepadPath(g_pads[i]);
            w.name = name ? name : "";
            w.serial = serial ? serial : "";
            w.path = path ? path : "";
        }
        SDL_CloseGamepad(g_pads[i]);
        g_pads[i] = nullptr;
        g_source[i] = Source::Unknown;
        LOGI("input: controller %d unplugged", i + 1);
    }
}

// [local change, The Suffering: Ties That Bind] The owner's own controller is controller 1. Parsec's controller for
// the friend was found before the owner's (their sessions 24 to 32 of 2026-11-28: "Xbox 360 Controller for Windows"
// on port 0, the owner's "Xbox One Game Controller" on port 1) and the menus did nothing for the owner; version 71's
// "the one used in the menus takes port 0" let the friend take it back with any press. Now, while a controller of this
// PC is plugged in, a made one is never on port 0 in the front end: at the start, and whenever the front end is up
// (SetMenusPickFirst), the first of this PC's takes port 0 at once. In a level the ports stay as they are.
void Arrange(const char* when) {
    if (!LocalFirst() || Nearby(0)) return;
    for (int i = 1; i < 4; i++)
        if (Nearby(i)) {
            SwapPorts(0, i);
            const char* name = SDL_GetGamepadName(g_pads[0]);
            if (g_pads[i])
                LOGI("input: %s: controller %d is this PC's own (%s): it is controller 1 now, the one made for someone far away is controller %d",
                     when, i + 1, name ? name : "", i + 1);
            else
                LOGI("input: %s: controller %d is this PC's own (%s): it is controller 1 now (no controller was 1)", when, i + 1, name ? name : "");
            return;
        }
}

// [local change, The Suffering: Ties That Bind] Tests of the code below with more than one controller, where no real
// one can be pressed: S2_TEST_VPADS="<pad>,<second>,<held seconds>[,<button>][;...]" makes controllers of SDL's own
// (as many as the highest pad named, counted from 1 in the order they are made) and presses a button on them at
// those seconds of the run ("|" between presses works too): A unless named (A, B, X, Y, START, BACK, UP, DOWN, LEFT, RIGHT). They come to the game
// the way real ones do, through SDL's notices and the ports below. While they exist the real controllers plugged
// into this PC are not read at all: those are in the owner's hands for something else.
struct TestPress {
    int pad;
    double at, held;
    SDL_GamepadButton button;
};
std::vector<TestPress> g_test_presses;
std::vector<SDL_Joystick*> g_test_pads;
const auto g_test_start = std::chrono::steady_clock::now();
struct TestUnplug {
    int pad;
    double at, back;
    int done = 0;  // 1: taken away, 2: back
};
std::vector<TestUnplug> g_test_unplugs;
SDL_Joystick* MakeTestPad(int i) {
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    static char names[4][32];  // (SDL keeps the pointer)
    char* name = names[i & 3];
    std::snprintf(name, 32, "Test controller %d", i + 1);
    d.name = name;
    d.vendor_id = 0x1234;  // (numbers of their own, so that each can be known again when it comes back)
    d.product_id = uint16_t(1 + i);
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
    SDL_Joystick* joy = id ? SDL_OpenJoystick(id) : nullptr;
    LOGI("input: test: %s %s", name, joy ? "made" : SDL_GetError());
    return joy;
}
void MakeTestPads() {
    const char* v = std::getenv("S2_TEST_VPADS");
    if (!v) return;
    int most = 0;
    for (const char* c = v; c && *c; c = std::strpbrk(c, ";|") ? std::strpbrk(c, ";|") + 1 : nullptr) {  // ("|" too: tools\run.ps1 splits its -Vars at ";")
        TestPress p{0, 0, 0.2, SDL_GAMEPAD_BUTTON_SOUTH};
        char name[16] = "";
        if (std::sscanf(c, "%d,%lf,%lf,%15[A-Z]", &p.pad, &p.at, &p.held, name) < 2 || p.pad < 1 || p.pad > 4) continue;
        static const struct {
            const char* name;
            SDL_GamepadButton button;
        } kNames[] = {{"A", SDL_GAMEPAD_BUTTON_SOUTH},      {"B", SDL_GAMEPAD_BUTTON_EAST},        {"X", SDL_GAMEPAD_BUTTON_WEST},
                      {"Y", SDL_GAMEPAD_BUTTON_NORTH},      {"START", SDL_GAMEPAD_BUTTON_START},   {"BACK", SDL_GAMEPAD_BUTTON_BACK},
                      {"UP", SDL_GAMEPAD_BUTTON_DPAD_UP},   {"DOWN", SDL_GAMEPAD_BUTTON_DPAD_DOWN}, {"LEFT", SDL_GAMEPAD_BUTTON_DPAD_LEFT},
                      {"RIGHT", SDL_GAMEPAD_BUTTON_DPAD_RIGHT}};
        for (const auto& k : kNames)
            if (!std::strcmp(name, k.name)) p.button = k.button;
        g_test_presses.push_back(p);
        most = std::max(most, p.pad);
    }
    for (int i = 0; i < most; i++) g_test_pads.push_back(MakeTestPad(i));
    // S2_TEST_UNPLUG="<pad>,<second>,<second it is back>[|...]": that test controller is taken away at the first
    // second and plugged in again at the other (0: never), as a controller that is unplugged or goes to sleep
    for (const char* c = std::getenv("S2_TEST_UNPLUG"); c && *c; c = std::strpbrk(c, ";|") ? std::strpbrk(c, ";|") + 1 : nullptr) {
        TestUnplug u{0, 0, 0};
        if (std::sscanf(c, "%d,%lf,%lf", &u.pad, &u.at, &u.back) >= 2 && u.pad >= 1 && u.pad <= most) g_test_unplugs.push_back(u);
    }
}
void PressTestPads() {
    if (g_test_pads.empty()) return;
    double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_test_start).count();
    for (TestUnplug& u : g_test_unplugs) {
        SDL_Joystick*& joy = g_test_pads[u.pad - 1];
        if (u.done == 0 && t >= u.at && joy) {
            SDL_JoystickID id = SDL_GetJoystickID(joy);
            SDL_CloseJoystick(joy);
            SDL_DetachVirtualJoystick(id);
            joy = nullptr;
            u.done = 1;
            LOGI("input: test: test controller %d is taken away", u.pad);
        } else if (u.done == 1 && u.back > 0 && t >= u.back) {
            joy = MakeTestPad(u.pad - 1);
            u.done = 2;
            LOGI("input: test: test controller %d is plugged in again", u.pad);
        }
    }
    for (size_t i = 0; i < g_test_pads.size(); i++) {
        if (!g_test_pads[i]) continue;
        bool down[SDL_GAMEPAD_BUTTON_COUNT] = {};
        for (const TestPress& p : g_test_presses)
            if (p.pad == int(i) + 1 && t >= p.at && t < p.at + p.held) down[p.button] = true;
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; b++) SDL_SetJoystickVirtualButton(g_test_pads[i], b, down[b]);
    }
}
// (a real controller while a test's own exist: not read)
bool Left(SDL_Gamepad* pad) { return !g_test_pads.empty() && !SDL_IsJoystickVirtual(SDL_GetGamepadID(pad)); }
// (S2_TEST_REMOTE: by the order the test's controllers were made, not by name: SDL gives them all the first one's)
bool TestRemote(SDL_Gamepad* pad) {
    const char* v = std::getenv("S2_TEST_REMOTE");
    if (!v) return false;
    for (size_t i = 0; i < g_test_pads.size(); i++)
        if (g_test_pads[i] && SDL_GetJoystickID(g_test_pads[i]) == SDL_GetGamepadID(pad))
            for (const char* c = v; *c; c++)
                if (*c - '0' == int(i) + 1) return true;
    return false;
}

// [local change, The Suffering: Ties That Bind] The ports are given in the order the controllers were found, which
// is not the order Windows numbers them in: with an Xbox 360 and an Xbox One controller plugged in, the owner's
// presses on his own (Windows' first) reached port 1, and the title and the main menu did nothing (2026-11-28,
// version 70). While the game is in its menus (SetMenusPickFirst), the controller that is used takes port 0.
bool g_menus_pick = false;
bool Used(SDL_Gamepad* pad) {
    if (Left(pad)) return false;
    for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; b++)
        if (SDL_GetGamepadButton(pad, SDL_GamepadButton(b))) return true;
    for (SDL_GamepadAxis a : {SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY})
        if (std::abs(int(SDL_GetGamepadAxis(pad, a))) > 20000) return true;
    return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000 || SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000;
}
void PickFirst() {
    if (!g_menus_pick) return;
    Arrange("in the menus");
    if (g_pads[0] && Used(g_pads[0])) return;
    // (a made controller takes port 0 only while none of this PC's is plugged in)
    bool nearby = LocalFirst() && (Nearby(0) || Nearby(1) || Nearby(2) || Nearby(3));
    for (int i = 1; i < 4; i++)
        if (g_pads[i] && !(nearby && Remote(i)) && Used(g_pads[i])) {
            SwapPorts(0, i);
            const char* name = SDL_GetGamepadName(g_pads[0]);
            LOGI("input: controller %d is used in the menus: it is controller 1 now (%s), controller 1 is %d", i + 1, name ? name : "", i + 1);
            return;
        }
}

// [local change, The Suffering: Ties That Bind] the log says whenever the game's window goes behind another or comes
// back in front, and for each port what its controller is read through: through XInput or HIDAPI it keeps working
// behind another window, through Windows.Gaming.Input (WGI) it hands the game nothing until the window is in front
const char* ReadThrough(SDL_Gamepad* pad) {
    const char* path = SDL_GetGamepadPath(pad);
    if (SDL_IsJoystickVirtual(SDL_GetGamepadID(pad))) return "SDL's own (a test's)";
    if (path && !std::strncmp(path, "XInput#", 7)) return "XInput (works behind another window)";
    if (path && (std::strstr(path, "hid#") || std::strstr(path, "HID#") || std::strstr(path, "\\\\?\\"))) return "HIDAPI (works behind another window)";
    return "Windows.Gaming.Input (nothing while another window is in front)";
}
void SayFront() {
    static int was = -1;
    DWORD owner = 0;
    HWND front = GetForegroundWindow();
    if (front) GetWindowThreadProcessId(front, &owner);
    int now = owner == GetCurrentProcessId() ? 1 : 0;
    if (now == was) return;
    was = now;
    char title[96] = "";
    if (!now && front) GetWindowTextA(front, title, sizeof title);
    LOGI("input: the game's window is %s%s%s", now ? "in front" : "behind another window", !now && front ? ": " : "", title);
    for (int i = 0; i < 4; i++)
        if (g_pads[i]) LOGI("input:   controller %d (%s) is read through %s", i + 1, SDL_GetGamepadName(g_pads[i]), ReadThrough(g_pads[i]));
}

// once a millisecond at most, however many ports and threads read
void UpdatePads() {
    static uint64_t last = 0;
    uint64_t now = SDL_GetTicks();
    if (!g_sdl || now == last) return;
    last = now;
    static uint64_t front_checked = 0;
    if (now - front_checked >= 250) front_checked = now, SayFront();
    PressTestPads();
    SDL_PumpEvents();
    SDL_Event e;
    while (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1) {
        if (e.type == SDL_EVENT_GAMEPAD_ADDED) AddPad(e.gdevice.which);
        else if (e.type == SDL_EVENT_GAMEPAD_REMOVED) RemovePad(e.gdevice.which);
    }
}

}  // namespace

void Init() {
    if (g_sdl) return;  // started already for the game code window
    // Xbox controllers (and the ones Parsec, Steam or ViGEm make, which are Xbox 360 controllers to Windows) are read
    // through XInput, which reads the triggers apart and keeps reading while the game's window is not the one in
    // front. HIDAPI takes PlayStation and Switch pads (read from the device itself, in front or not), and
    // Windows.Gaming.Input any other. Reads come from the guest's threads, so SDL's own thread takes the device notices.
    // [local change, The Suffering: Ties That Bind] Until version 98 every controller was read through
    // Windows.Gaming.Input (XInput off), which hands a program nothing while its window is not in front: the owner
    // plays split screen with a friend over Parsec, and whenever another window was in front the friend's controller
    // was dead (the owner's sessions 47 to 49 of 2026-12-12: START at 48.0 s did nothing, a held stick read "0 0"; the
    // record, which reads XInput itself, saw the presses). WGI still takes the controllers XInput does not know.
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
    // S2_NO_XINPUT=1: as before version 98 (for a before test)
    SDL_SetHint(SDL_HINT_XINPUT_ENABLED, std::getenv("S2_NO_XINPUT") ? "0" : "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        LOGE("input: SDL failed to start, no controllers: %s", SDL_GetError());
        return;
    }
    int v = SDL_GetVersion();
    LOGI("input: SDL %d.%d.%d", SDL_VERSIONNUM_MAJOR(v), SDL_VERSIONNUM_MINOR(v), SDL_VERSIONNUM_MICRO(v));
    std::lock_guard lock(g_lock);
    g_sdl = true;
    MakeTestPads();
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        for (int i = 0; i < count; i++) AddPad(ids[i]);
        SDL_free(ids);
    }
    Arrange("at the start");
}

Pad PollRaw(int port, bool pick);
Pad PollRaw(int port) { return PollRaw(port, false); }
Pad PollRaw(int port, bool pick) {
    Pad p;
    {
        std::lock_guard lock(g_lock);
        UpdatePads();
        if (port == 0 && pick) PickFirst();
        SDL_Gamepad* pad = port >= 0 && port < 4 ? g_pads[port] : nullptr;
        if (pad && Left(pad)) {
            p.connected = true;  // (a real controller during a test with its own: plugged in, at rest)
        } else if (pad) {
            p.connected = true;
            constexpr SDL_GamepadButton kButtons[] = {
                SDL_GAMEPAD_BUTTON_DPAD_UP,   SDL_GAMEPAD_BUTTON_DPAD_DOWN,  SDL_GAMEPAD_BUTTON_DPAD_LEFT,
                SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_START,     SDL_GAMEPAD_BUTTON_BACK,
                SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK};
            for (int i = 0; i < 8; i++) p.buttons |= uint16_t(SDL_GetGamepadButton(pad, kButtons[i]) << i);
            // A B X Y black white
            constexpr SDL_GamepadButton kAnalog[] = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
                                                     SDL_GAMEPAD_BUTTON_WEST,  SDL_GAMEPAD_BUTTON_NORTH,
                                                     SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER};
            for (int i = 0; i < 6; i++) p.analog[i] = SDL_GetGamepadButton(pad, kAnalog[i]) ? 0xFF : 0;
            auto axis = [&](SDL_GamepadAxis a) { return int(SDL_GetGamepadAxis(pad, a)); };
            // 0 to 32767 into 0 to 255
            p.analog[6] = uint8_t(std::max(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), 0) >> 7);
            p.analog[7] = uint8_t(std::max(axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), 0) >> 7);
            // SDL's sticks have y down
            // not plain negation: -32768 has no positive
            p.lx = int16_t(axis(SDL_GAMEPAD_AXIS_LEFTX));
            p.ly = int16_t(-1 - axis(SDL_GAMEPAD_AXIS_LEFTY));
            p.rx = int16_t(axis(SDL_GAMEPAD_AXIS_RIGHTX));
            p.ry = int16_t(-1 - axis(SDL_GAMEPAD_AXIS_RIGHTY));
        }
    }
    return p;
}

Pad Poll(int port) {
    Pad p = PollRaw(port, true);
    if (app::kGame.pad) app::kGame.pad(port, p);
    static const bool real_test = std::getenv("S2_TEST_REAL_PADS") != nullptr;
    if ((!g_test_pads.empty() || real_test) && port >= 0 && port < 4) {  // (tests: what the title is handed for each port, when it changes)
        static uint32_t before[4] = {};
        uint32_t now = uint32_t(p.buttons) | (p.analog[0] ? 0x100u : 0) | (p.analog[1] ? 0x200u : 0) | (p.analog[2] ? 0x400u : 0) | (p.analog[3] ? 0x800u : 0) | (p.connected ? 0x10000u : 0);
        if (now != before[port]) LOGI("input: test: port %d hands the game buttons %05X (was %05X)", port, now, before[port]);
        before[port] = now;
        // (and the analog buttons, the triggers and the sticks, each time one of them changes by a real step)
        static uint8_t analog_before[4][8] = {};
        static int stick_before[4][4] = {};
        auto step = [](int v) { return v / 8192; };  // (a quarter of a stick's half: no chatter)
        int sticks[4] = {step(p.lx), step(p.ly), step(p.rx), step(p.ry)};
        bool changed = std::memcmp(sticks, stick_before[port], sizeof sticks) != 0;
        for (int i = 0; i < 8; i++) changed = changed || (p.analog[i] >> 5) != (analog_before[port][i] >> 5);
        if (changed) {
            LOGI("input: test: port %d hands the game A %u B %u X %u Y %u black %u white %u, left trigger %u right trigger %u, left stick %d %d, right stick %d %d",
                 port, p.analog[0], p.analog[1], p.analog[2], p.analog[3], p.analog[4], p.analog[5], p.analog[6], p.analog[7], p.lx, p.ly, p.rx, p.ry);
            std::memcpy(stick_before[port], sticks, sizeof sticks);
            std::memcpy(analog_before[port], p.analog, 8);
        }
    }
    return p;
}

void SetMenusPickFirst(bool on) {
    static const bool off = std::getenv("S2_NO_MENU_PICK") != nullptr;  // tests: as before version 71
    g_menus_pick = on && !off;
}
bool TestPads() { return !g_test_pads.empty(); }

uint16_t HeldOnAnyController() {
    constexpr std::pair<SDL_GamepadButton, uint16_t> kFaceButtons[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, 0x1000}, {SDL_GAMEPAD_BUTTON_EAST, 0x2000},
        {SDL_GAMEPAD_BUTTON_WEST, 0x4000},  {SDL_GAMEPAD_BUTTON_NORTH, 0x8000}};
    std::lock_guard lock(g_lock);
    UpdatePads();
    uint16_t held = 0;
    for (SDL_Gamepad* pad : g_pads)
        for (auto [button, mask] : kFaceButtons)
            if (pad && SDL_GetGamepadButton(pad, button)) held |= mask;
    return held;
}

// the motors run until set again
void Rumble(int port, uint16_t left, uint16_t right) {
    if (app::kGame.rumble) app::kGame.rumble(port, left, right);
    // [local change, The Suffering: Ties That Bind] a hidden test run (XBE_TEST_HIDDEN) never shakes a real controller:
    // it is in somebody's hands (the owner, 2026-12-22: "my controller is vibrating stop that")
    static const bool hidden = std::getenv("XBE_TEST_HIDDEN") != nullptr;
    if (hidden) {
        static bool said = false;
        if (!said && (left || right)) said = true, LOGI("input: a hidden test run: the game's rumble (port %d: %u, %u) is kept from the controllers", port, left, right);
        return;
    }
    std::lock_guard lock(g_lock);
    if (port >= 0 && port < 4 && g_pads[port]) SDL_RumbleGamepad(g_pads[port], left, right, 0);
}

}  // namespace input
