// the host: window, message loop, crash dumps; the game is described by app::kGame
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstdlib>
#include <windows.h>
#include <dbghelp.h>
#include <timeapi.h>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cwchar>
#include <new.h>
#include <thread>

#include <imgui.h>
#include <backends/imgui_impl_win32.h>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "image_symbols.h"
#include "kernel/kernel.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace app {

namespace {

HWND g_hwnd = nullptr;
constexpr UINT kApplyDisplay = WM_APP + 1, kOpenWindow = WM_APP + 2;
bool g_mode_changed = false;
bool g_apply_posted = false;  // a display apply is waiting in the queue or running

// [local change, The Suffering: Ties That Bind] The game's own memory is written beside the crash dump, in a file of
// its own (<the dump's name>.game-memory.bin): the image's data and the game's heap, guest 0x00010000 to 0x10000000
// where it is committed (some tens of MB in play; no more than 192 MB are taken, from the bottom). A crash of
// 2026-11-29 was the game's heap with a free block's list words overwritten, and the dump held 1 KB round one
// register: nothing to see what had lain there. (Textures and the like live from 0x80000000 and stay out. The dump
// library's own way of adding memory, a callback, ended the process without a dump in a test: so a plain file.)
// The file: "S2MEM1\0\0", the number of pieces, then for each piece its guest address, its length and where its
// bytes begin in the file (two 32-bit numbers and a 64-bit one), then the bytes.
struct GuestRanges {
    static constexpr int kMost = 512;
    uint32_t base[kMost];
    uint32_t size[kMost];
    int n = 0;
};
GuestRanges g_guest_ranges;         // (no memory is asked for in the handler)
uint8_t g_guest_copy[1 << 20];
void FindGuestRanges(GuestRanges& r) {
    r.n = 0;
    if (!kernel::g_base) return;
    const uint8_t* at = kernel::g_base + 0x10000;
    const uint8_t* end = kernel::g_base + 0x10000000;
    uint64_t total = 0;
    while (at < end && r.n < GuestRanges::kMost && total < (192ull << 20)) {
        MEMORY_BASIC_INFORMATION mi{};
        if (!VirtualQuery(at, &mi, sizeof mi) || !mi.RegionSize) break;
        const uint8_t* region_end = static_cast<const uint8_t*>(mi.BaseAddress) + mi.RegionSize;
        if (region_end > end) region_end = end;
        bool readable = mi.State == MEM_COMMIT && mi.Protect && !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD));
        if (readable && region_end > at) {
            uint32_t b = uint32_t(at - kernel::g_base), bytes = uint32_t(region_end - at);
            total += bytes;
            // (one piece after another: a neighbour is joined to the piece before it)
            if (r.n && r.base[r.n - 1] + r.size[r.n - 1] == b) r.size[r.n - 1] += bytes;
            else r.base[r.n] = b, r.size[r.n] = bytes, r.n++;
        }
        at = region_end;
    }
}
// returns the bytes written, 0 when the file could not be made
uint64_t WriteGuestMemory(const std::filesystem::path& file) {
    FindGuestRanges(g_guest_ranges);
    const GuestRanges& r = g_guest_ranges;
    if (!r.n) return 0;
    HANDLE f = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD done = 0;
    uint64_t at = 8 + 4 + uint64_t(r.n) * 16, total = 0;
    uint32_t count = uint32_t(r.n);
    WriteFile(f, "S2MEM1\0\0", 8, &done, nullptr);
    WriteFile(f, &count, 4, &done, nullptr);
    for (int i = 0; i < r.n; i++) {
        WriteFile(f, &r.base[i], 4, &done, nullptr);
        WriteFile(f, &r.size[i], 4, &done, nullptr);
        WriteFile(f, &at, 8, &done, nullptr);
        at += r.size[i];
    }
    for (int i = 0; i < r.n; i++) {
        for (uint32_t o = 0; o < r.size[i];) {
            uint32_t n = r.size[i] - o < sizeof g_guest_copy ? r.size[i] - o : uint32_t(sizeof g_guest_copy);
            SIZE_T got = 0;
            // (through the system, so that a page that has gone away meanwhile is zeros in the file and no fault here)
            if (!ReadProcessMemory(GetCurrentProcess(), kernel::g_base + r.base[i] + o, g_guest_copy, n, &got) || got != n) {
                std::memset(g_guest_copy, 0, n);
                for (uint32_t page = 0; page < n; page += 4096)
                    ReadProcessMemory(GetCurrentProcess(), kernel::g_base + r.base[i] + o + page, g_guest_copy + page, n - page < 4096 ? n - page : 4096, &got);
            }
            WriteFile(f, g_guest_copy, n, &done, nullptr);
            o += n, total += n;
        }
    }
    CloseHandle(f);
    return total;
}

// crash dump in CrashDumps beside the exe (see DumpDir)
// [local change, The Suffering: Ties That Bind] The files of a crash report are written by a routine of their own, so
// that a test can ask for the same report while the game runs on (WriteDumpNow: every thread's stack, the game's
// memory, and what a test keeps beside them through g_after_dump).
std::filesystem::path WriteDumpFiles(EXCEPTION_POINTERS* e, const wchar_t* tag) {
    auto dir = DumpDir();
    std::error_code dir_error;
    std::filesystem::create_directories(dir, dir_error);
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t name[96];
    swprintf(name, 96, L"%ls.%04u.%02u.%02u_%02u.%02u.%02u%ls.dmp", kGame.name, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
             t.wSecond, tag ? tag : L"");
    HANDLE f = CreateFileW((dir / name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), e, FALSE};
    MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f,
                      MINIDUMP_TYPE(MiniDumpWithDataSegs | MiniDumpWithHandleData | MiniDumpWithThreadInfo |
                                    MiniDumpWithUnloadedModules | MiniDumpWithIndirectlyReferencedMemory),
                      e ? &info : nullptr, nullptr, nullptr);
    CloseHandle(f);
    logx::Flush();
    {   // (the game's own memory, after the dump is safe)
        std::filesystem::path memory = dir / name;
        memory += L".game-memory.bin";
        uint64_t bytes = WriteGuestMemory(memory);
        LOGE("crash dump: %.1f MB of the game's memory in %d pieces are beside it (%ls.game-memory.bin)", double(bytes) / 1048576.0, g_guest_ranges.n, name);
    }
    if (g_after_dump) g_after_dump((dir / name).c_str());
    logx::Flush();
    return dir / name;
}
LONG WINAPI WriteCrashDump(EXCEPTION_POINTERS* e) {
    // the dump holds no guest memory: the guest registers and return addresses go to the log, the game's own memory
    // into a file beside the dump (above)
    if (kernel::Thread* t = kernel::Current(); e && t && t->ctx) {
        auto* r = e->ExceptionRecord;
        LOGE("exception %08lX at %p on guest thread %X", r->ExceptionCode, r->ExceptionAddress, t->id);
        if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2) {
            uint64_t va = r->ExceptionInformation[1], g = uint64_t(reinterpret_cast<uintptr_t>(kernel::g_base));
            LOGE("  %s %llX, guest %08llX", r->ExceptionInformation[0] ? "write" : "read", (unsigned long long)va,
                 (unsigned long long)(va - g));
        }
        kernel::LogGuestStack(*t->ctx, 256);
    }
    WriteDumpFiles(e, nullptr);
    return EXCEPTION_CONTINUE_SEARCH;
}

void DumpThreads() {
    gpu::g_capture = true;
    for (auto& t : kernel::Threads())
        if (t->ctx) {
            LOGI("thread %X", t->id);
            kernel::LogGuestStack(*t->ctx, 32);
        }
}

// window thread only
void ApplyNow() {
    const Settings& s = Get();
    HMONITOR mon = MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    if (g_mode_changed) {
        ChangeDisplaySettingsExW(mi.szDevice, nullptr, nullptr, 0, nullptr);
        g_mode_changed = false;
    }
    Mode out = Output();
    LONG_PTR visible = IsWindowVisible(g_hwnd) ? WS_VISIBLE : 0;  // a window held back for a splash or handover stays so
    DEVMODEW desktop{};
    desktop.dmSize = sizeof(desktop);
    EnumDisplaySettingsW(mi.szDevice, ENUM_REGISTRY_SETTINGS, &desktop);
    // [local change, The Suffering: Ties That Bind] XBE_TEST_HIDDEN=1 (test runs): a window of the size asked for,
    // far off every screen, never in front and not on the taskbar, so that a test does not get in the way of
    // whoever is using the PC. It still draws, and can be captured (PrintWindow). A hidden test never changes the
    // monitor's mode either: Full screen at another size than the desktop's is the window alone.
    static const bool hidden = std::getenv("XBE_TEST_HIDDEN") != nullptr;
    // the desktop's own size is no mode change: switching to it anyway blanks the screen for nothing
    if (s.display_mode == DisplayMode::Fullscreen && s.width && s.height && !hidden &&
        (s.width != desktop.dmPelsWidth || s.height != desktop.dmPelsHeight)) {
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        dm.dmPelsWidth = s.width;
        dm.dmPelsHeight = s.height;
        dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
        g_mode_changed = ChangeDisplaySettingsExW(mi.szDevice, &dm, nullptr, CDS_FULLSCREEN, nullptr) == DISP_CHANGE_SUCCESSFUL;
        GetMonitorInfoW(mon, &mi);
    }
    if (hidden) {
        // (S2_TEST_WINDOW=<width>x<height>: the window that size whatever the resolution says, as a Borderless window is
        // on a monitor of another size)
        uint32_t ww = out.width, wh = out.height;
        if (const char* size = std::getenv("S2_TEST_WINDOW")) {
            uint32_t a = 0, b = 0;
            const char* c = size;
            while (*c >= '0' && *c <= '9') a = a * 10 + uint32_t(*c++ - '0');
            if (*c == 'x') c++;
            while (*c >= '0' && *c <= '9') b = b * 10 + uint32_t(*c++ - '0');
            if (a >= 64 && b >= 64) ww = a, wh = b;
        }
        SetWindowLongPtrW(g_hwnd, GWL_STYLE, WS_POPUP | visible);
        SetWindowLongPtrW(g_hwnd, GWL_EXSTYLE, WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW);
        SetWindowPos(g_hwnd, HWND_BOTTOM, -30000, -30000, int(ww), int(wh), SWP_FRAMECHANGED | SWP_NOACTIVATE);
        return;
    }
    if (s.display_mode == DisplayMode::Windowed) {
        RECT r{0, 0, LONG(out.width), LONG(out.height)};
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        int w = r.right - r.left, h = r.bottom - r.top;
        const RECT& a = mi.rcWork;
        SetWindowLongPtrW(g_hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | visible);
        SetWindowPos(g_hwnd, HWND_NOTOPMOST, a.left + (a.right - a.left - w) / 2, a.top + (a.bottom - a.top - h) / 2, w, h,
                     SWP_FRAMECHANGED);
    } else {
        const RECT& m = mi.rcMonitor;
        SetWindowLongPtrW(g_hwnd, GWL_STYLE, WS_POPUP | visible);
        SetWindowPos(g_hwnd, HWND_NOTOPMOST, m.left, m.top, m.right - m.left, m.bottom - m.top, SWP_FRAMECHANGED);
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    {
        std::lock_guard lock(UiLock());
        if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return 1;
    }
    if (intptr_t result = 0; kGame.message && kGame.message(hwnd, msg, wp, lp, &result)) return result;
    switch (msg) {
        case WM_KEYDOWN:
            if (wp == VK_F3) DumpThreads();
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) {
                // a changed display mode steps aside for the desktop, minimized, and comes back on return; not while
                // handing over to the next instance, which runs in the same mode
                if (g_mode_changed && !kernel::g_relaunching) {
                    MONITORINFOEXW mi{};
                    mi.cbSize = sizeof(mi);
                    GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi);
                    ChangeDisplaySettingsExW(mi.szDevice, nullptr, nullptr, 0, nullptr);
                    g_mode_changed = false;
                    ShowWindow(hwnd, SW_MINIMIZE);
                }
            } else if (Get().display_mode == DisplayMode::Fullscreen && Get().width && Get().height && !g_mode_changed &&
                       IsWindowVisible(hwnd) && !g_apply_posted) {
                // once: restoring the window activates it again from inside the apply, and a second apply switched
                // the mode back and forth, after which presents were not taken for a while (the game stood still
                // until the next alt-tab)
                g_apply_posted = true;
                PostMessageW(hwnd, kApplyDisplay, 0, 0);
            }
            break;
        case kApplyDisplay:
            if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
            ApplyNow();
            g_apply_posted = false;
            return 0;
        case kOpenWindow:
            CloseSplash();
            if (wp) ApplyNow();
            if (std::getenv("XBE_TEST_HIDDEN")) {  // [local change] a test run: shown, never brought to the front
                ShowWindow(hwnd, SW_SHOWNOACTIVATE);
                return 0;
            }
            ShowWindow(hwnd, SW_SHOW);
            SetForegroundWindow(hwnd);
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

std::filesystem::path ExeDir() {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    return std::filesystem::path(p).parent_path();
}

// [local change, The Suffering: Ties That Bind] Where the session logs and the crash dumps go. In the folder that is
// handed out the executable sits in "Game Files" under the folder with the one program the player starts; there the
// logs go to "Logs" beside that program, crash dumps to "Logs\crash dumps": one folder to find, zip and send
// (asked for on 2026-11-25). Anywhere else: "logs" and "CrashDumps" beside the executable, as before.
bool HandedOut() { return _wcsicmp(ExeDir().filename().c_str(), L"Game Files") == 0; }
std::filesystem::path LogDir() { return HandedOut() ? ExeDir().parent_path() / "Logs" : ExeDir() / "logs"; }
// [local change, The Suffering: Ties That Bind] a crash report's files while the game runs on (a test's finding)
std::filesystem::path WriteDumpNow(const wchar_t* tag) { return WriteDumpFiles(nullptr, tag); }
std::filesystem::path DumpDir() { return HandedOut() ? LogDir() / "crash dumps" : ExeDir() / "CrashDumps"; }


int Instance() {
    static const int n = [] {
        const wchar_t* p = std::wcsstr(GetCommandLineW(), L"--instance");
        return p ? std::max(0, std::min(8, _wtoi(p + 10))) : 0;
    }();
    return n;
}

void* Window() { return g_hwnd; }

std::recursive_mutex& UiLock() {
    static std::recursive_mutex m;
    return m;
}

void ApplyDisplay() { PostMessageW(g_hwnd, kApplyDisplay, 0, 0); }
void OpenGameWindow(bool apply) { SendMessageW(g_hwnd, kOpenWindow, apply, 0); }

namespace {

// the game window's monitor's refresh rate, read again each second (a mode change, a move to another monitor); 0
// when unreadable
uint32_t RefreshRate() {
    static uint32_t rate = 0;
    static ULONGLONG next = 0;
    if (ULONGLONG now = GetTickCount64(); now >= next) {
        next = now + 1000;
        MONITORINFOEXW mi{};
        mi.cbSize = sizeof(mi);
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        rate = GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi) &&
                       EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1
                   ? mode.dmDisplayFrequency
                   : 0;
    }
    return rate;
}

}  // namespace

// [local change, The Suffering: Ties That Bind] see app.h
uint32_t MonitorRate() {
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    return g_hwnd && GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi) && EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1
               ? mode.dmDisplayFrequency
               : 0;
}

void TellRefused();  // [local change] below
void Pace() {
    using clock = std::chrono::steady_clock;
    TellRefused();
    static clock::time_point next = clock::now();
    uint32_t cap = Get().fps_cap;
    // a few under the refresh rate, so a variable refresh display stays in its range and vsync never waits a whole
    // refresh
    constexpr uint32_t kRefreshMargin = 3;
    if (cap == kFpsCapRefresh) cap = RefreshRate() > kRefreshMargin ? RefreshRate() - kRefreshMargin : 0;
    auto now = clock::now();
    if (!cap) {
        next = now;
        return;
    }
    cap = std::max(cap, g_pace_floor.load());  // [local change, The Suffering: Ties That Bind] see app.h
    auto period = std::chrono::nanoseconds(1000000000ull / cap);
    // [local change] tests: a PC that needs so many milliseconds for a frame, however high the cap is
    static const double slow = std::getenv("XBE_TEST_FRAME_MS") ? std::atof(std::getenv("XBE_TEST_FRAME_MS")) : 0.0;
    if (slow > 0.0) period = std::max(period, std::chrono::nanoseconds(int64_t(slow * 1e6)));
    next += period;
    if (next < now - period) next = now;
    while (clock::now() + std::chrono::milliseconds(2) < next) Sleep(1);
    while (clock::now() < next) std::this_thread::yield();
}

// [local change, The Suffering: Ties That Bind] Memory that is not to be had at this moment. Windows gives out as much as
// the RAM and the page file hold together, to all programs; when that is used up, the next one that asks is refused. It
// is often a matter of a moment (the page file grows, another program lets go), but the program that was refused ended:
// a test copy of this game on 2026-12-24, over 2 MB for a texture, and two other programs on the same PC with it. Now
// the thread that is refused waits and asks again, for half a minute at most; then the game ends as before, with the
// reason in its log. Called by `new`, and by kernel::Commit, with the size that was refused; 1 means: ask again.
// Tests: XBE_TEST_MEMORY_ASBEFORE=1: refused is refused, as it was (tools\starve.py does the refusing).
std::atomic<uint32_t> g_refused{0}, g_refused_ms{0};
std::atomic<uint64_t> g_refused_size{0};
int __cdecl MemoryRefused(size_t size) {
    using clock = std::chrono::steady_clock;
    using ms = std::chrono::milliseconds;
    static thread_local clock::time_point first{}, last{};
    static thread_local size_t what = 0;
    static thread_local bool telling = false;
    if (telling || size > (size_t(1) << 30)) return 0;  // (a gigabyte at once is a wrong number, not a shortage)
    const auto now = clock::now();
    if (size != what || now - last > ms(500)) what = size, first = now, g_refused++;  // (another request than the last)
    const auto waited = std::chrono::duration_cast<ms>(now - first).count();
    if (uint32_t(waited) > g_refused_ms) g_refused_ms = uint32_t(waited);
    if (size > g_refused_size) g_refused_size = size;
    if (waited > 30000) {
        telling = true;
        try {
            LOGE("memory: this PC has had none to give for %lld s (%zu kB asked for): the game cannot go on", (long long)(waited / 1000), size >> 10);
        } catch (...) {}
        telling = false;
        return 0;
    }
    Sleep(20);
    last = clock::now();
    return 1;
}
// a line when there was a refusal, once a second at most (from Pace: nothing is logged while memory is short)
void TellRefused() {
    static uint32_t told = 0;
    static double when = 0.0;
    const uint32_t n = g_refused.load();
    if (n == told || logx::Seconds() - when < 1.0) return;
    told = n, when = logx::Seconds();
    LOGW("memory: this PC had none to give for a moment: %u requests of this game have had to wait so far, the longest %u ms, the largest %llu kB", n, g_refused_ms.load(),
         static_cast<unsigned long long>(g_refused_size.load() >> 10));
}

}  // namespace app

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    SetUnhandledExceptionFilter(app::WriteCrashDump);
    if (!std::getenv("XBE_TEST_MEMORY_ASBEFORE")) _set_new_handler(app::MemoryRefused);  // [local change] see there
    std::signal(SIGABRT, [](int) { app::WriteCrashDump(nullptr); });
    timeBeginPeriod(1);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // one log a session: a relaunch into another image carries on its predecessor's
    bool relaunched = std::wcsstr(GetCommandLineW(), L"--relaunched") != nullptr;
    std::string log = app::kGame.log;
    if (app::Instance() > 1) log += "-" + std::to_string(app::Instance());
    logx::Init(app::LogDir().string(), log, relaunched);
    app::Load();
    if (app::kGame.init) app::kGame.init();
    if (relaunched && !logx::kVerbose) LOGR("Relaunched: %s", IMAGE_XBE);
    else app::LogSystem();

    app::GameFiles game;
    if (!app::FindGame(game)) return 1;
    if (!app::PrepareGameCode(game)) return 1;

    const bool test_hidden = std::getenv("XBE_TEST_HIDDEN") != nullptr;  // [local change] no splash in a hidden test run
    bool splash = !test_hidden && app::OpenSplash(), handover = app::StartHandover();

    WNDCLASSEXW wc{sizeof(wc)};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = app::WndProc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = app::kGame.name;
    RegisterClassExW(&wc);
    app::g_hwnd = CreateWindowExW(0, wc.lpszClassName, app::kGame.title, WS_POPUP, 0, 0, 1280, 720,
                                  nullptr, nullptr, inst, nullptr);
    // behind a splash the window stays hidden until the game's first frame; handed over, it is set up hidden
    if (handover) {
        app::ApplyNow();
    } else if (!splash) {
        app::ApplyNow();
        ShowWindow(app::g_hwnd, test_hidden ? SW_SHOWNOACTIVATE : SW_SHOW);
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    ImGui_ImplWin32_Init(app::g_hwnd);

    input::Init();
    if (app::kGame.window) app::kGame.window(app::g_hwnd);
    std::wstring hdd = app::Instance() > 1 ? L"hdd" + std::to_wstring(app::Instance()) : L"hdd";
    if (app::Instance())
        SetWindowTextW(app::g_hwnd, (std::wstring(app::kGame.title) + L" [" + std::to_wstring(app::Instance()) + L"]").c_str());
    if (!kernel::Boot(std::move(game.xbe), IMAGE_XBE, game.dir.string(), (app::ExeDir() / hdd).string())) {
        MessageBoxW(app::g_hwnd, L"The game failed to start, see the log in the logs folder.", app::kGame.short_title,
                    MB_ICONERROR);
        return 1;
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (app::g_mode_changed) ChangeDisplaySettingsW(nullptr, 0);
    logx::Flush();
    kernel::Shutdown(0);
}
