// the settings file beside the exe
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

#include <toml++/toml.hpp>

#include "app/app.h"
#include "core/log.h"

namespace app {

namespace {

const char* kModes[] = {"fullscreen", "borderless", "windowed"};

std::filesystem::path File() { return ExeDir() / kGame.settings; }

}  // namespace

Settings& Get() {
    static Settings s;
    return s;
}

void Load() {
    Settings& s = Get();
    toml::table t;
    try {
        t = toml::parse_file(File().string());
    } catch (...) {
        return;
    }
    std::string mode = t["display_mode"].value_or(std::string(kModes[uint32_t(s.display_mode)]));
    for (uint32_t i = 0; i < 3; i++)
        if (mode == kModes[i]) s.display_mode = DisplayMode(i);
    s.width = t["width"].value_or(s.width);
    s.height = t["height"].value_or(s.height);
    s.render_percent = t["render_percent"].value_or(s.render_percent);
    s.fps_cap = t["fps_cap"].value_or(s.fps_cap);
    s.thread_turns = t["thread_turns"].value_or(s.thread_turns);  // [local change] read, never written: a switch for a player who is told to try it
    s.vsync = t["vsync"].value_or(s.vsync);
    s.aniso = t["anisotropic_filtering"].value_or(s.aniso);
    s.custom_textures = t["custom_textures"].value_or(s.custom_textures);
    s.dump_textures = t["dump_textures"].value_or(s.dump_textures);
    s.texture_dump_format = std::min(t["texture_dump_format"].value_or(s.texture_dump_format), 1u);
    s.hd_textures = std::min(t["hd_textures"].value_or(s.hd_textures), 3u);
    s.join_ip = t["join_ip"].value_or(s.join_ip);
    for (const Option& o : kGame.options) {
        if (o.flag) *o.flag = t[o.key].value_or(*o.flag);
        else *o.value = t[o.key].value_or(*o.value);
    }
    if (kGame.load) kGame.load(&t);
}

namespace {

toml::table Table() {
    const Settings& s = Get();
    toml::table t{{"display_mode", kModes[uint32_t(s.display_mode)]},
                  {"width", int64_t(s.width)},
                  {"height", int64_t(s.height)},
                  {"render_percent", int64_t(s.render_percent)},
                  {"fps_cap", int64_t(s.fps_cap)},
                  {"vsync", s.vsync},
                  {"anisotropic_filtering", int64_t(s.aniso)},
                  {"custom_textures", s.custom_textures},
                  {"dump_textures", s.dump_textures},
                  {"texture_dump_format", int64_t(s.texture_dump_format)},
                  {"hd_textures", int64_t(s.hd_textures)},
                  {"join_ip", s.join_ip}};
    for (const Option& o : kGame.options) {
        if (o.flag) t.insert(o.key, *o.flag);
        else t.insert(o.key, int64_t(*o.value));
    }
    if (kGame.save) kGame.save(&t);
    return t;
}

}  // namespace

// [local change, The Suffering: Ties That Bind] The file is written by a thread of its own. Save used to open, write
// and close it in the thread that changed the setting, and that is the game's own: a row of the menu, a joined
// player's change that his PC keeps. When the disk took its time (3.9 s in a test game of 2026-12-23, at one press
// on the menu's Co-op row) the game stood still for as long, and the player's next press was lost. Now Save makes
// the file's text from the settings as they are at that moment and hands it over; of two texts that wait the newer
// one is written. FlushSettings, before the process ends, waits until the file is on the disk.
namespace {

std::mutex g_save_mutex;
std::condition_variable g_save_wake, g_save_done;
std::string g_save_text;      // the file's text that waits to be written
bool g_save_waits = false;    // ... there is one
bool g_save_writing = false;  // the writer has taken one and is writing it
bool g_saver_runs = false;

// The text goes into a file beside the settings file, which then takes the settings file's place in one step. A game
// that is closed, stopped or cut off by a crash in the middle of a slow write so keeps its old settings whole.
// Written straight into the file, as it was, such a game left it empty or half written, and the next start read
// that as "nothing set": every setting back to its first value. (On the PC this was found on, with disks almost
// full, one write of these few hundred bytes took 9 and 12 seconds.)
// Tests: XBE_TEST_SETTINGS_STALL=<ms> makes every write of the file take so long, standing still half way through
// it (a disk that stands still). XBE_TEST_SETTINGS_DIRECT=1 writes as before the writer thread existed, in the
// thread that changed the setting; XBE_TEST_SETTINGS_INPLACE=1 writes straight into the file, as before. With the
// stall they are the faults, without them their twins.
void WriteNow(const std::string& text) {
    static const char* stall = std::getenv("XBE_TEST_SETTINGS_STALL");
    static const bool in_place = std::getenv("XBE_TEST_SETTINGS_INPLACE") != nullptr;
    auto from = std::chrono::steady_clock::now();
    auto put = [&](const std::filesystem::path& to) {
        std::ofstream f(to);
        if (stall) {
            f << text.substr(0, text.size() / 2);
            f.flush();
            std::this_thread::sleep_for(std::chrono::milliseconds(std::atoi(stall)));
            f << text.substr(text.size() / 2);
        } else {
            f << text;
        }
        f.flush();
        return f.good();
    };
    std::filesystem::path file = File(), fresh = file;
    fresh += ".new";
    bool done = false;
    if (!in_place) {
        std::error_code ec;
        if (put(fresh)) {
            std::filesystem::rename(fresh, file, ec);  // (takes the place of the file that is there)
            done = !ec;
            if (ec) LOGW("settings: the new settings file cannot take the old one's place (%s): written straight into it", ec.message().c_str());
        }
        if (!done) std::filesystem::remove(fresh, ec);
    }
    if (!done) put(file);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    if (ms >= 100) LOGW("settings: writing the settings file took %.0f ms (the disk)", ms);
}

void Saver() {
    for (;;) {
        std::string text;
        {
            std::unique_lock<std::mutex> lock(g_save_mutex);
            g_save_wake.wait(lock, [] { return g_save_waits; });
            text.swap(g_save_text);
            g_save_waits = false;
            g_save_writing = true;
        }
        WriteNow(text);
        {
            std::lock_guard<std::mutex> lock(g_save_mutex);
            g_save_writing = false;
        }
        g_save_done.notify_all();
    }
}

}  // namespace

void Save() {
    std::ostringstream text;
    text << Table() << "\n";
    static const bool direct = std::getenv("XBE_TEST_SETTINGS_DIRECT") != nullptr;
    if (direct) {  // (a test's twin: as it was)
        WriteNow(text.str());
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_save_mutex);
        g_save_text = text.str();
        g_save_waits = true;
        if (!g_saver_runs) {
            g_saver_runs = true;
            std::thread(Saver).detach();
        }
    }
    g_save_wake.notify_one();
}

// The settings file is on the disk as last saved when this comes back (before the process ends). It waits five
// seconds at most: a disk that stands still does not keep the game from closing. A text the writer has not taken
// by then (the process is going down and the writer does not run any more) is written from here.
void FlushSettings() {
    std::string text;
    {
        std::unique_lock<std::mutex> lock(g_save_mutex);
        if (!g_saver_runs) return;
        if (g_save_done.wait_for(lock, std::chrono::seconds(5), [] { return !g_save_waits && !g_save_writing; })) return;
        if (!g_save_waits || g_save_writing) {
            LOGW("settings: the settings file was still being written when the game closed");
            return;
        }
        text.swap(g_save_text);
        g_save_waits = false;
    }
    WriteNow(text);
}

void LogSettings() {
    std::ostringstream text;
    text << Table();
    std::istringstream lines(text.str());
    LOGR("Settings:");
    for (std::string line; std::getline(lines, line);)
        if (!line.empty()) LOGR("  %s", line.c_str());
}

Mode Desktop() {
    HMONITOR mon = MonitorFromWindow(static_cast<HWND>(Window()), MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (GetMonitorInfoW(mon, &mi) && EnumDisplaySettingsW(mi.szDevice, ENUM_REGISTRY_SETTINGS, &dm))
        return {dm.dmPelsWidth, dm.dmPelsHeight};
    return {uint32_t(GetSystemMetrics(SM_CXSCREEN)), uint32_t(GetSystemMetrics(SM_CYSCREEN))};
}

Mode Output() {
    const Settings& s = Get();
    if (s.width && s.height) return {s.width, s.height};
    return Desktop();
}

bool Widescreen() {
    if (g_four_by_three) return false;  // the title renders 4:3 whatever the console reports
    // asked per frame and per HUD quad: the desktop mode lookup only runs when the resolution setting changes
    static std::atomic<uint64_t> key{~0ull};
    static std::atomic<bool> wide{true};
    const Settings& s = Get();
    uint64_t k = uint64_t(s.width) << 32 | s.height;
    if (key.exchange(k) != k) {
        Mode m = Output();
        wide = m.width * 2 >= m.height * 3;  // 3:2 or wider
    }
    return wide;
}

// Output for every frame: the desktop mode lookup reads the registry, so it runs again only when the resolution
// setting or the window's monitor changes
Mode CachedOutput() {
    struct Key {
        uint32_t width;
        uint32_t height;
        HMONITOR monitor;
        bool operator==(const Key&) const = default;
    };
    static std::mutex lock;
    static Key key{};
    static Mode mode{};
    const Settings& s = Get();
    Key now{s.width, s.height, MonitorFromWindow(static_cast<HWND>(Window()), MONITOR_DEFAULTTOPRIMARY)};
    std::lock_guard<std::mutex> guard(lock);
    if (!(now == key) || !mode.height) {
        key = now;
        mode = Output();
    }
    return mode;
}

float RenderScale(uint32_t guest_height) {
    float h = CachedOutput().height * (Get().render_percent / 100.0f) * g_render_boost.load();
    return guest_height ? std::max(h / guest_height, 0.1f) : 1.0f;
}

}  // namespace app
