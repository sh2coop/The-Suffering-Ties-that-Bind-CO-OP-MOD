// Real video for the joined player's picture in an online game (net.cpp): H.264, packed and unpacked by the graphics
// card where it can, and by Windows' own encoder and decoder on the processor where it cannot (Media Foundation
// transforms all of them; nothing is bundled). First built 2026-11-27 for the online co-op
// of that week ("I think the real video is fine", the owner, in place of a second copy of the game running in step,
// with sixty pictures a second as its goal), taken out with it the same day, and back since 2026-12-22 with the
// online co-op.
//
// Why video: a picture sent whole, as a JPEG, is four times the data. Measured 2026-11-27 on 540 pictures in a row
// from a two-copy run at 1440 x 1080 (walking, turning, firing): a JPEG of quality 70 is 115 kB a picture, 57 Mbit/s
// at sixty a second; H.264 at quality 80 is 27 kB a picture, 13 Mbit/s, as close to the picture that went in (43.1 dB
// against 42.5), 3.5 ms to pack and 6.5 ms to unpack, and each picture comes out as soon as it went in (no delay),
// on both sides.
//
//   The encoder (CLSID_CMSH264EncoderMFT, mfh264enc.dll: the software one, it works alike on every PC):
//     - its settings go in through ICodecAPI BEFORE the output type is set (Microsoft's page says so for the quality
//       and the B pictures), the output type before the input type;
//     - rate mode "quality": every picture as sharp as the setting says, as many bits as that takes (the host's line
//       is no limit; a joined player whose line is, reports lost pictures and the host goes down in quality, then in
//       size: net.cpp). The mean bit rate modes aim at their rate over many seconds and were 40% under it in the
//       bench; "low delay VBR" is refused by this encoder;
//     - low latency mode on (slices packed side by side, one picture in, one out), no B pictures, CABAC on (12%
//       smaller), a key picture only when asked for (the first, a new size, a loss on the way): the GOP is endless;
//     - quality and "a key picture now" can be set between two pictures (Windows 8 on).
//   The decoder (CLSID_CMSH264DecoderMFT, msmpeg2vdec.dll), without a graphics device (it unpacks on the CPU):
//     - low latency mode is a must: without it the first picture came out after 31 had gone in (half a second);
//     - it tells its picture's size by refusing the first output (MF_E_TRANSFORM_STREAM_CHANGE): the output type is
//       then picked again (NV12). The buffer's rows are the picture's width apart and there are more of them than
//       the picture has (1088 for 1080: whole blocks of 16); the colour rows follow those.
//   Colours: full range, the matrix JPEG uses (both ends are this code: what the stream says of its colours is not
//   read by anybody), so the picture has the colours it had as a JPEG.
//
//   The graphics card (2026-12-23; the owner: "Player should be able to play at any resolution, any FPS that they
//   want"): every card of the last ten years has a video unit beside the part that draws. On the owner's PC, with
//   pictures of the game in motion at quality 80 (the time from the renderer's rows to the unit, and back to NV12):
//                       packed by the processor   by the card      unpacked by the processor   by the card
//        1920 x 1080           5.6 ms              3.1 ms                  4 to 5 ms              2.0 ms
//        2560 x 1440          11.0 (22 at times)   5.4 (7.5)               7 to 9                 3.2
//        3840 x 2160          19.6                11.0                    17 to 19                6.6
//   and a third less data for the same sharpness. So 1440p comes 120 times a second, and 4K sixty times.
//     - the encoder is the driver's (whichever of the makers'), and an asynchronous one: CardEncoder. It is checked
//       before anybody depends on it (CheckCard), and if it stops in the middle of a game the processor goes on with the
//       same picture. The decoder is Microsoft's with the card lent to it (GiveCard); its first picture is compared
//       with the processor's.
//     - the pictures go through this PC's memory on both sides, as before: the times above have that in them, and
//       it works alike with every card and with two in one PC.
//
// A PC without these transforms (Windows N without the media pack) says so once and the pictures stay JPEG.
// The pictures come from the renderer as rows of blue, green, red and a fourth byte (gpu::g_friend).
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <mftransform.h>
#include <codecapi.h>
#include <strmif.h>
#include <wmcodecdsp.h>
#include <d3d11.h>
#include <d3d10.h>
#include <wrl/client.h>
#include <emmintrin.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "wmcodecdspuuid.lib")
#pragma comment(lib, "strmiids.lib")
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <execution>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "app/app.h"
#include "core/log.h"

namespace game_video {
// Two rows of blue, green, red and a fourth byte (w pixels, even) to two rows of brightness and one of colour.
// Sixteen pixels at a time (SSE2, which every 64-bit PC has); the plain loop below does the rest of the row and gives
// the same numbers.
static void RowsToNv12(const uint8_t* p0, const uint8_t* p1, int w, uint8_t* y0, uint8_t* y1, uint8_t* c) {
        int x = 0;
#ifdef _WIN32
        // (each pixel as two words blue, red and two words green, fourth: one multiplication with two factors each)
        const __m128i low = _mm_set1_epi16(0x00FF), half = _mm_set1_epi32(128), off = _mm_set1_epi32(131584);
        const __m128i y_br = _mm_setr_epi16(29, 77, 29, 77, 29, 77, 29, 77), y_g = _mm_setr_epi16(150, 0, 150, 0, 150, 0, 150, 0);
        const __m128i u_br = _mm_setr_epi16(128, -43, 128, -43, 128, -43, 128, -43), u_g = _mm_setr_epi16(-85, 0, -85, 0, -85, 0, -85, 0);
        const __m128i v_br = _mm_setr_epi16(-21, 128, -21, 128, -21, 128, -21, 128), v_g = _mm_setr_epi16(-107, 0, -107, 0, -107, 0, -107, 0);
        auto pairs = [](__m128i a, __m128i b) {  // eight pixels' sums of two rows: neighbours added, four are left
            const __m128 fa = _mm_castsi128_ps(a), fb = _mm_castsi128_ps(b);
            return _mm_add_epi16(_mm_castps_si128(_mm_shuffle_ps(fa, fb, _MM_SHUFFLE(2, 0, 2, 0))), _mm_castps_si128(_mm_shuffle_ps(fa, fb, _MM_SHUFFLE(3, 1, 3, 1))));
        };
        for (; x + 16 <= w; x += 16, p0 += 64, p1 += 64) {
            __m128i br[4], g[4], l0[4], l1[4];
            for (int k = 0; k < 4; k++) {
                const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p0 + k * 16)), b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p1 + k * 16));
                const __m128i a_br = _mm_and_si128(a, low), a_g = _mm_srli_epi16(a, 8), b_br = _mm_and_si128(b, low), b_g = _mm_srli_epi16(b, 8);
                l0[k] = _mm_srli_epi32(_mm_add_epi32(_mm_add_epi32(_mm_madd_epi16(a_br, y_br), _mm_madd_epi16(a_g, y_g)), half), 8);
                l1[k] = _mm_srli_epi32(_mm_add_epi32(_mm_add_epi32(_mm_madd_epi16(b_br, y_br), _mm_madd_epi16(b_g, y_g)), half), 8);
                br[k] = _mm_add_epi16(a_br, b_br), g[k] = _mm_add_epi16(a_g, b_g);
            }
            _mm_storeu_si128(reinterpret_cast<__m128i*>(y0 + x), _mm_packus_epi16(_mm_packs_epi32(l0[0], l0[1]), _mm_packs_epi32(l0[2], l0[3])));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(y1 + x), _mm_packus_epi16(_mm_packs_epi32(l1[0], l1[1]), _mm_packs_epi32(l1[2], l1[3])));
            __m128i u[2], v[2];
            for (int k = 0; k < 2; k++) {
                const __m128i s_br = pairs(br[k * 2], br[k * 2 + 1]), s_g = pairs(g[k * 2], g[k * 2 + 1]);
                u[k] = _mm_srai_epi32(_mm_add_epi32(_mm_add_epi32(_mm_madd_epi16(s_br, u_br), _mm_madd_epi16(s_g, u_g)), off), 10);
                v[k] = _mm_srai_epi32(_mm_add_epi32(_mm_add_epi32(_mm_madd_epi16(s_br, v_br), _mm_madd_epi16(s_g, v_g)), off), 10);
            }
            const __m128i both = _mm_packus_epi16(_mm_packs_epi32(u[0], u[1]), _mm_packs_epi32(v[0], v[1]));  // (eight U, then eight V)
            _mm_storeu_si128(reinterpret_cast<__m128i*>(c + x), _mm_unpacklo_epi8(both, _mm_srli_si128(both, 8)));
        }
#endif
        for (; x < w; x += 2, p0 += 8, p1 += 8) {
            int b0 = p0[0], g0 = p0[1], r0 = p0[2], b1 = p0[4], g1 = p0[5], r1 = p0[6];
            int b2 = p1[0], g2 = p1[1], r2 = p1[2], b3 = p1[4], g3 = p1[5], r3 = p1[6];
            y0[x] = uint8_t((77 * r0 + 150 * g0 + 29 * b0 + 128) >> 8);
            y0[x + 1] = uint8_t((77 * r1 + 150 * g1 + 29 * b1 + 128) >> 8);
            y1[x] = uint8_t((77 * r2 + 150 * g2 + 29 * b2 + 128) >> 8);
            y1[x + 1] = uint8_t((77 * r3 + 150 * g3 + 29 * b3 + 128) >> 8);
            int r = r0 + r1 + r2 + r3, g = g0 + g1 + g2 + g3, b = b0 + b1 + b2 + b3;
            // (the sums of four: the factors are those of 0..255 over 1024; the shift floors, so the half is added
            // to a value made positive first)
            c[x] = uint8_t(std::clamp(((-43 * r - 85 * g + 128 * b + 131584) >> 10), 0, 255));
            c[x + 1] = uint8_t(std::clamp(((128 * r - 107 * g - 21 * b + 131584) >> 10), 0, 255));
        }
}

// rows of blue, green, red and a fourth byte (four bytes a pixel, `pitch` bytes a row) to NV12: w and h even. Large
// pictures in four strips side by side (the standard library's thread pool).
void BgraToNv12(const uint8_t* bgra, int w, int h, int pitch, uint8_t* out, int out_pitch, int out_rows) {
    uint8_t* yp = out;
    uint8_t* uv = out + size_t(out_pitch) * out_rows;
    const int strips = h >= 720 ? 4 : 1, index[4] = {0, 1, 2, 3};
    std::for_each(std::execution::par, index, index + strips, [&](int strip) {
        const int from = (h / 2) * strip / strips * 2, to = strip == strips - 1 ? h : (h / 2) * (strip + 1) / strips * 2;
        for (int y = from; y < to; y += 2) {
            const uint8_t* p0 = bgra + size_t(y) * pitch;
            uint8_t* y0 = yp + size_t(y) * out_pitch;
            RowsToNv12(p0, p0 + pitch, w, y0, y0 + out_pitch, uv + size_t(y / 2) * out_pitch);
        }
    });
}

// NV12 to rows of blue, green, red, 255 (the frame the joined game shows), w even. Sixteen pixels at a time (SSE2,
// which every 64-bit PC has): the bench's plain loop took 4.6 to 7 ms for 1440 x 1080, sixty times a second. Large
// pictures in four strips side by side.
static void Nv12Rows(const uint8_t* yp, const uint8_t* uv, int stride, int w, int from, int to, uint8_t* out, int out_pitch);
void Nv12ToBgra(const uint8_t* yp, const uint8_t* uv, int stride, int w, int h, uint8_t* out, int out_pitch) {
    const int strips = h >= 720 ? 4 : 1, index[4] = {0, 1, 2, 3};
    std::for_each(std::execution::par, index, index + strips, [&](int strip) {
        const int from = (h / 2) * strip / strips * 2, to = strip == strips - 1 ? h : (h / 2) * (strip + 1) / strips * 2;
        Nv12Rows(yp, uv, stride, w, from, to, out, out_pitch);
    });
}
static void Nv12Rows(const uint8_t* yp, const uint8_t* uv, int stride, int w, int from, int to, uint8_t* out, int out_pitch) {
#ifdef _WIN32
    const __m128i zero = _mm_setzero_si128(), c128 = _mm_set1_epi16(128), alpha = _mm_set1_epi8(char(0xFF));
    // (six bits after the point: 1.402, 0.344, 0.714, 1.772)
    const __m128i kRV = _mm_set1_epi16(90), kGU = _mm_set1_epi16(-22), kGV = _mm_set1_epi16(-46), kBU = _mm_set1_epi16(113);
#endif
    for (int y = from; y < to; y++) {
        const uint8_t* yr = yp + size_t(y) * stride;
        const uint8_t* c = uv + size_t(y / 2) * stride;
        uint8_t* d = out + size_t(y) * out_pitch;
        int x = 0;
#ifdef _WIN32
        for (; x + 16 <= w; x += 16) {
            __m128i yv = _mm_loadu_si128(reinterpret_cast<const __m128i*>(yr + x));
            __m128i cv = _mm_loadu_si128(reinterpret_cast<const __m128i*>(c + x));   // U V U V ... (eight pairs)
            __m128i u8 = _mm_and_si128(cv, _mm_set1_epi16(0x00FF));                   // eight U as words
            __m128i v8 = _mm_srli_epi16(cv, 8);                                       // eight V as words
            u8 = _mm_sub_epi16(u8, c128), v8 = _mm_sub_epi16(v8, c128);
            __m128i rv = _mm_srai_epi16(_mm_mullo_epi16(v8, kRV), 6);
            __m128i gv = _mm_srai_epi16(_mm_add_epi16(_mm_mullo_epi16(u8, kGU), _mm_mullo_epi16(v8, kGV)), 6);
            __m128i bv = _mm_srai_epi16(_mm_mullo_epi16(u8, kBU), 6);
            // each colour pair serves two pixels
            __m128i r_lo = _mm_unpacklo_epi16(rv, rv), r_hi = _mm_unpackhi_epi16(rv, rv);
            __m128i g_lo = _mm_unpacklo_epi16(gv, gv), g_hi = _mm_unpackhi_epi16(gv, gv);
            __m128i b_lo = _mm_unpacklo_epi16(bv, bv), b_hi = _mm_unpackhi_epi16(bv, bv);
            __m128i y_lo = _mm_unpacklo_epi8(yv, zero), y_hi = _mm_unpackhi_epi8(yv, zero);
            __m128i r = _mm_packus_epi16(_mm_add_epi16(y_lo, r_lo), _mm_add_epi16(y_hi, r_hi));
            __m128i g = _mm_packus_epi16(_mm_add_epi16(y_lo, g_lo), _mm_add_epi16(y_hi, g_hi));
            __m128i b = _mm_packus_epi16(_mm_add_epi16(y_lo, b_lo), _mm_add_epi16(y_hi, b_hi));
            __m128i bg_lo = _mm_unpacklo_epi8(b, g), bg_hi = _mm_unpackhi_epi8(b, g);
            __m128i ra_lo = _mm_unpacklo_epi8(r, alpha), ra_hi = _mm_unpackhi_epi8(r, alpha);
            _mm_storeu_si128(reinterpret_cast<__m128i*>(d + x * 4), _mm_unpacklo_epi16(bg_lo, ra_lo));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(d + x * 4 + 16), _mm_unpackhi_epi16(bg_lo, ra_lo));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(d + x * 4 + 32), _mm_unpacklo_epi16(bg_hi, ra_hi));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(d + x * 4 + 48), _mm_unpackhi_epi16(bg_hi, ra_hi));
        }
#endif
        for (; x < w; x++) {
            int Y = yr[x], U = c[x & ~1] - 128, V = c[(x & ~1) + 1] - 128;
            d[x * 4] = uint8_t(std::clamp(Y + ((113 * U) >> 6), 0, 255));
            d[x * 4 + 1] = uint8_t(std::clamp(Y + ((-22 * U - 46 * V) >> 6), 0, 255));
            d[x * 4 + 2] = uint8_t(std::clamp(Y + ((90 * V) >> 6), 0, 255));
            d[x * 4 + 3] = 255;
        }
    }
}

#ifdef _WIN32
namespace {
using Microsoft::WRL::ComPtr;

// Media Foundation, once for the program; COM, once for each thread that packs or unpacks
bool Started() {
    static thread_local bool com = (CoInitializeEx(nullptr, COINIT_MULTITHREADED), true);
    (void)com;
    static const bool ok = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
    return ok;
}
void SetNumber(ICodecAPI* codec, const GUID& what, uint32_t value) {
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_UI4, v.ulVal = value;
    codec->SetValue(&what, &v);
}
void SetSwitch(ICodecAPI* codec, const GUID& what, bool value) {
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_BOOL, v.boolVal = value ? VARIANT_TRUE : VARIANT_FALSE;
    codec->SetValue(&what, &v);
}

void SetLong(ICodecAPI* codec, const GUID& what, uint64_t value) {
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_UI8, v.ullVal = value;
    codec->SetValue(&what, &v);
}
std::string Code(const char* what, HRESULT hr) {
    char text[160];
    std::snprintf(text, sizeof text, "%s (%08lX)", what, static_cast<unsigned long>(hr));
    return text;
}

// ---- the graphics card's encoder
// It lives in the driver and works on its own (an asynchronous transform): it says when it takes a picture and when
// it has one packed. What it says comes on one of Media Foundation's threads and is counted here.
struct CardEvents final : public IMFAsyncCallback {
    std::atomic<ULONG> refs{1};
    ComPtr<IMFMediaEventGenerator> from;
    std::mutex lock;
    std::condition_variable cv;
    int wants = 0, has = 0;  // the pictures it would take now, the units it has ready
    bool broken = false, closed = false;
    STDMETHODIMP QueryInterface(REFIID id, void** out) override {
        if (id == __uuidof(IUnknown) || id == __uuidof(IMFAsyncCallback)) {
            *out = static_cast<IMFAsyncCallback*>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++refs; }
    STDMETHODIMP_(ULONG) Release() override {
        ULONG left = --refs;
        if (!left) delete this;
        return left;
    }
    STDMETHODIMP GetParameters(DWORD*, DWORD*) override { return E_NOTIMPL; }
    STDMETHODIMP Invoke(IMFAsyncResult* result) override {
        ComPtr<IMFMediaEvent> event;
        MediaEventType type = MEUnknown;
        HRESULT hr = from->EndGetEvent(result, &event);
        if (SUCCEEDED(hr)) hr = event->GetType(&type);
        bool more;
        {
            std::lock_guard l(lock);
            if (FAILED(hr) || type == MEError) broken = true;
            else if (type == METransformNeedInput) wants++;
            else if (type == METransformHaveOutput) has++;
            more = !closed && !broken;
        }
        cv.notify_all();
        if (more && FAILED(from->BeginGetEvent(this, nullptr))) {
            {
                std::lock_guard l(lock);
                broken = true;
            }
            cv.notify_all();
        }
        return S_OK;
    }
};

// The quantiser for a quality (net.cpp's steps, 40 to 80). Chosen so that a step is as sharp whichever of the two
// packs: on pictures of the game (2560 x 1440, walking and turning) the card's were within half a decibel of Windows'
// own at qualities 48, 64 and 80, with a third to a half less data.
uint32_t QuantiserFor(uint32_t quality) { return uint32_t(std::clamp(51.0f - 0.35f * float(quality), 16.0f, 51.0f) + 0.5f); }

// A device on the graphics card with its video unit, and what hands it to Media Foundation's transforms. Making one
// takes a third of a second and more; an encoder without one makes its own, every time it is opened.
struct CardDevice {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IMFDXGIDeviceManager> manager;
    bool Make() {
        const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_VIDEO_SUPPORT, levels, 2, D3D11_SDK_VERSION, &device, nullptr, &context))) return false;
        ComPtr<ID3D10Multithread> many;
        if (SUCCEEDED(device.As(&many)) && many) many->SetMultithreadProtected(TRUE);
        // (IDXGIDevice::SetGPUThreadPriority(7) was tried, so that the pictures do not wait behind the game's own
        // drawing: at 1440p 6.8 ms a picture instead of 7.9, at 1800 rows 10.7 instead of 9.7: no difference to speak of)
        UINT token = 0;
        return SUCCEEDED(MFCreateDXGIDeviceManager(&token, &manager)) && SUCCEEDED(manager->ResetDevice(device.Get(), token));
    }
};
// the encoders' device (the check makes it, before the first encoder is asked for a picture)
CardDevice g_enc_device;

struct CardEncoder {
    ComPtr<IMFActivate> maker;
    ComPtr<IMFTransform> mft;
    ComPtr<ICodecAPI> codec;
    ComPtr<CardEvents> events;
    uint32_t w = 0, h = 0, quality = 0, out_bytes = 0;
    bool provides = false;
    uint64_t pictures = 0;
    std::string name, why;  // the driver's name for it; what went wrong
    // The buffers its pictures go in with, used again once it has let go of them (a new one for every picture is
    // memory the system hands over page by page).
    struct Room {
        ComPtr<IMFSample> sample;
        ComPtr<IMFMediaBuffer> buffer;
    };
    std::vector<Room> rooms;

    CardEncoder() = default;
    CardEncoder(CardEncoder&&) = default;
    CardEncoder& operator=(CardEncoder&&) = default;
    ~CardEncoder() { Close(); }

    void Close() {
        if (events) {
            std::lock_guard l(events->lock);
            events->closed = true;
        }
        if (mft) {
            mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
            mft->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH, 0);
            mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING, 0);
            ComPtr<IMFShutdown> down;
            if (SUCCEEDED(mft.As(&down)) && down) down->Shutdown();
        }
        rooms.clear();
        if (events) events->cv.notify_all();
        codec.Reset(), mft.Reset(), events.Reset();
        if (maker) maker->ShutdownObject();
        maker.Reset();
        w = h = 0, pictures = 0;
    }

    // The transform itself, for no size yet: 60 ms, so it is done beforehand (Spare)
    bool MakeOne(IMFActivate* a) {
        wchar_t* text = nullptr;
        UINT32 length = 0;
        name = "no name";
        if (SUCCEEDED(a->GetAllocatedString(MFT_FRIENDLY_NAME_Attribute, &text, &length)) && text) {
            name.clear();
            for (UINT32 i = 0; i < length; i++) name += text[i] > 31 && text[i] < 127 ? char(text[i]) : '?';
            CoTaskMemFree(text);
        }
        HRESULT hr = a->ActivateObject(IID_PPV_ARGS(&mft));
        if (FAILED(hr)) return why = Code("it cannot be made", hr), false;
        maker = a;
        ComPtr<IMFAttributes> attrs;
        if (FAILED(hr = mft->GetAttributes(&attrs)) || !attrs) return why = Code("it has no attributes", hr), false;
        attrs->SetUINT32(MF_TRANSFORM_ASYNC_UNLOCK, TRUE);
        attrs->SetUINT32(MF_LOW_LATENCY, TRUE);
        UINT32 aware = 0;
        if (g_enc_device.manager && SUCCEEDED(attrs->GetUINT32(MF_SA_D3D11_AWARE, &aware)) && aware)
            mft->ProcessMessage(MFT_MESSAGE_SET_D3D_MANAGER, ULONG_PTR(g_enc_device.manager.Get()));  // (refused: it works with a device of its own)
        mft.As(&codec);
        if (!codec) return why = "it takes no settings", false;
        return true;
    }

    // `skip`: how many of this PC's encoders to pass over (a laptop has two graphics cards, and the first may refuse)
    bool Make(UINT32 skip = 0) {
        Close();
        if (!Started()) return why = "Media Foundation is not to be had", false;
        MFT_REGISTER_TYPE_INFO in{MFMediaType_Video, MFVideoFormat_NV12}, out{MFMediaType_Video, MFVideoFormat_H264};
        IMFActivate** list = nullptr;
        UINT32 count = 0;
        HRESULT hr = MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER, &in, &out, &list, &count);
        if (FAILED(hr) || count <= skip) why = skip ? why : "this PC's graphics card offers none";
        const bool ok = SUCCEEDED(hr) && skip < count && MakeOne(list[skip]);
        for (UINT32 i = 0; SUCCEEDED(hr) && i < count; i++) list[i]->Release();
        if (list) CoTaskMemFree(list);
        if (!ok) Close();
        return ok;
    }

    // One that is made, for pictures of ww x hh (both even). False: it takes none of that size (`why`).
    bool Open(uint32_t ww, uint32_t hh, uint32_t q) {
        HRESULT hr;
        // (a fixed quantiser: every picture as sharp as the setting says, as many bits as that takes; see the head)
        SetNumber(codec.Get(), CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_Quality);
        SetLong(codec.Get(), CODECAPI_AVEncVideoEncodeQP, QuantiserFor(q));
        SetSwitch(codec.Get(), CODECAPI_AVLowLatencyMode, true);
        SetNumber(codec.Get(), CODECAPI_AVEncMPVGOPSize, 0x7FFFFFFF);
        SetNumber(codec.Get(), CODECAPI_AVEncMPVDefaultBPictureCount, 0);
        SetNumber(codec.Get(), CODECAPI_AVEncCommonQualityVsSpeed, 33);
        SetSwitch(codec.Get(), CODECAPI_AVEncH264CABACEnable, true);
        ComPtr<IMFMediaType> out, in;
        MFCreateMediaType(&out);
        out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        out->SetUINT32(MF_MT_AVG_BITRATE, 40000000);
        MFSetAttributeSize(out.Get(), MF_MT_FRAME_SIZE, ww, hh);
        MFSetAttributeRatio(out.Get(), MF_MT_FRAME_RATE, 60, 1);
        MFSetAttributeRatio(out.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        out->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        out->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
        if (FAILED(hr = mft->SetOutputType(0, out.Get(), 0))) return why = Code("it refuses this size", hr), false;
        MFCreateMediaType(&in);
        in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        MFSetAttributeSize(in.Get(), MF_MT_FRAME_SIZE, ww, hh);
        MFSetAttributeRatio(in.Get(), MF_MT_FRAME_RATE, 60, 1);
        MFSetAttributeRatio(in.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        in->SetUINT32(MF_MT_DEFAULT_STRIDE, ww);
        if (FAILED(hr = mft->SetInputType(0, in.Get(), 0))) return why = Code("it refuses pictures of this kind", hr), false;
        events.Attach(new CardEvents);
        if (FAILED(hr = mft.As(&events->from))) return why = Code("it says nothing", hr), false;
        MFT_OUTPUT_STREAM_INFO info{};
        mft->GetOutputStreamInfo(0, &info);
        out_bytes = info.cbSize ? info.cbSize : ww * hh * 2;
        provides = (info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
        if (FAILED(hr = events->from->BeginGetEvent(events.Get(), nullptr))) return why = Code("it says nothing", hr), false;
        mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
        if (FAILED(hr = mft->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0))) return why = Code("it does not start", hr), false;
        w = ww, h = hh, quality = q, pictures = 0;
        return true;
    }

    // A thing it has to say within `ms` (a counter of its events goes up): false when it does not, or is broken
    bool Await(int CardEvents::*what, uint32_t ms) {
        std::unique_lock l(events->lock);
        if (!events->cv.wait_for(l, std::chrono::milliseconds(ms), [&] { return events.Get()->*what > 0 || events->broken; })) return false;
        if (events.Get()->*what <= 0) return false;
        (events.Get()->*what)--;
        return true;
    }

    // One picture in, its unit out (as Encode). False: `why`, and it has to be closed.
    bool Pack(const uint8_t* bgra, uint32_t pitch, bool key, uint32_t q, std::vector<uint8_t>& unit, bool& was_key) {
        const DWORD bytes = w * h * 3 / 2;
        const uint32_t patience = pictures ? 400 : 3000;  // (the first one is slow: the driver sets itself up)
        if (q != quality) SetLong(codec.Get(), CODECAPI_AVEncVideoEncodeQP, QuantiserFor(q)), quality = q;
        if (key && pictures) SetNumber(codec.Get(), CODECAPI_AVEncVideoForceKeyFrame, 1);
        Room* room = nullptr;
        for (Room& r : rooms) {
            r.sample->AddRef();
            if (r.sample->Release() == 1) {  // (nobody holds it but this)
                room = &r;
                break;
            }
        }
        if (!room) {
            if (rooms.size() >= 8) return why = "it keeps every picture it was given", false;
            Room r;
            if (FAILED(MFCreateSample(&r.sample)) || FAILED(MFCreateMemoryBuffer(bytes, &r.buffer))) return why = "there is no memory for the picture", false;
            r.sample->AddBuffer(r.buffer.Get());
            rooms.push_back(std::move(r));
            room = &rooms.back();
        }
        BYTE* p = nullptr;
        if (FAILED(room->buffer->Lock(&p, nullptr, nullptr))) return why = "its buffer cannot be written", false;
        BgraToNv12(bgra, int(w), int(h), int(pitch), p, int(w), int(h));
        room->buffer->Unlock();
        room->buffer->SetCurrentLength(bytes);
        const LONGLONG span = 10000000 / 60;
        room->sample->SetSampleTime(LONGLONG(pictures) * span);
        room->sample->SetSampleDuration(span);
        if (!Await(&CardEvents::wants, patience)) return why = "it takes no picture", false;
        HRESULT hr = mft->ProcessInput(0, room->sample.Get(), 0);
        if (FAILED(hr)) return why = Code("it does not take a picture", hr), false;
        pictures++;
        unit.clear();
        was_key = false;
        for (int turn = 0; turn < 3 && unit.empty(); turn++) {
            if (!Await(&CardEvents::has, patience)) return why = "it gives nothing back for a picture", false;
            MFT_OUTPUT_DATA_BUFFER od{};
            ComPtr<IMFSample> mine;
            if (!provides) {
                ComPtr<IMFMediaBuffer> space;
                if (FAILED(MFCreateSample(&mine)) || FAILED(MFCreateMemoryBuffer(out_bytes, &space))) return why = "there is no memory for its unit", false;
                mine->AddBuffer(space.Get());
                od.pSample = mine.Get();
            }
            DWORD status = 0;
            hr = mft->ProcessOutput(0, 1, &od, &status);
            if (od.pEvents) od.pEvents->Release();
            if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {  // (its output type is settled only now: taken as it offers it)
                ComPtr<IMFMediaType> type;
                if (FAILED(mft->GetOutputAvailableType(0, 0, &type)) || FAILED(mft->SetOutputType(0, type.Get(), 0))) return why = "its change of type cannot be taken", false;
                continue;
            }
            if (FAILED(hr)) return why = Code("it gives no unit", hr), false;
            IMFSample* got = od.pSample;
            ComPtr<IMFMediaBuffer> all;
            if (got && SUCCEEDED(got->ConvertToContiguousBuffer(&all))) {
                BYTE* b = nullptr;
                DWORD length = 0;
                if (SUCCEEDED(all->Lock(&b, nullptr, &length))) {
                    unit.assign(b, b + length);
                    all->Unlock();
                }
                UINT32 clean = 0;
                got->GetUINT32(MFSampleExtension_CleanPoint, &clean);
                was_key = clean != 0;
            }
            if (provides && got) got->Release();
        }
        if (unit.empty()) return why = "its unit is empty", false;
        if (was_key && !HasSets(unit)) {  // (the parameter sets belong in front of every key picture: a friend can come in at any)
            ComPtr<IMFMediaType> type;
            UINT8* sets = nullptr;
            UINT32 size = 0;
            if (SUCCEEDED(mft->GetOutputCurrentType(0, &type)) && SUCCEEDED(type->GetAllocatedBlob(MF_MT_MPEG_SEQUENCE_HEADER, &sets, &size)) && sets && size) unit.insert(unit.begin(), sets, sets + size);
            if (sets) CoTaskMemFree(sets);
        }
        return true;
    }

    // is a sequence parameter set (unit type 7) among the first bytes
    static bool HasSets(const std::vector<uint8_t>& u) {
        for (size_t i = 0; i + 3 < std::min<size_t>(u.size(), 256); i++)
            if (!u[i] && !u[i + 1] && u[i + 2] == 1 && (u[i + 3] & 31) == 7) return true;
        return false;
    }
};

struct Encoder {
    ComPtr<IMFTransform> mft;
    ComPtr<ICodecAPI> codec;
    uint32_t w = 0, h = 0, quality = 0, out_bytes = 0;
    bool provides = false;
    uint64_t pictures = 0;
} g_enc;
bool g_enc_none = false;  // this PC has no encoder (said once)

struct Decoder {
    ComPtr<IMFTransform> mft;
    int w = 0, h = 0, stride = 0, rows = 0;  // the picture, and its buffer's rows
    uint32_t out_bytes = 0;
    bool provides = false;
    uint64_t units = 0;
    // The sample its pictures are written into, kept from one picture to the next: a new buffer of 3 MB for every
    // picture is memory the system hands over page by page as it is first written (570 pages, sixty times a second).
    ComPtr<IMFSample> room_sample;
    ComPtr<IMFMediaBuffer> room;
    uint32_t room_bytes = 0;
    // With the graphics card (its video unit unpacks): a device of the decoder's own, and the texture its picture is
    // copied into to be read here.
    bool card = false;
    CardDevice on;
    ComPtr<ID3D11Texture2D> copy;
    uint32_t copy_w = 0, copy_h = 0;
} g_dec;

bool PickOutput(Decoder& d) {
    for (DWORD i = 0;; i++) {
        ComPtr<IMFMediaType> t;
        if (FAILED(d.mft->GetOutputAvailableType(0, i, &t))) return false;
        GUID sub{};
        t->GetGUID(MF_MT_SUBTYPE, &sub);
        if (sub != MFVideoFormat_NV12) continue;
        if (FAILED(d.mft->SetOutputType(0, t.Get(), 0))) return false;
        UINT32 fw = 0, fh = 0;
        MFGetAttributeSize(t.Get(), MF_MT_FRAME_SIZE, &fw, &fh);
        d.stride = int(MFGetAttributeUINT32(t.Get(), MF_MT_DEFAULT_STRIDE, fw));
        if (d.stride < int(fw)) d.stride = int(fw);
        d.rows = int(fh), d.w = int(fw), d.h = int(fh);
        MFVideoArea area{};
        if (SUCCEEDED(t->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, reinterpret_cast<UINT8*>(&area), sizeof area, nullptr)) && area.Area.cx > 0 && area.Area.cy > 0)
            d.w = area.Area.cx, d.h = area.Area.cy;
        MFT_OUTPUT_STREAM_INFO info{};
        d.mft->GetOutputStreamInfo(0, &info);
        d.out_bytes = info.cbSize;
        d.provides = (info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
        return true;
    }
}
}  // namespace

// Which encoder packs: 0 the graphics card has not been looked at yet, 1 its encoder is fit for this, 2 it is not
std::atomic<int> g_card_fit{0};
namespace {
CardEncoder g_card;                          // (the packing thread's)
UINT32 g_card_which = 0;                     // which of this PC's encoders it is (the check settles it)
uint32_t g_card_no_w = 0, g_card_no_h = 0;   // a size it refused
int g_card_stops = 0;                        // how often it stopped in the middle of a game

// An encoder is for one size of picture. Making one takes 60 ms and closing one 100: on the packing thread every
// change of the picture's size would be a halt that long in the joined player's picture. So the next one is made
// beforehand, and the one before is closed, on a thread of its own; what is left for the packing thread takes 6 ms.
// While the next one is not made yet (somebody pulls at his window's edge: a new size with every picture) the
// processor packs.
struct Spare {
    std::mutex lock;
    std::unique_ptr<CardEncoder> ready;
    bool busy = false;
    int fails = 0;
} g_spare;
void MakeSpare() {
    {
        std::lock_guard l(g_spare.lock);
        if (g_spare.busy || g_spare.ready || g_spare.fails >= 3) return;
        g_spare.busy = true;
    }
    std::thread([] {
        Started();
        auto next = std::make_unique<CardEncoder>();
        const bool ok = next->Make(g_card_which);
        std::lock_guard l(g_spare.lock);
        g_spare.busy = false;
        if (ok) {
            g_spare.ready = std::move(next), g_spare.fails = 0;
        } else if (++g_spare.fails >= 3) {
            g_card_fit = 2;
            LOGW("video: the graphics card gives no more encoders (%s): the processor packs from here on", next->why.c_str());
        }
    }).detach();
}
void PutAway(CardEncoder&& card) {
    std::thread([d = std::make_unique<CardEncoder>(std::move(card))] {
        Started();
        d->Close();
    }).detach();
    card = CardEncoder{};
}
// The encoder for pictures of that size, in g_card (the packing thread). False: there is none just now, or it takes
// none of that size (then the size is noted).
bool CardFor(uint32_t w, uint32_t h, uint32_t quality) {
    if (g_card.mft) PutAway(std::move(g_card));
    std::unique_ptr<CardEncoder> next;
    {
        std::lock_guard l(g_spare.lock);
        next = std::move(g_spare.ready);
    }
    MakeSpare();
    if (!next) return false;
    if (!next->Open(w, h, quality)) {
        g_card_no_w = w, g_card_no_h = h;
        LOGW("video: the graphics card's encoder takes no pictures of %u x %u (%s): the processor packs them", w, h, next->why.c_str());
        PutAway(std::move(*next));
        return false;
    }
    g_card = std::move(*next);
    LOGI("video: the graphics card packs the pictures (%s): %u x %u at quality %u", g_card.name.c_str(), w, h, quality);
    return true;
}
}  // namespace

// False once this PC has turned out to have no encoder at all (asking again is no use then)
bool CanEncode() { return !g_enc_none || g_card_fit.load() == 1; }

// Does the graphics card pack them just now (its times are even: net.cpp goes closer to the limit with it)
std::atomic<bool> g_by_card{false};
bool PackedByCard() { return g_by_card.load(); }
// What packs the pictures just now, for the record
std::string EncoderName() { return g_card.mft ? "the graphics card, " + g_card.name : g_enc.mft ? "Windows' encoder" : "nothing yet"; }

static void SoftClose() {
    if (g_enc.mft) {
        g_enc.mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
        g_enc.mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING, 0);
    }
    g_enc = Encoder{};
}
void EncoderClose() {
    SoftClose();
    if (g_card.mft) PutAway(std::move(g_card));
}

// The encoder for pictures of w x h (both even), at that quality (1 to 100). False: this PC has none, or it refuses.
bool EncoderOpen(uint32_t w, uint32_t h, uint32_t quality) {
    SoftClose();
    if (g_enc_none || !Started()) return false;
    ComPtr<IMFTransform> mft;
    HRESULT hr = CoCreateInstance(CLSID_CMSH264EncoderMFT, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&mft));
    if (FAILED(hr)) {
        g_enc_none = true;
        LOGW("video: Windows' H.264 encoder is not to be had on this PC (%08lX): the joined player's pictures stay JPEG", static_cast<unsigned long>(hr));
        return false;
    }
    ComPtr<ICodecAPI> codec;
    mft.As(&codec);
    if (codec) {
        SetNumber(codec.Get(), CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_Quality);
        SetNumber(codec.Get(), CODECAPI_AVEncCommonQuality, quality);
        SetSwitch(codec.Get(), CODECAPI_AVLowLatencyMode, true);
        SetNumber(codec.Get(), CODECAPI_AVEncMPVGOPSize, 0x7FFFFFFF);
        SetNumber(codec.Get(), CODECAPI_AVEncMPVDefaultBPictureCount, 0);
        SetNumber(codec.Get(), CODECAPI_AVEncCommonQualityVsSpeed, 33);
        SetSwitch(codec.Get(), CODECAPI_AVEncH264CABACEnable, true);
    }
    ComPtr<IMFMediaType> out, in;
    MFCreateMediaType(&out);
    out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    out->SetUINT32(MF_MT_AVG_BITRATE, 12000000);  // (must be there and above nought; the quality mode does not go by it)
    MFSetAttributeSize(out.Get(), MF_MT_FRAME_SIZE, w, h);
    MFSetAttributeRatio(out.Get(), MF_MT_FRAME_RATE, 60, 1);
    MFSetAttributeRatio(out.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    out->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    out->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
    MFCreateMediaType(&in);
    in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    MFSetAttributeSize(in.Get(), MF_MT_FRAME_SIZE, w, h);
    MFSetAttributeRatio(in.Get(), MF_MT_FRAME_RATE, 60, 1);
    MFSetAttributeRatio(in.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    if (FAILED(hr = mft->SetOutputType(0, out.Get(), 0)) || FAILED(hr = mft->SetInputType(0, in.Get(), 0))) {
        LOGW("video: Windows' H.264 encoder refuses pictures of %u x %u (%08lX)", w, h, static_cast<unsigned long>(hr));
        return false;
    }
    mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    mft->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    MFT_OUTPUT_STREAM_INFO info{};
    mft->GetOutputStreamInfo(0, &info);
    g_enc.mft = mft, g_enc.codec = codec, g_enc.w = w, g_enc.h = h, g_enc.quality = quality;
    g_enc.out_bytes = info.cbSize ? info.cbSize : w * h * 2;
    g_enc.provides = (info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
    LOGI("video: Windows' H.264 encoder is open for pictures of %u x %u at quality %u", w, h, quality);
    return true;
}

// One picture in (rows of blue, green, red and a fourth byte, `pitch` bytes apart; w x h, of which the even part is
// taken), one unit out: the H.264 bytes of that picture, start codes and all, with the parameter sets in front of a
// key picture. `key`: this one is to be a key picture (the first one after EncoderOpen is anyway). False: no unit
// came (the encoder is closed then, and the next call opens it anew).
bool Encode(const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t pitch, bool key, uint32_t quality, std::vector<uint8_t>& unit, bool& was_key, uint32_t& out_w, uint32_t& out_h) {
    uint32_t ew = w & ~1u, eh = h & ~1u;
    out_w = ew, out_h = eh;
    if (ew < 64 || eh < 64) return false;
    if (g_card_fit.load() == 1 && !(ew == g_card_no_w && eh == g_card_no_h)) {
        if ((g_card.mft && g_card.w == ew && g_card.h == eh) || CardFor(ew, eh, quality)) {
            if (g_card.Pack(bgra, pitch, key, quality, unit, was_key)) {
                if (g_enc.mft) SoftClose();
                g_by_card = true;
                return true;
            }
            // (the processor takes over with this very picture, a key picture: its encoder is opened anew)
            if (++g_card_stops >= 2) g_card_fit = 2;
            LOGW("video: the graphics card's encoder stopped at picture %llu (%s): the processor packs %s", static_cast<unsigned long long>(g_card.pictures), g_card.why.c_str(),
                 g_card_fit.load() == 2 ? "from here on" : "this one, then the card is tried once more");
            EncoderClose();
        }
    } else if (g_card.mft) {
        EncoderClose();
    }
    g_by_card = false;
    if (!g_enc.mft || g_enc.w != ew || g_enc.h != eh) {
        if (!EncoderOpen(ew, eh, quality)) return false;
    }
    if (g_enc.codec && quality != g_enc.quality) SetNumber(g_enc.codec.Get(), CODECAPI_AVEncCommonQuality, quality), g_enc.quality = quality;
    if (g_enc.codec && key && g_enc.pictures) SetNumber(g_enc.codec.Get(), CODECAPI_AVEncVideoForceKeyFrame, 1);
    ComPtr<IMFSample> sample;
    ComPtr<IMFMediaBuffer> buffer;
    const DWORD bytes = ew * eh * 3 / 2;
    if (FAILED(MFCreateSample(&sample)) || FAILED(MFCreateMemoryBuffer(bytes, &buffer))) return false;
    BYTE* p = nullptr;
    if (FAILED(buffer->Lock(&p, nullptr, nullptr))) return false;
    BgraToNv12(bgra, int(ew), int(eh), int(pitch), p, int(ew), int(eh));
    buffer->Unlock();
    buffer->SetCurrentLength(bytes);
    sample->AddBuffer(buffer.Get());
    const LONGLONG span = 10000000 / 60;
    sample->SetSampleTime(LONGLONG(g_enc.pictures) * span);
    sample->SetSampleDuration(span);
    HRESULT hr = g_enc.mft->ProcessInput(0, sample.Get(), 0);
    if (FAILED(hr)) {
        LOGW("video: the encoder does not take picture %llu (%08lX): it is opened anew", static_cast<unsigned long long>(g_enc.pictures), static_cast<unsigned long>(hr));
        SoftClose();
        return false;
    }
    g_enc.pictures++;
    unit.clear();
    was_key = false;
    for (;;) {
        MFT_OUTPUT_DATA_BUFFER od{};
        ComPtr<IMFSample> mine;
        if (!g_enc.provides) {
            ComPtr<IMFMediaBuffer> room;
            if (FAILED(MFCreateSample(&mine)) || FAILED(MFCreateMemoryBuffer(g_enc.out_bytes, &room))) return false;
            mine->AddBuffer(room.Get());
            od.pSample = mine.Get();
        }
        DWORD status = 0;
        hr = g_enc.mft->ProcessOutput(0, 1, &od, &status);
        if (od.pEvents) od.pEvents->Release();
        if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) break;
        if (FAILED(hr)) {
            LOGW("video: the encoder gives no unit for picture %llu (%08lX): it is opened anew", static_cast<unsigned long long>(g_enc.pictures), static_cast<unsigned long>(hr));
            EncoderClose();
            return false;
        }
        IMFSample* got = od.pSample;
        ComPtr<IMFMediaBuffer> all;
        if (got && SUCCEEDED(got->ConvertToContiguousBuffer(&all))) {
            BYTE* b = nullptr;
            DWORD len = 0;
            if (SUCCEEDED(all->Lock(&b, nullptr, &len))) {
                unit.insert(unit.end(), b, b + len);
                all->Unlock();
            }
            UINT32 clean = 0;
            got->GetUINT32(MFSampleExtension_CleanPoint, &clean);
            was_key |= clean != 0;
        }
        if (g_enc.provides && got) got->Release();
    }
    return !unit.empty();
}

namespace {
void CloseDecoder(Decoder& d) {
    if (d.mft) {
        d.mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
        d.mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING, 0);
    }
    d = Decoder{};
}

// The graphics card's video unit for a decoder: a device made for it, handed over before anything else is settled.
bool GiveCard(Decoder& d) {
    ComPtr<IMFAttributes> attrs;
    UINT32 aware = 0;
    if (FAILED(d.mft->GetAttributes(&attrs)) || !attrs || FAILED(attrs->GetUINT32(MF_SA_D3D11_AWARE, &aware)) || !aware) return false;
    if (!d.on.Make()) return false;
    return SUCCEEDED(d.mft->ProcessMessage(MFT_MESSAGE_SET_D3D_MANAGER, ULONG_PTR(d.on.manager.Get())));
}

bool OpenDecoder(Decoder& d, bool card) {
    CloseDecoder(d);
    if (!Started()) return false;
    HRESULT hr = CoCreateInstance(CLSID_CMSH264DecoderMFT, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d.mft));
    if (FAILED(hr)) return false;
    if (card && !GiveCard(d)) {
        CloseDecoder(d);
        return false;
    }
    d.card = card;
    ComPtr<IMFAttributes> attrs;
    if (SUCCEEDED(d.mft->GetAttributes(&attrs)) && attrs) attrs->SetUINT32(CODECAPI_AVLowLatencyMode, TRUE);
    ComPtr<IMFMediaType> in;
    MFCreateMediaType(&in);
    in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_MixedInterlaceOrProgressive);
    if (FAILED(d.mft->SetInputType(0, in.Get(), 0)) || !PickOutput(d)) {
        CloseDecoder(d);
        return false;
    }
    d.mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    d.mft->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    return true;
}
}  // namespace

// Is there a decoder on this PC (asked once, on any thread: one is made and let go)
bool CanDecode() {
    static const bool can = [] {
        if (!Started()) return false;
        ComPtr<IMFTransform> mft;
        bool ok = SUCCEEDED(CoCreateInstance(CLSID_CMSH264DecoderMFT, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&mft)));
        if (!ok) LOGW("video: Windows' H.264 decoder is not to be had on this PC: the host is told to send JPEG pictures");
        return ok;
    }();
    return can;
}

// What the decoder holds is thrown away: before a key picture that follows a gap
void DecoderFlush() {
    if (g_dec.mft) g_dec.mft->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH, 0);
}

using Show = std::function<void(const uint8_t* y, const uint8_t* uv, int stride, int w, int h)>;
namespace {
// The picture of a sample the graphics card made: copied to where the processor can read it
bool ShowFromCard(Decoder& d, IMFSample* got, const Show& show) {
    ComPtr<IMFMediaBuffer> buffer;
    ComPtr<IMFDXGIBuffer> on_card;
    ComPtr<ID3D11Texture2D> texture;
    UINT part = 0;
    if (FAILED(got->GetBufferByIndex(0, &buffer)) || FAILED(buffer.As(&on_card)) || FAILED(on_card->GetResource(IID_PPV_ARGS(&texture))) || FAILED(on_card->GetSubresourceIndex(&part))) return false;
    D3D11_TEXTURE2D_DESC is{};
    texture->GetDesc(&is);
    if (is.Format != DXGI_FORMAT_NV12) return false;
    if (!d.copy || d.copy_w != is.Width || d.copy_h != is.Height) {
        d.copy.Reset();
        D3D11_TEXTURE2D_DESC want{};
        want.Width = is.Width, want.Height = is.Height, want.MipLevels = 1, want.ArraySize = 1, want.Format = is.Format;
        want.SampleDesc.Count = 1, want.Usage = D3D11_USAGE_STAGING, want.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(d.on.device->CreateTexture2D(&want, nullptr, &d.copy))) return false;
        d.copy_w = is.Width, d.copy_h = is.Height;
    }
    d.on.context->CopySubresourceRegion(d.copy.Get(), 0, 0, 0, 0, texture.Get(), part, nullptr);
    D3D11_MAPPED_SUBRESOURCE at{};
    if (FAILED(d.on.context->Map(d.copy.Get(), 0, D3D11_MAP_READ, 0, &at)) || !at.pData) return false;
    const uint8_t* rows = static_cast<const uint8_t*>(at.pData);
    const bool ok = d.w > 0 && d.h > 0 && uint32_t(d.w) <= is.Width && uint32_t(d.h) <= is.Height;
    if (ok) show(rows, rows + size_t(at.RowPitch) * is.Height, int(at.RowPitch), d.w & ~1, d.h);
    d.on.context->Unmap(d.copy.Get(), 0);
    return ok;
}

bool DecodeWith(Decoder& d, const uint8_t* unit, size_t size, const Show& show) {
    ComPtr<IMFSample> sample;
    ComPtr<IMFMediaBuffer> buffer;
    if (FAILED(MFCreateSample(&sample)) || FAILED(MFCreateMemoryBuffer(DWORD(size), &buffer))) return false;
    BYTE* p = nullptr;
    if (FAILED(buffer->Lock(&p, nullptr, nullptr))) return false;
    std::memcpy(p, unit, size);
    buffer->Unlock();
    buffer->SetCurrentLength(DWORD(size));
    sample->AddBuffer(buffer.Get());
    const LONGLONG span = 10000000 / 60;
    sample->SetSampleTime(LONGLONG(d.units) * span);
    sample->SetSampleDuration(span);
    d.units++;
    bool shown = false, fed = false;
    for (int round = 0; round < 8; round++) {
        if (!fed) {
            HRESULT hr = d.mft->ProcessInput(0, sample.Get(), 0);
            if (SUCCEEDED(hr)) fed = true;
            else if (hr != MF_E_NOTACCEPTING) {
                LOGW("video: the decoder does not take a unit of %zu bytes (%08lX): it is opened anew", size, static_cast<unsigned long>(hr));
                CloseDecoder(d);
                return false;
            }
        }
        // what it has ready
        for (int outs = 0; outs < 8; outs++) {
            MFT_OUTPUT_DATA_BUFFER od{};
            if (!d.provides) {
                const uint32_t want = d.out_bytes ? d.out_bytes : 1;
                if (!d.room_sample || d.room_bytes != want) {
                    d.room_sample.Reset(), d.room.Reset(), d.room_bytes = 0;
                    if (FAILED(MFCreateSample(&d.room_sample)) || FAILED(MFCreateMemoryBuffer(want, &d.room))) {
                        d.room_sample.Reset(), d.room.Reset();
                        return shown;
                    }
                    d.room_sample->AddBuffer(d.room.Get());
                    d.room_bytes = want;
                }
                d.room->SetCurrentLength(0);
                od.pSample = d.room_sample.Get();
            }
            DWORD status = 0;
            HRESULT hr = d.mft->ProcessOutput(0, 1, &od, &status);
            if (od.pEvents) od.pEvents->Release();
            if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) break;
            if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
                if (!PickOutput(d)) {
                    LOGW("video: the decoder's new picture size cannot be taken: it is opened anew");
                    CloseDecoder(d);
                    return shown;
                }
                LOGI("video: the decoder's pictures are %d x %d (rows %d apart, %d of them in its buffer)", d.w, d.h, d.stride, d.rows);
                continue;
            }
            if (FAILED(hr)) {
                LOGW("video: the decoder gives no picture (%08lX): it is opened anew", static_cast<unsigned long>(hr));
                CloseDecoder(d);
                return shown;
            }
            IMFSample* got = od.pSample;
            ComPtr<IMFMediaBuffer> all;
            if (got && d.card && ShowFromCard(d, got, show)) {
                shown = true;
            } else if (got && SUCCEEDED(got->ConvertToContiguousBuffer(&all))) {
                BYTE* b = nullptr;
                DWORD len = 0;
                if (SUCCEEDED(all->Lock(&b, nullptr, &len))) {
                    if (d.w > 0 && d.h > 0 && len >= DWORD(d.stride) * DWORD(d.rows) * 3 / 2) {
                        show(b, b + size_t(d.stride) * d.rows, d.stride, d.w & ~1, d.h);
                        shown = true;
                    }
                    all->Unlock();
                }
            }
            if (d.provides && got) got->Release();
        }
        if (fed) break;
    }
    return shown;
}
}  // namespace

namespace {
// A driver can take the game down with it, and a game whose Co-op is set to Online looks at the card each time it
// starts: it would end at every start, before its owner can change anything. So a mark is left on the disk while the
// card is being tried and taken away afterwards, whatever came out: a game that finds one from before leaves the card
// alone. For two weeks: there may be a newer driver by then.
struct TryMark {
    std::filesystem::path file;
    explicit TryMark(const char* name) : file(app::ExeDir() / "logs" / name) {}
    bool Stands() const {
        std::error_code ec;
        const auto at = std::filesystem::last_write_time(file, ec);
        return !ec && std::filesystem::file_time_type::clock::now() - at < std::chrono::hours(24 * 14);
    }
    void Set(const char* what) const { std::ofstream(file) << what << " is being tried. The game takes this file away again a moment later.\r\n"; }
    void Take() const {
        std::error_code ec;
        std::filesystem::remove(file, ec);
    }
};
const char kPackMark[] = "graphics_card_packs.txt", kUnpackMark[] = "graphics_card_unpacks.txt";
}  // namespace

// What unpacks: 0 not settled yet (the graphics card is tried with the next key picture), 1 the graphics card,
// 2 Windows' decoder on the processor
std::atomic<int> g_unpacks{0};
static int g_none = 0;  // units in a row the graphics card gave nothing for
void DecoderClose() { CloseDecoder(g_dec); }
// (what unpacks, for the record)
const char* DecoderName() { return g_dec.card ? "the graphics card" : "the processor"; }
// The graphics card's unpacker is opened before the first picture is there (the unpacking thread, when a joining
// begins): its device takes up to half a second, and the pictures of that time would pile up.
void DecoderWarm() {
    if (g_unpacks.load() == 2 || g_dec.mft || std::getenv("S2_NET_PLAIN_VIDEO")) return;
    if (g_unpacks.load() == 0) {
        const TryMark mark(kUnpackMark);
        if (mark.Stands()) {
            LOGW("video: the processor unpacks the pictures: the game ended while the graphics card was being tried (delete logs\\%s to have it tried again)", kUnpackMark);
            g_unpacks = 2;
            return;
        }
        mark.Set("The graphics card's decoder");
        OpenDecoder(g_dec, true);
        mark.Take();
        return;
    }
    OpenDecoder(g_dec, true);
}

// One unit in. True when a picture came out: `show` is called with it (the brightness rows, the colour rows, how far
// apart the rows are, the picture's size) while its buffer is held. False without a call: nothing came out (the
// decoder has to be given a key picture), or it failed.
// The graphics card is tried first. Its first picture is compared with the one the processor makes of the same unit
// (the standard leaves no room: every decoder gives the same numbers); if it differs or does not come, the
// processor unpacks from then on.
bool Decode(const uint8_t* unit, size_t size, const Show& show) {
    static const bool plain = std::getenv("S2_NET_PLAIN_VIDEO") != nullptr;  // (tests: the twin, no graphics card)
    if (plain) g_unpacks = 2;
    if (g_unpacks.load() == 0) {
        TryMark(kUnpackMark).Set("The graphics card's decoder");
        std::vector<uint8_t> first;
        int fw = 0, fh = 0;
        const bool opened = (g_dec.mft && g_dec.card) || OpenDecoder(g_dec, true);
        const bool came = opened && DecodeWith(g_dec, unit, size, [&](const uint8_t* y, const uint8_t* uv, int stride, int w, int h) {
            first.resize(size_t(w) * h * 3 / 2), fw = w, fh = h;
            for (int r = 0; r < h; r++) std::memcpy(first.data() + size_t(r) * w, y + size_t(r) * stride, w);
            for (int r = 0; r < h / 2; r++) std::memcpy(first.data() + size_t(h + r) * w, uv + size_t(r) * stride, w);
        });
        Decoder other;
        bool same = false, shown = false;
        double off = 0;
        if (OpenDecoder(other, false)) {
            shown = DecodeWith(other, unit, size, [&](const uint8_t* y, const uint8_t* uv, int stride, int w, int h) {
                if (came && w == fw && h == fh) {
                    uint64_t sum = 0;
                    for (int r = 0; r < h * 3 / 2; r++) {
                        const uint8_t* a = first.data() + size_t(r) * w;
                        const uint8_t* b = r < h ? y + size_t(r) * stride : uv + size_t(r - h) * stride;
                        for (int x = 0; x < w; x++) sum += uint64_t(std::abs(int(a[x]) - int(b[x])));
                    }
                    off = double(sum) / (double(w) * h * 1.5);
                    same = off < 0.5;
                }
                show(y, uv, stride, w, h);
            });
        }
        if (came && (same || !shown)) {
            g_unpacks = 1;
            LOGI("video: the graphics card unpacks the pictures (%d x %d; its first one is the same as the processor's)", fw, fh);
            if (!shown) show(first.data(), first.data() + size_t(fw) * fh, fw, fw, fh), shown = true;
        } else {
            g_unpacks = 2;
            if (!opened) LOGI("video: this PC's graphics card does not unpack video: the processor does it");
            else if (!came) LOGW("video: the graphics card gives no picture: the processor unpacks from here on");
            else LOGW("video: the graphics card's picture is not the one the processor makes (%.1f of 255 apart): the processor unpacks from here on", off);
            CloseDecoder(g_dec);
            if (shown) g_dec = std::move(other), other = Decoder{};
        }
        CloseDecoder(other);
        TryMark(kUnpackMark).Take();
        return shown;
    }
    if (!g_dec.mft && !OpenDecoder(g_dec, g_unpacks.load() == 1)) {
        if (g_unpacks.load() == 1) g_unpacks = 2, LOGW("video: the graphics card's unpacker cannot be opened again: the processor unpacks from here on");
        return false;
    }
    const bool by_card = g_dec.card;
    if (DecodeWith(g_dec, unit, size, show)) {
        g_none = 0;
        return true;
    }
    // (three units in a row that give nothing, each with a key picture asked for: the card is let go)
    if (by_card && ++g_none >= 3) {
        g_none = 0, g_unpacks = 2;
        LOGW("video: the graphics card has stopped giving pictures: the processor unpacks from here on");
        CloseDecoder(g_dec);
    }
    return false;
}

// Is the graphics card's encoder fit for this? Looked at once for a run of the game, on a thread of its own, when the
// game is opened to a friend, so that nothing depends on a card that packs in another way than this needs. (Only a
// GeForce could be tried by hand; what an AMD or an Intel one does, its owner's PC finds out here.) Twelve made-up
// pictures go in, of a size that is no whole number of the format's blocks, and each unit is unpacked again by this
// PC's own decoder. Every one has to come back at once, before the next picture goes in, and like the picture that
// went in; a key picture has to come when one is asked for; a lower quality has to make a smaller picture (what
// net.cpp does for a bad line depends on that); and it must not take longer than the processor would.
namespace {
bool LookAtCard(CardEncoder& card, std::string& said) {
    constexpr int w = 1300, h = 732;
    if (!card.mft || !card.Open(w, h, 64)) return said = card.why, false;
    Decoder d;
    if (!OpenDecoder(d, false)) return said = "there is no decoder to check it with", false;
    std::vector<uint8_t> px(size_t(w) * h * 4), nv(size_t(w) * h * 3 / 2), unit;
    double worst = 99;
    std::vector<double> times;
    size_t plain = 0, sharp = 0;
    for (int n = 0; n < 12; n++) {
        const uint32_t quality = n == 8 ? 40 : n > 8 ? 80 : 64;
        const bool ask = n == 6 || n == 8 || n == 9;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                uint8_t* p = px.data() + (size_t(y) * w + x) * 4;
                p[0] = uint8_t(40 + (x + n * 6) * 160 / w), p[1] = uint8_t(30 + (y + n * 4) * 170 / h);
                p[2] = (((x + n * 6) / 48 + (y + n * 4) / 48) & 1) ? 200 : 70, p[3] = 255;
            }
        BgraToNv12(px.data(), w, h, w * 4, nv.data(), w, h);
        bool key = false, came = false;
        const auto from = std::chrono::steady_clock::now();
        if (!card.Pack(px.data(), w * 4, ask, quality, unit, key)) {
            said = card.why + " (picture " + std::to_string(n + 1) + ")";
            CloseDecoder(d);
            return false;
        }
        if (n) times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
        if (n == 8) plain = unit.size();
        if (n == 9) sharp = unit.size();
        double off_y = 0, off_c = 0;
        DecodeWith(d, unit.data(), unit.size(), [&](const uint8_t* y, const uint8_t* uv, int stride, int gw, int gh) {
            if (gw != w || gh != h) return;
            came = true;
            for (int r = 0; r < h * 3 / 2; r++) {
                const uint8_t* a = nv.data() + size_t(r) * w;
                const uint8_t* b = r < h ? y + size_t(r) * stride : uv + size_t(r - h) * stride;
                uint64_t sum = 0;
                for (int x = 0; x < w; x++) sum += uint64_t((int(a[x]) - int(b[x])) * (int(a[x]) - int(b[x])));
                (r < h ? off_y : off_c) += double(sum);
            }
        });
        const auto db = [](double sum, double count) { return 10.0 * std::log10(65025.0 / std::max(sum / count, 0.01)); };
        const double both = came ? std::min(db(off_y, double(w) * h), db(off_c, double(w) * h / 2)) : 0;
        const double least = n == 8 ? 25.0 : 30.0;
        if (both < least || ((n == 0 || ask) && !key)) {
            said = !came ? "its unit gives no picture of its own" : both < least ? "its pictures are not like those that went in (" + std::to_string(int(both)) + " dB)" : "it makes no key picture when asked";
            said += " (picture " + std::to_string(n + 1) + ")";
            CloseDecoder(d);
            return false;
        }
        worst = std::min(worst, both);
    }
    CloseDecoder(d);
    std::sort(times.begin(), times.end());
    const double ms = times[times.size() / 2];
    char text[240];
    std::snprintf(text, sizeof text, "%s: twelve pictures came back, each before the next went in, %.1f ms each, %.0f dB from what went in at worst; %zu bytes at quality 40 and %zu at 80", card.name.c_str(), ms, worst,
                  plain, sharp);
    said = text;
    if (sharp * 4 < plain * 5) return said = "it does not follow the quality it is told (" + said + ")", false;
    if (ms > 9.0) return said = "it is slower than the processor (" + said + ")", false;
    return true;
}
}  // namespace
// (the game closes: what is being tried just now has not failed)
void TriesOver() {
    TryMark(kPackMark).Take();
    TryMark(kUnpackMark).Take();
}
void CheckCard() {
    static std::atomic<bool> asked{false};
    if (asked.exchange(true)) return;
    if (std::getenv("S2_NET_PLAIN_VIDEO")) {  // (tests: the twin, the processor packs)
        g_card_fit = 2;
        return;
    }
    std::thread([] {
        const TryMark mark(kPackMark);
        if (mark.Stands()) {
            LOGW("video: the processor packs the joined player's pictures: the game ended while the graphics card was being tried (delete logs\\%s to have it tried again)", kPackMark);
            g_card_fit = 2;
            return;
        }
        mark.Set("The graphics card's encoder");
        Started();
        g_enc_device.Make();  // (without one each encoder makes its own)
        std::string said;
        bool fit = false;
        for (UINT32 which = 0; which < 4 && !fit; which++) {
            CardEncoder card;
            card.why = said;
            if (!card.Make(which)) {
                if (said.empty()) said = card.why;
                break;
            }
            fit = LookAtCard(card, said);
            card.Close();
            if (fit) g_card_which = which;
            else LOGI("video: the graphics card's encoder is not fit for the joined player's pictures: %s: %s", card.name.c_str(), said.c_str());
        }
        if (fit) LOGI("video: the graphics card's encoder packs the joined player's pictures (%s)", said.c_str());
        else LOGI("video: the processor packs the joined player's pictures (%s)", said.c_str());
        mark.Take();
        g_card_fit = fit ? 1 : 2;
        if (fit) MakeSpare();
    }).detach();
}
#else
void CheckCard() {}
void TriesOver() {}
std::string EncoderName() { return "nothing"; }
bool PackedByCard() { return false; }
const char* DecoderName() { return "nothing"; }
void DecoderWarm() {}
bool CanEncode() { return false; }
void EncoderClose() {}
bool Encode(const uint8_t*, uint32_t, uint32_t, uint32_t, bool, uint32_t, std::vector<uint8_t>&, bool&, uint32_t&, uint32_t&) { return false; }
void DecoderClose() {}
bool CanDecode() { return false; }
void DecoderFlush() {}
bool Decode(const uint8_t*, size_t, const std::function<void(const uint8_t*, const uint8_t*, int, int, int)>&) { return false; }
#endif
}  // namespace game_video
