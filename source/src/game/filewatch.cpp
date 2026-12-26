// Test aid: who opens files while the game is played.
//
// A thread that opens a file stands still for as long as the disk does, and a disk can stand still for seconds (a full
// one, a sleeping one, other programs' work): log lines, the settings and the compiled shaders are therefore read and
// written by threads of their own. S2_TEST_FILES=1 shows what is left: every call of this program, its C++ libraries
// and the graphics driver that opens, looks up, moves or deletes a file goes through here first, by their import
// tables, and gets a line in the log with the thread, the path and the calls that led to it (as offsets into
// Suffering2.exe: tools\\filewatch.py names them and says which are the game's and the renderer's threads). The driver
// is watched once it is loaded: the tables are gone through again a few seconds after the start.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "core/log.h"
#include "kernel/kernel.h"

namespace game_filewatch {
namespace {
thread_local bool t_inside = false;
void Note(const char* what, const wchar_t* path) {
    if (t_inside) return;
    t_inside = true;
    void* at[24];
    const USHORT n = CaptureStackBackTrace(2, 24, at, nullptr);
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    static const uintptr_t end = [base] {
        MODULEINFO m{};
        GetModuleInformation(GetCurrentProcess(), GetModuleHandleW(nullptr), &m, sizeof m);
        return base + m.SizeOfImage;
    }();
    char calls[200] = {};
    int len = 0;
    for (USHORT i = 0; i < n && len < 160; i++) {
        const auto a = reinterpret_cast<uintptr_t>(at[i]);
        if (a >= base && a < end) len += std::snprintf(calls + len, sizeof calls - size_t(len), " %llX", static_cast<unsigned long long>(a - base));
    }
    kernel::Thread* t = kernel::Current();
    LOGI("files: %s \"%ls\" by thread %lu%s, calls%s", what, path ? path : L"", GetCurrentThreadId(), t ? " (the title's)" : "", calls);
    t_inside = false;
}
#define WATCH(ret, name, what, params, args, path)                 \
    using name##Fn = ret(WINAPI*) params;                          \
    name##Fn g_##name = nullptr;                                   \
    ret WINAPI My##name params {                                   \
        Note(what, path);                                          \
        return g_##name args;                                      \
    }
WATCH(HANDLE, CreateFileW, "opens", (LPCWSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES q, DWORD d, DWORD f, HANDLE h), (p, a, s, q, d, f, h), p)
WATCH(HANDLE, CreateFile2, "opens", (LPCWSTR p, DWORD a, DWORD s, DWORD d, LPCREATEFILE2_EXTENDED_PARAMETERS q), (p, a, s, d, q), p)
WATCH(DWORD, GetFileAttributesW, "looks up", (LPCWSTR p), (p), p)
WATCH(BOOL, GetFileAttributesExW, "looks up", (LPCWSTR p, GET_FILEEX_INFO_LEVELS l, LPVOID o), (p, l, o), p)
WATCH(HANDLE, FindFirstFileExW, "lists", (LPCWSTR p, FINDEX_INFO_LEVELS l, LPVOID o, FINDEX_SEARCH_OPS s, LPVOID q, DWORD f), (p, l, o, s, q, f), p)
WATCH(HANDLE, FindFirstFileW, "lists", (LPCWSTR p, LPWIN32_FIND_DATAW o), (p, o), p)
WATCH(BOOL, MoveFileExW, "moves", (LPCWSTR p, LPCWSTR to, DWORD f), (p, to, f), p)
WATCH(BOOL, DeleteFileW, "deletes", (LPCWSTR p), (p), p)
#undef WATCH
struct Watched {
    const char* name;
    void* mine;
    void** theirs;
};
const Watched kWatched[] = {
    {"CreateFileW", reinterpret_cast<void*>(MyCreateFileW), reinterpret_cast<void**>(&g_CreateFileW)},
    {"CreateFile2", reinterpret_cast<void*>(MyCreateFile2), reinterpret_cast<void**>(&g_CreateFile2)},
    {"GetFileAttributesW", reinterpret_cast<void*>(MyGetFileAttributesW), reinterpret_cast<void**>(&g_GetFileAttributesW)},
    {"GetFileAttributesExW", reinterpret_cast<void*>(MyGetFileAttributesExW), reinterpret_cast<void**>(&g_GetFileAttributesExW)},
    {"FindFirstFileExW", reinterpret_cast<void*>(MyFindFirstFileExW), reinterpret_cast<void**>(&g_FindFirstFileExW)},
    {"FindFirstFileW", reinterpret_cast<void*>(MyFindFirstFileW), reinterpret_cast<void**>(&g_FindFirstFileW)},
    {"MoveFileExW", reinterpret_cast<void*>(MyMoveFileExW), reinterpret_cast<void**>(&g_MoveFileExW)},
    {"DeleteFileW", reinterpret_cast<void*>(MyDeleteFileW), reinterpret_cast<void**>(&g_DeleteFileW)},
};
int Patch(HMODULE module) {
    auto* b = reinterpret_cast<uint8_t*>(module);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(b);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(b + dos->e_lfanew);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return 0;
    int n = 0;
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(b + dir.VirtualAddress); d->Name; d++) {
        if (!d->OriginalFirstThunk) continue;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(b + d->OriginalFirstThunk);
        auto* there = reinterpret_cast<IMAGE_THUNK_DATA*>(b + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, there++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            const char* name = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(b + names->u1.AddressOfData)->Name;
            for (const Watched& w : kWatched)
                if (!std::strcmp(name, w.name)) {
                    DWORD old;
                    if (!VirtualProtect(&there->u1.Function, 8, PAGE_READWRITE, &old)) continue;
                    if (reinterpret_cast<void*>(there->u1.Function) != w.mine) there->u1.Function = reinterpret_cast<uintptr_t>(w.mine), n++;
                    VirtualProtect(&there->u1.Function, 8, old, &old);
                }
        }
    }
    return n;
}
}  // namespace

void Init() {
    if (!std::getenv("S2_TEST_FILES")) return;
    HMODULE base = GetModuleHandleW(L"kernelbase.dll");
    for (const Watched& w : kWatched) *w.theirs = reinterpret_cast<void*>(GetProcAddress(base, w.name));
    auto all = [] {
        int n = 0;
        for (const wchar_t* m : {static_cast<const wchar_t*>(nullptr), L"ucrtbase.dll", L"msvcp140.dll", L"d3d12.dll", L"D3D12Core.dll", L"dxgi.dll", L"nvwgf2umx.dll", L"nvldumdx.dll"})
            if (HMODULE h = GetModuleHandleW(m)) n += Patch(h);
        LOGR("files: watched (%d places more)", n);
    };
    all();
    std::thread([all] {
        for (int s : {3, 5, 12}) std::this_thread::sleep_for(std::chrono::seconds(s)), all();
    }).detach();
}
}  // namespace game_filewatch
