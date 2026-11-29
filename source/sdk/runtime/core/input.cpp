// controllers through SDL: Xbox, PlayStation and Switch pads read into the console controller's report
#include "core/input.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <mutex>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "app/app.h"
#include "core/log.h"

namespace input {

namespace {

// a controller takes the lowest free port when it is plugged in and keeps it until it is unplugged
std::mutex g_lock;
bool g_sdl = false;
SDL_Gamepad* g_pads[4] = {};

void AddPad(SDL_JoystickID id) {
    for (SDL_Gamepad* pad : g_pads)
        if (pad && SDL_GetGamepadID(pad) == id) return;
    SDL_Gamepad** slot = std::find(std::begin(g_pads), std::end(g_pads), nullptr);
    if (slot == std::end(g_pads)) return;
    *slot = SDL_OpenGamepad(id);
    const char* name = *slot ? SDL_GetGamepadName(*slot) : SDL_GetError();
    LOGI("input: controller %d %s: %s", int(slot - g_pads) + 1, *slot ? "plugged in" : "failed to open", name ? name : "");
}

void RemovePad(SDL_JoystickID id) {
    for (int i = 0; i < 4; i++) {
        if (!g_pads[i] || SDL_GetGamepadID(g_pads[i]) != id) continue;
        SDL_CloseGamepad(g_pads[i]);
        g_pads[i] = nullptr;
        LOGI("input: controller %d unplugged", i + 1);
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
    for (int i = 0; i < most; i++) {
        SDL_VirtualJoystickDesc d;
        SDL_INIT_INTERFACE(&d);
        d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        d.naxes = SDL_GAMEPAD_AXIS_COUNT;
        d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        static char names[4][32];  // (SDL keeps the pointer)
        char* name = names[i & 3];
        std::snprintf(name, 32, "Test controller %d", i + 1);
        d.name = name;
        SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
        SDL_Joystick* joy = id ? SDL_OpenJoystick(id) : nullptr;
        g_test_pads.push_back(joy);
        LOGI("input: test: %s %s", name, joy ? "made" : SDL_GetError());
    }
}
void PressTestPads() {
    if (g_test_pads.empty()) return;
    double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_test_start).count();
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
    if (!g_menus_pick || (g_pads[0] && Used(g_pads[0]))) return;
    for (int i = 1; i < 4; i++)
        if (g_pads[i] && Used(g_pads[i])) {
            std::swap(g_pads[0], g_pads[i]);
            const char* name = SDL_GetGamepadName(g_pads[0]);
            LOGI("input: controller %d is used in the menus: it is controller 1 now (%s), controller 1 is %d", i + 1, name ? name : "", i + 1);
            return;
        }
}

// once a millisecond at most, however many ports and threads read
void UpdatePads() {
    static uint64_t last = 0;
    uint64_t now = SDL_GetTicks();
    if (!g_sdl || now == last) return;
    last = now;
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
    // WGI reads the triggers apart and HIDAPI takes PlayStation and Switch pads. Reads come from the guest's threads,
    // so SDL's own thread takes the device notices.
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
    SDL_SetHint(SDL_HINT_XINPUT_ENABLED, "0");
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
}

Pad Poll(int port) {
    Pad p;
    {
        std::lock_guard lock(g_lock);
        UpdatePads();
        if (port == 0) PickFirst();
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
    if (app::kGame.pad) app::kGame.pad(port, p);
    if (!g_test_pads.empty() && port >= 0 && port < 4) {  // (tests: what the title is handed for each port, when it changes)
        static uint32_t before[4] = {};
        uint32_t now = uint32_t(p.buttons) | (p.analog[0] ? 0x100u : 0) | (p.analog[1] ? 0x200u : 0) | (p.analog[2] ? 0x400u : 0) | (p.analog[3] ? 0x800u : 0) | (p.connected ? 0x10000u : 0);
        if (now != before[port]) LOGI("input: test: port %d hands the game buttons %05X (was %05X)", port, now, before[port]);
        before[port] = now;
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
    std::lock_guard lock(g_lock);
    if (port >= 0 && port < 4 && g_pads[port]) SDL_RumbleGamepad(g_pads[port], left, right, 0);
}

}  // namespace input
