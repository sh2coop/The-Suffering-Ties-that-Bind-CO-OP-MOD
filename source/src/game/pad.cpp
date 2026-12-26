// Pad 0 from the keyboard, a script file and a command file (Windows build). Test tooling, after the Batman Begins
// port's, but timed in seconds: the runtime polls every port four times a second on its own, so poll counts are
// not frames.
//   Keyboard (while the game window has the focus): arrows = d-pad, Enter = START, Backspace = BACK,
//             Space or J = A, K = B, U = X, I = Y, O = white, P = black, W/A/S/D = left stick, Q = left trigger,
//             E = right trigger, Numpad 8/2/4/6 = right stick.
//   pad_script2.txt beside the exe: the same for a second controller on port 1 (it is plugged in when the file
//     has presses).
//   pad_script.txt beside the exe: lines "seconds buttons [seconds held]" (0.15 by default), # comments, buttons
//     joined by +: UP DOWN LEFT RIGHT START BACK A B X Y WHITE BLACK LT RT LS LSD LSL LSR RS RSD RSL RSR L3 R3.
//     Seconds count from the start of the game process.
//     A line whose word begins with "!" is a command, done once when its time comes (Commands, below): the game is
//     closed or killed, its line is cut, its window is resized or minimised: what a test of an online game needs to
//     happen at a known moment of the play. In pad_script2.txt, "!UNPLUG [seconds]" takes controller 2 away.
//   cmd beside the exe, read ten times a second and emptied: "CAPTURE" saves a frame (needs XBE_CAPTURE_DIR),
//     "PEEK address [count]" (hex) logs dwords of the game's memory, "POKES address text" writes a string there,
//     "QUIT" ends the game as closing its window does, "buttons [seconds held]" presses them from now.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "net.h"

namespace game_coop {
void Controller2(input::Pad& p);  // coop.cpp
void Controller1(input::Pad& p);  // Player 1's teleport hold
bool SecondStart();               // Player 2 is pressing START: the pause is both players'
void SecondLook(input::Pad& p);   // Player 2's own look settings, on his right stick
void RemoteLook(input::Pad& p);   // ... those of an online game's joined player, as his PC sent them
void GhostPad(input::Pad& p);     // ghost.cpp (tests): controller 1 walks a recorded route
void TestLedgePad(int port, input::Pad& p);  // S2_TEST_LEDGE (coop.cpp)
bool InLevel();                   // a level is in play
bool PausedBySecond();            // the pause menu is up and Player 2 opened it: it is his to use
bool PausedByFirst();             // ... and Player 1 opened it (or took it over): Player 2's START is not for it
bool FirstStart(bool down);       // Player 1's START at this poll; true: the game is not to see it (he takes Player 2's menu over)
input::Pad SecondRaw();
}
namespace game_record {
void Mark(const std::string& why);  // record.cpp: a full-size picture of the window now, and the game's state into the log
}
namespace game_menu {
bool PauseItemP1Only();  // Player 2 has the pause menu and its focus is on Save, Load or Quit
bool FrontEnd();         // the logo films, the title or the main menu is up
bool Typing();           // an address is being typed on the Co-op page: the keyboard's letters are letters there
}
namespace game_pad {
namespace {
struct Press { double at; std::string buttons; double len; };

const auto g_start = std::chrono::steady_clock::now();
double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count(); }

std::mutex g_lock;
Press g_live{-1, "", 0};          // the cmd file's press
std::atomic<uint64_t> g_polls{0};  // port 0 polls so far

std::vector<Press> LoadScript(const char* name = "pad_script.txt") {
    std::vector<Press> v;
    std::string path = (app::ExeDir() / name).string();
    if (FILE* f = std::fopen(path.c_str(), "r")) {
        char line[160];
        while (std::fgets(line, sizeof line, f)) {
            char b[64]; double t, len = 0.15;
            if (line[0] != '#' && std::sscanf(line, "%lf %63s %lf", &t, b, &len) >= 2) v.push_back({t, b, len});
        }
        std::fclose(f);
    }
    if (!v.empty()) LOGR("pad: %s with %zu presses", name, v.size());
    return v;
}

// Tests: a script's keys of the keyboard, "KEY_W", "KEY_SPACE", "KEY_ENTER", "KEY_BACKSPACE", "KEY_UP" (the arrows),
// "KEY_NUM8": held as a button is. They go where the real keyboard's keys go (Keyboard, below), so a hidden test,
// whose window never has the real keyboard, plays a player who has no controller. The keys of this read:
thread_local int t_keys[8];
thread_local int t_key_count = 0;
void TestKey(const std::string& name) {
    int vk = 0;
    if (name.size() == 1) vk = std::toupper(static_cast<unsigned char>(name[0]));
    else if (name == "SPACE") vk = 0x20;
    else if (name == "ENTER") vk = 0x0D;
    else if (name == "BACKSPACE") vk = 0x08;
    else if (name == "LEFT") vk = 0x25;
    else if (name == "UP") vk = 0x26;
    else if (name == "RIGHT") vk = 0x27;
    else if (name == "DOWN") vk = 0x28;
    else if (name.size() == 4 && name.rfind("NUM", 0) == 0) vk = 0x60 + (name[3] - '0');
    if (vk && t_key_count < 8) t_keys[t_key_count++] = vk;
}

void Apply(const std::string& s, input::Pad& p) {
    size_t at = 0;
    while (at <= s.size()) {
        size_t e = s.find('+', at);
        if (e == std::string::npos) e = s.size();
        std::string b = s.substr(at, e - at);
        at = e + 1;
        if (b.rfind("KEY_", 0) == 0) TestKey(b.substr(4));
        else if (b == "UP") p.buttons |= 1;
        else if (b == "DOWN") p.buttons |= 2;
        else if (b == "LEFT") p.buttons |= 4;
        else if (b == "RIGHT") p.buttons |= 8;
        else if (b == "START") p.buttons |= 16;
        else if (b == "BACK") p.buttons |= 32;
        else if (b == "L3") p.buttons |= 64;
        else if (b == "R3") p.buttons |= 128;
        else if (b == "A") p.analog[0] = 255;
        else if (b == "B") p.analog[1] = 255;
        else if (b == "X") p.analog[2] = 255;
        else if (b == "Y") p.analog[3] = 255;
        else if (b == "BLACK") p.analog[4] = 255;
        else if (b == "WHITE") p.analog[5] = 255;
        else if (b == "LT") p.analog[6] = 255;
        else if (b == "RT") p.analog[7] = 255;
        else if (b == "LS") p.ly = 32767;
        else if (b == "LSD") p.ly = -32767;
        else if (b == "LSL") p.lx = -32767;
        else if (b == "LSR") p.lx = 32767;
        else if (b == "RS") p.ry = 32767;
        else if (b == "RSD") p.ry = -32767;
        else if (b == "RSL") p.rx = -32767;
        else if (b == "RSR") p.rx = 32767;
    }
}

#ifdef _WIN32
thread_local bool g_keyboard_ours = false;  // the game has the keyboard (this read)
bool Key(int vk) {
    for (int i = 0; i < t_key_count; i++)
        if (t_keys[i] == vk) return true;  // (a test's key)
    return g_keyboard_ours && (GetAsyncKeyState(vk) & 0x8000) != 0;
}
void Keyboard(input::Pad& p) {
    g_keyboard_ours = GetForegroundWindow() == (HWND)app::Window();  // only while the game has the keyboard
    if (!g_keyboard_ours && !t_key_count) return;
    if (Key(VK_UP)) p.buttons |= 1;
    if (Key(VK_DOWN)) p.buttons |= 2;
    if (Key(VK_LEFT)) p.buttons |= 4;
    if (Key(VK_RIGHT)) p.buttons |= 8;
    if (Key(VK_RETURN)) p.buttons |= 16;
    // (while an address is typed on the Co-op page the letters are letters, and Backspace takes one away)
    const bool letters = !game_menu::Typing();
    if (Key(VK_BACK) && letters) p.buttons |= 32;
    if (Key(VK_SPACE) || (letters && Key('J'))) p.analog[0] = 255;
    if (letters && Key('K')) p.analog[1] = 255;
    if (letters && Key('U')) p.analog[2] = 255;
    if (letters && Key('I')) p.analog[3] = 255;
    if (letters && Key('P')) p.analog[4] = 255;
    if (letters && Key('O')) p.analog[5] = 255;
    if (letters && Key('Q')) p.analog[6] = 255;
    if (letters && Key('E')) p.analog[7] = 255;
    if (letters && Key('W')) p.ly = 32767;
    if (letters && Key('S')) p.ly = -32767;
    if (letters && Key('A')) p.lx = -32767;
    if (letters && Key('D')) p.lx = 32767;
    if (Key(VK_NUMPAD8)) p.ry = 32767;
    if (Key(VK_NUMPAD2)) p.ry = -32767;
    if (Key(VK_NUMPAD4)) p.rx = -32767;
    if (Key(VK_NUMPAD6)) p.rx = 32767;
}
#endif

// the cmd file, off the game's threads so it works whether or not the game reads the pad
void Watch() {
    std::string cmd = (app::ExeDir() / "cmd").string();
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        FILE* f = std::fopen(cmd.c_str(), "r");
        if (!f) continue;
        char line[160] = {}, b[64] = {}; double len = 0.15;
        bool got = std::fgets(line, sizeof line, f) && std::sscanf(line, "%63s %lf", b, &len) >= 1;
        std::fclose(f);
        if (!got) continue;
        if (FILE* w = std::fopen(cmd.c_str(), "w")) std::fclose(w);
        if (std::string(b) == "PEEK") {
            // "PEEK address [count]" in hex: that many dwords of the game's memory, into the log
            unsigned addr = 0, count = 8;
            std::sscanf(line, "%*s %x %x", &addr, &count);
            count = std::min(count, 64u);
            std::string out;
            char t[16];
            for (unsigned i = 0; i < count; i++) {
                std::snprintf(t, sizeof t, " %08X", kernel::R32(addr + i * 4));
                out += t;
            }
            LOGR("peek %08X:%s", addr, out.c_str());
        } else if (std::string(b) == "POKES") {
            // "POKES address text": the text and its terminating zero into the game's memory (a test's level name)
            unsigned addr = 0;
            int at = 0;
            if (std::sscanf(line, "%*s %x %n", &addr, &at) >= 1 && at > 0 && addr) {
                std::string text(line + at);
                while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) text.pop_back();
                std::memcpy(kernel::HostPtr(addr), text.c_str(), text.size() + 1);
                LOGR("poke %08X: \"%s\"", addr, text.c_str());
            }
        } else if (std::string(b) == "CAPTURE") {
            // (S2_CAP_RAW=<address in hex>,<bytes>[;<address>,<bytes>...]: those bytes of the game's memory as they
            // are at this moment, into raw_<address>.bin beside the exe: what a texture's memory holds against what
            // the renderer drew from it)
            if (const char* raw = std::getenv("S2_CAP_RAW")) {
                for (const char* c = raw; c && *c; c = std::strpbrk(c, ";|") ? std::strpbrk(c, ";|") + 1 : nullptr) {
                    unsigned addr = 0, bytes = 0;
                    if (std::sscanf(c, "%x,%u", &addr, &bytes) != 2 || !addr || !bytes || bytes > (64u << 20) || !mem::Spans(addr, bytes)) continue;
                    char name[64];
                    std::snprintf(name, sizeof name, "raw_%08X_%.0f.bin", addr, Now());
                    if (FILE* out = std::fopen((app::ExeDir() / name).string().c_str(), "wb")) {
                        std::fwrite(kernel::HostPtr(addr), 1, bytes, out);
                        std::fclose(out);
                        LOGR("pad: %u bytes at %08X written to %s", bytes, addr, name);
                    }
                }
            }
            gpu::g_capture = true;
            LOGR("pad: capture asked at %.1f s, %llu polls of port 0 so far", Now(), (unsigned long long)g_polls.load());
        } else if (std::string(b) == "QUIT") {
            // the game ends as it does when its player closes it (a test's games are otherwise stopped from
            // outside, which is a crash to everything that has last words: the goodbye of an online game)
            LOGR("pad: asked to end the game at %.1f s", Now());
            kernel::Shutdown(0);
        } else {
            std::lock_guard<std::mutex> lock(g_lock);
            g_live = {Now(), b, len};
        }
    }
}
}  // namespace

// GameInfo::init
// (S2_NO_CMD=1: this game leaves the cmd file alone: the second of two games started from one folder in a test)
// (S2_CAPTURE_AT=<seconds>: one CAPTURE at that time, for a game that does not read the cmd file)
void Init() {
    if (!std::getenv("S2_NO_CMD")) std::thread(Watch).detach();
    if (const char* at = std::getenv("S2_CAPTURE_AT")) {
        double when = std::atof(at);
        std::thread([when] {
            while (Now() < when) std::this_thread::sleep_for(std::chrono::milliseconds(50));
            gpu::g_capture = true;
            LOGR("pad: capture asked at %.1f s", Now());
        }).detach();
    }
}

// reads of port 0 so far: one a frame while the game runs (watchdog.cpp)
uint64_t Polls() { return g_polls.load(); }

// Tests, S2_TEST_SCRIPT_WAITS=1: a script's time leaves out the time the game stood still. Between two reads of
// controller 1 the scripts' clock goes on by a tenth of a second at most, so every press (0.15 s) is seen by at
// least one read and the presses keep their order. By the clock alone, a game that stood still for seconds never
// saw the presses of those seconds, the next ones went to the wrong menu rows and the test played something else
// (2026-12-23, on a PC with its disks almost full: the game's own file reads stood still for 5 to 15 seconds at a
// time, and three menu tests of that night were lost so). The typed keys (menu.cpp S2_KEYS) and the marks
// (record.cpp S2_TEST_MARK_AT) go by the same clock. Not counted while this game is in another's online: its own
// game stands still then by design and its controller is sent by a thread of its own.
std::atomic<double> g_script_lost{0};
double ScriptLost() { return g_script_lost.load(); }

// (S2_TEST_SCRIPT_FROM_LEVEL=1: the scripts' times count from the moment a level is first in play, not from the game's
// start: with other work on this PC a level took anything from 20 to 95 s to load, and the presses came before it.
// In a game that has joined another online: from the moment the host's level is on its screen.)
// Read by the game's thread and, in a joined game, by the thread that sends the controller.
double ScriptTime() {
    static const bool from_level = std::getenv("S2_TEST_SCRIPT_FROM_LEVEL") != nullptr;
    double now = Now() - g_script_lost.load();
    if (!from_level) return now;
    static std::atomic<double> began{-1.0};
    double b = began.load();
    if (b < 0 && (game_coop::InLevel() || (game_net::JoinPhase() == 4 && game_net::HostInLevel()))) {
        if (began.compare_exchange_strong(b, now)) b = now, LOGR("pad: the scripts' time begins");
    }
    return b < 0 ? -1 : now - b;
}

// (S2_PAD_SCRIPT=<file> names another script file than pad_script.txt)
static const std::vector<Press>& Script() {
    static const std::vector<Press> script = LoadScript(std::getenv("S2_PAD_SCRIPT") ? std::getenv("S2_PAD_SCRIPT") : "pad_script.txt");
    return script;
}

// A script's commands: "<seconds> !WORD [<seconds>]", each done once when the scripts' time reaches it.
//   !QUIT          the game ends as it does when its player closes it: it has its last words
//   !KILL          the game is gone at once, without a word: a crash, a power cut, the task manager
//   !SILENT n      this game's line is cut for n seconds (0 or nothing given: for good): nothing goes out and nothing
//                  comes in, as when the PC's internet connection drops
//   !MUTE n        ... nothing goes out;  !DEAF n: nothing comes in
//   !SPOIL         the port this game's online play uses is dead from now on: nothing sent from it arrives and
//                  nothing comes in by it, while the PC's line is fine (what a router does to a game whose
//                  conversation it has put on another outside port)
//   !WINDOW:WxH    the game's window gets that size, as when its player drags its edge or maximises it
//   !MINIMIZE      the window is minimised;  !RESTORE: it is shown again (never brought to the front)
//   !MARK:<word>   a mark: a picture of the window and the game's state in the log, named by the word (the marks of
//                  S2_TEST_MARK_AT go by the session's clock, these by the script's)
void Command(const Press& s) {
    const std::string& w = s.buttons;
    double seconds = s.len > 0.16 ? s.len : 0.0;  // (0.15 is "nothing given")
    LOGR("pad: the script's command %s at %.1f s", w.c_str(), Now());
    if (w == "!QUIT") {
        std::thread([] { kernel::Shutdown(0); }).detach();  // (not on the thread that reads the controller)
    } else if (w == "!KILL") {
        logx::Flush();
#ifdef _WIN32
        TerminateProcess(GetCurrentProcess(), 9);
#endif
    } else if (w == "!SILENT") game_net::TestCut(3, seconds);
    else if (w == "!MUTE") game_net::TestCut(1, seconds);
    else if (w == "!DEAF") game_net::TestCut(2, seconds);
    else if (w == "!SPOIL") game_net::TestSpoil();
#ifdef _WIN32
    else if (w.rfind("!WINDOW:", 0) == 0) {
        int width = 0, height = 0;
        if (std::sscanf(w.c_str() + 8, "%dx%d", &width, &height) == 2 && width >= 64 && height >= 64)
            SetWindowPos((HWND)app::Window(), nullptr, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    } else if (w == "!MINIMIZE") ShowWindowAsync((HWND)app::Window(), SW_SHOWMINNOACTIVE);
    else if (w == "!RESTORE") ShowWindowAsync((HWND)app::Window(), SW_SHOWNOACTIVATE);
    else if (w.rfind("!MARK", 0) == 0) game_record::Mark("the script's mark" + (w.size() > 6 ? " " + w.substr(6) : std::string()));
#endif
    else LOGE("pad: the script's command %s is not known", w.c_str());
}
void Commands(double t) {
    const std::vector<Press>& script = Script();
    static std::vector<std::atomic<bool>> done(script.size() + 1);
    for (size_t i = 0; i < script.size(); i++) {
        const Press& s = script[i];
        if (s.buttons.empty() || s.buttons[0] != '!' || t < s.at || done[i].exchange(true)) continue;
        Command(s);
    }
}

// What this PC's player presses besides his controller: the test script, the cmd file's press and the keyboard.
// For the game's own port 0 (Hook), and for a joined game's thread that sends the controller to the host.
void Made(input::Pad& p) {
    double t = ScriptTime();
    t_key_count = 0;
    Commands(t);
    for (const Press& s : Script())
        if (t >= s.at && t < s.at + s.len) Apply(s.buttons, p);
    t = Now();
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (g_live.at >= 0 && t >= g_live.at && t < g_live.at + g_live.len) Apply(g_live.buttons, p);
    }
#ifdef _WIN32
    Keyboard(p);
#endif
}

void Hook(int port, input::Pad& p) {
    // A hidden test run (XBE_TEST_HIDDEN, tools/run.ps1) plays its scripts and nothing else: the
    // controllers plugged into this PC are the owner's, in his hands for whatever he is doing meanwhile. (Found
    // 2026-11-27: his presses of START, A, B and Y reached a hidden test of the apartment level and paused it.)
    // (not a test that brings controllers of its own, S2_TEST_VPADS: the runtime reads those and no real one)
    // (S2_TEST_REAL_PADS=1: a hidden test that reads the real ones all the same, for a controller a program makes and
    // presses, such as a ViGEm pad in Parsec's place; input.cpp then writes what each port hands the game)
    static const bool hidden = std::getenv("XBE_TEST_HIDDEN") != nullptr && !input::TestPads() && !std::getenv("S2_TEST_REAL_PADS");
    if (hidden) {
        static bool said = false;
        if (!said && (p.buttons || p.analog[0] || p.analog[1] || p.analog[2] || p.analog[3] || p.analog[6] || p.analog[7]))
            said = true, LOGR("pad: a hidden test run: the controllers plugged into this PC are left out (a button was pressed on port %d)", port);
        p = {};
    }
    if (port == 1) {
        // a second controller for tests: pad_script2.txt beside the exe plugs one in on port 1 and plays it
        // (S2_PAD_SCRIPT2=<file> names another one: several test games from one folder, each with its own)
        static const std::vector<Press> script2 = LoadScript(std::getenv("S2_PAD_SCRIPT2") ? std::getenv("S2_PAD_SCRIPT2") : "pad_script2.txt");
        if (!script2.empty()) {
            p.connected = true;
            double t = ScriptTime();
            for (const Press& s : script2)
                if (t >= s.at && t < s.at + s.len) Apply(s.buttons, p);
            // ("<seconds> !UNPLUG [<seconds>]": from then on, for so long or for good, controller 2 is not plugged in)
            for (const Press& s : script2)
                if (s.buttons == "!UNPLUG" && t >= s.at && (s.len <= 0.16 || t < s.at + s.len)) {
                    static bool said = false;
                    if (!said) said = true, LOGR("pad: the script's command !UNPLUG: controller 2 is taken away at %.1f s", Now());
                    p = {};
                }
        }
        game_coop::TestLedgePad(1, p);
        // An online game with a player in: his controller, as it came over the link, is controller 2 (a second
        // controller of this PC is left out meanwhile), with the look settings his PC sent.
        if (game_net::RemotePad(p)) game_coop::RemoteLook(p);
        else game_coop::SecondLook(p);
        game_coop::Controller2(p);  // co-op takes Player 2's teleport hold, START and BACK for itself
        return;
    }
    if (port != 0) return;
    // In the front end (the logo films, the title, the main menu and what it opens) the controller that is used is
    // Player 1's: whoever uses the menus plays Player 1 (input.cpp SetMenusPickFirst). Once a game is under way the
    // controllers keep their players, through loading screens too (menu.cpp FrontEnd).
    static const bool any_menu = std::getenv("S2_TEST_PICK_ANY_MENU") != nullptr;  // tests: as versions 71 to 73 (whenever no level is in play)
    input::SetMenusPickFirst((game_menu::FrontEnd() || any_menu) && !game_coop::InLevel() && !hidden);
    g_polls++;
    p.connected = true;
    {   // (tests: the scripts' clock waits while the game stands still, see ScriptLost)
        static const bool waits = std::getenv("S2_TEST_SCRIPT_WAITS") != nullptr;
        static double last = -1, said = 0;
        double now = Now();
        if (waits && last >= 0 && now - last > 0.1 && game_net::JoinPhase() != 4) {
            double lost = g_script_lost.load() + (now - last - 0.1);
            g_script_lost = lost;
            if (lost - said >= 1.0) said = lost, LOGR("pad: the game stood still, the scripts' clock is %.1f s behind the session's now", lost);
        }
        last = now;
    }
    Made(p);
    // Joined to a game online: this controller and keyboard go to the host (net.cpp sends them from a thread of
    // its own) and this PC's own game, behind the host's picture, sees none of it.
    if (game_net::PadTaken(p)) {
        p = {};
        p.connected = true;
        return;
    }
    game_coop::GhostPad(p);
    game_coop::TestLedgePad(0, p);
    game_coop::Controller1(p);  // co-op takes Player 1's teleport hold
    // (Player 1's START in Player 2's pause menu: held for two seconds it makes the menu his, coop.cpp FirstStart)
    if (game_coop::FirstStart((p.buttons & 16) != 0)) p.buttons &= ~16;
    if (game_coop::PausedBySecond()) {  // Player 2's pause menu: his controller is the menu's, Player 1 waits
        bool connected = p.connected;
        p = game_coop::SecondRaw();
        p.connected = connected;
        // An item that is Player 1's is in focus: A does nothing there. That is the Options list as it opens, on
        // Controller Settings; the only entry that is Player 2's is "Display and Co-op", two below. Until
        // 2026-12-23 the focus stayed where it was, on an entry that looked chosen and did nothing: now it is
        // moved down for him (short presses of the d-pad, until the focus is on an entry of his).
        // (The A that opened the list is often still down when the focus arrives there: it is not the game's
        // until it has been let go, or the page would open by itself.)
        static double since = -1;
        static bool a_waits = false;
        if (game_menu::PauseItemP1Only()) {
            a_waits = true;
            double now = Now();
            if (since < 0) since = now;
            if (std::fmod(now - since, 0.30) >= 0.12 && std::fmod(now - since, 0.30) < 0.20) p.buttons |= 2;
        } else since = -1;
        if (a_waits && p.analog[0] < 30 && !game_menu::PauseItemP1Only()) a_waits = false;
        if (a_waits) p.analog[0] = 0;
    } else if (game_coop::SecondStart() && !game_coop::PausedByFirst()) {
        // Player 2's START pauses for both. Not while Player 1's own pause menu is up: until 2026-12-23 it was
        // START for his menu too, where it closed the menu under him, stepped the row he had in focus (the
        // Resolution, the Co-op row) or chose the entry he was on ("Quit Without Saving"). The player who paused
        // uses the menu.
        p.buttons |= 16;
    }
}
}  // namespace game_pad

// The seat view on the truck ride (coop.cpp, "the driver's view") turned with the keyboard and the mouse: for trying
// it at one PC without a second controller (the owner, 2026-11-30: "i wnat to use my mouse and keyboard to control
// player 2s camera,. just on this version so i can test"). Only with S2_CAB_MOUSE=1, which the test build's second
// launcher sets: Z and C turn it, and so does the mouse while the game's window is in front (the pointer is kept in
// the middle of the window meanwhile). Returns the turn for this frame, in radians, right is positive.
namespace game_coop {
float CabKeysAndMouse(float dt, bool on) {
#ifdef _WIN32
    static const bool wanted = std::getenv("S2_CAB_MOUSE") != nullptr;
    static bool held = false;
    if (!wanted || !on) {
        held = false;
        return 0.0f;
    }
    float turn = 0.0f;
    HWND front = GetForegroundWindow();
    DWORD owner = 0;
    if (front) GetWindowThreadProcessId(front, &owner);
    if (!front || owner != GetCurrentProcessId()) {
        held = false;
        return 0.0f;
    }
    if (GetAsyncKeyState('Z') & 0x8000) turn -= 2.4f * dt;
    if (GetAsyncKeyState('C') & 0x8000) turn += 2.4f * dt;
    RECT r;
    POINT p;
    if (GetWindowRect(front, &r) && GetCursorPos(&p)) {
        int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
        if (held) turn += float(p.x - cx) * 0.0025f;
        SetCursorPos(cx, cy);
        held = true;
    }
    return turn;
#else
    (void)dt, (void)on;
    return 0.0f;
#endif
}
}  // namespace game_coop
