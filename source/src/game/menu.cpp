// Display settings and co-op in the game's own Options menu.
//
// The Options menu has six entries on its paper strip and no room for a seventh, so the "Brightness Setting" entry
// becomes "Display and Co-op": the game's own page (the brightness slider with its picture and instructions) gets
// rows under the slider, made of the game's own text widgets in the page's own style, one section at a time:
//     Display   Resolution (every size the monitor offers, with its shape, and "Desktop"), Window mode (Full
//               screen, Borderless, Windowed), Picture shape (Automatic, 4:3, 16:10, 16:9, 21:9, 32:9), Frame rate
//               (60, 120, the monitor's, no limit), VSync, HD textures (Off, Automatic, 2x, 4x: the set made on this
//               PC by tools\launcher\hdtex.h; switching it on the first time starts the making)
//     Co-op     Co-op (Off, Split screen, Online). With Online this PC hosts a game for a friend's PC (net.cpp) and
//               the rows of online play are on the page: Invite code (the code a friend joins with, from the
//               meeting point: meet.cpp; A copies it), Join (a friend's code, entered a letter and a digit at a
//               time or typed; A joins), Address (a host's address on one's own network, entered a digit at a
//               time or typed), Volume when joined, and a line that says who is in whose game
//     Players   Player 1 character and Player 2 character (Torque or Blackmore: skins.cpp), Player 1 look and
//               Player 2 look (Normal or Inverted, each player's own), Player 2 look speed
//     Sound     HD sound (Off, On: the set made on this PC by tools\launcher\hdsound.h; switching it on the first time
//               starts the making, src\game\hdsound.cpp)
// Up and down move between the slider and the rows, left and right (or A) change the row's value, and a change
// takes effect at once and is saved. Before a new game starts the game shows its own brightness page, without
// these rows (since 2026-11-26: the constructor's hook, below). The main menu's "Co-op" entry opens the page at its
// Co-op section; Player 2's pause menu opens it as his own page, with his rows only (his character, his look, and
// for a player on another PC his volume).
// (Online co-op was here until 2026-11-27, when the owner dropped it: "I want to abandon online co-op entirely". It
// is back since 2026-12-22: "implement ... peer to peer online coop", and "find a way to do it peer to peer without
// tailscale ... and don't require port forwarding for either party": hence the invite code.)
//
// How the game's menus work (read from the code; xbox\NOTES.md has the longer account):
//   - A screen is a widget (base constructor 0x13F010(template)), its children at +0x50 (array), +0x58 (count);
//     +0x0C template handle, +0x24 state (2 hidden, 4 idle, 5 highlighted), +0x38 x, +0x3C y, +0x40 width, +0x44
//     height, in 640 x 480 units. Method +0x38 sets the state, +0x14 takes an input event, +0x5C runs once a frame.
//   - A text widget (0xBC bytes, constructor 0x140450(template), methods 0x340E40) shows a string: 0x13F610(wide
//     string) sets it, 0x1403E0(id) sets one of the game's own (the id stays at +0x80; the characters are at +0x68,
//     their count and one at +0x6C). 0x13C900(child) adds a widget to a screen.
//     Its layout is 0x140010 (method +0x58, no arguments; the draw 0x13F740 uses its result): the string is
//     broken into lines no wider than the box less the template's side margins (properties 0x20 and 0x21), at
//     most as many as the word at +0x84 says (0x13FF70(n) sets that and makes the two lists of n: where each line
//     starts at +0x8C, how wide it is at +0x98); the lines it made are counted at +0x88, the widest is at +0xA4,
//     their height at +0xA8. What is over after the last line is dropped, and the box clips what it does not hold.
//   - The Brightness screen: constructor 0x14BF00 (methods 0x341850), slider at +0x68, input 0x14BDA0, once a frame
//     0x14C340, destructor 0x14BEE0. Input events: 0x40A up, 0x40B down, 0x40C left, 0x40D right, 0x41A accept (A,
//     START), 0x421 back (B, BACK), 0x450 (X). Up and down do nothing on the original page.
//   - The Options menu: constructor 0x14AE60, the Brightness entry's button at +0x7C.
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
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "kernel/memory.h"
#include "net.h"
#include "xdk/hle.h"

namespace game_view {
extern uint32_t g_shape_setting;  // width * 1000 / height of the picture, 0 for the output's own shape (view.cpp)
}
namespace game_pad {
double ScriptLost();  // pad.cpp (tests): how far the scripts' clock is behind the session's
}

namespace game_coop {             // coop.cpp
extern uint32_t g_mode_setting;   // 0 off, 1 split screen, 2 online: this PC hosts (kept in the settings file as "coop")
extern uint32_t g_p2_volume;      // how loud a host's game is on this PC when it has joined one (per cent)
// Player 2's own settings as they hold now (a joined player's own while one is in, else this PC's): 0 look
// inverted, 1 look speed in per cent, 2 volume in per cent, 3 character. Set: true when it is this PC's own and the
// settings file is to be written.
uint32_t P2Setting(int which);
bool SetP2Setting(int which, uint32_t value);
bool RemoteIn();  // an online game's joined player is in: he is Player 2
int Pauser();  // 0 not paused, 1 or 2: whose pause menu is up
std::string CallersOf(X86Context& ctx);  // (traces)
}
namespace game_hdsound {  // hdsound.cpp
extern uint32_t g_setting;  // settings.toml hd_sound
void Apply();
int State(int* made, int* total);  // 0 off, 1 on, 2 on and being made
}
namespace game_skins {  // skins.cpp: each player's character
extern uint32_t g_p1_body, g_p2_body;  // 0 Torque, 1 Blackmore
bool Available();  // Blackmore's model is in the Player package
bool ChiefAvailable();  // ... and Chief's (the owner's own files, characters\chief)
}
namespace gpu::texturedumper {
bool StartHdMaker();  // texturedumper.cpp: Build Recomp's HD textures maker, in the background
}
namespace game_menu {
extern uint32_t g_invert_pitch;  // Player 1's Invert Pitch Axis, kept between runs (KeepInvert, below)
namespace {
using Clock = std::chrono::steady_clock;
constexpr uint32_t kAlloc = 0x229E10, kTextCtor = 0x140450, kAddChild = 0x13C900, kSetText = 0x13F610, kSetTextId = 0x1403E0;
constexpr uint32_t kLayout = 0x140010, kSetLinesMost = 0x13FF70;
constexpr uint32_t kCopy = 0x74, kLinesMost = 0x84, kLines = 0x88, kStarts = 0x8C, kWidths = 0x98, kWidest = 0xA4, kTall = 0xA8, kScaleX = 0xB4, kScaleY = 0xB8;
constexpr uint32_t kTextMethods = 0x340E40;
constexpr uint32_t kChildren = 0x50, kCount = 0x58, kTemplate = 0x0C, kState = 0x24, kX = 0x38, kY = 0x3C, kW = 0x40, kH = 0x44;
constexpr uint32_t kString = 0x68, kStringSize = 0x6C, kTextId = 0x80;
constexpr uint32_t kSlider = 0x68, kBrightnessEntry = 0x7C;
constexpr uint32_t kSetState = 0x38;
constexpr uint32_t kUp = 0x40A, kDown = 0x40B, kLeft = 0x40C, kRight = 0x40D, kAccept = 0x41A, kBack = 0x421;
constexpr uint32_t kHidden = 2, kIdle = 4, kHighlighted = 5;

// The rows. The page shows one section at a time (the first row chooses it: Display, Co-op, Players or Sound), so
// that it is never crowded: a section has at most six rows under its heading, 20 apart. Player 2's own page (he
// opened it from his pause menu) has his rows and nothing else. The rows are in the order they are shown in.
enum Row {
    kSection, kResolution, kWindow, kShape, kRate, kVsync, kHd,
    kCoop, kInvite, kJoin, kAddress, kVolume, kLink,        // (the five after Co-op: online play, while Co-op is Online)
    kChar1, kChar2, kLook1, kLook, kSpeed, kVolume2,        // (the last: a joined player's own volume, on his page)
    kHdSound, kRows
};
int g_section = 0;  // 0 Display, 1 Co-op, 2 Players, 3 Sound

// Where a widget's words are (16-bit characters, `size` of them with the closing 0), or 0 when it has none of `least` to
// `most` characters or they cannot be read. What is read has to lie in committed memory, and no byte more is asked
// for. Until 2026-12-24 the byte after the words, and the one after the widget's text number, was looked at too: a
// widget or words that end just where the game's committed memory does counted as none, and 2 of 83 pause screens of
// the test games kept the console's "Friends" for their last entry instead of "Co-op" (the owner's session 32 before
// them). S2_TEST_WORDS_ASBEFORE=1: as it was.
uint32_t WordsOf(uint32_t w, uint32_t& size, uint32_t least = 2, uint32_t most = 64) {
    size = 0;
    if (!w || !mem::Spans(w, kStringSize + 3)) return 0;
    const uint32_t at = kernel::R32(w + kString), n = kernel::R32(w + kStringSize);
    if (!at || n < least || n > most || !mem::Spans(at, n * 2 - 1)) return 0;
    const bool widget = !mem::Spans(w, kTextId + 4);
    if (widget || !mem::IsCommitted(at + n * 2)) {
        static const bool before = std::getenv("S2_TEST_WORDS_ASBEFORE") != nullptr;
        static int said = 0;
        if (said++ < 6) {
            std::string text;
            for (uint32_t i = 0; i + 1 < n; i++) text += char(kernel::R16(at + i * 2) & 0x7F);
            LOGI("menu: \"%s\" is at the end of the game's committed memory (the %s: widget %08X, words %08X)%s", text.c_str(), widget ? "widget" : "words", w, at,
                 before ? ": not seen, as it was" : "");
        }
        if (before) return 0;
    }
    size = n;
    return at;
}
constexpr int kSections = 4;
constexpr const char* kSectionNames[kSections] = {"Display", "Co-op", "Player", "Sound"};
enum Coop { kOff, kSplit, kOnline, kCoops };

struct Page {
    uint32_t screen = 0, slider = 0;
    uint32_t caption = 0;  // "Brightness" over the slider: it shows when the slider is the control in focus
    uint32_t words = 0;    // the page's instructions; help for the co-op rows while one of them is in focus
    uint32_t words_id = 0;            // the game's own text in them (a string id), to put back,
    std::vector<uint16_t> words_own;  // or its characters when it has no id
    uint32_t rows[kRows] = {};
    std::string shown[kRows];  // what each row says now
    std::string asked[kRows];  // ... and what it was to say (its longest wording: a shorter one is shown when that does not fit)
    uint32_t probe = 0;        // a text widget that is never shown: the game's own layout says how a string would be laid out
    uint32_t probe_most = 0;   // ... and how many lines it may make now
    float row_width = 0;
    uint32_t row_most = 0, words_most = 0;  // how many lines a row's widget and the instructions' may make
    int words_lines = 5;       // how many lines the instructions' box shows
    bool row_seen[kRows] = {}; // the row's own layout of what it says now has been read back (the witness)
    bool words_seen = false;
    std::string help_asked;    // the instructions' longest wording now,
    std::string help_next;     // ... and the one that fits their box
    float slot_top = 0, slot_step = 0, margin = 0;  // where the visible rows go, one after another
    float row_y[kRows] = {};
    uint32_t title = 0;
    bool seconds = false;      // laid out as Player 2's own page
    std::string title_text;    // what the title says now
    uint32_t prompt = 0;       // the button line ("A Accept, B Cancel")
    bool plain = false;        // no slider: Player 2's own page
    std::string help;          // what the instructions say now (empty: the game's own text)
    int focus = 0;  // 0 the slider, 1.. the rows
};
Page g_page;
uint32_t g_scratch = 0;  // guest memory for a string handed to the game
constexpr uint32_t kScratchChars = 400;

uint32_t ThisCall(X86Context& ctx, uint32_t fn, uint32_t self, std::initializer_list<uint32_t> args) {
    uint32_t ecx = ctx.ecx;
    ctx.ecx = self;
    uint32_t r = kernel::CallGuest(ctx, fn, args);
    ctx.ecx = ecx;
    return r;
}
uint32_t Method(X86Context& ctx, uint32_t self, uint32_t slot, std::initializer_list<uint32_t> args) {
    return ThisCall(ctx, kernel::R32(kernel::R32(self) + slot), self, args);
}
float ReadF(uint32_t at) {
    float f;
    std::memcpy(&f, kernel::HostPtr(at), 4);
    return f;
}
void WriteF(uint32_t at, float f) { std::memcpy(kernel::HostPtr(at), &f, 4); }

// a template's property by index: the game's own lookup (object table at [0x384BA4], 0x113E0(handle) gives the
// object, its property bag at +4, the bag's method +8 (index, -1) gives the value's address)
uint32_t Property(X86Context& ctx, uint32_t handle, uint32_t index) {
    uint32_t object = ThisCall(ctx, 0x113E0, kernel::R32(0x384BA4), {handle});
    if (!object) return 0;
    uint32_t bag = kernel::R32(object + 4);
    return bag ? Method(ctx, bag, 8, {index, 0xFFFFFFFFu}) : 0;
}

void SetWide(X86Context& ctx, uint32_t widget, const uint16_t* text, size_t count) {
    if (!g_scratch) g_scratch = mem::AllocSystem((kScratchChars + 1) * 2);
    uint32_t n = uint32_t(std::min<size_t>(count, kScratchChars));
    for (uint32_t i = 0; i < n; i++) kernel::W16(g_scratch + i * 2, text[i]);
    kernel::W16(g_scratch + n * 2, 0);
    ThisCall(ctx, kSetText, widget, {g_scratch});
}
void SetText(X86Context& ctx, uint32_t widget, const std::string& text) {
    std::vector<uint16_t> wide(text.size());
    for (size_t i = 0; i < text.size(); i++) wide[i] = uint8_t(text[i]);
    SetWide(ctx, widget, wide.data(), wide.size());
}

// ---- the settings behind the rows ---------------------------------------------------------------------------

struct Size {
    uint32_t w, h;
    bool operator<(const Size& o) const { return w != o.w ? w < o.w : h < o.h; }
    bool operator==(const Size& o) const { return w == o.w && h == o.h; }
};

// every size the game window's monitor offers, smallest first; the desktop's own is {0, 0} at the front
const std::vector<Size>& Sizes() {
    static std::vector<Size> sizes;
    if (!sizes.empty()) return sizes;
    std::vector<Size> found;
#ifdef _WIN32
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromWindow(static_cast<HWND>(app::Window()), MONITOR_DEFAULTTOPRIMARY), &mi)) {
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        for (DWORD i = 0; EnumDisplaySettingsW(mi.szDevice, i, &dm); i++)
            if (dm.dmPelsWidth >= 640 && dm.dmPelsHeight >= 480) found.push_back({dm.dmPelsWidth, dm.dmPelsHeight});
    }
#endif
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    sizes.push_back({0, 0});
    sizes.insert(sizes.end(), found.begin(), found.end());
    return sizes;
}

// "16:9" and the like for a size; the common names first, then the reduced fraction
std::string ShapeName(uint32_t w, uint32_t h) {
    if (!w || !h) return "";
    static const struct {
        float ratio;
        const char* name;
    } known[] = {{4.0f / 3, "4:3"}, {5.0f / 4, "5:4"}, {3.0f / 2, "3:2"}, {16.0f / 10, "16:10"}, {16.0f / 9, "16:9"},
                 {21.0f / 9, "21:9"}, {2.4f, "21:9"}, {32.0f / 9, "32:9"}, {17.0f / 9, "17:9"}};
    float r = float(w) / float(h);
    for (const auto& k : known)
        if (std::fabs(r - k.ratio) < 0.035f) return k.name;
    uint32_t a = w, b = h;
    while (b) {
        uint32_t t = a % b;
        a = b;
        b = t;
    }
    char out[32];
    std::snprintf(out, sizeof out, "%u:%u", w / a, h / a);
    return out;
}

constexpr uint32_t kShapes[] = {0, 1333, 1600, 1778, 2370, 3556};
constexpr const char* kShapeNames[] = {"Automatic", "4:3", "16:10", "16:9", "21:9", "32:9"};
constexpr uint32_t kRates[] = {60, 120, app::kFpsCapRefresh, 0};
constexpr const char* kRateNames[] = {"60", "120", "Monitor's", "No limit"};
constexpr const char* kWindowNames[] = {"Full screen", "Borderless", "Windowed"};
constexpr const char* kCoopNames[kCoops] = {"Off", "Split screen", "Online"};

template <typename T, size_t N>
int IndexOf(const T (&list)[N], T value) {
    for (size_t i = 0; i < N; i++)
        if (list[i] == value) return int(i);
    return 0;
}

// ---- co-op: the choice ------------------------------------------------------------------------------------------

// The Co-op row's choice: the saved setting. Split screen takes effect at once (coop.cpp: Player 2 comes in when a
// level is in play, and is taken out when it is switched off). So does Online: this PC hosts from the next frame on
// (net.cpp follows the setting), and stops when the row is moved on, which ends the game of whoever had joined.
int CoopChoice() { return game_coop::g_mode_setting == 2 ? kOnline : game_coop::g_mode_setting == 1 ? kSplit : kOff; }
void SetCoop(int choice) { game_coop::g_mode_setting = choice == kOnline ? 2 : choice == kSplit ? 1 : 0; }

// ---- the look of each player ----------------------------------------------------------------------------------------
// The game has one "Invert Pitch Axis" (Options, Controller Settings) and applies it to every Player (the Pitch
// state's update, 0x2D460, turns the stick's value round when bit 0x10 of the options' switches is set). It is
// Player 1's: the Player 1 look row changes it, as the game's own page does, and it is kept between runs
// (KeepInvert, invert_pitch). Player 2's is his own (p2_look_inverted): coop.cpp turns his stick round when his
// choice and the game's differ, so the game's setting does not change him. ("both players need to be able to
// change inverted options", the owner, 2026-11-27.)
constexpr uint32_t kOptions = 0x392158, kSwitches = kOptions + 0x50, kInverted = 0x10, kOptionsMethods = 0x347C44;
bool GameInverted() {
    return mem::IsCommitted(kSwitches) && kernel::R32(kOptions) == kOptionsMethods && (kernel::R32(kSwitches) & kInverted) != 0;
}
void SetGameInverted(bool on) {
    g_invert_pitch = on ? 1 : 0;  // (first: KeepInvert puts back any other value than this one)
    if (!mem::IsCommitted(kSwitches) || kernel::R32(kOptions) != kOptionsMethods) return;
    uint32_t switches = kernel::R32(kSwitches);
    kernel::W32(kSwitches, on ? switches | kInverted : switches & ~kInverted);
}

// ---- the HD textures (tools\launcher\hdtex.h writes textures\hd beside the game: version.txt once it has started,
// progress.txt "made total" as it goes, made.txt when the disc's textures are all made) -------------------------------
struct HdState {
    bool started = false, whole = false;
    int made = 0, total = 0;
};
HdState ReadHd() {
    static HdState last;
    static Clock::time_point when;
    if (when != Clock::time_point{} && Clock::now() - when < std::chrono::seconds(1)) return last;
    when = Clock::now();
    HdState st;
    std::error_code ec;
    std::filesystem::path dir = app::ExeDir() / "textures" / "hd";
    st.started = std::filesystem::exists(dir / "version.txt", ec);
    st.whole = std::filesystem::exists(dir / "made.txt", ec);
    if (FILE* f = _wfopen((dir / "progress.txt").c_str(), L"r")) {
        if (std::fscanf(f, "%d %d", &st.made, &st.total) != 2) st.made = st.total = 0;
        std::fclose(f);
    }
    last = st;
    return st;
}
// the set the game draws now, as texturedumper.cpp chooses it (HdScale)
const char* HdNow(uint32_t setting) {
    if (setting == 2) return "2x";
    if (setting == 3) return "4x";
    return app::Output().height > 1080 ? "4x" : "2x";
}

const char* CharacterName(uint32_t body) {
    if (body == 2 && game_skins::ChiefAvailable()) return "Chief";
    return body == 1 && game_skins::Available() ? "Blackmore" : "Torque";
}
// the next character a step left or right: Torque, Blackmore, then Chief when his files are there
uint32_t NextCharacter(uint32_t body, int dir) {
    uint32_t count = !game_skins::Available() ? 1 : game_skins::ChiefAvailable() ? 3 : 2;
    return uint32_t((int(std::min(body, count - 1)) + dir + int(count)) % int(count));
}

// ---- online play: the rows under Co-op while it is Online ---------------------------------------------------------
// (The owner, 2026-12-22: "find a way to do it peer to peer without tailscale ... and don't require port forwarding
// for either party".) net.cpp has the link between two games, meet.cpp the meeting point that gives a host its
// invite code. Nothing of it is asked for while Co-op is Off or Split screen: the game then opens no port.

// Player 2 opened this page from his own pause menu: it is his settings page, and only his rows are on it
bool SecondsPage() { return game_coop::Pauser() == 2; }
// the rows of online play are on the page now
bool OnlineRows() { return !SecondsPage() && g_section == 1 && CoopChoice() == kOnline; }

struct Online {
    int internet = 0;               // this PC's internet connection as net.cpp has it (OutsideKind)
    std::string code;               // the friend's code entered last, for the next time (this run of the game)
    Clock::time_point copied{};     // the invite code was copied then: the row says so for a moment
    Clock::time_point end_asked{};  // the Co-op row was moved while a friend is in: once more within a moment ends his game
};
Online g_online;

// Once a frame while the rows are up (asking keeps the address servers asked: net.cpp).
void OnlineRead() { g_online.internet = game_net::OutsideKind(); }
// a PC's name as the page shows it (fifteen characters, a Windows PC's name at its longest)
std::string Short(const std::string& name) { return name.substr(0, 15); }
// The friend in this PC's game, as the instructions name him: by his PC's name, or in plain words when the
// instructions are worded again because they were too long with the name (Refresh).
bool g_no_name = false;
std::string Friend(const char* otherwise) { return g_no_name ? std::string(otherwise) : Short(game_net::FriendName()); }
// the Co-op row was moved a moment ago while a friend is in: the next move ends his game
bool EndAsked() {
    return g_online.end_asked != Clock::time_point{} && Clock::now() - g_online.end_asked < std::chrono::seconds(4) && game_net::HostHasPlayer();
}
// what went wrong or ended last, when it is about joining (net.cpp's other note is about hosting)
std::string JoinNote() {
    std::string note = game_net::LastNote(g_no_name);
    return note.rfind("Cannot host", 0) == 0 ? std::string() : note;
}

// ---- a host's address, entered --------------------------------------------------------------------------------------
// Without a code: two PCs on one home network, when the meeting point cannot be had. Four numbers
// of three digits, as on a console's network screen: a controller turns one digit at a time, a keyboard types the
// numbers (a full stop goes on to the next one) and Ctrl+V takes an address out of whatever text is on the
// clipboard. The address entered last stays (join_ip in the settings file: net.cpp keeps it there when a join
// begins).
const std::string& Address() { return app::Get().join_ip; }

// "a.b.c.d" at the start of a text (all of it, when whole)
bool Quad(const char* s, int out[4], bool whole) {
    unsigned f[4];
    int used = 0;
    if (!std::isdigit(static_cast<unsigned char>(s[0]))) return false;
    if (std::sscanf(s, "%3u.%3u.%3u.%3u%n", &f[0], &f[1], &f[2], &f[3], &used) != 4) return false;
    for (unsigned v : f)
        if (v > 255) return false;
    char after = s[used];
    if (whole ? after != 0 : (std::isdigit(static_cast<unsigned char>(after)) != 0)) return false;
    for (int i = 0; i < 4; i++) out[i] = int(f[i]);
    return true;
}
std::string QuadText(const int f[4]) {
    char out[24];
    std::snprintf(out, sizeof out, "%d.%d.%d.%d", f[0], f[1], f[2], f[3]);
    return out;
}

constexpr int kFields = 4, kDigits = 12;
struct Entry {
    int field[kFields] = {};
    int caret = 0;      // the digit in hand, 0 to 11
    int typed = 0;      // digits typed into this number from a keyboard so far
    bool full = false;  // the last digit typed filled its number and went on to the next (a full stop typed now is
                        // the one between the two, not a step further)
};
Entry g_entry;
// 0 nothing is being entered, 1 a host's address, 2 a friend's code (the controller code asks: the keyboard's letters
// are letters meanwhile, and Backspace is not the BACK button)
std::atomic<int> g_typing{0};
// One press of a button is several events (A is 0x412, 0x418, 0x41A, 0x420 and 0x44B). When the entry ends on one
// of them, the others of that press are not the page's: for this many frames more the page's events are dropped
// and B does not close the page.
int g_after_entry = 0;

int FieldAt(int caret) { return std::clamp(caret / 3, 0, kFields - 1); }
int LastOf(int n) { return n * 3 + 2; }
int DigitsOf(int value) { return value >= 100 ? 3 : value >= 10 ? 2 : value > 0 ? 1 : 0; }

Clock::time_point g_entry_opened{};  // when the address or the code entry was opened last
void EntryStart() {
    g_entry = {};
    g_entry_opened = Clock::now();
    if (!Quad(Address().c_str(), g_entry.field, true)) g_entry.field[0] = 192, g_entry.field[1] = 168;  // (as most home networks begin)
    g_typing = 1;
    game_net::ClearNote();  // (what the last try came to is about the address before)
    LOGI("menu: a host's address is being entered");
}
void EntryEnd(bool keep) {
    g_typing = 0;
    g_after_entry = 2;
    LOGI("menu: the address was %s", keep ? "entered" : "left as it was");
    if (!keep) return;
    bool started = game_net::JoinAddress(QuadText(g_entry.field));
    LOGR("menu: joining by address %s", started ? "started" : "did not start");
}
void EntryMove(int dir) {
    g_entry.caret = std::clamp(g_entry.caret + dir, 0, kDigits - 1);
    g_entry.typed = 0;
    g_entry.full = false;
}
// the digit in hand, one up or down; values that would take its number past 255 are passed over
void EntryTurn(int dir) {
    int n = FieldAt(g_entry.caret);
    int& field = g_entry.field[n];
    int place = 1;
    for (int i = g_entry.caret; i < LastOf(n); i++) place *= 10;
    int digit = field / place % 10;
    for (int step = 1; step <= 10; step++) {
        int next = ((digit + dir * step) % 10 + 10) % 10;
        int value = field + (next - digit) * place;
        if (value <= 255) {
            field = value;
            break;
        }
    }
    g_entry.typed = 0;
    g_entry.full = false;
}
void EntryDigit(int digit) {
    int n = FieldAt(g_entry.caret);
    int& field = g_entry.field[n];
    field = g_entry.typed ? std::min(field * 10 + digit, 255) : digit;
    g_entry.typed++;
    g_entry.caret = LastOf(n);
    g_entry.full = false;
    if (g_entry.typed < 3 && field * 10 <= 255) return;  // room for another digit
    g_entry.typed = 0;
    if (n < kFields - 1) g_entry.caret = n * 3 + 3, g_entry.full = true;
}
void EntryNext() {  // a full stop
    int n = FieldAt(g_entry.caret);
    if (n < kFields - 1 && !g_entry.full) g_entry.caret = n * 3 + 3;
    g_entry.typed = 0;
    g_entry.full = false;
}
void EntryDelete() {  // Backspace: the number's last digit goes; from a number that is nought, back to the one before
    g_entry.full = false;
    int n = FieldAt(g_entry.caret);
    if (g_entry.field[n]) {
        g_entry.field[n] /= 10;
        g_entry.caret = LastOf(n);
        g_entry.typed = DigitsOf(g_entry.field[n]);  // (the next digit typed goes behind what is left)
    } else if (n > 0) {
        g_entry.caret = LastOf(n - 1);
        g_entry.typed = 0;
    }
}
// "100.101.1[0]2.103": the digit in hand in brackets
std::string EntryText() {
    char cells[24];
    std::snprintf(cells, sizeof cells, "%03d.%03d.%03d.%03d", g_entry.field[0], g_entry.field[1], g_entry.field[2], g_entry.field[3]);
    std::string out;
    int digit = 0;
    for (const char* c = cells; *c; c++) {
        bool is_digit = *c != '.';
        bool hand = is_digit && digit == g_entry.caret;
        if (hand) out += '[';
        out += *c;
        if (hand) out += ']';
        digit += is_digit;
    }
    return out;
}


// ---- a friend's invite code, entered ----------------------------------------------------------------------------------
// Four letters and four digits, WOLF-4271 (the meeting point's codes: meet.cpp). A controller turns one letter or
// digit at a time, a keyboard types them, and Ctrl+V takes a code out of whatever text is on the clipboard (a
// friend's message with it in). A joins. The code entered last comes up again the next time.
constexpr int kCells = 8;
struct CodeEntry {
    char cell[kCells + 1] = "AAAA0000";
    int caret = 0;  // the letter or digit in hand, 0 to 7
};
CodeEntry g_code;
bool LetterCell(int i) { return i < 4; }
std::string CodeOf(const CodeEntry& c) { return std::string(c.cell, 4) + "-" + std::string(c.cell + 4, 4); }

void CodeStart() {
    g_code = {};
    g_entry_opened = Clock::now();
    if (g_online.code.size() == 9) std::memcpy(g_code.cell, g_online.code.c_str(), 4), std::memcpy(g_code.cell + 4, g_online.code.c_str() + 5, 4);
    g_typing = 2;
    game_net::ClearNote();  // (what the last try came to is about the code before)
    LOGI("menu: a friend's code is being entered");
}
void CodeEnd(bool keep) {
    g_typing = 0;
    g_after_entry = 2;
    LOGI("menu: the code was %s", keep ? "entered" : "left as it was");
    if (!keep) return;
    g_online.code = CodeOf(g_code);
    bool started = game_net::JoinCode(g_online.code);
    LOGR("menu: joining with the code %s %s", g_online.code.c_str(), started ? "started" : "did not start");
}
void CodeMove(int dir) { g_code.caret = std::clamp(g_code.caret + dir, 0, kCells - 1); }
void CodeTurn(int dir) {
    char& c = g_code.cell[g_code.caret];
    if (LetterCell(g_code.caret)) c = char('A' + ((c - 'A' + dir) % 26 + 26) % 26);
    else c = char('0' + ((c - '0' + dir) % 10 + 10) % 10);
}
// a letter or a digit from the keyboard: it goes into the place in hand when it is of that kind, and the next
// place is in hand
void CodeType(char key) {
    bool letter = key >= 'A' && key <= 'Z';
    if (letter != LetterCell(g_code.caret)) {
        // (a digit typed after the fourth letter was skipped over, or a letter typed too early: the first place of
        // its kind that the hand has not passed)
        if (!letter && g_code.caret < 4) g_code.caret = 4;
        else return;
    }
    g_code.cell[g_code.caret] = key;
    if (g_code.caret < kCells - 1) g_code.caret++;
}
void CodeDelete() {  // Backspace: the place before the one in hand is in hand, as it was before anything was entered
    if (g_code.caret > 0) g_code.caret--;
    g_code.cell[g_code.caret] = LetterCell(g_code.caret) ? 'A' : '0';
}
// "WO[L]F-4271": the letter or digit in hand in brackets
std::string CodeText() {
    std::string out;
    for (int i = 0; i < kCells; i++) {
        if (i == 4) out += '-';
        if (i == g_code.caret) out += '[';
        out += g_code.cell[i];
        if (i == g_code.caret) out += ']';
    }
    return out;
}
// a code anywhere in a text: four letters, a dash or a space or nothing, four digits ("": none)
std::string CodeIn(const std::string& text) {
    for (size_t i = 0; i + 8 <= text.size(); i++) {
        if (i && std::isalnum(static_cast<unsigned char>(text[i - 1]))) continue;
        size_t at = i;
        std::string letters, digits;
        while (letters.size() < 4 && at < text.size() && std::isalpha(static_cast<unsigned char>(text[at]))) letters += char(std::toupper(static_cast<unsigned char>(text[at++])));
        if (letters.size() != 4) continue;
        if (at < text.size() && (text[at] == '-' || text[at] == ' ')) at++;
        while (digits.size() < 4 && at < text.size() && std::isdigit(static_cast<unsigned char>(text[at]))) digits += text[at++];
        if (digits.size() != 4 || (at < text.size() && std::isalnum(static_cast<unsigned char>(text[at])))) continue;
        return letters + "-" + digits;
    }
    return "";
}

// Tests: S2_KEYS="70:1,70.3:9,71:.,75:b,76:v" are keys of the keyboard at those seconds after the start, in place of
// the real ones (a test must not type into whatever window the player has in front): a digit, a full stop, a
// capital letter, b Backspace, d Delete, e Escape, n Enter, v Ctrl+V (the clipboard is then the text in
// S2_KEYS_PASTE), c Ctrl+C (what is copied goes to the log and to the file S2_KEYS_COPY names, not to the
// clipboard).
const Clock::time_point g_started = Clock::now();
struct TestKey {
    double at;
    char key;
};
std::vector<TestKey>& TestKeys() {
    static std::vector<TestKey> keys = [] {
        std::vector<TestKey> out;
        const char* v = std::getenv("S2_KEYS");
        while (v && *v) {
            double at = 0;
            char key = 0;
            if (std::sscanf(v, "%lf:%c", &at, &key) == 2) out.push_back({at, key});
            v = std::strchr(v, ',');
            if (v) v++;
        }
        return out;
    }();
    return keys;
}
char TestKeyNow() {
    double t = std::chrono::duration<double>(Clock::now() - g_started).count() - game_pad::ScriptLost();
    for (TestKey& k : TestKeys())
        if (k.key && t >= k.at) {
            char key = k.key;
            k.key = 0;
            return key;
        }
    return 0;
}

#ifdef _WIN32
// a key went down since the last look
bool Pressed(int vk) {
    static bool down[256] = {};
    bool now = (GetAsyncKeyState(vk) & 0x8000) != 0;
    bool edge = now && !down[vk & 255];
    down[vk & 255] = now;
    return edge;
}
std::string Clipboard() {
    std::string out;
    if (!TestKeys().empty()) return std::getenv("S2_KEYS_PASTE") ? std::getenv("S2_KEYS_PASTE") : "";
    if (!OpenClipboard(nullptr)) return out;
    if (HANDLE h = GetClipboardData(CF_TEXT)) {
        if (const char* text = static_cast<const char*>(GlobalLock(h))) {
            out.assign(text, strnlen(text, 256));
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}
// Ctrl+V: the first address anywhere in the clipboard's text (a friend's message with it in) becomes the address
// in hand; A then joins it.
void Paste() {
    std::string text = Clipboard();
    for (size_t i = 0; i < text.size(); i++) {
        char before = i ? text[i - 1] : ' ';
        if (std::isdigit(static_cast<unsigned char>(before)) || before == '.') continue;
        int f[kFields];
        if (!Quad(text.c_str() + i, f, false)) continue;
        if (g_typing != 1) EntryStart();
        std::copy(f, f + kFields, g_entry.field);
        g_entry.caret = kDigits - 1;
        g_entry.typed = 0;
        g_entry.full = false;
        LOGI("menu: an address was pasted");
        return;
    }
    LOGI("menu: nothing like an address is on the clipboard");
}
// the invite code goes to the clipboard, for a message to the friend
void Copy(const std::string& text) {
    if (!TestKeys().empty() || std::getenv("XBE_TEST_HIDDEN")) {  // (a test must not change what the player has copied)
        LOGI("menu: \"%s\" would be copied to the clipboard", text.c_str());
        if (const char* file = std::getenv("S2_KEYS_COPY"))
            if (FILE* f = std::fopen(file, "wb")) std::fwrite(text.data(), 1, text.size(), f), std::fclose(f);
        return;
    }
    if (!OpenClipboard(static_cast<HWND>(app::Window()))) return;
    EmptyClipboard();
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1)) {
        if (char* to = static_cast<char*>(GlobalLock(h))) {
            std::memcpy(to, text.c_str(), text.size() + 1);
            GlobalUnlock(h);
            if (!SetClipboardData(CF_TEXT, h)) GlobalFree(h);
        } else GlobalFree(h);
    }
    CloseClipboard();
    LOGI("menu: the invite code was copied to the clipboard");
}
// The keyboard on the rows of online play, once a frame. `row`: the row in focus when something can be entered or
// copied on it (kInvite, kJoin or kAddress; -1 none). The keys are looked at either way, so that one held down
// before the row had the focus is not a press on it.
void Keys(int row) {
    bool front = GetForegroundWindow() == static_cast<HWND>(app::Window());
    bool control = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    int digit = -1;
    char letter = 0;
    // (the digit keys with or without Shift: on a French keyboard the digits of the top row are typed with it)
    for (int d = 0; d < 10; d++)
        if (int(Pressed('0' + d)) | int(Pressed(VK_NUMPAD0 + d))) digit = d;
    for (int c = 'A'; c <= 'Z'; c++)
        if (Pressed(c)) letter = char(c);
    // (with Ctrl held, V pastes and C copies, and no letter is typed)
    bool paste = control && letter == 'V', copy = control && letter == 'C';
    if (control) letter = 0;
    bool next = (int(Pressed(VK_OEM_PERIOD)) | int(Pressed(VK_DECIMAL)) | int(Pressed(VK_OEM_COMMA))) != 0;
    bool del = Pressed(VK_BACK), clear = Pressed(VK_DELETE), leave = Pressed(VK_ESCAPE), enter = Pressed(VK_RETURN);
    if (!TestKeys().empty()) {  // (tests)
        char key = row >= 0 ? TestKeyNow() : 0;
        front = true, paste = key == 'v', copy = key == 'c', digit = key >= '0' && key <= '9' ? key - '0' : -1;
        letter = key >= 'A' && key <= 'Z' ? key : 0;
        next = key == '.', del = key == 'b', clear = key == 'd', leave = key == 'e', enter = key == 'n';
    }
    if (row < 0 || !front) return;
    if (row == kInvite) {
        if (copy && game_meet::HostState() == 2) Copy(game_meet::HostCode()), g_online.copied = Clock::now();
        return;
    }
    if (row == kJoin) {
        if (paste) {  // the first code anywhere in the clipboard's text becomes the code in hand; A then joins
            std::string found = CodeIn(Clipboard());
            if (found.empty()) {
                LOGI("menu: nothing like a code is on the clipboard");
                return;
            }
            if (g_typing != 2) CodeStart();
            std::memcpy(g_code.cell, found.c_str(), 4), std::memcpy(g_code.cell + 4, found.c_str() + 5, 4);
            g_code.caret = kCells - 1;
            LOGI("menu: a code was pasted");
            return;
        }
        // (a code is typed after A has opened the entry: before that the keyboard's letters are the controller's
        // buttons and sticks, W and S among them)
        if (g_typing != 2) return;
        if (letter) CodeType(letter);
        if (digit >= 0) CodeType(char('0' + digit));
        if (del) CodeDelete();
        if (clear) std::memcpy(g_code.cell, "AAAA0000", kCells), g_code.caret = 0;
        // (Enter is the START button too, and on a page START is A: the press that opened the entry is not the
        // press that ends it)
        if (leave) CodeEnd(false);
        else if (enter && Clock::now() - g_entry_opened > std::chrono::milliseconds(300)) CodeEnd(true);
        return;
    }
    if (paste) {
        Paste();
        return;
    }
    if (g_typing != 1) {  // a digit typed on the row starts a new address
        if (digit < 0) return;
        EntryStart();
        std::fill(g_entry.field, g_entry.field + kFields, 0);
    }
    if (digit >= 0) EntryDigit(digit);
    if (next) EntryNext();
    if (del) EntryDelete();
    if (clear) g_entry.field[FieldAt(g_entry.caret)] = 0, g_entry.typed = 0, g_entry.full = false;
    if (leave) EntryEnd(false);
    else if (enter && g_typing == 1 && Clock::now() - g_entry_opened > std::chrono::milliseconds(300)) EntryEnd(true);
}
#endif

// ---- what the rows of online play say ---------------------------------------------------------------------------------
const char kLeaveHelp[] = "To leave the game, hold BACK (keyboard: Backspace) for two seconds.";
std::string FriendInHelp() { return Friend("A friend") + " is playing in your game. To join another game, set Co-op to Off first: that ends his."; }

// A row is one line: the game breaks a text that is too wide for its liking, and the row's box cuts the upper
// line off (a row with a friend's PC name and the delay did that: "ms)" was all that showed; Lay, below, has the
// game's rules). So a row that can be long has several wordings, the longest first, and Refresh shows the first
// one that the game's own layout leaves in one line. PC names differ, and capitals are wide in this font.
struct Wording {
    std::string text;
    std::string widest;  // the same with its changing number at its widest: that has to fit too, so that a wording does not come and go
    Wording(const char* t) : text(t) {}
    Wording(std::string t) : text(std::move(t)) {}
    Wording(std::string t, std::string w) : text(std::move(t)), widest(std::move(w)) {}
};
using Texts = std::vector<Wording>;
char g_wide_digit = '8';  // this font's widest digit (the page measures it when it is built)
Texts InviteTexts() {
    if (game_net::Joined()) return {"Invite code:  none while in a friend's game", "Invite code:  none while joined"};
    switch (game_meet::HostState()) {
        case 2: {
            bool copied = g_online.copied != Clock::time_point{} && Clock::now() - g_online.copied < std::chrono::seconds(3);
            return {"Invite code:  " + game_meet::HostCode() + (copied ? "  (copied)" : "")};
        }
        case 3: return {"Invite code:  none"};
    }
    return {"Invite code:  one moment"};
}
Texts JoinTexts() {
    if (g_typing == 2) return {"Code:  " + CodeText()};
    if (game_net::Joined()) {
        std::string name = Short(game_net::JoinName());
        if (game_net::JoinPhase() >= 2) return {"Joined " + name, name};
        return {"Calling " + name + "...", name};
    }
    if (game_net::HostHasPlayer()) return {"Join:  a friend is in your game"};
    if (g_online.code.empty()) return {"Join:  with a friend's code"};
    return {"Join:  with a friend's code (" + g_online.code + ")", "Join:  with the code " + g_online.code, "Join:  " + g_online.code};
}
Texts AddressTexts() {
    if (g_typing == 1) return {"Address:  " + EntryText()};
    if (Address().empty()) return {"Address:  none entered"};
    return {"Address:  " + Address().substr(0, 24), Address().substr(0, 24)};
}
// (the other PC's name, how the two are connected and the time there and back: "direct, 31 ms". The time changes
// every second, so each wording is also tried with three of the widest digits. What the row is stays as long as
// it can: with a PC named as Windows names them, DESKTOP- and seven more, it reads "Player 2:  DESKTOP-M4W8QK2, 31 ms")
Texts Linked(const std::string& label, const std::string& name, const std::string& link) {
    size_t comma = link.rfind(", ");
    if (comma == std::string::npos) return {label + name + " (" + link + ")", label + name, name};
    std::string kind = link.substr(0, comma + 2), delay = link.substr(comma + 2);
    size_t digits = size_t(std::count_if(delay.begin(), delay.end(), [](char c) { return c >= '0' && c <= '9'; }));
    std::string most = std::string(std::max<size_t>(digits, 3), g_wide_digit) + " ms";
    return {{label + name + " (" + kind + delay + ")", label + name + " (" + kind + most + ")"},
            {label + name + ", " + delay, label + name + ", " + most},
            {name + " (" + kind + delay + ")", name + " (" + kind + most + ")"},
            {name + ", " + delay, name + ", " + most},
            name};
}
Texts LinkTexts() {
    if (game_net::Joined()) {
        std::string name = Short(game_net::JoinName());
        if (game_net::JoinPhase() < 2) return {"Calling " + name + "...", name};
        return Linked("Host:  ", name, game_net::HostLink());
    }
    if (game_net::HostHasPlayer()) return Linked("Player 2:  ", Short(game_net::FriendName()), game_net::FriendLink());
    if (game_net::HostCalling()) return {"Hosting:  a friend's game is calling"};
    if (game_net::Hosting()) return {"Hosting:  nobody has joined yet"};
    if (game_net::LastNote().rfind("Cannot host", 0) == 0) return {"Not hosting:  no network on this PC"};
    return {"Hosting:  one moment"};
}

std::string CoopHelp() {
    if (EndAsked()) return Friend("A friend") + " is playing in your game. Left or right once more ends the game for him.";
    switch (CoopChoice()) {
        case kSplit: return "Split screen: two players on this PC, side by side. Player 2 uses the second controller.";
        case kOnline: return "Online: this PC hosts. Give a friend the invite code below, or join his game with his code. Nothing has to be set on a router.";
    }
    return "Off: one player. Split screen: two players on this PC. Online: two players over the internet, each on his own PC.";
}
std::string InviteHelp() {
    if (game_net::Joined()) return kLeaveHelp;
    if (game_net::HostHasPlayer()) return Friend("A friend") + " is playing in your game. The code stays as it is: if he drops out, he comes back with the same one.";
    switch (game_meet::HostState()) {
        case 2:
            if (g_online.internet == 2)
                return "Tell your friend this code (A copies it). With this PC's kind of internet connection, joining fails with some routers on his side.";
            return "Tell your friend this code. He sets Co-op to Online, goes to Join and enters it. A copies the code. It is new each time the game is started.";
        case 3: return game_meet::Note();
    }
    return "Asking the meeting point for a code. It takes a moment.";
}
std::string JoinHelp() {
    if (g_typing == 2) return "Up and down change the letter or digit, left and right move. A joins, B cancels. A keyboard types the code, Ctrl+V pastes it, Enter joins.";
    if (game_net::Joined()) return kLeaveHelp;
    if (game_net::HostHasPlayer()) return FriendInHelp();
    if (std::string note = JoinNote(); !note.empty()) return note;
    return "Press A and enter the code your friend's game shows as its invite code. You play as Player 2 there, in his game and on his save.";
}
const char kNoHomeNetwork[] = "Without a code, for a friend on your own home network. This PC is not on one: join with the invite code instead.";
std::string AddressHelp() {
    if (g_typing == 1) return "Up and down change the digit, left and right move. A joins, B cancels. A keyboard types the numbers, Ctrl+V pastes an address, Enter joins.";
    if (game_net::Joined()) return kLeaveHelp;
    if (game_net::HostHasPlayer()) return FriendInHelp();
    if (std::string note = JoinNote(); !note.empty()) return note;
    // (this PC's own address, for the friend who enters it on the other PC; its port only when it is not the game's
    // own. A PC without a router of its own has no such address: its own is the internet's, or one its provider
    // shares out, and the game lets nobody in from there without the code.)
    std::string mine = game_net::HomeAddress();
    if (mine.empty() && !game_net::LocalAddress().empty()) return kNoHomeNetwork;
    if (size_t colon = mine.rfind(':'); colon != std::string::npos && mine.substr(colon) == ":27025") mine.resize(colon);
    return "Without a code, for a friend on your own home network: press A and enter his PC's address." + (mine.empty() ? std::string() : " This PC's is " + mine + ".");
}
std::string LinkHelp() {
    if (game_net::Joined()) return kLeaveHelp;
    if (game_net::HostHasPlayer()) return Friend("Your friend") + " plays as Player 2. He is in the game whenever a level is in play, and sees your pause menu and scenes.";
    if (std::string note = game_net::LastNote(); note.rfind("Cannot host", 0) == 0) return note;
    if (game_net::HostCalling()) return "A friend's game showed your invite code and the two games are finding each other. It takes a few seconds.";
    if (game_net::Hosting()) {
        if (g_online.internet == 3)
            return game_net::HomeAddress().empty() ? "This PC hosts, but its game gets no answer from the internet. A firewall or a security program may be keeping it back."
                                                   : "This PC hosts, but its game gets no answer from the internet: a friend can only join from your own network, by address.";
        return "This PC hosts. A friend joins with the invite code above and comes in as Player 2 when a level is in play. Just play meanwhile.";
    }
    return "Starting to host.";
}

// ---- what the rows say -----------------------------------------------------------------------------------------

std::string Value(int row) {
    const app::Settings& s = app::Get();
    char out[96];
    switch (row) {
        case kResolution: {
            bool desktop = !(s.width && s.height);
            app::Mode m = desktop ? app::Desktop() : app::Mode{s.width, s.height};
            // test aid: S2_TEST_DESKTOP=1920x1200 makes this row read as on such a desktop (the text only)
            if (const char* test = std::getenv("S2_TEST_DESKTOP")) {
                unsigned w = 0, h = 0;
                if (std::sscanf(test, "%ux%u", &w, &h) == 2 && w && h) m = {w, h}, desktop = true;
            }
            std::snprintf(out, sizeof out, "%s%u x %u (%s)", desktop ? "Desktop " : "", m.width, m.height, ShapeName(m.width, m.height).c_str());
            return out;
        }
        case kWindow: return kWindowNames[std::min<uint32_t>(uint32_t(s.display_mode), 2)];
        case kShape: return kShapeNames[IndexOf(kShapes, game_view::g_shape_setting)];
        case kRate: return kRateNames[IndexOf(kRates, s.fps_cap)];
        case kVsync: return s.vsync ? "On" : "Off";
        case kHd: {
            if (!s.hd_textures || !ReadHd().started) return "Off";
            if (s.hd_textures == 1) return std::string("Automatic (") + HdNow(1) + ")";
            return s.hd_textures == 2 ? "2x" : "4x";
        }
        case kCoop: return kCoopNames[CoopChoice()];
        case kSection: return kSectionNames[std::clamp(g_section, 0, kSections - 1)];
        case kHdSound: {
            int made, total;
            int st = game_hdsound::State(&made, &total);
            if (!st) return "Off";
            if (st == 2 && total) {
                std::snprintf(out, sizeof out, "On (being made, %d%%)", made * 100 / total);
                return out;
            }
            return st == 2 ? "On (being made)" : "On";
        }
        // (Player 2's own are a joined player's while one is in: coop.cpp P2Setting)
        case kLook1: return GameInverted() ? "Inverted" : "Normal";
        case kLook: return game_coop::P2Setting(0) ? "Inverted" : "Normal";
        case kChar1: return CharacterName(game_skins::g_p1_body);
        case kChar2: return CharacterName(game_coop::P2Setting(3));
        case kSpeed:
            std::snprintf(out, sizeof out, "%u%%", std::clamp<uint32_t>(game_coop::P2Setting(1), 40, 100));
            return out;
        case kVolume: case kVolume2:
            std::snprintf(out, sizeof out, "%u%%", std::min<uint32_t>(row == kVolume ? game_coop::g_p2_volume : game_coop::P2Setting(2), 100));
            return out;
    }
    return "";
}

constexpr const char* kLabels[kRows] = {"Settings", "Resolution", "Window mode", "Picture shape", "Frame rate", "VSync", "HD textures",
                                        "Co-op", "Invite code", "Join", "Address", "Volume when joined", "Game",
                                        "Player 1 character", "Player 2 character", "Player 1 look", "Player 2 look", "Player 2 look speed", "Player 2 volume",
                                        "HD sound"};

// What is on the page now: Player 2's own page, his rows (his volume when he plays from another PC: in split screen
// both players have one sound); otherwise the section's rows under the row that chooses the section.
void MoveFocusTo(int focus);
bool Visible(int row) {
    if (SecondsPage()) return row == kChar2 || row == kLook || row == kSpeed || (row == kVolume2 && game_coop::RemoteIn());
    switch (row) {
        case kSection: return true;
        case kResolution: case kWindow: case kShape: case kRate: case kVsync: case kHd: return g_section == 0;
        case kCoop: return g_section == 1;
        case kInvite: case kJoin: case kAddress: case kVolume: case kLink: return g_section == 1 && CoopChoice() == kOnline;
        case kChar1: case kChar2: case kLook1: case kLook: case kSpeed: return g_section == 2;
        case kHdSound: return g_section == 3;
    }
    return false;
}
bool Focusable(int) { return true; }

// a row's wordings, the longest first (the last is what is shown when none fits in the row's one line)
Texts RowTexts(int row, bool focused) {
    switch (row) {  // (the rows of online play say what is, each in its own words)
        case kInvite: return InviteTexts();
        case kJoin: return JoinTexts();
        case kAddress: return AddressTexts();
        case kLink: return LinkTexts();
    }
    std::string v = Value(row);
    if (row == kSection) return {focused ? "<  " + v + " settings  >" : v + " settings"};
    auto labelled = [&](const std::string& value) { return std::string(kLabels[row]) + (focused ? ":  < " : ":  ") + value + (focused ? " >" : ""); };
    Texts texts{labelled(v)};
    // (the desktop's size with a shape of five characters, "Desktop 1920 x 1200 (16:10)", is four units too wide
    // for the row once it is selected, and the row lost its first half: without the shape then)
    if (size_t shape = v.rfind(" ("); row == kResolution && shape != std::string::npos) texts.push_back(labelled(v.substr(0, shape)));
    texts.push_back(focused ? "< " + v + " >" : v);
    return texts;
}

// What the page's instructions say while a co-op row is in focus (empty: the game's own words about the slider).
// The box holds five lines of about thirty characters.
std::string Help() {
    int row = g_page.focus - 1;
    if (row == kVolume2)
        return SecondsPage() ? "Your volume, Player 2: how loud the host's game is on your own PC. Your own setting: your PC keeps it."
                             : "How loud the game is on Player 2's own PC. It only changes Player 2.";
    if (SecondsPage() && row != kChar2 && row != kLook && row != kSpeed)
        return "Player 2's own settings. Go down to choose your character and how you look around. Nothing here changes Player 1.";
    // (a joined player's own settings, while he is in: what is changed here goes to his PC, which keeps it. On the
    // page he opened himself the words speak to him: until 2026-12-23 they told him of "your friend's own setting")
    const bool friends = game_coop::RemoteIn();
    if (SecondsPage() && friends && row == kLook) return "Your up and down, Player 2: Inverted turns your right stick round. Your own setting: your PC keeps it.";
    if (SecondsPage() && friends && row == kSpeed) return "How fast you turn, Player 2, as a share of the game's own look speed. Your own setting: your PC keeps it.";
    switch (row) {
        case kCoop: return CoopHelp();
        case kInvite: return InviteHelp();
        case kJoin: return JoinHelp();
        case kAddress: return AddressHelp();
        case kVolume: return "How loud the host's game is on this PC while you are in it. Your own setting, kept on this PC.";
        case kLink: return LinkHelp();
        case kShape:
            return game_coop::g_mode_setting == 1 ? "The picture's shape. Split screen is on: the picture fills the whole screen whatever is chosen here."
                                                  : "The picture's shape. Automatic is the screen's own; another leaves bars at the sides or above and below.";
        case kSection:
            switch (g_section) {
                case 1: return "Co-op: two players, on this PC or online with a friend. Left or right goes to the other settings.";
                case 2: return "Players: each player's character and how he looks around. Left or right goes to the other settings.";
                case 3: return "Sound: HD sound. Left or right goes to the other settings.";
            }
            return "Display: resolution, window, picture shape and frame rate. Left or right goes to the other settings.";
        case kHd: {
            HdState hd = ReadHd();
            const app::Settings& s = app::Get();
            char text[200];
            if (!hd.started || !s.hd_textures)
                return "Sharper textures, upscaled from your own game on this PC. Right turns them on (the first time they are made in the background).";
            if (!hd.whole && hd.total) {
                std::snprintf(text, sizeof text, "Being made in the background: %d of %d. The ones you see come first and show up as they are done.", hd.made, hd.total);
                return text;
            }
            return "Automatic: 2x up to 1080p, 4x above (1440p, 4K). 2x and 4x always use that set. Off shows the game's own textures.";
        }
        case kHdSound: {
            int made, total;
            int st = game_hdsound::State(&made, &total);
            char text[200];
            if (!st)
                return "Clearer sound: the voices and effects recorded at low rates get their treble back. Right turns it on (the first time it is made, in about a minute).";
            if (st == 2) {
                std::snprintf(text, sizeof text, "Being made in the background: %d of %d sounds. The ones made already play in HD.", made, total);
                return total ? text : "Being made in the background. The sounds made already play in HD.";
            }
            return "On: the treble of the low-rate sounds is made back and every sound is resampled smoothly. Off plays them as the console did.";
        }
        case kChar1: case kChar2: {
            const char* who = row == kChar1 ? "Player 1" : "Player 2";
            char text[220];
            if (!game_skins::Available())
                std::snprintf(text, sizeof text, "%s's character. Blackmore's model could not be read from this copy of the game, so Torque is the only one.", who);
            else
                std::snprintf(text, sizeof text, game_skins::ChiefAvailable() ? "%s's character: Torque, Blackmore in his red suit, or Chief. Only how %s looks changes." : "%s's character: Torque, or Blackmore in his red suit. Only how %s looks changes, nothing else.", who, who);
            return text;
        }
        case kLook1: return "Player 1's up and down: Inverted turns the right stick round. It is the game's Invert Pitch Axis.";
        case kLook:
            return friends ? "Player 2's up and down, your friend's own setting: Inverted turns his right stick round. His PC keeps a change made here."
                           : "Player 2's up and down: Inverted turns his right stick round. It only changes Player 2.";
        case kSpeed:
            return friends ? "How fast Player 2 turns, as a share of the game's own look speed. Your friend's own setting: his PC keeps a change made here."
                           : "How fast Player 2 turns, as a share of the game's own look speed. It only changes Player 2.";
    }
    return "";
}

// one step left or right through a row's values (`accept`: A or START was pressed, which is a step to the right
// where a row has values, and the row's own doing where it has one); the change is applied and saved
void Step(int row, int dir, bool accept) {
    app::Settings& s = app::Get();
    auto wrap = [dir](int i, int n) { return (i + dir + n) % n; };
    bool save = true;  // (false: what was changed is a joined player's own, not this PC's)
    switch (row) {
        case kInvite:
            if (accept && !game_net::Joined() && game_meet::HostState() == 2) {
#ifdef _WIN32
                Copy(game_meet::HostCode());
#endif
                g_online.copied = Clock::now();
            }
            return;
        case kJoin:
            if (accept && !game_net::Joined() && !game_net::HostHasPlayer()) CodeStart();
            return;
        case kAddress:
            if (accept && !game_net::Joined() && !game_net::HostHasPlayer()) EntryStart();
            return;
        case kLink: return;  // (a line that says how things are)
        case kResolution: {
            const std::vector<Size>& sizes = Sizes();
            int n = int(sizes.size()), cur = 0;
            for (int i = 0; i < n; i++)
                if (sizes[i].w == s.width && sizes[i].h == s.height) cur = i;
            cur = wrap(cur, n);
            s.width = sizes[cur].w;
            s.height = sizes[cur].h;
            app::ApplyDisplay();
            break;
        }
        case kWindow:
            s.display_mode = app::DisplayMode(wrap(int(std::min<uint32_t>(uint32_t(s.display_mode), 2)), 3));
            app::ApplyDisplay();
            break;
        case kShape: game_view::g_shape_setting = kShapes[wrap(IndexOf(kShapes, game_view::g_shape_setting), int(std::size(kShapes)))]; break;
        case kRate: s.fps_cap = kRates[wrap(IndexOf(kRates, s.fps_cap), int(std::size(kRates)))]; break;
        case kVsync:
            s.vsync = !s.vsync;
            app::ApplyDisplay();
            break;
        case kHd: {  // Off, Automatic, 2x, 4x; the first time on, the set starts being made
            bool started = ReadHd().started;
            uint32_t now = started ? s.hd_textures : 0;
            now = uint32_t((int(now) + dir + 4) % 4);
            s.hd_textures = now;
            if (now && !ReadHd().whole) gpu::texturedumper::StartHdMaker();
            break;
        }
        case kCoop:
            // A friend is in this PC's game and moving the row ends it for him: asked once more first (the row is
            // one press away from the page's way in, and he would have to join again).
            if (CoopChoice() == kOnline && game_net::HostHasPlayer() && !EndAsked()) {
                g_online.end_asked = Clock::now();
                LOGI("menu: the Co-op row was moved while a friend is in: once more ends his game");
                return;
            }
            g_online.end_asked = {};
            SetCoop((CoopChoice() + dir + kCoops) % kCoops);
            break;
        case kSection: g_section = (g_section + dir + kSections) % kSections; break;
        case kHdSound:
            game_hdsound::g_setting = game_hdsound::g_setting ? 0 : 1;
            game_hdsound::Apply();  // on and not made: the maker starts
            break;
        case kLook1: SetGameInverted(!GameInverted()); break;
        case kLook: save = game_coop::SetP2Setting(0, game_coop::P2Setting(0) ? 0 : 1); break;
        case kChar1: game_skins::g_p1_body = NextCharacter(game_skins::g_p1_body, dir); break;
        case kChar2: save = game_coop::SetP2Setting(3, NextCharacter(game_coop::P2Setting(3), dir)); break;
        case kSpeed: {
            int percent = int(std::clamp<uint32_t>(game_coop::P2Setting(1), 40, 100)) + dir * 10;
            save = game_coop::SetP2Setting(1, uint32_t(percent > 100 ? 40 : percent < 40 ? 100 : percent));
            break;
        }
        case kVolume:
            game_coop::g_p2_volume = uint32_t(std::clamp(int(std::min<uint32_t>(game_coop::g_p2_volume, 100)) + dir * 10, 0, 100));
            break;
        case kVolume2:
            save = game_coop::SetP2Setting(2, uint32_t(std::clamp(int(std::min<uint32_t>(game_coop::P2Setting(2), 100)) + dir * 10, 0, 100)));
            break;
    }
    if (save) app::Save();
    LOGI("menu: %s is now %s%s", kLabels[row], Value(row).c_str(), save ? "" : " (the joined player's own)");
}


// ---- the page ---------------------------------------------------------------------------------------------------

// How the game lays a string out in a text box (0x140010 and the line breaker's 0x1D5770 and 0x1D5A80, from the
// game's code; none of it is what one would guess):
//  - the lines are not broken at the box's width but at a share of it that the game picks for each string: of 75,
//    80, 70, 85, 65, 90, 60 and 95 per cent, in this order, the first at which the whole string is one line, or
//    at which it makes no more lines than the widget may have and its last line would be half full or more (the
//    others taken five per cent narrower); failing all, the one with the fullest last line. So a string is one
//    line only while it is narrower than 90 per cent of its box, and a string just over that is not broken near
//    its end but where the game likes it;
//  - the last line the widget may have is as wide as the box, and what is over is left out;
//  - a word that is wider than a line ends the breaking: the rest of the string stays one line, cut off by the box;
//  - the lines stand on the box's lower margin, and the box cuts off what is above it: of a row's two lines the
//    upper one is gone (a row with a friend's PC name and the delay showed "ms)" and nothing else).
// So nothing here reckons: the page lays a string out with the game's own code in a widget that is never shown
// (the probe: the rows' and the instructions' template, the box's width and as many lines as that widget may
// have) and reads the result, and each widget's own layout of what it shows is read back and said in the record.
struct Fit {
    int lines = 0;       // how many lines (0: it cannot be told now)
    bool whole = true;   // all of the string is in them: nothing left out after the last line the widget may have
    float widest = 0;    // the widest line, in the page's units
    std::string broken;  // the lines as they are, " / " between them
    bool In(int most, float width) const { return lines >= 1 && lines <= most && whole && widest <= width; }
};
// what a text widget's last layout made of its string
Fit Laid(uint32_t widget) {
    Fit fit;
    fit.lines = int(kernel::R32(widget + kLines));
    uint32_t copy = kernel::R32(widget + kCopy), starts = kernel::R32(widget + kStarts), string = kernel::R32(widget + kString);
    if (fit.lines < 1 || fit.lines > 64 || !copy || !starts || !string) return fit;
    fit.widest = ReadF(widget + kWidest) * ReadF(widget + kScaleX);
    uint32_t length = 0;  // (the string itself is whole; the breaks are zeros written into the widget's copy of it)
    while (length < 2000 && kernel::R16(string + length * 2)) length++;
    uint32_t end = 0;
    for (int l = 0; l < fit.lines; l++) {
        uint32_t at = kernel::R32(starts + l * 4);
        if (at < copy || at > copy + length * 2) return fit;
        uint32_t i = (at - copy) / 2;
        if (l) fit.broken += " / ";
        for (; i < length && kernel::R16(copy + i * 2); i++) {
            uint16_t c = kernel::R16(copy + i * 2);
            fit.broken += c >= 32 && c < 127 ? char(c) : '?';
        }
        end = i;
    }
    fit.whole = end >= length;
    return fit;
}
Fit Lay(X86Context& ctx, const std::string& text, float width, uint32_t most) {
    Fit fit;
    uint32_t probe = g_page.probe;
    if (text.empty()) {
        fit.lines = 1;
        return fit;
    }
    if (!probe || !most || most > 64) return fit;
    if (g_page.probe_most != most) {
        ThisCall(ctx, kSetLinesMost, probe, {most});
        g_page.probe_most = most;
    }
    WriteF(probe + kW, width);
    SetText(ctx, probe, text);
    if (!ThisCall(ctx, kLayout, probe, {})) return fit;
    return Laid(probe);
}
Fit LayRow(X86Context& ctx, const std::string& text) { return Lay(ctx, text, g_page.row_width, g_page.row_most); }
Fit LayWords(X86Context& ctx, const std::string& text) { return Lay(ctx, text, g_page.words ? ReadF(g_page.words + kW) : 0, g_page.words_most); }
// (a row: one line, and no wider than the game itself lets a line be, nine tenths of the box. A line with a word
// too long to break can be wider, and then it reaches the picture beside the rows)
bool RowFits(const Fit& fit) { return fit.In(1, g_page.row_width * 0.9f); }
bool WordsFit(const Fit& fit) { return fit.In(g_page.words_lines, g_page.words ? ReadF(g_page.words + kW) : 0); }
// test aid: S2_TEST_MENU_FIT=<file> lays out every text of that file when the page is built (one a line: "R text"
// a row's, "H text" the instructions'; before it "x " for one that is meant not to fit, "? " for one of several
// wordings, said and not counted), and the record says what the game makes of each
// (scripts\online\menu_texts.txt, tools\menufit.sh)
void FitCheck(X86Context& ctx) {
    const char* file = std::getenv("S2_TEST_MENU_FIT");
    if (!file || !g_page.probe || !g_page.words) return;
    std::FILE* f = std::fopen(file, "rb");
    if (!f) {
        LOGW("menu: fit check: %s cannot be read", file);
        return;
    }
    char line[512];
    int texts = 0, long_rows = 0, long_words = 0, wrong = 0;
    while (std::fgets(line, sizeof line, f)) {
        std::string text = line;
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
        bool meant = text.rfind("x ", 0) == 0, either = text.rfind("? ", 0) == 0;
        if (meant || either) text.erase(0, 2);
        bool row = text.rfind("R ", 0) == 0;
        if (text.size() < 3 || (!row && text.rfind("H ", 0) != 0)) continue;
        text.erase(0, 2);
        float all = Lay(ctx, text, 20000.0f, 1).widest;  // (the whole string as one line, in a box that is wide enough for anything)
        Fit fit = row ? LayRow(ctx, text) : LayWords(ctx, text);
        bool fits = row ? RowFits(fit) : WordsFit(fit);
        texts++, long_rows += row && !fits && !meant && !either, long_words += !row && !fits && !meant && !either, wrong += meant && fits;
        LOGI("menu: fit check: %s, %d line%s, %.0f wide (%.0f in all)%s%s: \"%s\"", row ? "row" : "words", fit.lines, fit.lines == 1 ? "" : "s", fit.widest, all,
             fit.whole ? "" : ", THE END IS LEFT OUT",
             fits ? (meant ? " (MEANT TO BE TOO LONG, AND IS NOT)" : either ? " (fits)" : "")
                  : meant ? " (too long, as it is meant to be)" : either ? " (does not fit: a shorter wording is shown)" : " (TOO LONG)",
             fit.broken.c_str());
    }
    std::fclose(f);
    LOGI("menu: fit check: %d texts, %d rows and %d instructions too long, %d meant to be too long that are not (a row: one line of a box %.0f wide; the "
         "instructions: %d lines of a box %.0f wide)",
         texts, long_rows, long_words, wrong, g_page.row_width, g_page.words_lines, ReadF(g_page.words + kW));
}

// The widgets follow the state: focus, what each row says, and what the instructions say. Called on every input
// and once a frame; nothing is touched that already says the right thing.
void MoveFocusTo(int focus) { g_page.focus = focus; }
void Refresh(X86Context& ctx) {
    if (!g_page.screen) return;
    auto state = [&](uint32_t widget, uint32_t want) {
        if (widget && kernel::R32(widget + kState) != want) Method(ctx, widget, kSetState, {want});
    };
    bool seconds = SecondsPage();
    if (seconds != g_page.seconds) {  // (the page is built once and can be either: who opened it decides)
        g_page.seconds = seconds;
        if (seconds && (g_page.focus == 0 || !Visible(g_page.focus - 1))) MoveFocusTo(kChar2 + 1);
        else if (!seconds && g_page.focus > 0 && !Visible(g_page.focus - 1)) MoveFocusTo(0);
    }
    if (OnlineRows()) OnlineRead();
    // (a row can go from under the focus: Player 2's volume when the joined player leaves while his page is up)
    if (g_page.focus > 0 && !Visible(g_page.focus - 1)) MoveFocusTo(seconds ? kChar2 + 1 : kSection + 1);
    std::string title = seconds ? "PLAYER 2 SETTINGS" : "DISPLAY AND CO-OP";
    if (g_page.title && title != g_page.title_text) {
        SetText(ctx, g_page.title, title);
        g_page.title_text = title;
    }
    bool plain = seconds;  // (no brightness on Player 2's page)
    if (plain != g_page.plain) {
        g_page.plain = plain;
        if (g_page.slider) Method(ctx, g_page.slider, kSetState, {plain ? kHidden : kIdle});
    }
    state(g_page.caption, plain ? kHidden : g_page.focus == 0 ? kHighlighted : kIdle);
    int slot = 0;
    for (int r = 0; r < kRows; r++) {
        if (!g_page.rows[r]) continue;
        bool focused = g_page.focus == r + 1, visible = Visible(r);
        if (visible) {  // the next free line (Player 2's page starts higher: there is no slider on it)
            float y = (seconds ? g_page.slot_top - 36.0f : g_page.slot_top) + g_page.slot_step * float(slot++) - g_page.margin;
            if (std::fabs(y - g_page.row_y[r]) > 0.01f) WriteF(g_page.rows[r] + kY, y), g_page.row_y[r] = y;
        }
        state(g_page.rows[r], !visible ? kHidden : focused ? kHighlighted : kIdle);
        // The witness: what the row's own widget made of what it says (the game lays it out when it draws it; a
        // new text takes the old layout away, 0x13F610, so a layout that is there is of the text the row has).
        // Not before the row has a text of this page: a row that was never shown still holds the template's
        // own words, four lines of them.
        if (visible && !g_page.row_seen[r] && !g_page.shown[r].empty() && kernel::R32(g_page.rows[r] + kLines)) {
            g_page.row_seen[r] = true;
            Fit drawn = Laid(g_page.rows[r]);
            if (!RowFits(drawn))
                LOGW("menu: the row \"%s\" is NOT in one line: the game draws it as %d lines, %.0f wide%s: \"%s\"", kLabels[r], drawn.lines, drawn.widest,
                     drawn.whole ? "" : ", the end left out", drawn.broken.c_str());
        }
        // (of the row's wordings the first that the game's own layout leaves in one line)
        Texts texts = visible ? RowTexts(r, focused) : Texts{Wording(std::string())};
        if (texts.front().text == g_page.asked[r]) continue;
        g_page.asked[r] = texts.front().text;
        // (each wording as it is, and with one blank after its colon instead of two: that is a few units narrower,
        // and it steps off the widths at which the game breaks a line that would fit)
        auto tight = [](std::string s) {
            if (size_t at = s.find(":  "); at != std::string::npos) s.erase(at + 1, 1);
            return s;
        };
        std::string text;
        size_t k = 0;
        Fit fit;
        // test aid: S2_TEST_MENU_ASBEFORE=1 shows every text in its first wording whether it fits or not, as the
        // page did before it asked the game's layout (the twin of a test of this)
        static const bool as_before = std::getenv("S2_TEST_MENU_ASBEFORE") != nullptr;
        if (as_before) texts.erase(texts.begin() + 1, texts.end()), texts[0].widest.clear();
        for (bool found = false; k < texts.size() && !found; k += !found) {
            for (int narrow = 0; narrow < (as_before ? 1 : 2) && !found; narrow++) {
                text = narrow ? tight(texts[k].text) : texts[k].text;
                if (narrow && text == texts[k].text) break;
                fit = LayRow(ctx, text);
                if (!RowFits(fit)) continue;
                std::string most = narrow ? tight(texts[k].widest) : texts[k].widest;
                found = most.empty() || most == text || RowFits(LayRow(ctx, most));
            }
        }
        if (k == texts.size()) {  // nothing fits: the shortest wording, and the record says so (below)
            k = texts.size() - 1;
            text = texts[k].text;
            fit = LayRow(ctx, text);
        }
        if (text == g_page.shown[r]) continue;
        SetText(ctx, g_page.rows[r], text);
        g_page.shown[r] = text;
        g_page.row_seen[r] = false;
        if (!visible) continue;
        // (the record has every row as it reads; of the row with the delay every new wording, and a new number
        // in the same wording at most once in five seconds)
        static Clock::time_point link_said{};
        static std::string link_wording;
        Clock::time_point now = Clock::now();
        std::string wording = text;
        for (char& c : wording)
            if (c >= '0' && c <= '9') c = '#';
        if (r != kLink || wording != link_wording || now - link_said >= std::chrono::seconds(5)) {
            if (r == kLink) link_said = now, link_wording = wording;
            LOGI("menu: the row \"%s\" now reads \"%s\" (%.0f wide)%s", kLabels[r], text.c_str(), fit.widest,
                 k ? " (a shorter wording: the longer one does not fit in one line)" : text != texts[k].text ? " (one blank after the colon: with two it does not fit)" : "");
        }
        if (!RowFits(fit)) LOGW("menu: the row \"%s\" does not fit in its line (%d lines, %.0f wide): \"%s\"", kLabels[r], fit.lines, fit.widest, fit.broken.c_str());
    }
    if (!g_page.words) return;
    // (the witness for the instructions, as for the rows)
    if (!g_page.words_seen && !g_page.help.empty() && kernel::R32(g_page.words + kLines)) {
        g_page.words_seen = true;
        Fit drawn = Laid(g_page.words);
        if (!WordsFit(drawn))
            LOGW("menu: the page's words do NOT fit their box: the game draws them as %d lines, %.0f wide%s: \"%s\"", drawn.lines, drawn.widest,
                 drawn.whole ? "" : ", the end left out", drawn.broken.c_str());
        else LOGI("menu: the page's words are drawn as %d line%s: \"%s\"", drawn.lines, drawn.lines == 1 ? "" : "s", drawn.broken.c_str());
    }
    std::string help = Help();
    if (help != g_page.help_asked) {
        g_page.help_asked = help;
        if (!help.empty()) {
            Fit fit = LayWords(ctx, help);
            static const bool as_before = std::getenv("S2_TEST_MENU_ASBEFORE") != nullptr;
            if (!WordsFit(fit) && !as_before) {  // more than the box shows: once more without the friend's PC's name
                g_no_name = true;
                std::string plain = Help();
                g_no_name = false;
                if (plain != help) {
                    Fit other = LayWords(ctx, plain);
                    if (WordsFit(other) || other.lines < fit.lines) help = plain, fit = other;
                }
            }
            LOGI("menu: the page's words now read \"%s\" (%d lines)", help.c_str(), fit.lines);
            if (!WordsFit(fit))
                LOGW("menu: the page's words do not fit their box (%d lines of %d, %.0f wide%s): \"%s\"", fit.lines, g_page.words_lines, fit.widest,
                     fit.whole ? "" : ", the end left out", fit.broken.c_str());
        }
        g_page.help_next = help;
    }
    help = g_page.help_next;
    if (help == g_page.help) return;
    uint32_t words = g_page.words;
    if (g_page.help.empty()) {  // the game's own words are up: what they are, to put them back later
        g_page.words_id = kernel::R32(words + kTextId);
        g_page.words_own.clear();
        uint32_t at = kernel::R32(words + kString), size = kernel::R32(words + kStringSize);
        if (!g_page.words_id && at && size > 1 && size <= kScratchChars)
            for (uint32_t i = 0; i + 1 < size; i++) g_page.words_own.push_back(kernel::R16(at + i * 2));
    }
    if (!help.empty()) SetText(ctx, words, help);
    else if (g_page.words_id) ThisCall(ctx, kSetTextId, words, {g_page.words_id});
    else SetWide(ctx, words, g_page.words_own.data(), g_page.words_own.size());
    g_page.help = help;
    g_page.words_seen = false;
}

void MoveFocus(int dir) {
    int f = g_page.focus;
    for (int tries = 0; tries <= kRows + 1; tries++) {
        f = (f + dir + kRows + 1) % (kRows + 1);
        if (f == 0 ? !SecondsPage() : (Visible(f - 1) && Focusable(f - 1))) break;  // (0 is the brightness: not on Player 2's page)
    }
    g_page.focus = f;
}

// once a frame while the page is up (a setting can change elsewhere: the game's own Invert Pitch Axis; the rows of
// online play change by themselves)
void Tick(X86Context& ctx) {
    if (g_after_entry > 0) g_after_entry--;
    // a code or an address can be entered while its row is in focus, this PC has joined nobody and nobody has
    // joined it; the invite code can be copied while its row is in focus
    bool free = OnlineRows() && !game_net::Joined() && !game_net::HostHasPlayer();
    int row = !OnlineRows() ? -1 : g_page.focus == kInvite + 1 ? kInvite : free && g_page.focus == kJoin + 1 ? kJoin : free && g_page.focus == kAddress + 1 ? kAddress : -1;
    if (g_typing == 1 && row != kAddress) EntryEnd(false);  // (a friend came into this PC's game meanwhile)
    if (g_typing == 2 && row != kJoin) CodeEnd(false);
#ifdef _WIN32
    Keys(row);
#endif
    Refresh(ctx);
}

// B on a screen. The menu manager ([0x391D64], once a frame 0x13E080) does not send B to the screen: it asks the
// screen in front whether B closes it (the screen's method +0x30; 0x14E980, "yes", for this page and most others),
// then asks its controller whether 0x421 was pressed (0x1A09C0 through its user object at +0x68) and closes the
// screen itself. While a host's address is entered, B gives the entry up and the page stays.
bool BackCloses(X86Context& ctx) {
    if (g_typing) {
        uint32_t manager = kernel::R32(0x391D64);
        if (manager && ThisCall(ctx, 0x1A09C0, kernel::R32(0x384BC8), {manager + 0x68, kBack, 1})) {
            if (g_typing == 2) CodeEnd(false);
            else EntryEnd(false);
        }
        return false;
    }
    return g_after_entry == 0;
}


bool g_open_coop = false;  // the page being made is the main menu's "Co-op": it opens at the Co-op section
void Build(X86Context& ctx, uint32_t screen) {
    g_page = {};
    g_typing = 0;
    g_after_entry = 0;
    {   // (the friend's code entered last stays for the next time the page is opened)
        std::string code = g_online.code;
        g_online = {};
        g_online.code = code;
    }
    uint32_t children = kernel::R32(screen + kChildren), count = kernel::R32(screen + kCount);
    uint32_t slider = kernel::R32(screen + kSlider);
    // the page's own texts: the title is the highest, the button line the lowest, the instructions lie between
    // (their strings are not loaded yet, only their places are known)
    uint32_t title = 0, prompt = 0, words = 0;
    for (uint32_t i = 0; i < count && i < 32; i++) {
        uint32_t c = kernel::R32(children + i * 4);
        if (!c || kernel::R32(c) != kTextMethods) continue;
        if (!title || ReadF(c + kY) < ReadF(title + kY)) title = c;
        if (!prompt || ReadF(c + kY) > ReadF(prompt + kY)) prompt = c;
    }
    for (uint32_t i = 0; i < count && i < 32; i++) {
        uint32_t c = kernel::R32(children + i * 4);
        if (!c || kernel::R32(c) != kTextMethods || c == title || c == prompt) continue;
        if (!words || ReadF(c + kH) > ReadF(words + kH)) words = c;
    }
    if (!slider || !title || !prompt || !words) {
        LOGW("menu: the Brightness page is not laid out as expected (%u children), no display rows", count);
        return;
    }
    // The page is laid out again, evenly, from what was measured on the original (640 x 480 units, tops of the
    // drawn lines): title 77, instructions 196 to 271 (five lines 16.5 apart), slider 291 to 312, button line 410.
    // Now: title, instructions from 116, "Brightness" at 206, slider from 222, rows 20 apart from 261 (at most
    // six lines: a section's heading and its five rows), button line;
    // the gaps between the blocks are 21, 15, 7, 18 and 19.
    //
    // A text widget draws its lines in the middle of its box less the template's margins (properties 0x1E above
    // and 0x1F below, fractions of the layout height [0x391D7C] times [0x3384D4]; 0 and about 54 for the
    // instructions' template) and clips them to the box, so a one-line box is margin + line + margin high and
    // starts the upper margin above its line. A line's glyphs start 3.4 under the line's top. The boxes overlap,
    // the lines do not.
    uint32_t tmpl = kernel::R32(words + kTemplate);
    float unit = ReadF(0x391D7C) * ReadF(0x3384D4);
    uint32_t p_top = Property(ctx, tmpl, 0x1E), p_bottom = Property(ctx, tmpl, 0x1F);
    float margin_top = p_top ? ReadF(p_top) * unit : 0, margin_bottom = p_bottom ? ReadF(p_bottom) * unit : 0;
    constexpr float kLine = 17.0f, kGlyphTop = 3.4f, kGlyphHeight = 10.0f;
    constexpr float kWordsUp = 80.0f;         // the instructions move up by this much
    constexpr float kSliderUp = 69.0f;        // and the slider by this much
    constexpr float kSliderDrawnTop = 6.2f, kSliderDrawnBottom = 27.4f;  // where its picture lies in its box
    constexpr float kCaptionGap = 7.0f, kRowsGap = 18.0f, kStep = 20.0f;  // (at most six lines show at a time: a section)
    if (margin_top < 0 || margin_top > 100 || margin_bottom < 0 || margin_bottom > 100) {
        LOGW("menu: unexpected text margins %.1f %.1f, no display rows", margin_top, margin_bottom);
        return;
    }
    WriteF(words + kY, ReadF(words + kY) - kWordsUp);
    float slider_y = ReadF(slider + kY) - kSliderUp;
    WriteF(slider + kY, slider_y);
    float caption_top = slider_y + kSliderDrawnTop - kCaptionGap - kGlyphHeight - kGlyphTop;
    float top = slider_y + kSliderDrawnBottom + kRowsGap - kGlyphTop;
    float step = kStep;
    constexpr int kMostLines = 7;  // the section row and the six rows of the longest sections (Display; Co-op while it is Online)
    float last_bottom = top + step * (kMostLines - 1) + kGlyphTop + kGlyphHeight;
    if (last_bottom > ReadF(prompt + kY)) {
        LOGW("menu: no room for the display rows (%.0f to %.0f)", top, ReadF(prompt + kY));
        return;
    }
    // wider than the instructions' box (the longest row, a 5120 x 1440 desktop, is about 300 wide), about the
    // same middle, inside the picture
    constexpr float kRowWidth = 336.0f;
    float w = std::max(ReadF(words + kW), kRowWidth);
    float x = std::clamp(ReadF(words + kX) + (ReadF(words + kW) - w) / 2, 8.0f, 632.0f - w);
    auto line = [&](float line_top) -> uint32_t {
        uint32_t t = kernel::CallGuest(ctx, kAlloc, {0, 0xC0});
        if (!t) return 0;
        ThisCall(ctx, kTextCtor, t, {tmpl});
        WriteF(t + kX, x);
        WriteF(t + kY, line_top - margin_top);
        WriteF(t + kW, w);
        WriteF(t + kH, margin_top + kLine + margin_bottom);
        ThisCall(ctx, kAddChild, screen, {t});
        return t;
    };
    g_page.caption = line(caption_top);
    if (g_page.caption) SetText(ctx, g_page.caption, "Brightness");
    for (int r = 0; r < kRows; r++) {
        g_page.rows[r] = line(top);  // (Refresh gives each visible row its line)
        g_page.row_y[r] = top - margin_top;
        if (!g_page.rows[r]) return;
    }
    // (the widget that is never shown, and what the rows' and the instructions' boxes hold: Lay)
    g_page.probe = line(top);
    g_page.row_width = w;
    g_page.row_most = kernel::R32(g_page.rows[0] + kLinesMost);
    g_page.words_most = kernel::R32(words + kLinesMost);
    g_page.words_lines = std::clamp(int((ReadF(words + kH) - margin_top - margin_bottom) / 16.5f + 0.25f), 1, int(std::max<uint32_t>(g_page.words_most, 1)));
    if (g_page.probe) {
        Method(ctx, g_page.probe, kSetState, {kHidden});
        g_page.probe_most = kernel::R32(g_page.probe + kLinesMost);
        Fit one = Lay(ctx, "Brightness", w, g_page.row_most);
        float digit_width = 0;
        for (char c = '0'; c <= '9'; c++)
            if (float width = Lay(ctx, std::string(10, c), 20000.0f, 1).widest; width > digit_width) digit_width = width, g_wide_digit = c;
        uint32_t p_left = Property(ctx, tmpl, 0x20), p_right = Property(ctx, tmpl, 0x21), p_across = Property(ctx, tmpl, 0x18),
                 p_down = Property(ctx, tmpl, 0x19);
        float unit_x = ReadF(0x391D78) * ReadF(0x3384D4);
        LOGI("menu: the page's text boxes: a row %.0f x %.0f, at most %u lines; the instructions %.0f x %.0f, at most %u lines, %d shown; margins left %.1f "
             "right %.1f top %.1f bottom %.1f; alignment %u across, %u down; a line is %.1f high, scale %.2f x %.2f; \"Brightness\" is %.0f wide; the widest digit "
             "is %c (%.1f)",
             w, margin_top + kLine + margin_bottom, g_page.row_most, ReadF(words + kW), ReadF(words + kH), g_page.words_most, g_page.words_lines,
             p_left ? ReadF(p_left) * unit_x : 0, p_right ? ReadF(p_right) * unit_x : 0, margin_top, margin_bottom, p_across ? kernel::R32(p_across) : 99,
             p_down ? kernel::R32(p_down) : 99, one.lines ? ReadF(g_page.probe + kTall) * ReadF(g_page.probe + kScaleY) / float(one.lines) : 0,
             ReadF(g_page.probe + kScaleX), ReadF(g_page.probe + kScaleY), one.widest, g_wide_digit, digit_width / 10);
    }
    g_page.slot_top = top, g_page.slot_step = step, g_page.margin = margin_top;
    g_page.title = title;
    g_page.prompt = prompt;
    g_page.seconds = false;
    g_section = g_open_coop ? 1 : 0;
    g_page.screen = screen;
    g_page.slider = slider;
    g_page.words = words;
    // the title is one line: its box is made wide enough for the longer name (the same middle)
    constexpr float kTitleWider = 80.0f;
    WriteF(title + kX, ReadF(title + kX) - kTitleWider / 2);
    WriteF(title + kW, ReadF(title + kW) + kTitleWider);
    SetText(ctx, title, "DISPLAY AND CO-OP");  // (the title font's P is drawn with a straight right side)
    g_page.title_text = "DISPLAY AND CO-OP";
    if (g_open_coop && !SecondsPage()) MoveFocusTo(kCoop + 1);  // (Player 2's page: his rows, Refresh)
    FitCheck(ctx);
    Refresh(ctx);
    LOGI("menu: Display and Co-op page built, rows from %.0f, %.1f apart (text margins %.1f and %.1f), %zu resolutions", top, step,
         margin_top, margin_bottom, Sizes().size());
}

}  // namespace

// The front end: the logo films, the title screen, or the main menu with whatever it has opened (Options, the pages
// before a new game, the list of saved games). There the controller that is used becomes controller 1 (pad.cpp; the
// runtime's input.cpp). Not once a game is under way. Until 2026-11-28 the rule was "no level is in play", and that
// is also true between two levels and while a checkpoint is loaded again: a Player 2 who kept his stick pushed over
// through a loading screen while Player 1 let his go would have come out of it as Player 1. (Found reading the
// code in the audit of 2026-11-28; the rule had never been run with two controllers.) The screens are told by their
// method tables: 0x341B70 the logo films, 0x3419E8 the title, 0x342198 the main menu.
std::atomic<bool> g_front_end{true};
bool FrontEnd() { return g_front_end.load(); }
void NoteFrontEnd() {
    uint32_t manager = kernel::R32(0x391D64);
    if (!manager || !mem::Spans(manager, kCount + 4)) return;  // (before the menus exist: the front end is to come)
    uint32_t screens = kernel::R32(manager + kChildren), count = kernel::R32(manager + kCount);
    if (count > 64 || (count && !screens)) return;
    bool front = false;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t screen = kernel::R32(screens + i * 4);
        uint32_t methods = screen && mem::Spans(screen, 4) ? kernel::R32(screen) : 0;
        front |= methods == 0x341B70 || methods == 0x3419E8 || methods == 0x342198;
    }
    if (!count) return;  // (no screen at all for a moment: as it was)
    if (front != g_front_end.load())
        LOGI("menu: %s", front ? "the front end is up (the title or the main menu): the controller that is used there is controller 1"
                               : "the front end is left: the controllers keep their players from here on");
    g_front_end = front;
}

std::vector<uint32_t> g_p1_only;  // the pause screen's items that are Player 1's alone
std::atomic<bool> g_p1_item{false};
bool PauseItemP1Only() { return g_p1_item.load(); }
bool Typing() { return g_typing.load() != 0; }  // a code or an address is being entered on the page (pad.cpp: the keyboard's letters are no buttons meanwhile)

// The pause screen's title says who paused, in co-op: "PLAYER 2 PAUSED" where the game writes "PAUSE". The title is
// one of the screen's own text widgets (the newest screen of the menu manager [0x391D64]; screens at +0x50, count
// +0x58; a screen's widgets the same way; a text widget's words at +0x68, their count with the end at +0x6C), so
// the game draws it, in its font, on its strip of paper, once for both players. pauser 0: not paused.
// tests: S2_MENU_TRACE=1 logs the words of the newest screen's widgets whenever another screen comes to the top
void TraceTop() {
    // (always since 2026-11-26: where in the menus the player is belongs in every session log; the widgets' words
    // only with S2_MENU_TRACE, except the first few with any, which name the screen)
    static const bool trace = std::getenv("S2_MENU_TRACE") != nullptr;
    static uint32_t before = 0;
    uint32_t manager = kernel::R32(0x391D64);
    uint32_t screens = manager ? kernel::R32(manager + kChildren) : 0, count = manager ? kernel::R32(manager + kCount) : 0;
    uint32_t top = screens && count && count <= 64 ? kernel::R32(screens + (count - 1) * 4) : 0;
    if (top == before || !top || !mem::Spans(top, kCount + 4)) return;
    before = top;
    uint32_t widgets = kernel::R32(top + kChildren), n = kernel::R32(top + kCount);
    LOGI("menu: screen %08X is on top (%u screens, %u widgets, methods %08X)", top, count, n, kernel::R32(top));
    int named = 0;
    for (uint32_t i = 0; widgets && i < n && i < 64 && (trace || named < 3); i++) {
        uint32_t w = kernel::R32(widgets + i * 4);
        uint32_t size = 0, at = WordsOf(w, size);
        if (!at) continue;
        std::string text;
        for (uint32_t k = 0; k + 1 < size; k++) {
            uint16_t c = kernel::R16(at + k * 2);
            text += c >= 32 && c < 127 ? char(c) : '?';
        }
        named++;
        LOGI("menu:   widget %u (state %u): \"%s\"", i, kernel::R32(w + kState), text.c_str());
    }
}

// The game's own "Invert Pitch Axis" (Options, Controller Settings) is kept between runs, and is off until the player
// turns it on (the owner, 2026-11-26: "keeps getting reset every time I launch the game again, it should be off by
// default"). The game keeps its options in an object at 0x392158 (methods 0x347C44; the switches in the word at
// +0x50, bit 0x10 = inverted) and starts every run with them at their defaults, inverted among them: they only
// come from Suffering2.cfg through the Options menu's "Save Settings" and "Load Settings". Here the port's own
// settings file holds the choice (invert_pitch). A change made on the Controller Settings screen (methods
// 0x3414D0, or within a moment of it closing) is the player's and is kept; any other change is the game putting its
// own value back, and is undone.
uint32_t g_invert_pitch = 0;
void KeepInvert() {
    constexpr uint32_t kControllerScreen = 0x3414D0;
    if (!mem::IsCommitted(kSwitches) || kernel::R32(kOptions) != 0x347C44) return;
    static Clock::time_point on_screen{};
    uint32_t manager = kernel::R32(0x391D64);
    uint32_t screens = manager ? kernel::R32(manager + kChildren) : 0, count = manager ? kernel::R32(manager + kCount) : 0;
    uint32_t top = screens && count && count <= 64 ? kernel::R32(screens + (count - 1) * 4) : 0;
    if (top && mem::IsCommitted(top) && kernel::R32(top) == kControllerScreen) on_screen = Clock::now();
    uint32_t switches = kernel::R32(kSwitches);
    bool now = (switches & kInverted) != 0, want = g_invert_pitch != 0;
    if (now == want) return;
    if (Clock::now() - on_screen < std::chrono::milliseconds(1500)) {
        g_invert_pitch = now ? 1 : 0;
        app::Save();
        LOGR("menu: Invert Pitch Axis is now %s, kept for the next runs", now ? "Yes" : "No");
    } else {
        kernel::W32(kSwitches, switches ^ kInverted);
        LOGI("menu: the game had Invert Pitch Axis at %s; it is put back to the player's %s", now ? "Yes" : "No", want ? "Yes" : "No");
    }
}

void PauseTitle(X86Context& ctx, int pauser, bool menu_up) {
    TraceTop();
    NoteFrontEnd();
    KeepInvert();
    static uint32_t titled = 0;  // the widget that was changed
    static int shown = 0;
    static const uint32_t grey = std::getenv("S2_MENU_GREY") ? uint32_t(std::atoi(std::getenv("S2_MENU_GREY"))) : 3;
    static std::vector<uint32_t> greyed;  // the entries greyed here for Player 2
    // Player 2's pause menu becomes Player 1's while it is up (coop.cpp: Player 2 left the game, his controller is
    // gone, or nothing comes from his PC): the entries greyed for Player 2 are Player 1's to choose again, and the
    // title says whose menu it is. Only widgets that are still on one of the menu manager's screens are touched.
    auto on_a_screen = [](uint32_t widget) {
        uint32_t manager = kernel::R32(0x391D64);
        uint32_t screens = manager ? kernel::R32(manager + kChildren) : 0, count = manager ? kernel::R32(manager + kCount) : 0;
        if (!screens || !count || count > 64) return false;
        for (uint32_t n = 0; n < count; n++) {
            uint32_t screen = kernel::R32(screens + n * 4);
            if (!screen || !mem::Spans(screen, kCount + 4)) continue;
            uint32_t widgets = kernel::R32(screen + kChildren), widget_count = kernel::R32(screen + kCount);
            if (!widgets || widget_count > 64) continue;
            for (uint32_t i = 0; i < widget_count; i++)
                if (kernel::R32(widgets + i * 4) == widget) return true;
        }
        return false;
    };
    auto give_back = [&](const char* title) {
        int back = 0;
        for (uint32_t widget : greyed)
            if (on_a_screen(widget) && mem::Spans(widget, kState + 4) && kernel::R32(widget + kState) == grey) Method(ctx, widget, kSetState, {kIdle}), back++;
        greyed.clear();
        g_p1_item = false;
        bool there = titled && on_a_screen(titled);
        if (there) SetText(ctx, titled, title);
        LOGR("menu: Player 2's pause menu is Player 1's now: %d entries are his to choose again, the title %s \"%s\"", back, there ? "says" : "is gone with its screen, it would say", title);
    };
    if (!pauser) {
        // (Player 2 is out of the game and the menu is still up: one player's menu, with the game's own title)
        // (menu_up: the game's time is still stopped by its pause menu; a menu that is closing keeps its words)
        if (menu_up && shown == 2 && titled && on_a_screen(titled)) give_back("PAUSE");
        else if (menu_up && shown == 1 && titled && on_a_screen(titled)) SetText(ctx, titled, "PAUSE"), LOGI("menu: the pause screen's title is the game's own again (one player)");
        titled = 0, shown = 0;  // (the screen is gone with its widgets; the next pause makes new ones)
        g_p1_only.clear();
        greyed.clear();
        g_p1_item = false;
        return;
    }
    if (pauser == 1 && shown == 2) give_back("P1 PAUSED"), shown = 1;
    // Player 2's pause: Save Game, Load Game and Quit Game are Player 1's (decided 2026-11-25). They are shown
    // greyed (the widget's state S2_MENU_GREY, 3 unless named) and A does nothing on them (pad.cpp asks
    // PauseItemP1Only; the item in focus is the highlighted one).
    if (pauser == 2 && shown == pauser) {
        bool on_one = false;
        auto to_grey = [&](uint32_t widget) {
            Method(ctx, widget, kSetState, {grey});
            if (std::find(greyed.begin(), greyed.end(), widget) == greyed.end()) greyed.push_back(widget);
        };
        // The Options list (the screen with the method table 0x3417D8, its entries the odd widgets from 5 on, as in
        // the pause screen): for Player 2 only "Display and Co-op" can be chosen, which is his settings page then.
        // The others are the host's game's settings (sound, controls, subtitles): greyed, and A does nothing on one
        // that still has the focus.
        {
            uint32_t manager = kernel::R32(0x391D64);
            uint32_t list = manager ? kernel::R32(manager + kChildren) : 0, n = manager ? kernel::R32(manager + kCount) : 0;
            uint32_t top = list && n && n <= 64 ? kernel::R32(list + (n - 1) * 4) : 0;
            if (top && mem::Spans(top, kCount + 4) && kernel::R32(top) == 0x3417D8) {
                uint32_t widgets = kernel::R32(top + kChildren), wn = kernel::R32(top + kCount);
                for (uint32_t i = 5; widgets && i < wn && i < 64; i += 2) {
                    uint32_t widget = kernel::R32(widgets + i * 4);
                    if (!widget || !mem::Spans(widget, kStringSize + 3)) continue;
                    uint32_t size = 0, at = WordsOf(widget, size, 18, 18);
                    bool mine = at && kernel::R16(at) == 'D' && kernel::R16(at + 2 * 12) == 'C';  // "Display and Co-op"
                    if (mine) continue;
                    uint32_t state = kernel::R32(widget + kState);
                    on_one |= state == kHighlighted;
                    if (state == kIdle) to_grey(widget);
                }
            }
        }
        for (uint32_t widget : g_p1_only) {
            if (!mem::Spans(widget, kState + 4)) continue;
            uint32_t state = kernel::R32(widget + kState);
            on_one |= state == kHighlighted;
            if (state == kIdle) to_grey(widget);
        }
        g_p1_item = on_one;
    }
    if (shown == pauser) return;
    uint32_t manager = kernel::R32(0x391D64);
    uint32_t screens = manager ? kernel::R32(manager + kChildren) : 0, count = manager ? kernel::R32(manager + kCount) : 0;
    if (!screens || !count || count > 64) return;
    static const bool trace = std::getenv("S2_MENU_TRACE") != nullptr;
    auto words = [](uint32_t widget) {
        std::string out;
        uint32_t size = 0, at = WordsOf(widget, size);
        if (!at) return out;
        for (uint32_t i = 0; i + 1 < size; i++) {
            uint16_t c = kernel::R16(at + i * 2);
            out += c >= 32 && c < 127 ? char(c) : '?';
        }
        return out;
    };
    for (uint32_t n = count; n-- > 0 && !titled;) {  // newest first: the pause screen is on top
        uint32_t screen = kernel::R32(screens + n * 4);
        if (!screen || !mem::Spans(screen, kCount + 4)) continue;
        uint32_t widgets = kernel::R32(screen + kChildren), widget_count = kernel::R32(screen + kCount);
        if (!widgets || widget_count > 64) continue;
        for (uint32_t i = 0; i < widget_count; i++) {
            uint32_t widget = kernel::R32(widgets + i * 4);
            std::string text = words(widget);
            if (trace && !text.empty()) LOGI("menu: screen %u widget %u says \"%s\"", n, i, text.c_str());
            if (text == "PAUSE" || text == "Pause" || text == "PAUSED") titled = widget;
            if (text == "Save Game" || text == "Load Game" || text == "Quit Game" || text == "Revert To Last Checkpoint") g_p1_only.push_back(widget);
        }
    }
    if (!titled) return;
    SetText(ctx, titled, pauser == 2 ? "P2 PAUSED" : "P1 PAUSED");
    shown = pauser;
    LOGI("menu: the pause screen's title says Player %d paused", pauser);
}
}  // namespace game_menu

X86_EXTERN_FUNC(__imp__sub_0014BF00);
X86_EXTERN_FUNC(__imp__sub_001598A0);
X86_EXTERN_FUNC(__imp__sub_0014BEE0);
X86_EXTERN_FUNC(__imp__sub_0014BDA0);
X86_EXTERN_FUNC(__imp__sub_0014C340);
X86_EXTERN_FUNC(__imp__sub_0014AE60);
X86_EXTERN_FUNC(__imp__sub_00157A60);
X86_EXTERN_FUNC(__imp__sub_00154550);

// the Brightness screen's constructor (this, template): the page as the game makes it, then the display rows.
// The game makes the screen in two places: for the Options menu (0x14B97C; the main menu's Co-op makes it the same
// way, OpenCoop) and in the main menu's code before a new game starts (0x157652). Before a new game it is the
// game's own brightness page and nothing more: until 2026-11-26 it had the display and co-op rows there too, and
// the owner asked for them to go ("i dont want to be able to change my resolution upon entering a new game ... the
// display for brightness is fine tho, it just made it a bit confusing when my friend joined"). Resolution and the
// rest are in Options, from the main menu and from the pause menu.
X86_FUNC(sub_0014BF00) {
    uint32_t screen = ctx.ecx;
    bool before_new_game = kernel::R32(ctx.esp) == 0x157657;  // (the address the call at 0x157652 returns to)
    __imp__sub_0014BF00(ctx, base);
    if (before_new_game) {
        LOGI("menu: the brightness page before a new game is the game's own (no display rows on it)");
        return;
    }
    game_menu::Build(ctx, screen);
}

// ---- the main menu's "Co-op" -----------------------------------------------------------------------------------------
// The main menu (its work each frame 0x157A60, this = the menu) has eleven entries (their text widgets at +0xC4)
// and does the chosen one's action when its way out has played: the action's number at +0x6C (0xF none), through
// the jump table at 0x1582C8. Action 6 is "Friends", the console's online friends list (0x154550, then 0x1CC250),
// done only while the online service's switch ([0x384B58] + 0xBC) is on: on this port it never is, and the entry
// did nothing. It is now "Co-op": the entry says so, the switch reads as on for that one action, and the action
// opens the Display and Co-op page at its Co-op section (Off or Split screen, each player's look). The page is made
// as the Options menu makes it (0x14B8D0): its template is property 0x22 of the Options menu's template, which is
// property 0x0D of the main menu's own resource (0x154570; the resource's handle at [0x376B98], 0x15E310 loads it).
namespace game_menu {
constexpr char kFriendsName[] = "Co-op";  // (the place holds a word as long as "Friends")
// (the pause screen's own "Friends" is renamed the same way and opens the page: PauseFriends, OpenCoopFromPause)
// The main menu writes "Sign-in failed" in its corner: the console's online service, which is not there. The
// line's widget is hidden while it says so (seen in every picture of the main menu, 2026-11-26).
void HideSignIn(X86Context& ctx, uint32_t menu) {
    uint32_t children = kernel::R32(menu + kChildren), count = kernel::R32(menu + kCount);
    for (uint32_t i = 0; children && i < count && i < 64; i++) {
        uint32_t w = kernel::R32(children + i * 4);
        if (!w || !mem::Spans(w, kTextId + 4) || kernel::R32(w) != kTextMethods || kernel::R32(w + kState) == kHidden) continue;
        uint32_t size = 0, at = WordsOf(w, size, 8, 40);
        if (!at) continue;
        static const char kSays[] = "sign-in";
        bool same = true;
        for (uint32_t k = 0; k < 7 && same; k++) same = std::tolower(int(kernel::R16(at + k * 2) & 0xFF)) == kSays[k];
        if (!same) continue;
        Method(ctx, w, kSetState, {kHidden});
        static bool said = false;
        if (!said) said = true, LOGI("menu: the main menu's sign-in line (the console's online service) is hidden");
    }
}
void FriendsEntry(X86Context& ctx, uint32_t menu) {
    HideSignIn(ctx, menu);
    static uint32_t named = 0;
    if (named == menu) return;
    // (the entries' words are text widgets among the menu's children; they get their strings some frames after the
    // menu is made)
    // candidates: the menu's children, and what its eleven entry widgets (+0xC4) point at
    std::vector<uint32_t> found;
    uint32_t children = kernel::R32(menu + kChildren), count = kernel::R32(menu + kCount);
    for (uint32_t i = 0; children && i < count && i < 64; i++) found.push_back(kernel::R32(children + i * 4));
    for (uint32_t i = 0; i < 11; i++) {
        uint32_t e = kernel::R32(menu + 0xC4 + i * 4);
        if (!e || !mem::Spans(e, 0x100)) continue;
        found.push_back(e);
        for (uint32_t off = 0x10; off < 0x100; off += 4) found.push_back(kernel::R32(e + off));
        uint32_t inner = kernel::R32(e + kChildren), n = kernel::R32(e + kCount);
        for (uint32_t k = 0; inner && n < 16 && k < n && mem::IsCommitted(inner + k * 4 + 4); k++) found.push_back(kernel::R32(inner + k * 4));
    }
    for (uint32_t w : found) {
        uint32_t size = 0, at = WordsOf(w, size, 8, 16);
        if (!at) continue;
        static const char kWas[] = "friends";
        bool same = true;
        for (uint32_t k = 0; k < 7 && same; k++) same = std::tolower(int(kernel::R16(at + k * 2) & 0xFF)) == kWas[k];
        if (!same) continue;
        LOGI("menu: the main menu's Friends entry is now %s (its box: %.0f %.0f, %.0f x %.0f)", kFriendsName, ReadF(w + kX), ReadF(w + kY), ReadF(w + kW), ReadF(w + kH));
        SetText(ctx, w, kFriendsName);
        named = menu;
        return;
    }
}
// The pause screen's "Friends" (methods 0x342290; its actions by number at +0x6C, the jump table at 0x159AF0 in its
// once-a-frame method 0x1598A0: action 6 is 0x154550, done only while the online service's switch is on, which on
// this port it never is) is "Co-op" since 2026-11-27, as on the main menu (the owner: "remove it from the game, menus
// etc."): it opens the Display and Co-op page at its Co-op section (Player 2's own settings when the pause is his).
// The page is made the way the pause screen makes its Options menu (0x158D50): the Options template is property 0x0E
// of the menus' resource (0x15E310: its +4 holds the properties), the page's is property 0x22 of that, and the pause
// screen hides itself while the page is up (it shows itself again when it is on top once more).
// its entry's words: "Friends" becomes "Co-op", once for each pause screen (they come some frames after it is made)
void PauseFriends(X86Context& ctx, uint32_t pause) {
    static uint32_t named = 0;
    // (looked at every time: a new pause screen can be made at the address of the one before, and the owner's
    // session 32 showed "Friends" again; an entry already renamed no longer reads "Friends")
    if (!mem::Spans(pause, kCount + 4)) return;
    uint32_t widgets = kernel::R32(pause + kChildren), n = kernel::R32(pause + kCount);
    for (uint32_t i = 0; widgets && i < n && i < 64; i++) {
        uint32_t w = kernel::R32(widgets + i * 4);
        uint32_t size = 0, at = WordsOf(w, size, 8, 8);  // (its entries are buttons, not plain text widgets)
        if (!at) continue;
        static const char kWas[] = "Friends";
        bool same = true;
        for (uint32_t k = 0; k < 7 && same; k++) same = kernel::R16(at + k * 2) == uint16_t(kWas[k]);
        if (!same) continue;
        SetText(ctx, w, kFriendsName);
        named = pause, (void)named;
        static int said = 0;
        if (said++ < 3) LOGI("menu: the pause screen's Friends entry is now %s", kFriendsName);
        return;
    }
}
void OpenCoopFromPause(X86Context& ctx, uint32_t pause) {
    uint32_t res = kernel::CallGuest(ctx, 0x15E310, {});
    uint32_t bag = res && mem::Spans(res, 8) ? kernel::R32(res + 4) : 0;
    uint32_t at = bag ? Method(ctx, bag, 8, {0x0E, 0xFFFFFFFFu}) : 0;
    uint32_t options_tmpl = at && mem::Spans(at, 4) ? kernel::R32(at) : 0;
    uint32_t page_at = options_tmpl ? Property(ctx, options_tmpl, 0x22) : 0;
    uint32_t page_tmpl = page_at ? kernel::R32(page_at) : 0, manager = kernel::R32(0x391D64);
    LOGR("menu: Co-op from the pause menu: the Options template is %08X, the page's %08X", options_tmpl, page_tmpl);
    if (!page_tmpl || !manager) return;
    uint32_t page = kernel::CallGuest(ctx, kAlloc, {0, 0xD4});
    if (!page) return;
    g_open_coop = true;
    ThisCall(ctx, 0x14BF00, page, {page_tmpl});
    g_open_coop = false;
    Method(ctx, manager, 8, {page});
    Method(ctx, pause, kSetState, {2});
    kernel::W32(pause + 0x70, 0);  // (as 0x158D50 does after it)
}
void OpenCoop(X86Context& ctx, uint32_t menu) {
    kernel::CallGuest(ctx, 0x15E310, {});
    uint32_t options = Property(ctx, kernel::R32(0x376B98), 0x0D);
    uint32_t options_tmpl = options ? kernel::R32(options) : 0;
    uint32_t page_at = options_tmpl ? Property(ctx, options_tmpl, 0x22) : 0;
    uint32_t page_tmpl = page_at ? kernel::R32(page_at) : 0, manager = kernel::R32(0x391D64);
    LOGR("menu: Co-op: the Options template is %08X, the page's %08X", options_tmpl, page_tmpl);
    if (!page_tmpl || !manager) return;
    Method(ctx, menu, kSetState, {2});
    uint32_t page = kernel::CallGuest(ctx, kAlloc, {0, 0xD4});
    if (!page) return;
    g_open_coop = true;
    ThisCall(ctx, 0x14BF00, page, {page_tmpl});
    g_open_coop = false;
    Method(ctx, manager, 8, {page});
}
}  // namespace game_menu

X86_FUNC(sub_00157A60) {
    uint32_t menu = ctx.ecx;
    game_menu::FriendsEntry(ctx, menu);
    uint32_t action = kernel::R32(menu + 0x6C);
    uint32_t live = kernel::R32(0x384B58), before = 0;
    bool mine = action == 6 && live && mem::Spans(live, 0xBC);
    if (mine) before = kernel::R32(live + 0xBC), kernel::W32(live + 0xBC, 1);
    __imp__sub_00157A60(ctx, base);
    if (mine && kernel::R32(0x384B58) == live) kernel::W32(live + 0xBC, before);
    // (and after its own work too: back from a page it opened, the menu showed the sign-in line again, run
    // main_coop2; only while it is still the main menu, methods 0x342198: its work may have ended it)
    if (mem::Spans(menu, 4) && kernel::R32(menu) == 0x342198) {
        uint32_t ecx = ctx.ecx;
        game_menu::HideSignIn(ctx, menu);
        ctx.ecx = ecx;
        static int probe = 0;
        if (std::getenv("S2_MENU_ENTRIES") && probe++ == 120) {
            for (uint32_t i = 0; i < 11; i++) {
                uint32_t e = kernel::R32(menu + 0xC4 + i * 4);
                if (!e || !mem::Spans(e, 0xC0)) { LOGI("menu entries: %u: %08X", i, e); continue; }
                std::string s;
                uint32_t at = kernel::R32(e + 0x68), n = kernel::R32(e + 0x6C);
                for (uint32_t k = 0; at && n < 40 && k < n && mem::IsCommitted(at + k * 2 + 2); k++) s += char(kernel::R16(at + k * 2) & 0x7F);
                LOGI("menu entries: %u: %08X methods %08X state %u box %.0f %.0f %.0f x %.0f parent %08X children %u alpha %.2f '%s'", i, e, kernel::R32(e),
                     kernel::R32(e + 0x24), game_menu::ReadF(e + 0x38), game_menu::ReadF(e + 0x3C), game_menu::ReadF(e + 0x40), game_menu::ReadF(e + 0x44),
                     kernel::R32(e + 0x64), kernel::R32(e + 0x58), game_menu::ReadF(e + 0x14), s.c_str());
            }
            uint32_t children = kernel::R32(menu + 0x50), count = kernel::R32(menu + 0x58);
            for (uint32_t i = 0; children && i < count && i < 64; i++) {
                uint32_t w = kernel::R32(children + i * 4);
                LOGI("menu entries: child %u: %08X methods %08X state %u", i, w, w ? kernel::R32(w) : 0, w ? kernel::R32(w + 0x24) : 0);
            }
        }
    }
}
// the pause screen's work each frame (this): its action 6 is done as the main menu's is, with the switch on for it
X86_FUNC(sub_001598A0) {
    uint32_t pause = ctx.ecx;
    uint32_t live = kernel::R32(0x384B58), before = 0;
    if (pause && kernel::R32(pause) == 0x342290) game_menu::PauseFriends(ctx, pause);
    bool mine = pause && kernel::R32(pause) == 0x342290 && kernel::R32(pause + 0x6C) == 6 && live && mem::Spans(live, 0xBC);
    if (mine) before = kernel::R32(live + 0xBC), kernel::W32(live + 0xBC, 1);
    __imp__sub_001598A0(ctx, base);
    if (mine && kernel::R32(0x384B58) == live) kernel::W32(live + 0xBC, before);
}
// the main menu's action 6 and the pause screen's (this = the menu or the pause screen): was the online friends list
X86_FUNC(sub_00154550) {
    if (ctx.ecx && kernel::R32(ctx.ecx) == 0x342290) game_menu::OpenCoopFromPause(ctx, ctx.ecx);
    else game_menu::OpenCoop(ctx, ctx.ecx);
    kernel::Return(ctx, 0, 0);
}

// ---- the screens before the main menu, skipped with any button ---------------------------------------------------------
// (The owner, 2026-11-26.) Two screens come up when the game starts:
//   - the publisher's and the developer's logos, films of fifteen seconds together (screen methods 0x341B70, once
//     a frame 0x14DA30). Its input handler 0x14D690 only answers event 0x420 (the A button).
//   - the title with the legal lines (methods 0x3419E8, once a frame 0x14C590), which loads the menu's resources and
//     then stays until its least time is over: state at +0x68, 4 = waiting for the time (shown since +0x6C against the
//     seconds in property 0x15), 5 = done. It takes no input at all (0x1D6540).
// Now any button of controller 1 (or the keyboard keys that stand for them) ends the film and ends the title's
// wait. The loading itself is not cut short: the main menu needs what it loads.
namespace game_menu {
bool AnyButtonPressed() {
    static bool before = true;  // (a button held since before the screen came up does not count)
    input::Pad p = input::Poll(0);
    bool now = p.buttons != 0;
    for (int i = 0; i < 8; i++) now |= p.analog[i] > 60;
    bool pressed = now && !before;
    before = now;
    return pressed;
}
}  // namespace game_menu
namespace game_menu {
uint32_t g_skipped_logos = 0;  // the logo screen whose films were skipped (it ends while its film still plays)
}
X86_EXTERN_FUNC(__imp__sub_0014DA30);
X86_FUNC(sub_0014DA30) {  // the logo film's screen, once a frame (this)
    if (ctx.ecx && kernel::R32(ctx.ecx) == 0x341B70 && game_menu::AnyButtonPressed()) {
        game_menu::g_skipped_logos = ctx.ecx;
        // (the screen plays a list of films, the one in hand at +0x68; +0x70 is set when a film has ended, and the
        // screen then goes on to the next one or, after the last, closes and makes the title screen: 0x14D8E0.
        // The A button's own way, [0x384B94]->method +0x3C, did not end a film on this port.)
        LOGR("menu: a button was pressed: the logo films are skipped");
        kernel::W32(ctx.ecx + 0x68, 0x7FFF);
        kernel::W32(ctx.ecx + 0x70, 1);
    }
    __imp__sub_0014DA30(ctx, base);
}
// The logo screen's handling of the A button (0x14D830, this = the screen, 1 for A): it tells its film player
// (+0x6C) to stop, through the player's method +0x30. Once the films were skipped above, the player is gone: an A
// pressed in that moment called a null method and the game stopped (the owner's session 017 at 170.8 s: "indirect
// call to 00000000" at 0x14D849, the A pressed 0.8 s after the skip, while the title's files loaded). A skipped
// screen, or one whose player has no such method, now only notes that its film has ended.
X86_EXTERN_FUNC(__imp__sub_0014D830);
X86_FUNC(sub_0014D830) {
    uint32_t screen = ctx.ecx, event = kernel::R32(ctx.esp + 4);
    if (event == 1 && screen && mem::Spans(screen, 0x74)) {
        uint32_t player = kernel::R32(screen + 0x6C);
        uint32_t methods = player && mem::Spans(player, 4) ? kernel::R32(player) : 0;
        uint32_t stop = methods && mem::Spans(methods, 0x34) ? kernel::R32(methods + 0x30) : 0;
        if (!stop || kernel::R32(screen + 0x68) == 0x7FFF) {
            static int said = 0;
            if (said++ < 3) LOGI("menu: A on the logo screen after its films were skipped (player %08X): nothing to stop", player);
            kernel::W32(screen + 0x70, 1);
            kernel::Return(ctx, 0, 1);
            return;
        }
    }
    __imp__sub_0014D830(ctx, base);
}
// The film player's message to its logo screen (0x14D860, cdecl: the screen, the message; set up by 0x14D870
// through the player's method +0xA0 and called from the player's work 0x215480). Skipped as above, the screen ends
// at once, but its film plays on unseen and still sends "film over" (message 0, handled by 0x14D770) to the screen
// when it would have ended: about 15 s after the game starts. By then the screen's memory is free and may hold
// something else; 0x14D770 took a dead object handle from it and the game stopped (hidden test of 2026-12-06,
// crashmenu_good1: a button at 15.0 s skipped the films, the films' end at 17.0 s, "read guest 00000004" at
// 0x14D7B8, called from 0x2155BB). A message to the skipped screen now goes nowhere.
X86_EXTERN_FUNC(__imp__sub_0014D860);
X86_FUNC(sub_0014D860) {
    uint32_t screen = kernel::R32(ctx.esp + 4), message = kernel::R32(ctx.esp + 8);
    static const bool as_before = std::getenv("S2_TEST_LOGO_MSG_AS_BEFORE") != nullptr;  // tests: the message goes through
    if (screen && screen == game_menu::g_skipped_logos && !as_before) {
        static int said = 0;
        if (said++ < 3) LOGI("menu: the skipped logo film's message %u to its screen %08X, which has ended: dropped", message, screen);
        kernel::Return(ctx, 0, 0);
        return;
    }
    if (screen && screen == game_menu::g_skipped_logos) LOGI("menu: the skipped logo film's message %u goes to its ended screen %08X (as before)", message, screen);
    __imp__sub_0014D860(ctx, base);
}
// a logo screen that starts a film (0x14D870, this) is alive and was not skipped
X86_EXTERN_FUNC(__imp__sub_0014D870);
X86_FUNC(sub_0014D870) {
    if (ctx.ecx == game_menu::g_skipped_logos) game_menu::g_skipped_logos = 0;
    __imp__sub_0014D870(ctx, base);
}
X86_EXTERN_FUNC(__imp__sub_0014C590);
X86_FUNC(sub_0014C590) {  // the title and legal screen, once a frame (this)
    static uint32_t asked = 0;  // the screen a button was pressed on (while it still loads: remembered until it waits)
    if (ctx.ecx && kernel::R32(ctx.ecx) == 0x3419E8) {
        if (game_menu::AnyButtonPressed()) asked = ctx.ecx;
        if (asked == ctx.ecx && kernel::R32(ctx.ecx + 0x68) == 4) {
            kernel::W32(ctx.ecx + 0x68, 5);
            asked = 0;
            LOGR("menu: a button was pressed: the title screen's wait is skipped");
        }
    }
    __imp__sub_0014C590(ctx, base);
}

// its destructor: the rows go with the screen's other children
X86_FUNC(sub_0014BEE0) {
    using namespace game_menu;
    if (ctx.ecx == g_page.screen) {
        if (std::getenv("S2_MENU_TRACE")) LOGI("menu: the page ends, called from %s", game_coop::CallersOf(ctx).c_str());
        g_page = {};
        g_typing = 0;  // (a code or an address half entered goes with the page)
        g_after_entry = 0;
    }
    __imp__sub_0014BEE0(ctx, base);
}

// "does B close this screen?" (this): the yes of most screens, and other yeses of theirs (one function for several
// methods). The manager's question about B comes from 0x13E23C.
X86_EXTERN_FUNC(__imp__sub_0014E980);
X86_FUNC(sub_0014E980) {
    if (kernel::R32(ctx.esp) == 0x13E23F && ctx.ecx == game_menu::g_page.screen && ctx.ecx && !game_menu::BackCloses(ctx)) {
        kernel::Return(ctx, 0, 0);
        return;
    }
    __imp__sub_0014E980(ctx, base);
}

// its input (this, event)
X86_FUNC(sub_0014BDA0) {
    using namespace game_menu;
    uint32_t event = kernel::R32(ctx.esp + 4);
    if (ctx.ecx != g_page.screen || !g_page.screen) {
        __imp__sub_0014BDA0(ctx, base);
        return;
    }
    static const bool trace = std::getenv("S2_MENU_TRACE") != nullptr;  // tests: every event the page is given
    if (trace) LOGI("menu: event %X (focus %d%s%s)", event, g_page.focus, g_typing == 1 ? ", address entry" : g_typing == 2 ? ", code entry" : "", g_after_entry ? ", entry ended" : "");
    if (g_after_entry) {  // the rest of the press that ended the address entry
        kernel::Return(ctx, 1, 1);
        return;
    }
    if (SecondsPage() && g_page.focus == 0 && (event == kLeft || event == kRight)) {  // (the brightness is Player 1's)
        kernel::Return(ctx, 1, 1);
        return;
    }
    if (g_typing == 2) {  // a friend's code is being entered: every button is the entry's
        switch (event) {
            case kLeft: CodeMove(-1); break;
            case kRight: CodeMove(1); break;
            case kUp: CodeTurn(1); break;
            case kDown: CodeTurn(-1); break;
            case kAccept: CodeEnd(true); break;
            case kBack: CodeEnd(false); break;  // (B is asked for in BackCloses too: the manager takes it first)
        }
        Refresh(ctx);
        kernel::Return(ctx, 1, 1);
        return;
    }
    if (g_typing) {  // a host's address is being entered: every button is the entry's
        switch (event) {
            case kLeft: EntryMove(-1); break;
            case kRight: EntryMove(1); break;
            case kUp: EntryTurn(1); break;
            case kDown: EntryTurn(-1); break;
            case kAccept: EntryEnd(true); break;
            case kBack: EntryEnd(false); break;  // (B is asked for in BackCloses too: the manager takes it first)
        }
        Refresh(ctx);
        kernel::Return(ctx, 1, 1);
        return;
    }
    if (event == kUp || event == kDown) {
        MoveFocus(event == kDown ? 1 : -1);
        Refresh(ctx);
        kernel::Return(ctx, 1, 1);
        return;
    }
    if (g_page.focus > 0 && (event == kLeft || event == kRight || event == kAccept)) {
        if (Visible(g_page.focus - 1)) Step(g_page.focus - 1, event == kLeft ? -1 : 1, event == kAccept);  // (never a row that is not shown)
        Refresh(ctx);
        kernel::Return(ctx, 1, 1);
        return;
    }
    __imp__sub_0014BDA0(ctx, base);
}

// once a frame (this)
X86_FUNC(sub_0014C340) {
    if (ctx.ecx == game_menu::g_page.screen && game_menu::g_page.screen) game_menu::Tick(ctx);
    __imp__sub_0014C340(ctx, base);
}

// the Options menu's constructor (this, template): its Brightness entry opens the page that is now Display and Co-op
X86_FUNC(sub_0014AE60) {
    uint32_t menu = ctx.ecx;
    __imp__sub_0014AE60(ctx, base);
    if (uint32_t entry = kernel::R32(menu + game_menu::kBrightnessEntry)) game_menu::SetText(ctx, entry, "Display and Co-op");
}

// ---- even spacing between letters -----------------------------------------------------------------------------
// The owner, 2026-11-27: "some of the text is still not looking correct, in terms of spacing" (the button line's
// "S elect"). The font's string drawer (0x1D5B60, this = the font) draws each letter as a sprite (0x1C6B20, called at
// 0x1D5F76) placed at a whole pixel by the font's whole-number widths; the runtime moves each letter so that the gaps
// between the letters' ink are even (xdk/d3d8.cpp LetterShift). The game says when a string begins and ends and
// while a letter is drawn. Only on a picture larger than 1000 pixels across: at 640 x 480 the game's own whole
// pixels are its look. S2_TEXT_GAPS=0: as the game has it.
#include "gpu/backend.h"
X86_EXTERN_FUNC(__imp__sub_001D5B60);
X86_FUNC(sub_001D5B60) {  // a string (this = the font)
    static const bool off = [] { const char* v = std::getenv("S2_TEXT_GAPS"); return v && *v == '0'; }();
    gpu::g_letter_spacing = !off && app::Output().width > 1000;
    gpu::g_letter_string++;
    {   // tests: S2_TEXT_ARGS=<seconds>: each string's text and arguments from then on (200 at most)
        static const double from = std::getenv("S2_TEXT_ARGS") ? std::atof(std::getenv("S2_TEXT_ARGS")) : -1;
        static int said = 0;
        if (from >= 0 && said < 200 && logx::Seconds() >= from) {
            said++;
            char text[64] = {};
            uint32_t at = kernel::R32(ctx.esp + 8);
            for (int i = 0; i < 60 && at && mem::IsCommitted(at + i * 2 + 1); i++) {
                uint16_t c = kernel::R16(at + i * 2);
                if (!c) break;
                text[i] = c < 128 ? char(c) : '?';
            }
            std::string line;
            for (int i = 1; i < 12; i++) {
                uint32_t v = kernel::R32(ctx.esp + 4 + i * 4);
                float f;
                std::memcpy(&f, &v, 4);
                char one[48];
                std::snprintf(one, sizeof one, " %08X(%.1f)", v, std::fabs(f) < 1e6f && std::fabs(f) > 1e-3f ? f : 0.0f);
                line += one;
            }
            LOGI("text: string \"%s\" this %08X ret %08X:%s", text, ctx.ecx, kernel::R32(ctx.esp), line.c_str());
        }
    }
    if (!gpu::g_letter_spacing || gpu::g_letter_pass) {  // (a string within a string: as the game has it)
        __imp__sub_001D5B60(ctx, base);
        return;
    }
    // twice: once to see where the letters go (nothing drawn), once to draw them where the plan puts them
    X86Context saved = ctx;
    uint32_t args[16];
    for (int i = 0; i < 16; i++) args[i] = kernel::R32(ctx.esp + 4 + i * 4);
    gpu::LetterBegin();
    gpu::g_letter_text.clear();  // the string's characters (its second argument, 16 bits each): where its spaces are
    for (uint32_t at = kernel::R32(ctx.esp + 8), i = 0; at && i < 512 && mem::IsCommitted(at + i * 2 + 1); i++) {
        uint16_t c = kernel::R16(at + i * 2);
        if (!c) break;
        gpu::g_letter_text.push_back(c);
    }
    gpu::g_letter_pass = 1;
    __imp__sub_001D5B60(ctx, base);
    gpu::LetterPlan();
    for (int i = 0; i < 16; i++) kernel::W32(saved.esp + 4 + i * 4, args[i]);
    ctx = saved;
    gpu::g_letter_pass = 2;
    __imp__sub_001D5B60(ctx, base);
    gpu::g_letter_pass = 0;
}
X86_EXTERN_FUNC(__imp__sub_001C6B20);
// A letter is cut to the box its string is drawn in (the sprite's 7th argument, a rectangle in 640 x 480 layout
// pixels: left, top, right, bottom; none: the screen). The Load Game list puts its save times at the left edge of
// their column's box, and a digit's ink starts a pixel or two left of the place the string starts at, so the
// first digit lost its left side ("9:57pm" showed as ":57pm"; the owner, 2026-11-27). A letter's box is made
// 4 pixels wider on the left and the right while it is drawn (top and bottom, which scrolling lists use, stay).
// S2_TEXT_CLIP=0: as the game has it.
X86_FUNC(sub_001C6B20) {  // a sprite: a letter when the string drawer calls it
    static const bool keep = [] { const char* v = std::getenv("S2_TEXT_CLIP"); return v && *v == '0'; }();
    bool letter = kernel::R32(ctx.esp) == 0x1D5F7B;
    bool before = gpu::g_letter_now;
    if (letter) gpu::g_letter_now = true;
    uint32_t box = letter ? kernel::R32(ctx.esp + 0x1C) : 0;
    bool wider = !keep && box && mem::IsCommitted(box) && mem::Spans(box, 15);
    int32_t left = 0, right = 0;
    if (wider) {
        left = int32_t(kernel::R32(box)), right = int32_t(kernel::R32(box + 8));
        static const double from = std::getenv("S2_TEXT_ARGS") ? std::atof(std::getenv("S2_TEXT_ARGS")) : -1;
        static int said = 0;
        if (from >= 0 && said < 100 && logx::Seconds() >= from)
            said++, LOGI("text: a letter's box %d %d %d %d", left, int32_t(kernel::R32(box + 4)), right, int32_t(kernel::R32(box + 12)));
        kernel::W32(box, uint32_t(std::max(0, left - 4)));
        kernel::W32(box + 8, uint32_t(right + 4));
    }
    __imp__sub_001C6B20(ctx, base);
    if (wider) kernel::W32(box, uint32_t(left)), kernel::W32(box + 8, uint32_t(right));
    gpu::g_letter_now = before;
}
