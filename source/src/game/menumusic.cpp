// The main menu's music (2026-12-04: the owner picked another of the game's own pieces for it, "calm 02").
//
// The main menu plays wave 007F0008 of Interface.sdu (48 s, a dark ambient bed; found by matching a recording of the
// menu against every wave of the disc, xbox\NOTES.md "The game's music"). The owner wanted wave 001700B7 of
// Share\Music.sdu there instead (137.5 s, a slow dark pad; both stereo Xbox ADPCM at 44100 Hz). The game is left to
// play it as it played the old one: when it opens Interface.sdu on the disc, it is given a copy made here from the
// player's own disc, in which 007F0008's directory entry points at 001700B7's data (appended before the directory)
// and its header says the new length. Everything else of the file is byte for byte the disc's.
//
// The .sdu layout (tools\sdu.py): "SRSC", u16, u32 the directory's offset, u16 its count of 14-byte entries
// (u16 kind, u32 id, u32 offset, u32 size; 0x302 a wave's 60-byte header, whose last word is the data's size, 0x304
// its data). The copy goes to music\<language>_<region>\Interface.sdu beside the exe; nothing of the game is shipped.
// Test switch S2_MENU_MUSIC=0: the game's own menu sound.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "kernel/disc.h"
#include "kernel/kernel.h"

namespace fs = std::filesystem;

namespace game_menumusic {
namespace {
constexpr uint32_t kOld = 0x007F0008;   // Interface.sdu: the menu's own
constexpr uint32_t kNew = 0x001700B7;   // Share\Music.sdu: "calm 02"
constexpr int kVersion = 2;             // made again when this changes
// calm 02 is stored about 14 dB below the menu's own bed (rms 1304 against 6656, its peak 9019): 3.5 times (+11 dB)
// brings it near the old bed's level without clipping
constexpr float kGain = 3.5f;

std::filesystem::path (*g_previous)(const std::vector<std::string>&) = nullptr;
std::mutex g_lock;
bool g_reading = false;
std::string g_made_for;
fs::path g_made;

std::string Upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
uint32_t U32(const std::vector<uint8_t>& d, size_t at) { uint32_t v; std::memcpy(&v, d.data() + at, 4); return v; }
uint16_t U16(const std::vector<uint8_t>& d, size_t at) { uint16_t v; std::memcpy(&v, d.data() + at, 2); return v; }
void Put32(std::vector<uint8_t>& d, size_t at, uint32_t v) { std::memcpy(d.data() + at, &v, 4); }

bool ReadDisc(const std::vector<std::string>& parts, std::vector<uint8_t>& out) {
    std::string path = "\\Device\\CdRom0";
    for (const std::string& p : parts) path += "\\" + p;
    g_reading = true;
    bool ok = kernel::ReadGameFile(path, out);
    g_reading = false;
    return ok;
}

struct Entry { size_t at; uint32_t off, size; };
// the directory entry of kind for id, its place in the file
bool Find(const std::vector<uint8_t>& d, uint32_t id, uint16_t kind, Entry* e) {
    if (d.size() < 12 || std::memcmp(d.data(), "SRSC", 4) != 0) return false;
    uint32_t dir = U32(d, 6), count = U16(d, 10);
    if (dir > d.size() || count * 14ull > d.size() - dir) return false;
    for (uint32_t k = 0; k < count; k++) {
        size_t at = dir + k * 14ull;
        if (U16(d, at) != kind || U32(d, at + 2) != id) continue;
        e->at = at, e->off = U32(d, at + 6), e->size = U32(d, at + 10);
        return e->off <= d.size() && e->size <= d.size() - e->off;
    }
    return false;
}

// ---- Xbox ADPCM: 36 bytes a block a channel, 64 frames (the header's sample, then 63 nibbles; sdk dsound.cpp) ----
constexpr int kStep[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73,
    80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767};
constexpr int kIndex[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

// one nibble's step from pred, as the console decodes it
void Step(int nib, int& pred, int& idx) {
    int step = kStep[idx], diff = step >> 3;
    if (nib & 1) diff += step >> 2;
    if (nib & 2) diff += step >> 1;
    if (nib & 4) diff += step;
    pred = std::clamp(nib & 8 ? pred - diff : pred + diff, -32768, 32767);
    idx = std::clamp(idx + kIndex[nib], 0, 88);
}

// The data again louder by gain (calm 02 is stored about 14 dB below the menu's own bed). Each block is decoded as
// the console does, scaled, and coded again; the coder follows the decoder's own steps, so what it predicts is what
// will play.
std::vector<uint8_t> Louder(const uint8_t* d, size_t size, int ch, float gain) {
    size_t blk = 36u * ch, blocks = size / blk;
    std::vector<uint8_t> out(blocks * blk, 0);
    int idx_enc[2] = {0, 0};
    for (size_t b = 0; b < blocks; b++) {
        const uint8_t* in = d + b * blk;
        uint8_t* o = out.data() + b * blk;
        for (int c = 0; c < ch; c++) {
            int s[64];
            int pred = int16_t(in[c * 4] | in[c * 4 + 1] << 8), idx = std::min<int>(in[c * 4 + 2], 88);
            s[0] = pred;
            for (int n = 0; n < 63; n++) {
                int k = n / 8, j = n % 8;
                Step((in[ch * 4 + (k * ch + c) * 4 + j / 2] >> ((j & 1) * 4)) & 15, pred, idx);
                s[n + 1] = pred;
            }
            for (int& v : s) v = std::clamp(int(std::lround(v * gain)), -32768, 32767);
            int ep = s[0], ei = idx_enc[c];
            o[c * 4] = uint8_t(ep & 0xFF), o[c * 4 + 1] = uint8_t((ep >> 8) & 0xFF), o[c * 4 + 2] = uint8_t(ei);
            for (int n = 0; n < 63; n++) {
                int step = kStep[ei], diff = s[n + 1] - ep, nib = 0;
                if (diff < 0) nib = 8, diff = -diff;
                if (diff >= step) nib |= 4, diff -= step;
                if (diff >= step >> 1) nib |= 2, diff -= step >> 1;
                if (diff >= step >> 2) nib |= 1;
                Step(nib, ep, ei);
                int k = n / 8, j = n % 8;
                o[ch * 4 + (k * ch + c) * 4 + j / 2] |= uint8_t(nib << ((j & 1) * 4));
            }
            idx_enc[c] = ei;
        }
    }
    return out;
}

bool Make(const std::vector<std::string>& parts, const fs::path& out) {
    std::vector<uint8_t> iface, music;
    if (!ReadDisc(parts, iface) || !ReadDisc({"Share", "Music.sdu"}, music)) {
        LOGR("menu music: the disc's Interface.sdu or Share\\Music.sdu could not be read: the game's own menu sound");
        return false;
    }
    Entry oh{}, od{}, nh{}, nd{};
    if (!Find(iface, kOld, 0x302, &oh) || !Find(iface, kOld, 0x304, &od) || !Find(music, kNew, 0x302, &nh) ||
        !Find(music, kNew, 0x304, &nd) || oh.size < 60 || nh.size < 60) {
        LOGR("menu music: wave %08X or %08X is not where it should be: the game's own menu sound", kOld, kNew);
        return false;
    }
    // the same format (word 11: bits and channels, word 12: the rate), or the game would play it wrong
    if (U32(iface, oh.off + 44) != U32(music, nh.off + 44) || U32(iface, oh.off + 48) != U32(music, nh.off + 48)) {
        LOGR("menu music: the two waves differ in format (%X %u, %X %u): the game's own menu sound",
             U32(iface, oh.off + 44), U32(iface, oh.off + 48), U32(music, nh.off + 44), U32(music, nh.off + 48));
        return false;
    }
    uint32_t dir = U32(iface, 6);
    std::vector<uint8_t> dirbytes(iface.begin() + dir, iface.end());
    iface.resize(dir);
    iface.resize((iface.size() + 0x7FF) & ~size_t(0x7FF), 0);
    uint32_t data = uint32_t(iface.size());
    int channels = int(U32(music, nh.off + 44) & 0xFFFF);
    if (channels < 1 || channels > 2) return false;
    std::vector<uint8_t> louder = Louder(music.data() + nd.off, nd.size, channels, kGain);
    nd.size = uint32_t(louder.size());
    iface.insert(iface.end(), louder.begin(), louder.end());
    uint32_t newdir = uint32_t(iface.size());
    iface.insert(iface.end(), dirbytes.begin(), dirbytes.end());
    Put32(iface, 6, newdir);
    Put32(iface, newdir + (od.at - dir) + 6, data);
    Put32(iface, newdir + (od.at - dir) + 10, nd.size);
    Put32(iface, oh.off + 56, nd.size);  // the header's size of the data
    std::error_code ec;
    fs::create_directories(out.parent_path(), ec);
    fs::path tmp = out;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(iface.data()), std::streamsize(iface.size()));
        if (!f) { LOGR("menu music: %s could not be written", tmp.string().c_str()); return false; }
    }
    fs::rename(tmp, out, ec);
    if (ec) return false;
    std::ofstream(out.parent_path() / "made.txt") << "version " << kVersion << "\n";
    LOGR("menu music: made %s (the menu plays %08X of Music.sdu, %u bytes, in place of %08X)", out.string().c_str(), kNew,
         nd.size, kOld);
    return true;
}

bool Known(const fs::path& out) {
    std::error_code ec;
    int version = 0;
    std::string word;
    if (std::ifstream f(out.parent_path() / "made.txt"); f) f >> word >> version;
    return version == kVersion && fs::exists(out, ec);
}

fs::path Replace(const std::vector<std::string>& parts) {
    size_t n = parts.size();
    if (!g_reading && n >= 3 && Upper(parts[n - 1]) == "INTERFACE.SDU" && Upper(parts[n - 2]) == "INTERFACE") {
        static const bool off = [] { const char* e = std::getenv("S2_MENU_MUSIC"); return e && e[0] == '0'; }();
        if (!off) {
            std::lock_guard<std::mutex> lock(g_lock);
            std::string folder;
            for (size_t k = 0; k + 3 < n; k++) folder += (folder.empty() ? "" : "_") + parts[k];
            if (folder != g_made_for) {
                g_made_for = folder;
                fs::path out = app::ExeDir() / "music" / (folder.empty() ? std::string("game") : folder) / "Interface.sdu";
                g_made = Known(out) || Make(parts, out) ? out : fs::path();
                if (!g_made.empty()) LOGR("menu music: Interface.sdu from %s", g_made.string().c_str());
            }
            if (!g_made.empty()) return g_made;
        }
    }
    return g_previous ? g_previous(parts) : fs::path();
}
}  // namespace

// after skins.cpp's Install: the disc's files it replaces are asked of it still
void Install() {
    g_previous = kernel::g_replace_disc_file;
    kernel::g_replace_disc_file = Replace;
}
}  // namespace game_menumusic
