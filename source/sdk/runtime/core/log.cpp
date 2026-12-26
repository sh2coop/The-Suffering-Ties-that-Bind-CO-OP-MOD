#include "core/log.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace logx {

static std::mutex g_mutex;
static FILE* g_file = nullptr;
static std::string g_path;
static auto g_start = std::chrono::steady_clock::now();

// [local change, The Suffering: Ties That Bind] Lines are written by a thread of their own. A line used to be written
// and, every quarter of a second, pushed to the disk by the thread that logged it, with the lock held: when the disk
// took its time (2.4 s and 3 s in two test games of 2026-12-22, each time in the game's own thread), that thread
// stood still for as long, and so did every other thread at its next line: the sound, the online link, the
// controllers. Now a thread that logs only adds its line to the text that waits (g_mutex), and the writer does the
// rest; Flush waits until everything that was logged before it is on the disk, as before.
static std::string g_waiting;                     // lines not yet handed to the file
static bool g_urgent = false;                     // ... one of them is a warning or an error: to the disk at once
static bool g_writing = false;                    // the writer has taken lines and is writing them
static uint64_t g_flush_asked = 0, g_flush_done = 0;
static bool g_writer_runs = false;
static std::thread::id g_writer_id;
static std::condition_variable g_wake, g_done;
static uint64_t g_dropped = 0;

// Tests: XBE_TEST_LOG_STALL=<second>:<ms> makes the disk stand still once, at that second of the log's clock, for so
// long (the write waits). XBE_TEST_LOG_DIRECT=1 writes as before the writer thread existed: by the thread that logs,
// with the lock held. Together they are the fault and its twin.
static void TestStall() {
    static const char* v = std::getenv("XBE_TEST_LOG_STALL");
    static bool done = false;
    if (!v || done) return;
    double at = std::atof(v);
    const char* colon = std::strchr(v, ':');
    if (std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count() < at) return;
    done = true;
    std::this_thread::sleep_for(std::chrono::milliseconds(colon ? std::atoi(colon + 1) : 2000));
}

static void Writer() {
    std::string batch;
    auto flushed = std::chrono::steady_clock::now();
    bool unflushed = false;
    for (;;) {
        uint64_t asked, done;
        bool urgent;
        FILE* file;
        {
            std::unique_lock<std::mutex> lock(g_mutex);
            g_wake.wait_for(lock, std::chrono::milliseconds(250), [] { return !g_waiting.empty() || g_flush_asked != g_flush_done; });
            batch.clear();
            batch.swap(g_waiting);
            asked = g_flush_asked, done = g_flush_done, urgent = g_urgent, file = g_file;
            g_urgent = false;
            g_writing = true;
        }
        if (!batch.empty()) {
            TestStall();
            if (file) std::fwrite(batch.data(), 1, batch.size(), file), unflushed = true;
            std::fwrite(batch.data(), 1, batch.size(), stderr);
        }
        // ordinary lines reach the disk within a quarter of a second too: a game that is closed from outside (or
        // freezes) used to lose the last seconds of its session log, the part that says what it was doing
        auto now = std::chrono::steady_clock::now();
        if (file && unflushed && (urgent || asked != done || now - flushed > std::chrono::milliseconds(250))) std::fflush(file), flushed = now, unflushed = false;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_writing = false;
            g_flush_done = asked;
        }
        g_done.notify_all();
    }
}

constexpr int kKeep = 30;

// the run number of prefix_NNN.log, 0 for another name
static int RunNumber(const fs::path& file, const std::string& prefix) {
    std::string name = file.filename().string();
    if (file.extension() != ".log" || name.size() <= prefix.size() + 1 || name.compare(0, prefix.size() + 1, prefix + "_"))
        return 0;
    return std::atoi(name.c_str() + prefix.size() + 1);
}

void Init(const std::string& dir, const std::string& prefix, bool append) {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (!kVerbose) {
        g_path = (fs::path(dir) / (prefix + ".log")).string();
        g_file = std::fopen(g_path.c_str(), append ? "a" : "w");
        return;
    }
    std::vector<std::pair<int, fs::path>> runs;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (int n = RunNumber(e.path(), prefix)) runs.emplace_back(n, e.path());
    std::sort(runs.begin(), runs.end());
    for (size_t i = 0; i + kKeep <= runs.size(); i++) fs::remove(runs[i].second, ec);
    char name[256];
    std::snprintf(name, sizeof(name), "%s_%03d.log", prefix.c_str(), runs.empty() ? 1 : runs.back().first + 1);
    g_path = (fs::path(dir) / name).string();
    g_file = std::fopen(g_path.c_str(), "w");
}

const std::string& Path() { return g_path; }
double Seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count(); }

void Write(Level lv, const char* fmt, ...) {
    if (!kVerbose && lv < Level::Error) return;
    char msg[4096];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
    static const char* names[] = {"debug", "info", "warn", "error", "info"};
    auto tid = std::hash<std::thread::id>()(std::this_thread::get_id()) & 0xFFFF;
    char line[4300];
    int n = kVerbose ? std::snprintf(line, sizeof(line), "[%9.3f] [%s] [t%04zx] %s\n", t, names[int(lv)], size_t(tid), msg)
                     : std::snprintf(line, sizeof(line), "[%9.3f] %s%s\n", t, lv == Level::Error ? "error: " : "", msg);
    n = std::min(n, int(sizeof(line)) - 1);
    static const bool direct = std::getenv("XBE_TEST_LOG_DIRECT") != nullptr;
    if (direct) {  // (a test's twin: as it was)
        std::lock_guard<std::mutex> lock(g_mutex);
        TestStall();
        if (g_file) std::fwrite(line, 1, size_t(n), g_file), std::fflush(g_file);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_writer_runs) {
            g_writer_runs = true;
            std::thread writer(Writer);
            g_writer_id = writer.get_id();
            writer.detach();
        }
        // (a disk that does not take anything for minutes: the newest lines are the ones that are kept out, and the
        // log says how many)
        if (g_waiting.size() > (64u << 20)) {
            g_dropped++;
            return;
        }
        if (g_dropped) {
            char note[96];
            int k = std::snprintf(note, sizeof note, "[%9.3f] log: %llu lines were left out, the disk did not take them\n", t, static_cast<unsigned long long>(g_dropped));
            g_waiting.append(note, size_t(k));
            g_dropped = 0;
        }
        g_waiting.append(line, size_t(n));
        if (lv >= Level::Warn) g_urgent = true;
    }
    g_wake.notify_one();
}

void Push() {
    // (a test's twin: as it was, the caller waits)
    static const bool before = std::getenv("XBE_TEST_PUSH_ASBEFORE") != nullptr;
    if (before) return Flush();
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_urgent = true;
    }
    g_wake.notify_one();
}

// Everything logged so far is on the disk when this comes back (before something that may end the process: a
// crash report, the game's end, a risky step). It waits two seconds at most for the writer; a writer that does not
// come (the process is going down, or the disk stands still) is not waited for longer, and what it has not taken
// is then written from here.
void Flush() {
    std::unique_lock<std::mutex> lock(g_mutex);
    if (g_writer_runs && std::this_thread::get_id() != g_writer_id) {
        uint64_t mine = ++g_flush_asked;
        g_wake.notify_one();
        if (g_done.wait_for(lock, std::chrono::seconds(2), [&] { return g_flush_done >= mine && g_waiting.empty() && !g_writing; })) return;
    }
    if (g_file && !g_writing) {
        if (!g_waiting.empty()) std::fwrite(g_waiting.data(), 1, g_waiting.size(), g_file), g_waiting.clear();
        std::fflush(g_file);
    }
}

}  // namespace logx
