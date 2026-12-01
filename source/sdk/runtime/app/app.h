#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace input {
struct Pad;
}

// the host side: window, settings
namespace app {

enum class DisplayMode : uint32_t { Fullscreen, Borderless, Windowed };
inline constexpr uint32_t kFpsCapRefresh = 1;  // fps_cap: just under the monitor's refresh rate

struct Settings {
    DisplayMode display_mode = DisplayMode::Borderless;
    uint32_t width = 0, height = 0;  // 0 is the desktop mode
    // [local change, The Suffering: Ties That Bind] 150 by default: the frame is drawn 1.5 times larger than shown
    // ("Smooth edges" in the Options; the owner's choice of 2026-12-01). Settings key smooth_edges: every earlier
    // version saved render_percent = 100, its default then, so that key is no longer read.
    uint32_t render_percent = 150;   // of the output height
    uint32_t fps_cap = 60;           // 0 unlimited, kFpsCapRefresh the monitor's refresh rate
    bool thread_turns = true;        // [local change, The Suffering: Ties That Bind] kernel/gate.h: the title's threads run one at a time
    bool vsync = true;
    // [local change, The Suffering: Ties That Bind] 16x by default (settings key texture_filtering; the older key
    // anisotropic_filtering was saved as 0 by every earlier version, so it is only read when above 0); 0 as the game asks
    uint32_t aniso = 16;
    // [local change, The Suffering: Ties That Bind] sharpening of the finished frame as it is shown, 0 to 100 (d3d12.cpp
    // BlitFrame, contrast adaptive); settings key sharpness (version 85 saved "sharpen" = 50 for everyone, its
    // default then: not read, so the new default reaches every player)
    uint32_t sharpen = 40;
    // [local change, The Suffering: Ties That Bind] local contrast of the finished frame, 0 to 100 (d3d12.cpp
    // BlitFrame; 50 is the "medium" the owner chose on 2026-12-01)
    uint32_t clarity = 50;
    // [local change, The Suffering: Ties That Bind] movie pictures are made larger along their edges before they are
    // drawn (d3d12.cpp MovieCopy); settings key movie_upscale
    bool movie_upscale = true;
    bool custom_textures = true;     // images in textures\replacement\ beside the exe replace the game's
    bool dump_textures = false;      // each texture once into textures\dumps\ beside the exe
    uint32_t texture_dump_format = 0;  // 0 PNG, 1 DDS
    // [local change, The Suffering: Ties That Bind] the HD textures made on the player's PC (textures\hd): 0 off,
    // 1 by the output's height (2x up to 1080 rows, else 4x), 2 the 2x set, 3 the 4x set
    uint32_t hd_textures = 1;
    std::string join_ip;                  // co-op: a host past the LAN the system link search also asks
};

Settings& Get();
void Load();
void Save();
void LogSettings();  // every setting, as the settings file has them
void LogSystem();    // the machine and the settings, at a run's start
void ApplyDisplay();  // any thread
struct Mode {
    uint32_t width, height;
};
Mode Desktop();
Mode Output();
float RenderScale(uint32_t guest_height);
// the output is 3:2 or wider: the console reports a widescreen TV and the frame is shown 16:9, else 4:3 as on a 4:3 TV
bool Widescreen();
// a game that has no widescreen mode sets this: the frame is always shown 4:3, centered
inline bool g_four_by_three = false;
// [local change, The Suffering: Ties That Bind] width / height the finished frame is shown at, set by a game that
// draws for any shape; 0: 16:9 or 4:3 as Widescreen() says
inline std::atomic<float> g_frame_aspect{0.0f};
// [local change, The Suffering: Ties That Bind] multiplies the render scale. A frame shown wider than its own
// 4:3 is stretched sideways; drawn this much larger it has a host pixel for every column of the picture (and
// more rows than the picture, which are averaged when it is shown).
inline std::atomic<float> g_render_boost{1.0f};

std::filesystem::path ExeDir();
std::filesystem::path LogDir();   // [local change, The Suffering: Ties That Bind] see main.cpp
std::filesystem::path DumpDir();
// [local change, The Suffering: Ties That Bind] A crash report's files (the dump with every thread's stack, the game's
// memory beside it) written while the game runs on, for a test that has found something: the dump's path, empty when
// it could not be made. `tag` goes into the name before ".dmp". And what is called after any such report's files are
// written, with the dump's path (a test keeps its own record beside them; it must ask for no memory and take no lock).
std::filesystem::path WriteDumpNow(const wchar_t* tag);
inline void (*g_after_dump)(const wchar_t* dump) = nullptr;
// the game in assets (game_files.cpp): its folder and this executable's xbe, from the extracted files or a disc
// image (.iso), which it mounts as D:; false after telling the player what is missing
struct GameFiles {
    std::filesystem::path dir;
    std::vector<uint8_t> xbe;
};
bool FindGame(GameFiles& game);
std::string Sha1(const std::vector<uint8_t>& data);  // lower case hex
// the recompiled code, <exe>.dll, built from the game in assets when missing or out of date (game_code.cpp) and
// loaded; false after telling the player why the game cannot start, or when they chose not to start it yet
bool PrepareGameCode(const GameFiles& game);
int Instance();  // --instance N on the command line, 0 without: a second copy on this PC for system link tests
void* Window();  // HWND
// boot splash: GameInfo::splash .bmp or .png beside the exe, up before the game window
bool OpenSplash();        // window thread, at launch; false without one, and the game window opens at once
void SplashFirstFrame();  // the game's first Swap: waits out the splash's minimum, then opens the game window
void CloseSplash();       // window thread
void OpenGameWindow(bool apply = true);  // any thread but the window thread's; returns once the window is up
// relaunched: the previous instance keeps its window up until this one has shown its first frames (handover.cpp)
bool StartHandover();   // window thread, at launch; true: the game window starts hidden
bool HandingOver();
void FinishHandover();  // any thread but the window thread's: opens the game window, lets the old instance go

// held around ImGui: the window thread's messages and the renderer's frame
std::recursive_mutex& UiLock();

// what the game repo defines once
struct Option {  // a setting in the settings file, flag or value
    const char* key;
    bool* flag;
    uint32_t* value;
};
struct GameInfo {
    const wchar_t* title;        // window and splash
    const wchar_t* short_title;  // message boxes
    const wchar_t* name;         // window classes, crash dumps, handover event
    const char* log;             // log prefix
    const char* settings;        // settings file beside the exe
    const wchar_t* splash;       // .bmp or .png beside the exe
    const wchar_t* missing;      // message when neither the game files nor a disc image are found
    std::vector<std::pair<const char*, const char*>> images;  // xbe file name, executable name
    std::vector<Option> options;
    // the settings file's toml::table, for what options cannot hold
    void (*load)(const void* table);
    void (*save)(void* table);
    void (*init)();                // after the settings load, before the window and boot
    void (*loaded)();              // image in memory, before its entry runs
    void (*window)(void* hwnd);    // the game window is up, before boot
    // window thread, each message after ImGui's; true returns result instead of the host's handling
    bool (*message)(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
    void (*ui)(double fps);        // each frame inside the ImGui frame, UiLock held
    void (*pad)(int port, input::Pad& pad);  // a polled pad before the game gets it
    void (*rumble)(int port, uint16_t& left, uint16_t& right);
};
extern const GameInfo kGame;

// sleeps out the rest of the frame for the fps cap
void Pace();

}  // namespace app
