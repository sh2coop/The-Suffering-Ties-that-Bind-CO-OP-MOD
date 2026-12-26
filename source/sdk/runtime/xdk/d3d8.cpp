// Direct3D 8 (XDK 4831 and 5849) entry points the title calls, implemented on the host renderer.
// Resource creation, locking and the XG helpers stay recompiled: they only manage memory.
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
#include <map>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#include "kernel/gate.h"
#include "app/app.h"
#include "core/diag.h"
#include "gpu/backend.h"
#include "gpu/shaders.h"
#include "gpu/texture.h"
#include "gpu/vertex.h"
#include "xdk/d3d8.h"
#include "xdk/hle.h"
#include "xdk/layout.h"

using namespace kernel;

namespace dispatch {
bool InCode(uint32_t va);  // cpu/dispatch.cpp
}

// configs written before the SDK knew the name
#ifndef SYM_D3DDevice_BeginPush
#define SYM_D3DDevice_BeginPush FFFFFE00
#define HAS_D3DDevice_BeginPush 0
#endif
#ifndef SYM_D3DDevice_EndPush
#define SYM_D3DDevice_EndPush FFFFFE01
#define HAS_D3DDevice_EndPush 0
#endif
#ifndef HAS_D3D_FvfShader
#define HAS_D3D_FvfShader 0
#endif
#ifndef SYM_D3DDevice_SetPalette
#define SYM_D3DDevice_SetPalette FFFFFE02
#define HAS_D3DDevice_SetPalette 0
#endif
#ifndef SYM_D3DDevice_GetVertexShaderFunction
#define SYM_D3DDevice_GetVertexShaderFunction FFFFFE03
#define HAS_D3DDevice_GetVertexShaderFunction 0
#endif
#ifndef SYM_D3DDevice_GetTile
#define SYM_D3DDevice_GetTile FFFFFE04
#define HAS_D3DDevice_GetTile 0
#endif
#ifndef SYM_D3DDevice_SetRenderTargetFast
#define SYM_D3DDevice_SetRenderTargetFast FFFFFE05
#define HAS_D3DDevice_SetRenderTargetFast 0
#endif
#ifndef SYM_D3DDevice_LoadVertexShaderProgram
#define SYM_D3DDevice_LoadVertexShaderProgram FFFFFE06
#define HAS_D3DDevice_LoadVertexShaderProgram 0
#endif
#ifndef SYM_D3DDevice_GetRasterStatus
#define SYM_D3DDevice_GetRasterStatus FFFFFE07
#define HAS_D3DDevice_GetRasterStatus 0
#endif
#ifndef SYM_D3DDevice_Reset
#define SYM_D3DDevice_Reset FFFFFE08
#define HAS_D3DDevice_Reset 0
#endif
#ifndef SYM_D3DDevice_RunPushBuffer
#define SYM_D3DDevice_RunPushBuffer FFFFFE09
#define HAS_D3DDevice_RunPushBuffer 0
#endif
#ifndef SYM_D3D_BlockOnNonSurfaceResource
#define SYM_D3D_BlockOnNonSurfaceResource FFFFFE0A
#define HAS_D3D_BlockOnNonSurfaceResource 0
#endif

namespace d3d {

namespace {

// A/B switch: 0 draws on the title's thread, as before
#ifndef XBE_RENDER_THREAD
#define XBE_RENDER_THREAD 1
#endif
constexpr bool kRenderThread = XBE_RENDER_THREAD;

// D3D globals of this build
constexpr uint32_t kDevice = SYM(D3D_Device);        // the static CDevice, g_pDevice points at it
constexpr uint32_t kDevicePtr = SYM(D3D_pDevice);
constexpr uint32_t kIndexData = SYM(D3D_IndexData);  // index data base the inline draws read
constexpr uint32_t kDirtyFlags = SYM(D3D_DirtyFlags);
constexpr uint32_t kTextureState = SYM(D3D_DeferredTextureState);  // [4][32]
constexpr uint32_t kRenderState = SYM(D3D_RenderState);            // [166]
constexpr uint32_t kStreams = SYM(D3D_Streams);                    // [16] stride, offset, buffer
constexpr uint32_t kSimpleEncode = SYM(D3D_SimpleRenderStateEncode);

// CDevice fields mirrored so the recompiled getters and resource code see what the XDK would
constexpr uint32_t kDevPush = XDK_CDevice_Push, kDevThreshold = XDK_CDevice_PushThreshold,
                   kDevBaseVertex = XDK_CDevice_BaseVertex, kDevIndexBuffer = XDK_CDevice_IndexBuffer,
                   kDevTextures = XDK_CDevice_Textures, kDevRenderTarget = XDK_CDevice_RenderTarget,
                   kDevDepth = XDK_CDevice_Depth, kDevSwapCount = XDK_CDevice_SwapCount,
                   kDevBackBuffer = XDK_CDevice_BackBuffer, kDevFrontBuffer = XDK_CDevice_FrontBuffer,
                   kDevZScale = XDK_CDevice_ZScale, kDevSuperX = XDK_CDevice_SuperSampleX,
                   kDevSuperY = XDK_CDevice_SuperSampleY, kDevTransforms = XDK_CDevice_Transforms,
                   kDevPalettes = XDK_CDevice_Palettes;
constexpr uint32_t kStageStates = XDK_TextureState_Stage, kStreamSize = XDK_Stream_Size;

gpu::State g_state;
std::unique_ptr<gpu::Backend> g_backend;
std::recursive_mutex g_lock;

std::unordered_map<uint32_t, std::shared_ptr<gpu::VertexShader>> g_vs;
std::unordered_map<uint32_t, std::shared_ptr<gpu::PixelShader>> g_ps;
std::array<uint32_t, 3> g_buffers{};  // front, back surfaces
uint32_t g_buffer_count = 2;
// [local change, The Suffering: Ties That Bind] how many times wider and taller than the picture the console's
// antialiased scene buffer is, from the device's multisample type (0x1121, two samples side by side: 2 and 1)
uint32_t g_sample_x = 1, g_sample_y = 1;
uint32_t g_depth = 0;
uint32_t g_scratch_push = 0, g_scratch_size = 0;
uint32_t g_walk = 0;  // first scratch command not read yet

uint32_t Dev(uint32_t off) { return R32(kDevice + off); }
void SetDev(uint32_t off, uint32_t v) { W32(kDevice + off, v); }

// The device's own references: a count in bits 19 to 22 of the resource's first dword. A surface's first one
// also holds its parent. The library's functions do it when the image has them, inlined ones are done here.
void AddRef(X86Context& ctx, uint32_t res) {
    if (!res) return;
#if HAS_D3D_InternalAddRef
    GUEST_CALL(D3D_InternalAddRef, ctx, {res});
#else
    (void)ctx;
    uint32_t common = R32(res);
    if (!(common & 0x780000) && (common & 0x70000) == 0x50000)
        if (uint32_t parent = R32(res + 0x14)) W32(parent, R32(parent) + 0x80000);
    W32(res, R32(res) + 0x80000);
#endif
}
void Release(X86Context& ctx, uint32_t res) {
    if (!res) return;
#if HAS_D3D_InternalRelease
    GUEST_CALL(D3D_InternalRelease, ctx, {res});
#else
    (void)ctx;
    // the library frees a resource nothing holds any more; without its function the memory stays
    auto drop = [](uint32_t r) {
        W32(r, R32(r) - 0x80000);
        if (!(R32(r) & 0x78FFFF)) LOG_FIRST(8, "d3d: resource %08X is not freed, the image has no D3D_InternalRelease", r);
    };
    uint32_t common = R32(res);
    if ((common & 0x780000) == 0x80000 && (common & 0x70000) == 0x50000)
        if (uint32_t parent = R32(res + 0x14)) drop(parent);
    drop(res);
#endif
}

void Walk(uint32_t end);

// Hardware commands a caller still pushes go to a scratch buffer, rewound at every request once Walk has read it
uint32_t ScratchPush(uint32_t bytes = 0) {
    Walk(Dev(kDevPush));
    uint32_t need = std::max<uint32_t>(0x10000, (bytes + 0x1FFF) & ~0xFFFu);
    if (need > g_scratch_size) {
        if (g_scratch_push) mem::FreeContiguous(g_scratch_push);
        g_scratch_push = mem::AllocContiguous(need, 0, 0xFFFFFFFF, 0x1000);
        g_scratch_size = need;
    }
    SetDev(kDevPush, g_scratch_push);
    SetDev(kDevThreshold, g_scratch_push + g_scratch_size - 0x1000);
    g_walk = g_scratch_push;
    return g_scratch_push;
}

gpu::Surface SurfaceOf(uint32_t header) {
    gpu::Surface s;
    s.header = header;
    if (header) {
        s.data = R32(header + 4);
        s.format = R32(header + 12);
        s.size = R32(header + 16);
    }
    return s;
}

uint32_t NewSurface(uint32_t w, uint32_t h, uint32_t fmt, uint32_t bpp) {
    uint32_t pitch = (w * bpp + 63) & ~63u;
    uint32_t data = mem::AllocContiguous(pitch * h, 0, 0xFFFFFFFF, 0x1000);
    uint32_t hdr = mem::AllocSystem(24);
    W32(hdr + 0, 0x000D0001);  // surface, one reference, one internal reference held by the device
    W32(hdr + 4, mem::PhysicalFromVirtual(data));
    W32(hdr + 8, 0);
    W32(hdr + 12, 0x00010021 | (fmt << 8));  // dma A, 2D, one level
    W32(hdr + 16, (w - 1) | (h - 1) << 12 | (pitch / 64 - 1) << 24);
    W32(hdr + 20, 0);
    return hdr;
}

void SyncDeferred() {
    // deferred states live in the title's memory, the inline SetRenderState and SetTextureStageState write them
    for (uint32_t i = gpu::kRsDeferredFirst; i < gpu::kRsComplexFirst; i++) g_state.rs[i] = R32(kRenderState + i * 4);
    for (int s = 0; s < 4; s++)
        for (uint32_t i = 0; i < gpu::kTssBumpEnvMat00; i++) g_state.tss[s][i] = R32(kTextureState + (s * kStageStates + i) * 4);
}

float ZScale(const gpu::Surface& zs) {
    uint32_t f = zs.header ? (zs.format >> 8) & 0xFF : 0x2E;
    return f == 0x2C || f == 0x30 ? 65535.0f : 16777215.0f;
}

bool g_own_constants = false;  // D3DSCM_NORESERVEDCONSTANTS: c-38 and c-37 are the title's

// c-38 and c-37 hold the viewport scale and offset, as D3D_GetViewportOffsetAndScale computes them
void UpdateViewportConstants() {
    auto& v = g_state.viewport;
    g_state.zscale = ZScale(g_state.zs);
    float hw = v.w * 0.5f, hh = v.h * 0.5f;
    if (!g_own_constants) {
        g_state.vsc[58] = {hw, -hh, (v.max_z - v.min_z) * g_state.zscale, 0};
        g_state.vsc[59] = {v.x + g_state.ss_offset_x + hw, v.y + g_state.ss_offset_y + hh, v.min_z * g_state.zscale, 0};
    }
    // the viewport as the library's SetViewport stores it, for inlined readers
    if (XDK_CDevice_Viewport != xdk::kUnknown) {
        uint32_t p = kDevice + XDK_CDevice_Viewport;
        W32(p, v.x);
        W32(p + 4, v.y);
        W32(p + 8, v.w);
        W32(p + 12, v.h);
        std::memcpy(HostPtr(p + 16), &v.min_z, 4);
        std::memcpy(HostPtr(p + 20), &v.max_z, 4);
    }
}

void SetComplex(uint32_t rs, uint32_t v) {
    g_state.rs[rs] = v;
    W32(kRenderState + rs * 4, v);
}

// The library's default render and texture stage states; its pushes land in the scratch buffer
void ApplyDefaultStates(X86Context& ctx) {
#if HAS_D3D_InitDefaultState
    GUEST_CALL(D3D_InitDefaultState, ctx, {});
#else
    (void)ctx;
    LOG_FIRST(1, "d3d: the image has no D3D_InitDefaultState, default states were not applied");
#endif
}

// The frame buffers a D3DPRESENT_PARAMETERS asks for become the device's targets, the viewport covers them. The
// renderer is made at the first ones' size.
void SetFrameBuffers(const char* caller, uint32_t pp) {
    uint32_t w = R32(pp), h = R32(pp + 4), fmt = R32(pp + 8), count = std::max<uint32_t>(R32(pp + 12), 1);
    uint32_t auto_depth = R32(pp + 0x20), depth_fmt = R32(pp + 0x24), interval = R32(pp + 0x30);
    if (!w) w = 640;
    if (!h) h = 480;
    // [local change, The Suffering: Ties That Bind] the multisample type and swap effect are logged too
    LOGI("d3d: %s %ux%u format %X buffers %u depth %u format %X interval %X flags %X multisample %X swap effect %X hz %u",
         caller, w, h, fmt, count, auto_depth, depth_fmt, interval, R32(pp + 0x28), R32(pp + 0x10), R32(pp + 0x14),
         R32(pp + 0x2C));
    uint32_t color_fmt = gpu::LinearColorFormat(fmt);
    uint32_t zf = auto_depth ? gpu::LinearDepthFormat(depth_fmt) : 0;
    // D3DMULTISAMPLE_TYPE: the scene buffer's scale in the low byte, x in its high nibble and y in its low one
    g_sample_x = std::clamp<uint32_t>(R32(pp + 0x10) >> 4 & 0xF, 1, 4);
    g_sample_y = std::clamp<uint32_t>(R32(pp + 0x10) & 0xF, 1, 4);
    // surfaces of the same shape are kept: a title wraps their memory in textures of its own across a Reset
    static std::array<uint32_t, 5> made{};
    std::array<uint32_t, 5> asked{w, h, color_fmt, std::min<uint32_t>(count + 1, 3), zf};
    if (asked != made) {
        made = asked;
        g_buffer_count = asked[3];
        for (uint32_t i = 0; i < g_buffer_count; i++) g_buffers[i] = NewSurface(w, h, color_fmt, 4);
        g_depth = zf ? NewSurface(w, h, zf, zf == 0x30 || zf == 0x31 ? 2 : 4) : 0;  // 0x30 LIN_D16, 0x31 LIN_F16
    }
    if (!g_backend) {
        g_backend = gpu::CreateBackend();
        if (!g_backend->Init(w, h)) {
            LOGE("d3d: renderer init failed");
            // no owner window: this runs on the title's thread and the window may already be fullscreen over the box
            MessageBoxW(nullptr,
                        L"Direct3D 12 could not be started. Make sure your graphics card supports it and its driver "
                        L"is up to date.",
                        app::kGame.short_title, MB_ICONERROR | MB_TOPMOST);
            kernel::Shutdown(1);
        }
        if (kRenderThread) g_backend = gpu::CreateThreadedBackend(std::move(g_backend));
    }
    g_state.viewport = {0, 0, w, h, 0.0f, 1.0f};
    SetDev(kDevRenderTarget, g_buffers[1]);
    SetDev(kDevDepth, g_depth);
    SetDev(kDevBackBuffer, g_buffers[1]);
    SetDev(kDevFrontBuffer, g_buffers[1]);
    float one = 1.0f, zs = g_depth && (R32(g_depth + 12) >> 8 & 0xFF) == 0x30 ? 65535.0f : 16777215.0f;
    std::memcpy(HostPtr(kDevice + kDevSuperX), &one, 4);
    std::memcpy(HostPtr(kDevice + kDevSuperY), &one, 4);
    std::memcpy(HostPtr(kDevice + kDevZScale), &zs, 4);
    // fields the library's init sets that inlined library code and the default states read
    if (XDK_CDevice_AutoDepth != xdk::kUnknown) SetDev(XDK_CDevice_AutoDepth, g_depth);
    if (XDK_CDevice_BackBufferScale != xdk::kUnknown) {
        std::memcpy(HostPtr(kDevice + XDK_CDevice_BackBufferScale), &one, 4);
        std::memcpy(HostPtr(kDevice + XDK_CDevice_BackBufferScale + 4), &one, 4);
    }
    g_state.rt = SurfaceOf(g_buffers[1]);
    g_state.zs = SurfaceOf(g_depth);
    UpdateViewportConstants();
}

constexpr bool kVBlank = XDK_CDevice_VBlankCount != xdk::kUnknown && XDK_CDevice_VBlankEvent != xdk::kUnknown &&
                         XDK_CDevice_VBlankCallback != xdk::kUnknown;

std::atomic<uint32_t> g_vblank_hz{60};

// what the library's vertical blank interrupt leaves for the title: count, event, callback
void VerticalBlank(X86Context& ctx) {
    using clock = std::chrono::steady_clock;
    uint32_t info = mem::AllocSystem(12), shown = 0;
    auto next = clock::now();
    for (;;) {
        next = std::max(next + std::chrono::microseconds(1000000 / std::max(1u, g_vblank_hz.load())), clock::now());
        std::this_thread::sleep_until(next);
        uint32_t count = Dev(XDK_CDevice_VBlankCount) + 1, swaps = Dev(kDevSwapCount);
        SetDev(XDK_CDevice_VBlankCount, count);
        ObjectRef event = FromPointer(kDevice + XDK_CDevice_VBlankEvent);
        SetEvent(*event);
        if (uint32_t callback = Dev(XDK_CDevice_VBlankCallback)) {
            // blank count, swaps shown, 1 when this blank showed one
            W32(info, count);
            W32(info + 4, swaps);
            W32(info + 8, swaps != shown);
            CallGuest(ctx, callback, {info});
        }
        shown = swaps;
        // the title clears the event in its own memory before a wait, which the host object does not see
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        ResetEvent(*event);
    }
}

}  // namespace

gpu::State& State() { return g_state; }
// [local change, The Suffering: Ties That Bind] the render target bound now, as drawn so far, for the stream sink
void SnapshotRenderTarget() {
    std::lock_guard lock(g_lock);
    if (g_backend && g_state.rt.header) g_backend->StreamSnapshot(mem::VirtualFromPhysical(g_state.rt.data));
}
std::recursive_mutex& Lock() { return g_lock; }
void SetVBlankHz(uint32_t hz) { g_vblank_hz = hz ? hz : 60; }
uint32_t VBlankHz() { return g_vblank_hz; }

}  // namespace d3d

using namespace d3d;

// device

HLE_STDCALL(Direct3D_CreateDevice, 6) {
    // [local change, The Suffering: Ties That Bind] kernel/gate.h, turns: making the device takes a third of a second in which
    // the calling thread runs none of the title's code (declared before this file's lock, taken back after it)
    kernel::GateBlocking gate_out;
    XDK_REQUIRE("d3d", XDK_DATA(D3D_Device), XDK_DATA(D3D_pDevice), XDK_DATA(D3D_DirtyFlags),
                XDK_DATA(D3D_DeferredTextureState), XDK_DATA(D3D_RenderState), XDK_DATA(D3D_Streams),
                XDK_DATA(D3D_SimpleRenderStateEncode));
    XDK_REQUIRE("d3d", XDK_KEY(CDevice_Push), XDK_KEY(CDevice_PushThreshold), XDK_KEY(CDevice_BaseVertex),
                XDK_KEY(CDevice_IndexBuffer), XDK_KEY(CDevice_ZScale), XDK_KEY(CDevice_SuperSampleX),
                XDK_KEY(CDevice_SuperSampleY), XDK_KEY(CDevice_Transforms), XDK_KEY(CDevice_Textures),
                XDK_KEY(CDevice_RenderTarget), XDK_KEY(CDevice_Depth), XDK_KEY(CDevice_BackBuffer),
                XDK_KEY(CDevice_FrontBuffer), XDK_KEY(CDevice_SwapCount), XDK_KEY(CDevice_Size),
                XDK_KEY(DirtyFlags_Texture), XDK_KEY(TextureState_Stage), XDK_KEY(Stream_Size),
                XDK_KEY(Stream_Stride), XDK_KEY(Stream_Buffer));
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    std::memset(HostPtr(kDevice), 0, XDK_CDevice_Size);
    W32(kDevicePtr, kDevice);
    ScratchPush();
    g_state = gpu::State{};
    SetFrameBuffers("CreateDevice", a[4]);
    // 60 Hz, widescreen
    if (XDK_CDevice_DisplayFlags != xdk::kUnknown) SetDev(XDK_CDevice_DisplayFlags, 0x400000 | (app::Widescreen() ? 0x10000 : 0));
    // the miniport's hardware init leaves an identity ramp in slot 0, which GetGammaRamp reads until one is set
    if (XDK_CDevice_GammaRamps != xdk::kUnknown) {
        uint8_t* ramp = static_cast<uint8_t*>(HostPtr(kDevice + XDK_CDevice_GammaRamps));  // red, green, blue
        for (uint32_t i = 0; i < 256; i++) ramp[i] = ramp[256 + i] = ramp[512 + i] = uint8_t(i);
    }
#if HAS_D3D_FvfShader
    if (XDK_CDevice_VertexShader != xdk::kUnknown) SetDev(XDK_CDevice_VertexShader, SYM(D3D_FvfShader));
#endif
    if (kVBlank) {
        // notification event, signalled
        SetDev(XDK_CDevice_VBlankEvent, 0x00040000);
        SetDev(XDK_CDevice_VBlankEvent + 4, 1);
        static bool started = false;
        if (!started) StartHostThread("vertical blank", VerticalBlank);
        started = true;
    }
    ApplyDefaultStates(ctx);
    if (a[5]) W32(a[5], kDevice);
    return 0;
}

HLE_STDCALL(D3DDevice_Release, 0) { return 1; }

// synchronisation, the renderer never runs behind

HLE_STDCALL(D3D_BlockOnResource, 1) {
    kernel::GateSettleLater settle;  // [local change, The Suffering: Ties That Bind] kernel/gate.h, turns
    uint32_t res = a[0];
    if (res && g_backend) {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        uint32_t type = R32(res) & 0x70000;  // 0x40000 texture, 0x50000 surface
        if (type == 0x40000 || type == 0x50000) {
            uint32_t data = mem::VirtualFromPhysical(R32(res + 4));
            // perf diagnostic: who blocks on which surface, once each
            static std::unordered_set<uint32_t> seen;
            if (diag::Perf() && seen.insert(data).second) {
                uint32_t code[4] = {}, n = 0;
                for (uint32_t i = 0; i < 32 && n < 4; i++) {
                    uint32_t v = R32(ctx.esp + i * 4);
                    if (dispatch::InCode(v)) code[n++] = v;
                }
                LOGI("d3d: BlockOnResource on surface %08X, stack %08X %08X %08X %08X", data, code[0], code[1], code[2], code[3]);
            }
            // [local change, The Suffering: Ties That Bind] ... and what it is, so that only the surface a render
            // target was made for gets its picture written back (Backend::Sync)
            gpu::TextureDesc what;
            g_backend->Sync(data, gpu::Describe(res, what) ? gpu::SurfaceKey(what.format, what.width, what.height) : 0);
        } else {
            g_backend->WaitResource(res);
        }
    }
    gpu::MarkDirty(res);
    return 0;
}
// lock(resource, face, level, locked, rect, flags): D3DLOCK_NOOVERWRITE skips the block above, yet a
// title may read what the GPU drew
HLE_WRAP(Lock2DSurface, 6) {
    uint32_t res = a[0];
    if ((a[5] & 0x20) && res && g_backend) {  // D3DLOCK_NOOVERWRITE
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        g_backend->SyncLate(mem::VirtualFromPhysical(R32(res + 4)));
    }
}
HLE_STDCALL(D3DResource_BlockUntilNotBusy, 1) {
    kernel::GateSettleLater settle;  // [local change, The Suffering: Ties That Bind] kernel/gate.h, turns
    if (a[0] && g_backend) {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        g_backend->WaitResource(a[0]);
    }
    gpu::MarkDirty(a[0]);
    return 0;
}
// (resource): Lock2 of a vertex buffer or palette. The library waits on GPU time stamps, which the host does not keep
// (BlockOnTime returns at once), so a title refilling a buffer would overwrite draws not yet taken.
HLE_STDCALL(D3D_BlockOnNonSurfaceResource, 1) {
    kernel::GateSettleLater settle;  // [local change, The Suffering: Ties That Bind] kernel/gate.h, turns
    if (a[0] && g_backend) {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        g_backend->WaitResource(a[0]);
    }
    gpu::MarkDirty(a[0]);
    return 0;
}
HLE_STDCALL(D3DResource_IsBusy, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t res = a[0];
    if (!res) return 0;
    // set on the device, a surface also through its texture
    uint32_t common = R32(res), parent = (common & 0x70000) == 0x50000 ? R32(res + 0x14) : 0;
    if ((common & 0x780000) || (parent && (R32(parent) & 0x780000))) return 1;  // internal reference count
    return g_backend && g_backend->Busy(res) ? 1 : 0;
}
HLE_STDCALL(D3D_BlockOnTime, 2) { return 0; }
HLE_STDCALL(D3DDevice_BlockOnFence, 1) {
    kernel::GateSettleLater settle;  // [local change, The Suffering: Ties That Bind] kernel/gate.h, turns
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (g_backend) g_backend->WaitFence(a[0]);
    return 0;
}
HLE_STDCALL(D3DDevice_InsertFence, 0) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    return g_backend ? g_backend->Fence() : 0;
}
HLE_STDCALL(D3DDevice_IsFencePending, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    return g_backend && g_backend->FencePending(a[0]) ? 1 : 0;
}
HLE_STDCALL(D3D_SetFence, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    return g_backend ? g_backend->Fence() : 0;
}
HLE_STDCALL(D3D_KickOffAndWaitForIdle, 0) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (g_backend) g_backend->Flush();
    return 0;
}
HLE_FASTCALL(CDevice_KickOff, 0) { return 0; }

HLE_STDCALL(D3DDevice_MakeSpace, 0) {
    LOG_FIRST(16, "d3d: MakeSpace from %08X, some caller still pushes hardware commands", R32(ctx.esp));
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    return ScratchPush();
}
HLE_STDCALL(D3D_MakeRequestedSpace, 2) {
    LOG_FIRST(16, "d3d: MakeRequestedSpace from %08X", R32(ctx.esp));
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    return ScratchPush();
}

HLE_STDCALL(D3DDevice_BlockUntilVerticalBlank, 0) {
    kernel::GateBlocking gate_out;  // [local change, The Suffering: Ties That Bind] kernel/gate.h
    std::this_thread::sleep_for(std::chrono::microseconds(1000000 / std::max(1u, g_vblank_hz.load())));
    return 0;
}
// (status): D3DRASTER_STATUS {InVBlank, ScanLine} on a 60 Hz frame clock. The library reads the GPU's scanline,
// which counts the front buffer's lines, then the blank: 45 lines per 480 shown, as on NTSC.
HLE_STDCALL(D3DDevice_GetRasterStatus, 1) {
    constexpr int64_t kFrameMicroseconds = 16667;
    constexpr uint32_t kBlankLines = 45;
    constexpr uint32_t kShownLines = 480;
    uint32_t shown = g_buffers[0] ? (R32(g_buffers[0] + 0x10) >> 12 & 0xFFF) + 1 : kShownLines;
    uint32_t lines = shown + shown * kBlankLines / kShownLines;
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    int64_t into_frame = std::chrono::duration_cast<std::chrono::microseconds>(now).count() % kFrameMicroseconds;
    uint32_t line = uint32_t(into_frame * lines / kFrameMicroseconds);
    W32(a[0], line >= shown);
    W32(a[0] + 4, line < shown ? line : 0);
    return 0;
}
HLE_STDCALL(D3DDevice_SetFlickerFilter, 1) { return 0; }
HLE_STDCALL(D3DDevice_SetSoftDisplayFilter, 1) { return 0; }
HLE_STDCALL(D3DDevice_EnableOverlay, 1) { return 0; }
// the front buffer, read back at the guest size, is kept for the next instance after a quick reboot, which may
// fade from it at its first frames
HLE_STDCALL(D3DDevice_PersistDisplay, 0) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t front = g_buffers[0], size = R32(front + 0x10);
    uint32_t pitch = ((size >> 24 & 0xFF) + 1) * 64, height = (size >> 12 & 0xFFF) + 1, bytes = pitch * height;
    uint32_t data = mem::VirtualFromPhysical(R32(front + 4));
    gpu::TextureDesc what;
    if (g_backend) g_backend->Sync(data, gpu::Describe(front, what) ? gpu::SurfaceKey(what.format, what.width, what.height) : 0);
    kernel::SavePersistedDisplay(R32(front), R32(front + 0xC), size, HostPtr(data), bytes);
    LOGI("d3d: PersistDisplay, %u bytes", bytes);
    return 0;
}
HLE_STDCALL(D3DDevice_FlushVertexCache, 0) { return 0; }

// The library keeps the ramp in one of two device slots for GetGammaRamp: both get it, whichever one its index names
HLE_STDCALL(D3DDevice_SetGammaRamp, 2) {
    uint8_t ramp[768];
    std::memcpy(ramp, HostPtr(a[1]), 768);
    if (XDK_CDevice_GammaRamps != xdk::kUnknown)
        for (uint32_t slot = 0; slot < 2; slot++)
            std::memcpy(HostPtr(kDevice + XDK_CDevice_GammaRamps + slot * sizeof(ramp)), ramp, sizeof(ramp));
    if (g_backend) g_backend->SetGamma(ramp);
    return 0;
}

// targets and presentation

namespace {
// the device's targets become rt and zs, the references move from the old ones
void ApplyRenderTarget(X86Context& ctx, uint32_t rt, uint32_t zs) {
    AddRef(ctx, rt);
    uint32_t old_rt = Dev(kDevRenderTarget);
    uint32_t old_zs = Dev(kDevDepth);
    SetDev(kDevRenderTarget, rt);
    SetDev(kDevDepth, zs);
    AddRef(ctx, zs);
    Release(ctx, old_rt);
    Release(ctx, old_zs);
    g_state.rt = SurfaceOf(rt);
    g_state.zs = SurfaceOf(zs);
}
}  // namespace

HLE_STDCALL(D3DDevice_SetRenderTarget, 2) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t rt = a[0] ? a[0] : Dev(kDevRenderTarget);
    ApplyRenderTarget(ctx, rt, a[1]);
    // SetRenderTarget resets the viewport to the whole target
    uint32_t w, h;
    gpu::SurfaceSize(g_state.rt, w, h);
    g_state.viewport = {0, 0, w, h, 0.0f, 1.0f};
    UpdateViewportConstants();
    return 0;
}

// (rt, zs, flags): the surfaces alone, the viewport stays as it was
HLE_STDCALL(D3DDevice_SetRenderTargetFast, 3) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    ApplyRenderTarget(ctx, a[0], a[1]);
    return 0;
}

HLE_STDCALL(D3DDevice_GetBackBuffer2, 1) {
    int32_t i = int32_t(a[0]);
    uint32_t s = i < 0 ? g_buffers[0] : g_buffers[std::min<uint32_t>(uint32_t(i) + 1, g_buffer_count - 1)];
    W32(s, R32(s) + 1);
    return s;
}

HLE_STDCALL(D3DDevice_GetRenderTarget2, 0) {
    uint32_t s = Dev(kDevRenderTarget);
    if (s) W32(s, R32(s) + 1);
    return s;
}

HLE_STDCALL(D3DDevice_GetDepthStencilSurface2, 0) {
    uint32_t s = Dev(kDevDepth);
    if (s) W32(s, R32(s) + 1);
    return s;
}

namespace {
std::atomic<uint32_t> g_presents{0};

// [local change, The Suffering: Ties That Bind] Swap's flags. A title may end its frame in two steps:
//   Swap(D3DSWAP_COPY or D3DSWAP_BYPASSCOPY)  the buffer that will be shown becomes the render target. COPY filters
//                                             the scene (the back buffer, GetBackBuffer(0)) into it first;
//                                             BYPASSCOPY leaves that to the title, which draws its own resolve of
//                                             the scene there and then what must stay sharp (its interface)
//   Swap(D3DSWAP_FINISH)                      that buffer is shown, the scene buffer is the render target again
// For BYPASSCOPY the library leaves its own copy set up for the title: the scene buffer is the texture of stage 0.
// This game (multisample type 0x1121, so the console keeps a separate antialiased scene buffer) does BYPASSCOPY,
// then draws one screen-sized triangle with its own states and no SetTexture call at all (0x1FB790; its texture
// coordinates are doubled when antialiasing is on, the scene buffer being twice as wide there), then its glow
// (0x1EFC40) and the menus, then FINISH (0x1E6AA0, 0x1E6A00). It also wraps the memory of GetBackBuffer(-1) and
// GetBackBuffer(1) in two textures at start (0x1E6520) and takes them in turn, starting with (1), as "the buffer
// being finished" (glow source 0x1FB3E0, Live overlay target) and "the frame before" (0x1FBAF0).
// So in a split swap: the scene buffer keeps its memory and is bound to stage 0, the last frame buffer is the one
// finished and shown, and it trades memory with the front buffer only. Taken as plain swaps (the flags were not
// read before) each half was shown as a frame of its own, every buffer's memory moved on twice a frame, and the
// triangle had no texture: a white screen every other frame.
constexpr uint32_t kSwapCopy = 1, kSwapBypassCopy = 2, kSwapFinish = 4;
bool g_split = false;          // between the first step and FINISH
void FramePresented();         // [local change, The Suffering: Ties That Bind] the 2D layer's frame count, below
uint32_t g_split_depth = 0;    // the depth buffer the scene had, back at FINISH
uint32_t g_post_buffer = 0;    // the buffer shown by a split swap when the device has no third frame buffer

uint32_t g_scene_texture = 0;  // the scene buffer's memory as a texture, for stage 0 after BYPASSCOPY

// A texture header over the scene buffer's memory (D3DTexture: common, data, lock, format, size). Its own
// reference count stays 1, so the device's references coming and going never free it.
// With antialiasing the console's scene buffer is wider or taller than the picture and the title addresses it in
// that buffer's texels (this game doubles its texture coordinates). The runtime draws the scene at the host's
// resolution whatever the sample count, so the header gives the console's dimensions and the coordinates land
// where they would there.
uint32_t SceneTexture() {
    constexpr uint32_t kTextureType = 0x00040000, kBorderFromColor = 8;
    if (!g_scene_texture) {
        g_scene_texture = mem::AllocSystem(20);
        W32(g_scene_texture, kTextureType | 1);
    }
    uint32_t back = g_buffers[1], size = R32(back + 16);
    uint32_t w = ((size & 0xFFF) + 1) * g_sample_x, h = ((size >> 12 & 0xFFF) + 1) * g_sample_y;
    uint32_t pitch = (w * 4 + 63) & ~63u;
    W32(g_scene_texture + 4, R32(back + 4));
    W32(g_scene_texture + 8, 0);
    W32(g_scene_texture + 12, R32(back + 12) | kBorderFromColor);
    W32(g_scene_texture + 16, (w - 1) | (h - 1) << 12 | (pitch / 64 - 1) << 24);
    return g_scene_texture;
}

// [local change, The Suffering: Ties That Bind] A texture of the title's own over the scene buffer's memory, made
// from the buffer's description (here: the picture's size). The title addresses it in the console's antialiased
// texels all the same (the shimmer around an enemy that appears, 0x1BF340, doubles u), so it is drawn as the scene
// texture above. Left as it was, the coordinates ran off the right edge: a see-through box with the background
// squeezed to half its width and smeared (seen 2026-11-25).
uint32_t SceneAsConsole(uint32_t tex) {
    if (!tex || (g_sample_x == 1 && g_sample_y == 1) || tex == g_scene_texture) return tex;
    uint32_t back = g_buffers[1];
    if (!back || R32(tex + 4) != R32(back + 4) || R32(tex + 16) != R32(back + 16)) return tex;
    LOG_FIRST(1, "d3d: the title's own texture %08X over the scene buffer is read in the console's antialiased texels", tex);
    return SceneTexture();
}

// as D3DDevice_SetTexture does
void BindTexture(X86Context& ctx, uint32_t stage, uint32_t tex) {
    uint32_t old = Dev(kDevTextures + stage * 4);
    bool same = tex == old;
    if (!same) AddRef(ctx, tex);
    SetDev(kDevTextures + stage * 4, tex);
    if (!same) Release(ctx, old);
    g_state.textures[stage] = tex;
    W32(kDirtyFlags, R32(kDirtyFlags) | XDK_DirtyFlags_Texture);
}

// the buffer a split swap shows: the last frame buffer, else one made like the back buffer
uint32_t PostBuffer() {
    if (g_buffer_count >= 3) return g_buffers[g_buffer_count - 1];
    if (!g_post_buffer) {
        uint32_t back = g_buffers[1], size = R32(back + 16);
        g_post_buffer = NewSurface((size & 0xFFF) + 1, (size >> 12 & 0xFFF) + 1, R32(back + 12) >> 8 & 0xFF, 4);
    }
    return g_post_buffer;
}
}  // namespace

// [local change, The Suffering: Ties That Bind] app::g_hold_frame: the title stands still here, the frame it has just
// shown presented again each time the game says so (the joined player of an online game: the renderer puts the
// host's newest picture over it at every present). The title's thread has given up its turn (kernel/gate.h) and
// holds this file's lock meanwhile, as it does while a frame waits for its time.
static void HoldFrame(const gpu::Surface& front) {
    while (app::g_hold_frame && app::g_hold_frame()) {
        if (g_backend) g_backend->Present(front);
        FramePresented();
    }
}

HLE_STDCALL(D3DDevice_Swap, 1) {
    // [local change, The Suffering: Ties That Bind] kernel/gate.h, turns: the end of a frame is where the main thread
    // stands still (it waits for the frame before to be shown, then for the frame's time). The gate is given up
    // before that, below, and taken back when the swap is done and this file's lock is let go: so declared first.
    kernel::GateBlockingLater frame_end;
    uint32_t flags = a[0];
    LOG_FIRST(8, "d3d: Swap flags %X", flags);
    if (flags & (kSwapCopy | kSwapBypassCopy)) {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        if (!g_split) {
            uint32_t post = PostBuffer();
            if ((flags & kSwapCopy) && g_backend) g_backend->Copy(SurfaceOf(g_buffers[1]), SurfaceOf(post), 0, 0, 0);
            g_split_depth = Dev(kDevDepth);
            AddRef(ctx, g_split_depth);  // kept while the shown buffer has no depth buffer
            ApplyRenderTarget(ctx, post, 0);
            if (flags & kSwapBypassCopy) BindTexture(ctx, 0, SceneTexture());
            g_split = true;
        }
        if (!(flags & kSwapFinish)) return Dev(kDevSwapCount);
    }
    app::SplashFirstFrame();
    // handed over from the previous instance: the window opens on the second frame, the first picture with
    // anything drawn over it right after
    if (app::HandingOver() && g_presents >= 2) {
        {
            std::lock_guard<std::recursive_mutex> lock(g_lock);
            if (g_backend) g_backend->Flush();
        }
        app::FinishHandover();
    }
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    g_presents++;
    // the kept display is shown until the title presents its own
    kernel::SetSavedDataAddress(0);
    // the ramp an inlined SetGammaRamp left for the vertical blank that shows this swap
    if (g_backend && XDK_CDevice_GammaPending != xdk::kUnknown && XDK_CDevice_GammaRamps != xdk::kUnknown) {
        uint32_t i = Dev(kDevSwapCount) & 1;
        if (Dev(XDK_CDevice_GammaPending + i * 4) == 1) {
            SetDev(XDK_CDevice_GammaPending + i * 4, 0);
            g_backend->SetGamma(static_cast<const uint8_t*>(HostPtr(kDevice + XDK_CDevice_GammaRamps + i * 0x300)));
        }
    }
    Walk(Dev(kDevPush));  // reports asked for at the end of the frame
    if (g_split) {
        // the second step of a split swap: the buffer the title finished is shown and becomes the front buffer,
        // whose memory is drawn to next; the scene buffer and its depth buffer are the targets again
        uint32_t post = PostBuffer(), front = g_buffers[0];
        frame_end.Out();
        if (!kRenderThread) gpu::g_frame_layout_now = gpu::g_frame_layout.exchange(0), gpu::g_friend_tag_now = gpu::g_friend.tag.load();  // [local change, The Suffering: Ties That Bind] (the render thread carries it with the present)
        if (g_backend) g_backend->Present(SurfaceOf(post));
        FramePresented();
        app::Pace();
        HoldFrame(SurfaceOf(post));  // [local change, The Suffering: Ties That Bind]
        uint32_t data = R32(post + 4), lk = R32(post + 8);
        W32(post + 4, R32(front + 4));
        W32(post + 8, R32(front + 8));
        W32(front + 4, data);
        W32(front + 8, lk);
        ApplyRenderTarget(ctx, g_buffers[1], g_split_depth);
        Release(ctx, g_split_depth);
        g_split_depth = 0;
        g_split = false;
        uint32_t n = Dev(kDevSwapCount) + 1;
        SetDev(kDevSwapCount, n);
        return n;
    }
    frame_end.Out();
    if (!kRenderThread) gpu::g_frame_layout_now = gpu::g_frame_layout.exchange(0), gpu::g_friend_tag_now = gpu::g_friend.tag.load();  // [local change, The Suffering: Ties That Bind]
    if (g_backend) g_backend->Present(SurfaceOf(g_buffers[1]));
    FramePresented();
    app::Pace();
    HoldFrame(SurfaceOf(g_buffers[1]));  // [local change, The Suffering: Ties That Bind]
    // like the XDK, the surfaces stay put and their memory rotates: titles keep back buffer pointers and copy its data
    uint32_t last = g_buffers[g_buffer_count - 1], data = R32(last + 4), lk = R32(last + 8);
    for (uint32_t i = g_buffer_count - 1; i > 0; i--) {
        W32(g_buffers[i] + 4, R32(g_buffers[i - 1] + 4));
        W32(g_buffers[i] + 8, R32(g_buffers[i - 1] + 8));
    }
    W32(g_buffers[0] + 4, data);
    W32(g_buffers[0] + 8, lk);
    g_state.rt = SurfaceOf(Dev(kDevRenderTarget));
    uint32_t n = Dev(kDevSwapCount) + 1;
    SetDev(kDevSwapCount, n);
    return n;
}

HLE_STDCALL(D3DDevice_Clear, 6) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    const uint8_t* rects = a[0] && a[1] ? static_cast<const uint8_t*>(HostPtr(a[1])) : nullptr;
    // tests: S2_CLEAR_TRACE=<n>: the first n clears are written down (rectangles, flags, colour, viewport, target);
    // S2_CLEAR_COLOR=<hex>: every clear of the colour uses that colour (what no draw covers then shows it)
    static const long trace = std::getenv("S2_CLEAR_TRACE") ? std::atol(std::getenv("S2_CLEAR_TRACE")) : 0;
    static const char* force = std::getenv("S2_CLEAR_COLOR");
    static long traced = 0;
    uint32_t color = a[3];
    if (force && *force) color = uint32_t(std::strtoul(force, nullptr, 16));
    if (traced < trace) {
        traced++;
        int32_t r[4] = {};
        if (rects) std::memcpy(r, rects, 16);
        LOGI("d3d: clear %ld: %u rects (%d %d %d %d) flags %X colour %08X z %.3f stencil %u; viewport %u %u %u x %u z %.2f..%.2f; target %08X; from %08X %08X %08X %08X",
             traced, a[0], r[0], r[1], r[2], r[3], a[2], a[3], ArgF(a, 4), a[5], g_state.viewport.x, g_state.viewport.y,
             g_state.viewport.w, g_state.viewport.h, g_state.viewport.min_z, g_state.viewport.max_z, g_state.rt.header,
             R32(ctx.esp), R32(ctx.esp + 0x20), R32(ctx.esp + 0x24), R32(ctx.esp + 0x28));
    }
    if (g_backend) g_backend->Clear(g_state, a[0], rects, a[2], color, ArgF(a, 4), a[5]);
    return 0;
}

// (pp): the frame buffers pp asks for, the targets on them and cleared, as the library's Reset leaves the device.
// The device's references move back to the frame buffers first, so kept ones hold theirs as CreateDevice made them.
HLE_STDCALL(D3DDevice_Reset, 1) {
    constexpr uint32_t kClearTargetAndZ = 3;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    ApplyRenderTarget(ctx, g_buffers[1], g_depth);
    SetFrameBuffers("Reset", a[0]);
    if (g_backend) g_backend->Clear(g_state, 0, nullptr, kClearTargetAndZ, 0, 1.0f, 0);
    return 0;
}

HLE_STDCALL(D3DDevice_CopyRects, 5) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (g_backend) g_backend->Copy(SurfaceOf(a[0]), SurfaceOf(a[3]), a[2], a[1], a[4]);
    return 0;
}

HLE_STDCALL(D3DDevice_SetViewport, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t v = a[0];
    g_state.viewport = {R32(v), R32(v + 4), R32(v + 8), R32(v + 12), GF(v + 16), GF(v + 20)};
    g_state.scissor_count = 0;
    UpdateViewportConstants();
    return 0;
}

HLE_STDCALL(D3DDevice_SetScissors, 3) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    g_state.scissor_count = std::min<uint32_t>(a[0], 8);
    for (uint32_t i = 0; i < g_state.scissor_count * 4; i++) g_state.scissors[i] = R32(a[2] + i * 4);
    return 0;
}

HLE_STDCALL(D3DDevice_SetScreenSpaceOffset, 2) {
    g_state.ss_offset_x = ArgF(a, 0);
    g_state.ss_offset_y = ArgF(a, 1);
    UpdateViewportConstants();
    return 0;
}

// render states

HLE_FASTCALL(D3DDevice_SetRenderState_Simple, 0) {
    uint32_t method = a[0] & 0x1FFC, value = a[1];
    g_state.simple[method >> 2] = value;
    return 0;
}

HLE_STDCALL(D3DDevice_SetRenderStateNotInline, 2) {
    uint32_t rs = a[0], v = a[1];
    if (rs < gpu::kRsDeferredFirst) {
        uint32_t method = R32(kSimpleEncode + rs * 4) & 0x1FFC;
        g_state.simple[method >> 2] = v;
        W32(kRenderState + rs * 4, v);  // titles read their states back from the library's table
    } else if (rs < gpu::kRsMax) {
        SetComplex(rs, v);
    }
    return 0;
}

#define COMPLEX_STATE(name, rs)                       \
    HLE_STDCALL(D3DDevice_SetRenderState_##name, 1) { \
        SetComplex(rs, a[0]);                         \
        return 0;                                     \
    }
COMPLEX_STATE(PSTextureModes, gpu::kRsPsTextureModes)
COMPLEX_STATE(VertexBlend, gpu::kRsVertexBlend)
// tests: S2_FOG_TRACE=<n>: the first n changes of the fog colour, with the game's code that set it (its stack)
HLE_STDCALL(D3DDevice_SetRenderState_FogColor, 1) {
    static const long trace = std::getenv("S2_FOG_TRACE") ? std::atol(std::getenv("S2_FOG_TRACE")) : 0;
    static long said = 0;
    static uint32_t last = 0;
    if (said < trace && a[0] != last) {
        said++;
        LOGI("d3d: fog colour %08X (was %08X) from %08X %08X %08X %08X %08X %08X", a[0], last, R32(ctx.esp), R32(ctx.esp + 8),
             R32(ctx.esp + 12), R32(ctx.esp + 16), R32(ctx.esp + 20), R32(ctx.esp + 24));
    }
    last = a[0];
    SetComplex(gpu::kRsFogColor, a[0]);
    return 0;
}
COMPLEX_STATE(FillMode, gpu::kRsFillMode)
COMPLEX_STATE(BackFillMode, gpu::kRsBackFillMode)
COMPLEX_STATE(TwoSidedLighting, gpu::kRsTwoSidedLighting)
COMPLEX_STATE(NormalizeNormals, gpu::kRsNormalizeNormals)
COMPLEX_STATE(ZEnable, gpu::kRsZEnable)
COMPLEX_STATE(StencilEnable, gpu::kRsStencilEnable)
COMPLEX_STATE(StencilFail, gpu::kRsStencilFail)
COMPLEX_STATE(FrontFace, gpu::kRsFrontFace)
COMPLEX_STATE(CullMode, gpu::kRsCullMode)
COMPLEX_STATE(TextureFactor, gpu::kRsTextureFactor)
COMPLEX_STATE(LogicOp, gpu::kRsLogicOp)
COMPLEX_STATE(EdgeAntiAlias, gpu::kRsEdgeAntiAlias)
COMPLEX_STATE(MultiSampleAntiAlias, gpu::kRsMultiSampleAntiAlias)
COMPLEX_STATE(MultiSampleMask, gpu::kRsMultiSampleMask)
COMPLEX_STATE(MultiSampleMode, gpu::kRsMultiSampleMode)
COMPLEX_STATE(MultiSampleRenderTargetMode, gpu::kRsMultiSampleRenderTargetMode)
COMPLEX_STATE(ShadowFunc, gpu::kRsShadowFunc)
COMPLEX_STATE(LineWidth, gpu::kRsLineWidth)
COMPLEX_STATE(SampleAlpha, gpu::kRsSampleAlpha)
COMPLEX_STATE(Dxt1NoiseEnable, gpu::kRsDxt1NoiseEnable)
COMPLEX_STATE(YuvEnable, gpu::kRsYuvEnable)
COMPLEX_STATE(OcclusionCullEnable, gpu::kRsOcclusionCullEnable)
COMPLEX_STATE(StencilCullEnable, gpu::kRsStencilCullEnable)
COMPLEX_STATE(RopZCmpAlwaysRead, gpu::kRsRopZCmpAlwaysRead)
COMPLEX_STATE(RopZRead, gpu::kRsRopZRead)
COMPLEX_STATE(DoNotCullUncompressed, gpu::kRsDoNotCullUncompressed)

HLE_STDCALL(D3DDevice_SetTextureState_TexCoordIndex, 2) {
    g_state.tss[a[0] & 3][gpu::kTssTexCoordIndex] = a[1];
    W32(kTextureState + ((a[0] & 3) * kStageStates + gpu::kTssTexCoordIndex) * 4, a[1]);
    return 0;
}
HLE_STDCALL(D3DDevice_SetTextureState_BumpEnv, 3) {
    if (a[1] >= gpu::kTssBumpEnvMat00 && a[1] <= gpu::kTssBumpEnvLOffset) g_state.tss[a[0] & 3][a[1]] = a[2];
    return 0;
}
HLE_STDCALL(D3DDevice_SetTextureState_BorderColor, 2) {
    g_state.tss[a[0] & 3][gpu::kTssBorderColor] = a[1];
    return 0;
}
HLE_STDCALL(D3DDevice_SetTextureState_ColorKeyColor, 2) {
    g_state.tss[a[0] & 3][gpu::kTssColorKeyColor] = a[1];
    return 0;
}
HLE_STDCALL(D3DDevice_SetTextureStageStateNotInline, 3) {
    uint32_t stage = a[0] & 3, type = a[1], v = a[2];
    if (type < gpu::kTssCount) {
        g_state.tss[stage][type] = v;
        W32(kTextureState + (stage * kStageStates + type) * 4, v);
    }
    return 0;
}

// the XDK's transform types: view 0, projection 1, texture 2-5, world 6-9; the renderer keeps Direct3D 8's numbers
// (view 2, projection 3, texture 16, world 256). The device copy is what GetTransform reads.
HLE_STDCALL(D3DDevice_SetTransform, 2) {
    uint32_t t = a[0];
    if (t >= 10) return 0;
    std::memcpy(HostPtr(kDevice + kDevTransforms + t * 64), HostPtr(a[1]), 64);
    uint32_t pc = t < 2 ? t + 2 : t < 6 ? t + 14 : t + 250;
    std::memcpy(g_state.transforms[pc].data(), HostPtr(a[1]), 64);
    return 0;
}

HLE_STDCALL(D3DDevice_SetMaterial, 1) {
    std::memcpy(g_state.material.data(), HostPtr(a[0]), 17 * 4);
    return 0;
}

// the XDK keeps its own light lists, the renderer gets a copy
HLE_WRAP(D3DDevice_SetLight, 2) {
    uint32_t i = a[0], l = a[1];
    if (i < 8 && l) {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        std::memcpy(g_state.lights[i].data(), HostPtr(l), 26 * 4);
    }
}
HLE_WRAP(D3DDevice_LightEnable, 2) {
    uint32_t i = a[0], on = a[1];
    if (i < 8) {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        g_state.light_enable = on ? g_state.light_enable | 1u << i : g_state.light_enable & ~(1u << i);
    }
}

// resources in use

HLE_STDCALL(D3DDevice_SetTexture, 2) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t stage = a[0] & 3, tex = a[1];
    uint32_t old = Dev(kDevTextures + stage * 4);
    // bound again: the AddRef and Release would cancel out
    bool same = tex == old;
    if (!same) AddRef(ctx, tex);
    SetDev(kDevTextures + stage * 4, tex);
    if (!same) Release(ctx, old);
    g_state.textures[stage] = SceneAsConsole(tex);
    W32(kDirtyFlags, R32(kDirtyFlags) | XDK_DirtyFlags_Texture);
    return 0;
}

// SetPalette(stage, palette): the colours a P8 texture of the stage looks up
HLE_STDCALL(D3DDevice_SetPalette, 2) {
    XDK_REQUIRE("d3d", XDK_KEY(CDevice_Palettes));
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t stage = a[0] & 3, pal = a[1];
    uint32_t old = Dev(kDevPalettes + stage * 4);
    AddRef(ctx, pal);
    SetDev(kDevPalettes + stage * 4, pal);
    Release(ctx, old);
    g_state.palettes[stage] = pal;
    return 0;
}

// SwitchTexture(method, data, format), fastcall: a swizzled texture of the bound one's shape replaces it. It is
// bound through a header of the stage's own holding the bound texture's fields with the new data and format.
HLE_FASTCALL(D3DDevice_SwitchTexture, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    static uint32_t headers[4];
    // texture methods from 0x1B00, 0x40 per stage
    uint32_t stage = (((a[0] & 0x1FFC) - 0x1B00) >> 6) & 3, cur = g_state.textures[stage];
    uint32_t& h = headers[stage];
    if (!h) h = mem::AllocSystem(20);
    if (cur && cur != h) std::memcpy(HostPtr(h), HostPtr(cur), 20);
    W32(h + 4, a[1]);
    W32(h + 12, a[2]);
    g_state.textures[stage] = h;
    return 0;
}

HLE_STDCALL(D3DDevice_SetStreamSource, 3) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t n = a[0] & 15, vb = a[1], stride = a[2];
    uint32_t old = R32(kStreams + n * kStreamSize + XDK_Stream_Buffer);
    bool same = vb == old;
    if (!same) AddRef(ctx, vb);
    W32(kStreams + n * kStreamSize + XDK_Stream_Stride, stride);
    W32(kStreams + n * kStreamSize + XDK_Stream_Buffer, vb);
    if (!same) Release(ctx, old);
    g_state.streams[n] = {vb, stride};
    return 0;
}

HLE_STDCALL(D3DDevice_SetIndices, 2) {
    XDK_REQUIRE("d3d", XDK_DATA(D3D_IndexData));
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t ib = a[0];
    uint32_t old = Dev(kDevIndexBuffer);
    bool same = ib == old;
    if (!same) AddRef(ctx, ib);
    W32(kIndexData, ib ? R32(ib + 4) : 0);
    SetDev(kDevIndexBuffer, ib);
    SetDev(kDevBaseVertex, a[1]);
    if (!same) Release(ctx, old);
    g_state.index_buffer = ib;
    g_state.index_data = ib ? R32(ib + 4) : 0;
    g_state.base_vertex = a[1];
    return 0;
}

// shaders

HLE_STDCALL(D3DDevice_CreateVertexShader, 4) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t decl = a[0], func = a[1], out = a[2];
    auto vs = std::make_shared<gpu::VertexShader>();
    if (decl) {
        for (uint32_t i = 0; i < 1024; i++) {
            uint32_t t = R32(decl + i * 4);
            vs->decl.push_back(t);
            if (t == 0xFFFFFFFF) break;
        }
    }
    if (func) {
        uint32_t hdr = R32(func);
        vs->program_type = hdr & 0xFFFF;
        uint32_t n = hdr >> 16;
        for (uint32_t i = 0; i < n * 4; i++) vs->program.push_back(R32(func + 4 + i * 4));
    }
    gpu::ParseDeclaration(*vs);
    uint32_t rec = mem::AllocSystem(16, 16);
    vs->handle = rec | 1;
    g_vs[vs->handle] = vs;
    W32(out, vs->handle);
    LOG_FIRST(64, "d3d: vertex shader %08X, %zu decl tokens, %zu instructions, type %X", vs->handle, vs->decl.size(),
              vs->program.size() / 4, vs->program_type);
    return 0;
}

HLE_STDCALL(D3DDevice_DeleteVertexShader, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    auto it = g_vs.find(a[0]);
    if (it != g_vs.end()) {
        mem::FreeSystem(a[0] & ~1u);
        g_vs.erase(it);
    }
    return 0;
}

// (handle, data, size in and out): the program as it was given, the size alone without data or room
HLE_STDCALL(D3DDevice_GetVertexShaderFunction, 3) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    auto it = g_vs.find(a[0]);
    uint32_t words = it == g_vs.end() ? 0 : uint32_t(it->second->program.size());
    uint32_t need = words ? 4 + words * 4 : 0, room = R32(a[2]);
    W32(a[2], need);
    if (need > room) return a[1] ? 0x88760867 : 0;  // D3DERR_MOREDATA
    if (!a[1] || !need) return 0;
    W32(a[1], it->second->program_type | words / 4 << 16);
    for (uint32_t i = 0; i < words; i++) W32(a[1] + 4 + i * 4, it->second->program[i]);
    return 0;
}

namespace {
void StoreProgram(uint32_t slot, const std::vector<uint32_t>& words);
constexpr uint32_t kNoSlot = ~0u;
uint32_t g_selected_slot = kNoSlot;  // the program memory slot the bound shader runs from
}  // namespace

HLE_STDCALL(D3DDevice_SetVertexShader, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t h = a[0];
    g_state.vs_handle = h;
    g_state.vs = nullptr;
    g_selected_slot = kNoSlot;
    if (h & 1) {
        auto it = g_vs.find(h);
        if (it != g_vs.end()) {
            g_state.vs = it->second;
            // a shader with a program is loaded at slot 0 and selected there: a later
            // LoadVertexShader at slot 0 alone replaces the program that runs
            if (!it->second->program.empty()) {
                StoreProgram(0, it->second->program);
                g_selected_slot = 0;
            }
            // constants declared with the shader load when it is selected
            for (auto& [reg, v] : it->second->constants)
                if (reg < 192) g_state.vsc[reg] = v;
        } else {
            LOG_FIRST(8, "d3d: SetVertexShader with unknown handle %08X", h);
        }
    }
    return 0;
}

HLE_FASTCALL(D3DDevice_SetVertexShaderConstant1Fast, 0) {
    uint32_t reg = a[0];
    if (reg < 192) std::memcpy(g_state.vsc[reg].data(), HostPtr(a[1]), 16);
    return 0;
}

HLE_FASTCALL(D3DDevice_SetVertexShaderConstant1, 0) {
    uint32_t reg = a[0];
    if (reg < 192) std::memcpy(g_state.vsc[reg].data(), HostPtr(a[1]), 16);
    return 0;
}

HLE_FASTCALL(D3DDevice_SetVertexShaderConstant4, 0) {
    uint32_t reg = a[0], src = a[1];
    for (uint32_t i = 0; i < 4 && reg + i < 192; i++) std::memcpy(g_state.vsc[reg + i].data(), HostPtr(src + i * 16), 16);
    return 0;
}

HLE_FASTCALL(D3DDevice_SetVertexShaderConstantNotInlineFast, 1) {
    uint32_t reg = a[0], src = a[1], dwords = a[2];
    for (uint32_t i = 0; i < dwords / 4 && reg + i < 192; i++) std::memcpy(g_state.vsc[reg + i].data(), HostPtr(src + i * 16), 16);
    return 0;
}

// Vertex program memory: Load writes instructions at a slot, Select runs the program that starts at one
namespace {
constexpr uint32_t kProgramSlots = 136;
constexpr uint32_t kInstructionDwords = 4;
constexpr uint32_t kLastInstruction = 1;  // bit 0 of an instruction's fourth dword
constexpr uint32_t kVertexProgramType = 0x2078;
constexpr uint32_t kInputRegisters = 16;

// guest vertex shader object, the record a handle points at
constexpr uint32_t kShaderInputs = 0x14;  // 16 inputs of {stream, offset, D3DVSDT type, unused}
constexpr uint32_t kShaderInputBytes = 16;
constexpr uint32_t kTypeNone = 0x02;  // D3DVSDT_NONE

std::array<uint32_t, kProgramSlots * kInstructionDwords> g_program_memory{};
std::map<uint64_t, std::shared_ptr<gpu::VertexShader>> g_selected;  // kept alive, the render thread keys by pointer

// bytes of one D3DVSDT element: kind in the low nibble, count in the next
uint32_t ElementBytes(uint32_t type) {
    uint32_t kind = type & 15;
    uint32_t count = (type >> 4) & 15;
    if (kind == 0 || kind == 6) return 4;          // D3DCOLOR, packed 11:11:10
    if (kind == 1 || kind == 5) return 2 * count;  // shorts
    if (kind == 4) return count;                   // bytes
    return 4 * count;                              // floats
}

void StoreProgram(uint32_t slot, const std::vector<uint32_t>& words) {
    if (slot >= kProgramSlots) return;
    size_t room = g_program_memory.size() - slot * kInstructionDwords;
    std::copy_n(words.begin(), std::min(words.size(), room), g_program_memory.begin() + slot * kInstructionDwords);
}

// a {type | count << 16, instructions} function's instructions
std::vector<uint32_t> FunctionWords(uint32_t function) {
    uint32_t count = R32(function) >> 16;
    std::vector<uint32_t> words(count * kInstructionDwords);
    for (uint32_t i = 0; i < words.size(); i++) words[i] = R32(function + 4 + i * 4);
    return words;
}

// the instructions from slot to the last one
std::vector<uint32_t> ProgramAt(uint32_t slot) {
    std::vector<uint32_t> program;
    for (; slot < kProgramSlots; slot++) {
        const uint32_t* insn = &g_program_memory[slot * kInstructionDwords];
        program.insert(program.end(), insn, insn + kInstructionDwords);
        if (insn[3] & kLastInstruction) break;
    }
    return program;
}

// a guest made shader's inputs, as its object holds them
void ApplyGuestInputs(uint32_t handle, gpu::VertexShader& vs) {
    uint32_t inputs = (handle & ~1u) + kShaderInputs;
    for (uint32_t reg = 0; reg < kInputRegisters; reg++) {
        uint32_t entry = inputs + reg * kShaderInputBytes;
        uint32_t stream = R32(entry);
        uint32_t offset = R32(entry + 4);
        uint32_t type = R32(entry + 8);
        if (type == kTypeNone || stream >= vs.stream_stride.size()) continue;
        vs.inputs[reg] = {int(stream), offset, type};
        uint32_t end = offset + ElementBytes(type);
        vs.stream_stride[stream] = std::max(vs.stream_stride[stream], end);
    }
}

// the vertex inputs a selected program reads: a host made shader's, else the guest object's
void ApplyShaderInputs(uint32_t handle, gpu::VertexShader& vs) {
    auto it = g_vs.find(handle);
    if (it == g_vs.end()) {
        ApplyGuestInputs(handle, vs);
        return;
    }
    vs.inputs = it->second->inputs;
    vs.stream_stride = it->second->stream_stride;
}

// one shader object per program and input layout; handle 0 keeps the bound shader's inputs
std::shared_ptr<gpu::VertexShader> SelectedShader(uint32_t handle, uint32_t slot) {
    gpu::VertexShader vs;
    vs.program = ProgramAt(slot);
    vs.program_type = kVertexProgramType;
    if (handle) {
        ApplyShaderInputs(handle, vs);
    } else {
        vs.inputs = g_state.vs->inputs;
        vs.stream_stride = g_state.vs->stream_stride;
    }
    uint64_t key = gpu::Hash(vs.program.data(), vs.program.size() * 4);
    key = gpu::Hash(vs.inputs.data(), sizeof(vs.inputs), key);
    key = gpu::Hash(vs.stream_stride.data(), sizeof(vs.stream_stride), key);
    auto& kept = g_selected[key];
    if (!kept) kept = std::make_shared<gpu::VertexShader>(std::move(vs));
    return kept;
}

// a Load at or before the selected slot changes the program the bound shader runs: resolve it again
void RefreshSelected(uint32_t loaded_slot) {
    if (g_selected_slot == kNoSlot || !g_state.vs || loaded_slot > g_selected_slot) return;
    g_state.vs = SelectedShader(0, g_selected_slot);
}
}  // namespace

// (handle, slot): the program a shader was made with, stored at the slot
HLE_STDCALL(D3DDevice_LoadVertexShader, 2) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    auto it = g_vs.find(a[0]);
    if (it == g_vs.end()) {
        LOG_FIRST(8, "d3d: LoadVertexShader with unknown handle %08X", a[0]);
        return 0;
    }
    StoreProgram(a[1], it->second->program);
    RefreshSelected(a[1]);
    return 0;
}

// (function, slot)
HLE_STDCALL(D3DDevice_LoadVertexShaderProgram, 2) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    StoreProgram(a[1], FunctionWords(a[0]));
    RefreshSelected(a[1]);
    return 0;
}

// (handle, slot): the program at the slot runs with the handle's inputs; handle 0 only moves the start
HLE_STDCALL(D3DDevice_SelectVertexShader, 2) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t handle = a[0];
    bool program_bound = (g_state.vs_handle & 1) && g_state.vs;
    if (!handle && !program_bound) {
        LOG_FIRST(8, "d3d: SelectVertexShader at slot %u without a bound vertex shader", a[1]);
        return 0;
    }
    g_state.vs = SelectedShader(handle, a[1]);
    g_selected_slot = a[1];
    if (handle) g_state.vs_handle = handle;
    return 0;
}
HLE_STDCALL(D3DDevice_SetShaderConstantMode, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    g_own_constants = a[0] & 0x10;  // D3DSCM_NORESERVEDCONSTANTS
    UpdateViewportConstants();
    return 0;
}

HLE_STDCALL(D3DDevice_CreatePixelShader, 2) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    auto ps = std::make_shared<gpu::PixelShader>();
    std::memcpy(ps->def, HostPtr(a[0]), sizeof(ps->def));
    uint32_t rec = mem::AllocSystem(16, 16);
    ps->handle = rec;
    g_ps[rec] = ps;
    W32(a[1], rec);
    return 0;
}

HLE_STDCALL(D3DDevice_DeletePixelShader, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (g_ps.erase(a[0])) mem::FreeSystem(a[0]);
    return 0;
}

HLE_STDCALL(D3DDevice_SetPixelShader, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    g_state.ps = nullptr;
    if (!a[0]) return 0;
    auto it = g_ps.find(a[0]);
    if (it != g_ps.end()) {
        g_state.ps = it->second;
    } else if (XDK_PixelShader_Definition != xdk::kUnknown) {
        // made by library code the title inlined: the object points at its definition, handles are reused
        static std::unordered_map<uint32_t, std::shared_ptr<gpu::PixelShader>> made;
        const void* def = HostPtr(R32(a[0] + XDK_PixelShader_Definition));
        auto& ps = made[a[0]];
        if (!ps || std::memcmp(ps->def, def, sizeof(ps->def))) {
            ps = std::make_shared<gpu::PixelShader>();
            ps->handle = a[0];
            std::memcpy(ps->def, def, sizeof(ps->def));
        }
        g_state.ps = ps;
    } else {
        LOG_FIRST(8, "d3d: SetPixelShader with unknown handle %08X", a[0]);
        return 0;
    }
    // the definition loads the combiner state like the XDK pushes it
    const uint32_t* d = g_state.ps->def;
    auto put = [&](uint32_t method, uint32_t v) { g_state.simple[method >> 2] = v; };
    for (int i = 0; i < 8; i++) {
        put(gpu::kMPsAlphaInputs + i * 4, d[0 + i]);
        put(gpu::kMPsConstant0 + i * 4, d[10 + i]);
        put(gpu::kMPsConstant1 + i * 4, d[18 + i]);
        put(gpu::kMPsAlphaOutputs + i * 4, d[26 + i]);
        put(gpu::kMPsRgbInputs + i * 4, d[34 + i]);
        put(gpu::kMPsRgbOutputs + i * 4, d[45 + i]);
    }
    put(gpu::kMPsFinalAbcd, d[8]);
    put(gpu::kMPsFinalEfgh, d[9]);
    put(gpu::kMPsCompareMode, d[42]);
    put(gpu::kMPsFinalConstant0, d[43]);
    put(gpu::kMPsFinalConstant1, d[44]);
    put(gpu::kMPsCombinerCount, d[53]);
    put(gpu::kMPsDotMapping, d[55]);
    put(gpu::kMPsInputTexture, d[56]);
    SetComplex(gpu::kRsPsTextureModes, d[54]);
    return 0;
}

HLE_STDCALL(D3DDevice_SetPixelShaderConstant, 3) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t reg = a[0], src = a[1], n = a[2];
    for (uint32_t i = 0; i < n && reg + i < 16; i++) std::memcpy(g_state.psc[reg + i].data(), HostPtr(src + i * 16), 16);
    gpu::ApplyPixelConstants(g_state, reg, n);
    return 0;
}

// drawing

// [local change, The Suffering: Ties That Bind] The 2D layer in a picture of another shape (gpu::g_flat2d).
// A draw belongs to it when its vertices are ready-made screen positions (an FVF with XYZRHW) and it goes to a
// frame buffer, and then:
//   - before the title's split swap (the scene buffer): only in a frame without a world, where the 2D is the whole
//     picture (menus, movies, loading screens). In a frame with a world these are lights' halos and the like, placed
//     by the title from the world, and they stay.
//   - after the first step of the split swap (the buffer that is shown): everything except passes that cover the
//     whole picture (the scene's copy, the glow, fades).
// "A frame with a world": a draw that is not ready-made screen positions was seen in this frame or the one before.
namespace {
uint32_t g_world_draws = 0;   // since the last present
bool g_world_before = false;  // the frame before had some
bool g_flat_draw = false;     // the draw being sent is squeezed
bool g_flat_cover = false;    // ... a whole-picture one, into one half and covering it (gpu::g_flat2d.cover)
float g_flat_middle = -1;     // ... and the height its vertices are about (-1: not known)
// [local change, The Suffering: Ties That Bind] Two views side by side: a picture of the 2D layer that is most of the
// screen (a chapter's title card, a vision's picture, drawn in tiles: each 30% of the width and height or more) is a picture
// for both players, not one player's HUD. It goes across the whole frame, once: in the first view's pass laid out
// as the layer is without halves, and left out of the second view's (g_flat_skip). (The owner, 2026-11-27: "the
// overlay pictures should go over the split in the splitscreen"; they were squeezed into each half.)
bool g_flat_big = false;
bool g_flat_skip = false;
uint64_t g_frames_shown = 0;  // frames shown

// S2_2D_TRACE=<frame>: the ready-made draws of that frame (counted in presents), each with the box of its vertices,
// its target and the game's code addresses on the stack: which part of the game draws which piece of the 2D layer.
void Trace2D(const uint8_t* vertices, uint32_t stride, uint32_t count) {
    static const uint64_t at = [] {
        const char* v = std::getenv("S2_2D_TRACE");
        return v ? uint64_t(std::atoll(v)) : 0;
    }();
    if (!((at && g_frames_shown == at) || gpu::g_trace_2d.load() > 0) || !vertices || stride < 8 || !count || count > 4096) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (uint32_t i = 0; i < count; i++) {
        float xy[2];
        std::memcpy(xy, vertices + size_t(i) * stride, 8);
        x0 = std::min(x0, xy[0]), x1 = std::max(x1, xy[0]);
        y0 = std::min(y0, xy[1]), y1 = std::max(y1, xy[1]);
    }
    X86Context& ctx = kernel::CurrentContext();
    std::string stack;
    char one[16];
    int most = 24;
    // a return address: the bytes before it are a call (E8 rel32, FF /2 with a register, a short or a long offset)
    auto after_call = [](uint32_t v) {
        const uint8_t* c = static_cast<const uint8_t*>(HostPtr(v - 6));
        if (c[1] == 0xE8) return true;
        if (c[4] == 0xFF && (c[5] & 0xF8) == 0x10) return true;
        if (c[3] == 0xFF && (c[4] & 0xF8) == 0x50) return true;
        if (c[0] == 0xFF && ((c[1] & 0xF8) == 0x90 || c[1] == 0x15)) return true;
        return false;
    };
    for (uint32_t i = 0; i < 1200 && most > 0; i++) {
        uint32_t slot = ctx.esp + i * 4;
        if (!mem::IsCommitted(slot)) break;
        uint32_t v = R32(slot);
        if (!dispatch::InCode(v) || !after_call(v)) continue;
        std::snprintf(one, sizeof one, " %06X", v);
        stack += one;
        most--;
    }
    auto simple = [](uint32_t method) { return g_state.simple[method >> 2]; };
    LOGI("2d trace: %u vertices, box %.2f %.2f to %.2f %.2f, target %s, blend %u (source %X, destination %X, operation %X), alpha test %u, "
         "depth test %u write %u, fog %u, texture %08X, called from%s",
         count, x0, y0, x1, y1, Dev(kDevRenderTarget) == PostBuffer() ? "shown buffer" : "other", simple(gpu::kMBlendEnable), simple(gpu::kMSrcBlend),
         simple(gpu::kMDestBlend), simple(gpu::kMBlendOp), simple(gpu::kMAlphaTestEnable), g_state.rs[gpu::kRsZEnable], simple(gpu::kMZWriteEnable),
         g_state.rs[gpu::kRsFogEnable], g_state.textures[0], stack.c_str());
    // (what the pixel is made of: a pixel program or the stages' operations, and what the colour is multiplied by)
    LOGI("2d trace:   pixel program %s (%u combiners); stage 0 colour op %X args %X %X, alpha op %X args %X %X; stage 1 colour op %X; "
         "texture factor %08X, lighting %u, alpha function %X against %X, colour write %X",
         g_state.ps ? "yes" : "no", simple(gpu::kMPsCombinerCount) & 0xFF, g_state.tss[0][gpu::kTssColorOp], g_state.tss[0][gpu::kTssColorArg1],
         g_state.tss[0][gpu::kTssColorArg2], g_state.tss[0][gpu::kTssAlphaOp], g_state.tss[0][gpu::kTssAlphaArg1], g_state.tss[0][gpu::kTssAlphaArg2],
         g_state.tss[1][gpu::kTssColorOp], g_state.rs[gpu::kRsTextureFactor], g_state.rs[gpu::kRsLighting], simple(gpu::kMAlphaFunc), simple(gpu::kMAlphaRef),
         simple(gpu::kMColorWriteEnable));
    // [local change, The Suffering: Ties That Bind] the first vertices as words (position, colour, texture
    // coordinates: which part of a texture a 2D piece is cut from)
    for (uint32_t i = 0; i < count && i < 4 && stride <= 64; i++) {
        std::string words;
        char w[24];
        for (uint32_t k = 0; k + 4 <= stride; k += 4) {
            float f;
            uint32_t u;
            std::memcpy(&f, vertices + size_t(i) * stride + k, 4);
            std::memcpy(&u, vertices + size_t(i) * stride + k, 4);
            if (std::fabs(f) > 1e-6f && std::fabs(f) < 1e6f) std::snprintf(w, sizeof w, " %.4f", f);
            else std::snprintf(w, sizeof w, " %08X", u);
            words += w;
        }
        LOGI("2d trace:   vertex %u:%s", i, words.c_str());
    }
    if (count <= 4 && x0 <= 1.0f && y0 <= 1.0f && x1 >= 600.0f && y1 >= 440.0f) {  // a whole-picture draw: every state, to set two of them side by side
        std::string all = "rs";
        char v[16];
        for (uint32_t i = 0; i < gpu::kRsMax; i++) std::snprintf(v, sizeof v, " %X", g_state.rs[i]), all += v;
        for (int st = 0; st < 4; st++) {
            std::snprintf(v, sizeof v, " | t%d", st), all += v;
            for (uint32_t i = 0; i < gpu::kTssCount; i++) std::snprintf(v, sizeof v, " %X", g_state.tss[st][i]), all += v;
            std::snprintf(v, sizeof v, " tex %X", g_state.textures[st] ? 1u : 0u), all += v;
        }
        all += " | simple";
        for (uint32_t m = 0x290; m <= 0x38C; m += 4) std::snprintf(v, sizeof v, " %X", g_state.simple[m >> 2]), all += v;
        std::snprintf(v, sizeof v, " | fvf %X", g_state.vs_handle), all += v;
        LOGI("2d trace:   states: %s", all.c_str());
    }
    if (stride == 0x20 && count >= 100) {  // a mesh of screen positions with texture coordinates: its first vertices
        for (uint32_t i = 0; i < 24 && i < count; i++) {
            float v[8];
            std::memcpy(v, vertices + size_t(i) * stride, 32);
            uint32_t c;
            std::memcpy(&c, &v[4], 4);
            LOGI("2d trace:   %u: x %.1f y %.1f z %.4f w %.4f colour %08X u %.2f v %.2f", i, v[0], v[1], v[2], v[3], c, v[6], v[7]);
        }
    }
}

// [local change, The Suffering: Ties That Bind] Even letter spacing. The title lays its letters out at whole pixels
// of its 640 x 480 layout by the font's whole-number widths, and each letter's picture is a cell with empty columns
// around the ink: "Select" came out with gaps of 0.4 to 2.3 layout pixels between letters, which show when the
// picture is four to six times larger. Each letter is moved so that the gap between its ink and the ink of the
// letter drawn before it in the same string is a tenth of its height. The ink is measured from the font texture's
// alpha (decoded once per texture). The title draws a string's letters one after another (either direction); a
// larger gap (a space) or a jump (another line, another pass of an outline) keeps the title's place, moved by what
// the letters before were moved. g_letter_dx is the move of the draw being made.
float g_letter_dx = 0;
int g_ink_threshold = [] { const char* v = std::getenv("S2_INK"); return v ? std::atoi(v) : 64; }();
namespace {
struct InkTexture {
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> alpha;
};
std::unordered_map<uint64_t, InkTexture> g_ink;
struct Letter {
    float x0, y0, y1, l, r, shift;
    bool space = false;  // an empty cell: the gaps on either side of it are kept
};
std::vector<Letter> g_letters;  // the string's letters, as its first run drew them (not drawn)
bool g_letter_skip = false;     // the draw being made is one of the first run's

const InkTexture* InkOf(uint32_t header) {
    gpu::TextureDesc d;
    if (!header || !gpu::Describe(header, d) || d.cube || d.width > 1024 || d.height > 1024) return nullptr;
    const gpu::FormatInfo& fi = gpu::Format(d.format);
    { static const bool tr = std::getenv("S2_TEXT_TRACE") != nullptr; static int n = 0; if (tr && n < 4) n++, LOGI("text: font texture %08X: %s %ux%u, host %d, compressed %d, swizzled %d", header, fi.name, d.width, d.height, int(fi.host), int(fi.compressed), int(fi.swizzled)); }
    bool bc3 = fi.host == gpu::Host::BC3, bc2 = fi.host == gpu::Host::BC2;
    if (fi.host != gpu::Host::BGRA8 && !bc3 && !bc2) return nullptr;
    uint64_t key = uint64_t(d.data) << 16 ^ uint64_t(d.format) << 8 ^ d.width;
    auto it = g_ink.find(key);
    if (it != g_ink.end()) return it->second.alpha.empty() ? nullptr : &it->second;
    InkTexture& t = g_ink[key];
    uint32_t bytes = gpu::LevelSize(d, 0);
    if (!bytes || !mem::IsCommitted(d.data) || !mem::IsCommitted(d.data + bytes - 1)) return nullptr;
    std::vector<uint8_t> bgra;
    uint32_t pitch = 0;
    gpu::DecodeLevel(d, 0, 0, static_cast<const uint8_t*>(HostPtr(d.data)), nullptr, bgra, pitch);
    t.w = d.width, t.h = d.height;
    if (bc3 || bc2) {  // 4 x 4 blocks of 16 bytes, the alpha in their first 8 (rows of blocks pitch bytes apart)
        uint32_t bw = (d.width + 3) / 4, bh = (d.height + 3) / 4;
        if (pitch < bw * 16 || bgra.size() < size_t(pitch) * bh) return nullptr;
        t.alpha.assign(size_t(t.w) * t.h, 0);
        for (uint32_t by = 0; by < bh; by++)
            for (uint32_t bx = 0; bx < bw; bx++) {
                const uint8_t* blk = bgra.data() + size_t(by) * pitch + size_t(bx) * 16;
                uint8_t a[16];
                if (bc3) {
                    uint32_t a0 = blk[0], a1 = blk[1], pal[8] = {a0, a1};
                    for (uint32_t i = 2; i < 8; i++)
                        pal[i] = a0 > a1 ? ((8 - i) * a0 + (i - 1) * a1) / 7 : i < 6 ? ((6 - i) * a0 + (i - 1) * a1) / 5 : i == 6 ? 0 : 255;
                    uint64_t bits = 0;
                    for (int i = 0; i < 6; i++) bits |= uint64_t(blk[2 + i]) << (8 * i);
                    for (int i = 0; i < 16; i++) a[i] = uint8_t(pal[(bits >> (3 * i)) & 7]);
                } else {
                    for (int i = 0; i < 16; i++) a[i] = uint8_t(((blk[i / 2] >> ((i & 1) * 4)) & 15) * 17);
                }
                for (uint32_t i = 0; i < 16; i++) {
                    uint32_t x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                    if (x < t.w && y < t.h) t.alpha[size_t(y) * t.w + x] = a[i];
                }
            }
        return &t;
    }
    if (pitch < d.width * 4 || bgra.size() < size_t(pitch) * d.height) return nullptr;
    t.alpha.resize(size_t(t.w) * t.h);
    for (uint32_t y = 0; y < t.h; y++)
        for (uint32_t x = 0; x < t.w; x++) t.alpha[size_t(y) * t.w + x] = bgra[size_t(y) * pitch + x * 4 + 3];
    return &t;
}

// the draw's move, from its corners (x, y first; u, v the last two floats of each)
void LetterShift(const uint8_t* vertices, uint32_t stride, uint32_t count) {
    g_letter_dx = 0;
    { static const bool tr = std::getenv("S2_TEXT_TRACE") != nullptr; static int n = 0; if (tr && gpu::g_letter_now && n < 10) n++, LOGI("text: a letter draw: spacing %d, vertices %p, stride %u, count %u, texture %08X", int(gpu::g_letter_spacing), (const void*)vertices, stride, count, g_state.textures[0]); }
    g_letter_skip = gpu::g_letter_now && gpu::g_letter_pass == 1;  // (the first run draws nothing, letter or not)
    if (!gpu::g_letter_now || !gpu::g_letter_spacing || !gpu::g_letter_pass || !vertices || stride < 24 || count < 3 || count > 6) return;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
    for (uint32_t i = 0; i < count; i++) {
        float p[2], t[2];
        std::memcpy(p, vertices + size_t(i) * stride, 8);
        std::memcpy(t, vertices + size_t(i) * stride + stride - 8, 8);
        x0 = std::min(x0, p[0]), x1 = std::max(x1, p[0]), y0 = std::min(y0, p[1]), y1 = std::max(y1, p[1]);
        u0 = std::min(u0, t[0]), u1 = std::max(u1, t[0]), v0 = std::min(v0, t[1]), v1 = std::max(v1, t[1]);
    }
    const InkTexture* ink = InkOf(g_state.textures[0]);
    if (!ink || !(x1 > x0) || !(y1 > y0) || x1 - x0 > 100 || !(u1 > u0)) return;
    // the cell's texels: coordinates in texels, or 0 to 1 (then times the size)
    bool unit = u1 <= 1.01f && v1 <= 1.01f;
    float tu0 = unit ? u0 * ink->w : u0, tu1 = unit ? u1 * ink->w : u1, tv0 = unit ? v0 * ink->h : v0, tv1 = unit ? v1 * ink->h : v1;
    int c0 = std::max(0, int(std::floor(tu0))), c1 = std::min(int(ink->w), int(std::ceil(tu1)));
    int r0 = std::max(0, int(std::floor(tv0))), r1 = std::min(int(ink->h), int(std::ceil(tv1)));
    // the ink's left and right: where the column sums of the alpha (less its faint glow) pass 4% and 96% of the
    // cell's whole, so that a thin stroke and a soft edge count as much as they show
    float cols[256] = {}, total = 0;
    for (int c = c0; c < c1 && c - c0 < 256; c++) {
        for (int r = r0; r < r1; r++) {
            int a = ink->alpha[size_t(r) * ink->w + c] - g_ink_threshold;
            if (a > 0) cols[c - c0] += float(a);
        }
        total += cols[c - c0];
    }
    if (total <= 0) {  // (an empty cell: a space)
        if (gpu::g_letter_pass == 1 && g_letters.size() < 512) g_letters.push_back({x0, y0, y1, x0, x1, 0, true});
        return;
    }
    int first = c0, last = c1 - 1;
    float run = 0;
    for (int c = c0; c < c1 && c - c0 < 256; c++) {
        run += cols[c - c0];
        if (run >= 0.04f * total) { first = c; break; }
    }
    run = 0;
    for (int c = std::min(c1, c0 + 256) - 1; c >= c0; c--) {
        run += cols[c - c0];
        if (run >= 0.04f * total) { last = c; break; }
    }
    float k = (x1 - x0) / (tu1 - tu0);
    float l = x0 + (float(first) - tu0) * k, r = x0 + (float(last + 1) - tu0) * k;
    // the first run of the string: the letter is noted and not drawn; the second: it is drawn where the plan puts it
    if (gpu::g_letter_pass == 1) {
        g_letter_skip = true;
        if (g_letters.size() < 512) g_letters.push_back({x0, y0, y1, l, r, 0});
        return;
    }
    for (const Letter& t : g_letters)
        if (t.x0 == x0 && t.y0 == y0) {
            g_letter_dx = t.shift;
            break;
        }
    static int said = 0;
    static const double trace_from = std::getenv("S2_TEXT_TRACE") ? std::atof(std::getenv("S2_TEXT_TRACE")) : -1;
    if (said < 3000 && trace_from >= 0 && logx::Seconds() >= trace_from)
        said++, LOGI("text: letter %.2f to %.2f (ink %.2f to %.2f), string %u, moved %.2f", x0, x1, l, r, gpu::g_letter_string, g_letter_dx);
}
}  // namespace

// [local change, The Suffering: Ties That Bind] The plan for the string just collected: line by line (letters whose
// tops are within a third of a letter's height), left to right by ink. The gaps between letters are all made the
// line's average gap; a gap of more than a third of a letter's height (a space) is kept. The line's first and last
// letters stay where the game put them: left, right and centred text keep their place, and nothing is pushed out of
// its box (the owner, 2026-11-27: the save times on the Load Game page lost their first digit when the line grew).
void LetterPlanNow() {
    std::vector<size_t> order(g_letters.size());
    for (size_t i = 0; i < order.size(); i++) order[i] = i;
    std::sort(order.begin(), order.end(), [](size_t a, size_t b) {
        const Letter &p = g_letters[a], &q = g_letters[b];
        float h = std::max(p.y1 - p.y0, q.y1 - q.y0);
        if (std::fabs(p.y0 - q.y0) > h / 3) return p.y0 < q.y0;
        return p.l < q.l;
    });
    // where the string's spaces are, from its characters: the k-th letter (by line, then left to right) is its k-th
    // character that is not a space; a gap with a space before it is kept. A "1" is narrow in a digit's wide step,
    // so its gap looks like a space ("1 1/27"). When the letters and characters do not match one for one (a tag
    // drawn as a picture, say), the gaps tell: one well above the line's usual gap is a space.
    std::vector<uint8_t> spaced(order.size(), 0);
    bool known = false;
    {
        size_t k = 0;
        bool pending = false;
        for (uint16_t c : gpu::g_letter_text) {
            if (c == 10 || c == 13) pending = true;
            else if (c == 32 || c == 9 || c == 0xA0 || c == 0x3000) pending = true;
            else {
                if (k < spaced.size()) spaced[k] = pending;
                pending = false;
                k++;
            }
        }
        known = k == order.size() && k > 0;
        for (size_t n = 0; n < spaced.size() && known; n++) known = !g_letters[order[n]].space;
    }
    size_t i = 0;
    while (i < order.size()) {
        size_t j = i + 1;
        float h = g_letters[order[i]].y1 - g_letters[order[i]].y0;
        while (j < order.size() && std::fabs(g_letters[order[j]].y0 - g_letters[order[i]].y0) <= h / 3) j++;
        // the gaps between letters: the line's usual gap and those near it; one well above it is a space ("5 - The")
        std::vector<float> usual;
        for (size_t k = i + 1; k < j; k++) {
            const Letter &t = g_letters[order[k]], &b = g_letters[order[k - 1]];
            float gap = t.l - b.r;
            if (!t.space && !b.space && gap < 0.33f * (t.y1 - t.y0) && gap > -0.5f * (t.y1 - t.y0)) usual.push_back(gap);
        }
        std::sort(usual.begin(), usual.end());
        float median = usual.empty() ? 0 : usual[usual.size() / 2];
        auto between = [&](size_t k) {  // the gap before letter k of the line, if it is one between letters (not a space)
            const Letter &t = g_letters[order[k]], &b = g_letters[order[k - 1]];
            float th = t.y1 - t.y0, gap = t.l - b.r;
            if (known) return !spaced[k] && gap < 0.6f * th && gap > -0.5f * th;
            return !t.space && !b.space && gap < 0.33f * th && gap > -0.5f * th && gap < median + 0.1f * th;
        };
        float sum = 0;
        int gaps = 0;
        for (size_t k = i + 1; k < j; k++)
            if (between(k)) sum += g_letters[order[k]].l - g_letters[order[k - 1]].r, gaps++;
        float even = gaps ? sum / gaps : 0, shift = 0;
        for (size_t k = i; k < j; k++) {
            Letter& t = g_letters[order[k]];
            if (k > i && between(k)) {
                const Letter& b = g_letters[order[k - 1]];
                shift = b.r + b.shift + even - t.l;
            }
            t.shift = shift;
        }
        i = j;
    }
}
void LetterBeginNow() { g_letters.clear(); }

// [local change, The Suffering: Ties That Bind] A menu page that covers the whole screen (the Options pages) lays
// its background out as six tiles over the 640 x 480 layout, the first from the top left corner, 213 x 240. In a
// picture of another shape the layout is squeezed about the middle, and beside it was whatever the frame held: from
// the main menu nothing (black), from the pause menu the renderer's work picture of the level, which it still copies
// to the screen each frame and adds its glow to (flat grey with bands, since nothing has drawn the level into it).
// On the console the page covers all of it. So when that first tile comes, in a frame with no world in it, the
// frame outside the squeezed layout is cleared to black: once a frame. S2_NO_PAGE_BARS=1 leaves it (tests).
// "Outside" is outside the tiles, not outside the layout: three tiles of 213 are 639 of the layout's 640 columns
// (the last one is in the overscan edge no television showed, and a 4:3 picture's is cropped here, gpu BlitFrame).
// With the black beginning at 640, a wide picture had the work picture's grey in that one column, a thin line
// down the right side of the Options pages opened from the pause menu, 1.5 pixels of a 1280 wide picture and 4.5 of
// a 3840 wide one (since the black was put in on 2026-12-01; found on 2026-12-23). And the black goes one of the
// frame's own pixels under the tiles' edge, which are drawn after it and cover that: where the squeezed layout
// begins between two pixels (a 16:10 picture: at 53.3) the black ended before it, a line down the left side, and
// where the frame's drawn size is not a whole multiple (a 1280 x 1024 window draws 1365 x 1024, and a clear's
// rectangle is cut to whole pixels of that, gpu ScaledRect) it ended a row before the page, a line along the top.
// S2_PAGE_BARS_ASBEFORE=1: the black from the layout's edges, rounded away from the page (tests: the twin).
bool g_page_bars_done = false;  // this frame's are cleared
void PageBars(const uint8_t* vertices, uint32_t stride, uint32_t count, uint32_t rt) {
    const gpu::Flat2D& flat = gpu::g_flat2d;
    if (g_page_bars_done || !flat.on || (flat.sx > 0.999f && flat.sy > 0.999f)) return;
    // (the frame that is shown: the back buffer, or with two views the buffer the views are put together in)
    bool shown = rt == g_buffers[1] || (g_split && rt == PostBuffer());
    if (!shown || g_world_draws || !vertices || stride < 8 || count != 4 || !g_backend) return;
    static const bool off = std::getenv("S2_NO_PAGE_BARS") != nullptr;
    if (off) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (uint32_t i = 0; i < count; i++) {
        float xy[2];
        std::memcpy(xy, vertices + size_t(i) * stride, 8);
        x0 = std::min(x0, xy[0]), x1 = std::max(x1, xy[0]);
        y0 = std::min(y0, xy[1]), y1 = std::max(y1, xy[1]);
    }
    // the first of three across and two down, from the corner
    bool tile = std::fabs(x0) <= 0.5f && std::fabs(y0) <= 0.5f && std::fabs(x1 - 213.0f) <= 1.5f && std::fabs(y1 - 240.0f) <= 1.5f;
    if (!tile) return;
    g_page_bars_done = true;
    uint32_t w = 640, h = 480;
    gpu::SurfaceSize(g_state.rt, w, h);
    // the squeezed layout in the frame: x' = ax * x + bx, y' = ay * y + by (ForDrawFlat), for a layout as large as
    // the frame
    float ax = flat.sx, bx = float(w) * 0.5f * (1 - flat.sx), ay = flat.sy, by = float(h) * 0.5f * (1 - flat.sy);
    // the tiles' box in the frame: three across and two down, each as large as this first one
    float tx0 = bx, ty0 = by, tx1 = bx + ax * 3 * x1, ty1 = by + ay * 2 * y1;
    int32_t left = tx0 > 0 ? int32_t(std::ceil(tx0)) + 1 : 0, top = ty0 > 0 ? int32_t(std::ceil(ty0)) + 1 : 0;
    int32_t right = int32_t(std::floor(tx1)) - 1, bottom = ty1 < float(h) ? int32_t(std::floor(ty1)) - 1 : int32_t(h);
    static const bool as_before = std::getenv("S2_PAGE_BARS_ASBEFORE") != nullptr;
    if (as_before) {
        left = int32_t(std::floor(bx)), top = int32_t(std::floor(by));
        right = int32_t(w) - left, bottom = int32_t(h) - top;
    }
    int32_t rects[4][4];
    uint32_t n = 0;
    auto add = [&](int32_t a, int32_t b, int32_t c, int32_t d) {
        if (c > a && d > b) rects[n][0] = a, rects[n][1] = b, rects[n][2] = c, rects[n][3] = d, n++;
    };
    add(0, 0, left, int32_t(h));
    add(right, 0, int32_t(w), int32_t(h));
    add(0, 0, int32_t(w), top);
    add(0, bottom, int32_t(w), int32_t(h));
    if (!n) return;
    gpu::State s = g_state;
    s.scissor_count = 0;
    g_backend->Clear(s, n, reinterpret_cast<const uint8_t*>(rects), gpu::kClearTarget, 0xFF000000, 1.0f, 0);
    // (once for each shape of the frame: the numbers are what a picture of the page is checked against)
    static float said_sx = 0, said_sy = 0;
    if (said_sx != flat.sx || said_sy != flat.sy) {
        said_sx = flat.sx, said_sy = flat.sy;
        LOGI("2d: a whole-screen page in a frame of another shape: the frame beside it is cleared (of its %u x %u: columns 0 to %d and %d to %u, rows 0 to %d and %d to %u; "
             "the page's tiles are %.2f to %.2f across and %.2f to %.2f down)", w, h, left, right, w, top, bottom, h, tx0, tx1, ty0, ty1);
    }
}

// vertices: the draw's vertices where they are at hand (x and y lead each), else null
void ClassifyDraw(const uint8_t* vertices, uint32_t stride, uint32_t count) {
    g_flat_draw = false;
    g_flat_cover = false;
    g_flat_big = false;
    g_flat_skip = false;
    g_letter_skip = false;
    bool ready_made = !(g_state.vs_handle & 1) && (g_state.vs_handle & 0xE) == 4;
    if (!ready_made) {
        g_world_draws++;
        return;
    }
    Trace2D(vertices, stride, count);
    LetterShift(vertices, stride, count);  // [local change, The Suffering: Ties That Bind]
    if (!gpu::g_flat2d.on && !gpu::g_flat2d.half) return;
    g_flat_middle = -1;
    uint32_t rt = Dev(kDevRenderTarget);
    PageBars(vertices, stride, count, rt);  // [local change, The Suffering: Ties That Bind]
    bool layer_now = gpu::g_flat2d.layer_now && !gpu::g_flat2d.half;  // [local change, The Suffering: Ties That Bind]
    if (!g_split && !layer_now) {
        g_flat_draw = rt == g_buffers[1] && !g_world_draws && !g_world_before;
        return;
    }
    if (!layer_now && rt != PostBuffer()) return;
    bool whole = false;
    if (vertices && stride >= 8 && count && count <= 4096) {
        uint32_t w = 640, h = 480;
        gpu::SurfaceSize(g_state.rt, w, h);
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (uint32_t i = 0; i < count; i++) {
            float xy[2];
            std::memcpy(xy, vertices + size_t(i) * stride, 8);
            x0 = std::min(x0, xy[0]), x1 = std::max(x1, xy[0]);
            y0 = std::min(y0, xy[1]), y1 = std::max(y1, xy[1]);
        }
        whole = x0 <= 1.0f && y0 <= 1.0f && x1 >= float(w) - 1.0f && y1 >= float(h) - 1.0f;
        g_flat_middle = (y0 + y1) * 0.5f;
        static const bool halves_only = std::getenv("S2_NO_BIG_2D") != nullptr;  // tests: as before
        // (not with the views stacked: each is a whole picture of its own there, and a picture for both players
        // goes into each view like the rest of its layer)
        g_flat_big = !whole && !halves_only && gpu::g_flat2d.half && !gpu::g_views.stacked && x1 - x0 >= float(w) * 0.3f && y1 - y0 >= float(h) * 0.3f;
        g_flat_skip = g_flat_big && gpu::g_flat2d.half == 2;
    }
    g_flat_cover = whole && gpu::g_flat2d.cover && gpu::g_flat2d.half;  // [local change, The Suffering: Ties That Bind]
    g_flat_draw = !whole || g_flat_cover;
}

// stream 0's vertices from the first one of a draw, or null
const uint8_t* StreamVertices(uint32_t start, uint32_t& stride) {
    stride = g_state.streams[0].stride;
    uint32_t vb = g_state.streams[0].vb;
    if (!vb || !stride) return nullptr;
    uint32_t data = R32(vb + 4);
    if (!data) return nullptr;
    return static_cast<const uint8_t*>(HostPtr(mem::VirtualFromPhysical(data))) + size_t(start) * stride;
}

void FramePresented() {
    g_world_before = g_world_draws > 0;
    g_world_draws = 0;
    g_page_bars_done = false;  // [local change, The Suffering: Ties That Bind]
    g_frames_shown++;
    if (gpu::g_trace_2d.load() > 0) gpu::g_trace_2d--;
    // [local change, The Suffering: Ties That Bind] How the frames came, into the session log every ten seconds: a
    // player's "it stuttered" could not be checked from his log before (2026-11-25, the first online session).
    {
        using PaceClock = std::chrono::steady_clock;
        static PaceClock::time_point last = PaceClock::now(), since = last;
        static uint32_t frames = 0, slow = 0, very_slow = 0;
        static double worst = 0;
        PaceClock::time_point now = PaceClock::now();
        double ms = std::chrono::duration<double, std::milli>(now - last).count();
        last = now;
        frames++;
        worst = std::max(worst, ms);
        if (ms > 25.0) slow++;
        if (ms > 50.0) very_slow++;
        // (each long one by itself too, at the moment it happens: what else the log says around it is the cause)
        if (ms > 50.0 && very_slow <= 20 && g_frames_shown > 30) LOGI("pace: a frame took %.0f ms", ms);
        double span = std::chrono::duration<double>(now - since).count();
        if (span >= 10.0) {
            LOGI("pace: %u frames in %.1f s (%.1f a second), slowest %.0f ms, %u over 25 ms, %u over 50 ms", frames, span,
                 double(frames) / span, worst, slow, very_slow);
            since = now, frames = slow = very_slow = 0, worst = 0;
        }
    }
}
}  // namespace

const gpu::State& ForDrawSplit();
// the state a draw goes out with: as set, moved for a split-screen HUD (gpu::g_hud_split), squeezed for a 2D layer
// that keeps its shape (gpu::g_flat2d)
const gpu::State& ForDrawFlat();
// [local change, The Suffering: Ties That Bind] A view's rectangle (gpu::g_views; half 1 or 2) in a target of
// w x h, as a box of whole pixels. (Two views side by side come out as they always did: the left one from 0 to
// w / 2, the right one from there, all the rows.) Half 3, a view that is not in the frame: one pixel in the
// corner, which the picture's edge crop hides.
void ViewBox(int half, uint32_t w, uint32_t h, uint32_t& x0, uint32_t& y0, uint32_t& x1, uint32_t& y1) {
    if (half == 3) {
        x0 = y0 = 0, x1 = y1 = 1;
        return;
    }
    const float* r = gpu::g_views.rect[half == 2 ? 1 : 0];
    x0 = uint32_t(float(w) * r[0]), y0 = uint32_t(float(h) * r[1]);
    x1 = std::min(w, x0 + uint32_t(float(w) * r[2])), y1 = std::min(h, y0 + uint32_t(float(h) * r[3]));
}
// [local change, The Suffering: Ties That Bind] the draw's state, a letter moved for even spacing (LetterShift)
const gpu::State& ForDraw() {
    const gpu::State& s = ForDrawFlat();
    if (g_letter_dx == 0 && !gpu::g_clip_half) return s;
    static gpu::State t;
    t = s;
    t.screen_dx += g_letter_dx;
    if (int half = gpu::g_clip_half) {  // (gpu::g_clip_half: one view's share of a pass over the whole frame)
        uint32_t w = 640, h = 480;
        gpu::SurfaceSize(g_state.rt, w, h);
        uint32_t x0, y0, x1, y1;
        ViewBox(half, w, h, x0, y0, x1, y1);
        if (!t.scissor_count) {
            t.scissor_count = 1;
            t.scissors[0] = x0, t.scissors[1] = y0, t.scissors[2] = x1, t.scissors[3] = y1;
        } else {
            for (uint32_t i = 0; i < t.scissor_count && i < 8; i++) {
                t.scissors[i * 4 + 0] = std::clamp(t.scissors[i * 4 + 0], x0, x1);
                t.scissors[i * 4 + 1] = std::clamp(t.scissors[i * 4 + 1], y0, y1);
                t.scissors[i * 4 + 2] = std::clamp(t.scissors[i * 4 + 2], x0, x1);
                t.scissors[i * 4 + 3] = std::clamp(t.scissors[i * 4 + 3], y0, y1);
            }
        }
    }
    return t;
}
const gpu::State& ForDrawFlat() {
    const gpu::State& base = ForDrawSplit();
    if (!g_flat_draw) return base;
    static gpu::State f;
    f = base;
    const gpu::Flat2D& flat = gpu::g_flat2d;
    uint32_t w = 640, h = 480;
    gpu::SurfaceSize(g_state.rt, w, h);
    // the draw's positions go through x' = ax * x + bx, y' = ay * y + by
    float ax = flat.sx, bx = float(w) * 0.5f * (1 - flat.sx), ay = flat.sy, by = float(h) * 0.5f * (1 - flat.sy);
    bool in_half = false;
    if (flat.half && g_split && g_flat_big) {  // a picture for both: the whole frame, as without halves
        if (!flat.on) return base;
    } else if (flat.half && g_split) {  // into one view (the layer of a frame with a world: see ClassifyDraw)
        in_half = true;
        // the view's rectangle in the frame, and the layout squeezed in it (gpu::g_views: side by side, the left
        // or the right half; stacked, the upper or the lower)
        int v = flat.half == 2 ? 1 : 0;
        const float* r = gpu::g_views.rect[v];
        float hsx = gpu::g_views.sx[v], hsy = gpu::g_views.sy[v];
        float rx = float(w) * r[0], ry = float(h) * r[1], rw = float(w) * r[2], rh = float(h) * r[3];
        ax = r[2] * hsx;
        bx = rx + rw * 0.5f * (1 - hsx);
        ay = r[3] * hsy;
        bool top = g_flat_middle >= 0 && g_flat_middle < float(h) / 3, bottom = g_flat_middle > float(h) * 2 / 3;
        by = ry + (top ? 0.0f : bottom ? rh * (1 - hsy) : rh * 0.5f * (1 - hsy));
        if (g_flat_cover) ax = r[2], bx = rx, ay = r[3], by = ry;  // the whole picture onto the view
    } else if (!flat.on) {
        return base;
    }
    // the vertex programs' end: p += d, then p += (p - middle) * s
    float cx = float(w) * 0.5f, cy = float(h) * 0.5f;
    f.screen_sx = ax - 1;
    f.screen_sy = ay - 1;
    f.screen_dx = base.screen_dx + (bx + ax * cx - cx) / ax;
    f.screen_dy = base.screen_dy + (by + ay * cy - cy) / ay;
    for (uint32_t i = 0; i < f.scissor_count && i < 8; i++) {  // its clip rectangles go with it
        auto map = [](uint32_t v, uint32_t size, float a, float b_, bool up) {
            float r = a * float(v) + b_;
            return uint32_t(std::clamp(up ? std::ceil(r) : std::floor(r), 0.0f, float(size)));
        };
        f.scissors[i * 4 + 0] = map(f.scissors[i * 4 + 0], w, ax, bx, false);
        f.scissors[i * 4 + 1] = map(f.scissors[i * 4 + 1], h, ay, by, false);
        f.scissors[i * 4 + 2] = map(f.scissors[i * 4 + 2], w, ax, bx, true);
        f.scissors[i * 4 + 3] = map(f.scissors[i * 4 + 3], h, ay, by, true);
    }
    // [local change, The Suffering: Ties That Bind] A layer that goes into one half stays in it. The title lays a
    // piece out for a frame of its own and lets some slide in from beyond the frame's edge (the notice that names a
    // weapon comes in from the right): with two views side by side "beyond the edge" of the left view is the right
    // one, and one player's notice crossed the other player's picture on its way in. (Seen in the audit of
    // 2026-11-28, run audit_form_p1: "Shotgun" in Player 2's half while Player 1's notice slid in.)
    if (in_half) {
        uint32_t x0, y0, x1, y1;
        ViewBox(flat.half == 2 ? 2 : 1, w, h, x0, y0, x1, y1);
        if (!f.scissor_count) {
            f.scissor_count = 1;
            f.scissors[0] = x0, f.scissors[1] = y0, f.scissors[2] = x1, f.scissors[3] = y1;
        } else {
            for (uint32_t i = 0; i < f.scissor_count && i < 8; i++) {
                f.scissors[i * 4 + 0] = std::clamp(f.scissors[i * 4 + 0], x0, x1);
                f.scissors[i * 4 + 1] = std::clamp(f.scissors[i * 4 + 1], y0, y1);
                f.scissors[i * 4 + 2] = std::clamp(f.scissors[i * 4 + 2], x0, x1);
                f.scissors[i * 4 + 3] = std::clamp(f.scissors[i * 4 + 3], y0, y1);
            }
        }
    }
    return f;
}

// as set, or moved for a split-screen HUD (gpu::g_hud_split)
const gpu::State& ForDrawSplit() {
    const gpu::HudSplit& h = gpu::g_hud_split;
    // the HUD: drawn with the whole screen's viewport offset (centre 320, 240 plus the half pixel), where the world of
    // a split pass is centred on its half
    if (!h.on) return g_state;
    static gpu::State s;
    bool hud = std::fabs(g_state.vsc[59][0] - 321.f) < 0.6f && std::fabs(g_state.vsc[59][1] - 241.f) < 0.6f;
    if (!hud && (h.view_dx != 0 || h.view_dy != 0)) {
        s = g_state;
        s.screen_dx = h.view_dx;  // the moved view's draws, its own scissor already in the state
        s.screen_dy = h.view_dy;
        return s;
    }
    if (!hud) return g_state;
    s = g_state;
    s.screen_dx = h.dx;  // the HUD's programs place it in screen pixels, without the viewport offset
    s.screen_dy = h.dy;
    if (h.dx != 0 || h.dy != 0) s.rs[gpu::kRsZEnable] = 0;  // moved, it would test against the other half's depth
    s.scissor_count = 1;
    for (int i = 0; i < 4; i++) s.scissors[i] = h.scissor[i];
    return s;
}

HLE_STDCALL(D3DDevice_DrawVertices, 3) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Walk(Dev(kDevPush));  // a visibility test begun since the last draw counts this one
    SyncDeferred();
    uint32_t flat_stride = 0;
    const uint8_t* flat_vertices = StreamVertices(a[1], flat_stride);
    ClassifyDraw(flat_vertices, flat_stride, a[2]);
    g_state.variant = gpu::g_draw_variant ? gpu::g_draw_variant(ctx, g_state) : 0;  // [local change, The Suffering: Ties That Bind]
    g_state.force_image = gpu::g_draw_force_image, gpu::g_draw_force_image = 0;  // [local change]
    if (g_backend && !g_flat_skip && !g_letter_skip) g_backend->Draw(ForDraw(), a[0], a[1], a[2], nullptr);
    return 0;
}

HLE_STDCALL(D3DDevice_DrawIndexedVertices, 3) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Walk(Dev(kDevPush));
    SyncDeferred();
    const uint8_t* indices = a[2] ? static_cast<const uint8_t*>(HostPtr(a[2])) : nullptr;
    ClassifyDraw(nullptr, 0, 0);
    g_state.variant = gpu::g_draw_variant ? gpu::g_draw_variant(ctx, g_state) : 0;  // [local change, The Suffering: Ties That Bind]
    g_state.force_image = gpu::g_draw_force_image, gpu::g_draw_force_image = 0;  // [local change]
    if (g_backend) g_backend->Draw(ForDraw(), a[0], 0, a[1], indices);
    return 0;
}

// DrawVerticesUP(prim, count, vertices, stride): the vertices are copied to a ring the render thread reads, stream 0
// points there through a vertex buffer header for the draw. A half of the ring is written again once the draws
// that read it are done.
namespace {
constexpr uint32_t kUpRing = 4u << 20, kUpHalf = kUpRing / 2;
uint32_t g_up_ring = 0, g_up_pos = 0, g_up_header = 0, g_up_fence[2] = {};

uint32_t UpVertices(const void* src, uint32_t bytes) {
    if (!g_up_ring) {
        g_up_ring = mem::AllocContiguous(kUpRing, 0, 0xFFFFFFFF, 0x1000);
        g_up_header = mem::AllocSystem(20);
        std::memset(HostPtr(g_up_header), 0, 20);
        W32(g_up_header, 1);  // a vertex buffer, one reference
    }
    bytes = std::min(bytes, kUpHalf);
    uint32_t room = (bytes + 63) & ~63u;
    uint32_t pos = g_up_pos + room > kUpRing ? 0 : g_up_pos;
    uint32_t from = g_up_pos ? (g_up_pos - 1) / kUpHalf : 1, to = (pos + room - 1) / kUpHalf;
    if (to != from) {
        g_up_fence[from] = g_backend->Fence();
        g_backend->WaitFence(g_up_fence[to]);
    }
    std::memcpy(HostPtr(g_up_ring + pos), src, bytes);
    g_up_pos = pos + room;
    W32(g_up_header + 4, mem::PhysicalFromVirtual(g_up_ring + pos));
    return g_up_header;
}

void DrawUp(uint32_t prim, uint32_t count, const void* vertices, uint32_t stride) {
    if (!g_backend || !count || !stride) return;
    SyncDeferred();
    auto stream = g_state.streams[0];
    g_state.streams[0] = {UpVertices(vertices, count * stride), stride};
    ClassifyDraw(static_cast<const uint8_t*>(vertices), stride, count);
    if (!g_flat_skip && !g_letter_skip) g_backend->Draw(ForDraw(), prim, 0, count, nullptr);
    g_state.streams[0] = stream;
}

// bytes per vertex of the bound format: stream 0 of the FVF or of the shader's declaration
uint32_t VertexBytes() {
    if (g_state.vs_handle & 1) return g_state.vs ? g_state.vs->stream_stride[0] : 0;
    gpu::VertexShader fvf;
    gpu::FvfInputs(g_state.vs_handle, fvf);
    return fvf.stream_stride[0];
}

uint32_t g_push_begin = 0;
}  // namespace

// Begin/End immediate mode. Titles inline Begin and the vertex data calls, so their commands are read from the scratch buffer.
namespace d3d {
namespace {
uint32_t g_im_prim = 0, g_im_mask = 0;  // open primitive, slots it wrote
float g_im_attr[64];                    // 16 slots of x y z w
std::vector<float> g_im_vertices;       // every slot per vertex

// visibility tests: depth passing pixels are counted while enabled, a report gets the count since the clear,
// at a physical address in the first 16 MB
void ApplyVisibilityMethod(uint32_t m, uint32_t v) {
    constexpr uint32_t kReportAddressMask = 0xFFFFFF;
    if (m == gpu::kMCountEnable) g_state.simple[gpu::kMCountEnable >> 2] = v;
    if (!g_backend) return;
    if (m == gpu::kMClearReport) g_backend->ClearReport();
    if (m == gpu::kMGetReport) g_backend->GetReport(mem::VirtualFromPhysical(v & kReportAddressMask));
}

// draws the open primitive: the slots it wrote are FLOAT4 inputs of the bound program, or of the fixed pipeline
void EndPrimitive() {
    struct Made {
        std::shared_ptr<gpu::VertexShader> from, vs;
    };
    // the render thread tells shaders apart by pointer: one object per program and slot set, the program kept alive
    static std::map<std::pair<gpu::VertexShader*, uint32_t>, Made> made;
    static std::vector<float> packed;
    uint32_t prim = g_im_prim, count = uint32_t(g_im_vertices.size() / 64), handle = g_state.vs_handle;
    g_im_prim = 0;
    if (!prim || !count) return;
    if (!(handle & 1) && (handle & 0xE) == 4) LOG_FIRST(1, "d3d: pretransformed immediate mode vertices are not supported");
    auto bound = g_state.vs, from = handle & 1 ? bound : nullptr;
    Made& m = made[{from.get(), g_im_mask}];
    if (!m.vs) {
        m.from = from;
        m.vs = std::make_shared<gpu::VertexShader>();
        if (from) {
            m.vs->program = from->program;
            m.vs->program_type = from->program_type;
        }
        for (uint32_t s = 0; s < 16; s++)
            if (g_im_mask >> s & 1) {
                m.vs->inputs[s] = {0, m.vs->stream_stride[0], 0x42};
                m.vs->stream_stride[0] += 16;
            }
    }
    packed.clear();
    for (uint32_t v = 0; v < count; v++)
        for (uint32_t s = 0; s < 16; s++)
            if (g_im_mask >> s & 1) packed.insert(packed.end(), &g_im_vertices[v * 64 + s * 4], &g_im_vertices[v * 64 + s * 4] + 4);
    g_state.vs = m.vs;
    g_state.vs_handle = handle | 1;
    DrawUp(prim, count, packed.data(), m.vs->stream_stride[0]);
    g_state.vs = bound;
    g_state.vs_handle = handle;
}

// a begin/end or vertex data method opens, feeds or draws the immediate primitive; false for any other method
bool ApplyImmediate(uint32_t m, uint32_t v) {
    float f;
    float* a = g_im_attr;
    bool last = true;  // the slot's last component
    std::memcpy(&f, &v, 4);
    if (m == 0x17FC) {  // begin/end, 0 ends
        if (v) {
            g_im_prim = v;
            g_im_mask = 0;
            g_im_vertices.clear();
        } else {
            EndPrimitive();
        }
        return true;
    } else if (m >= 0x1880 && m < 0x1900) {  // 2 floats, z = 0 and w = 1
        a += (m - 0x1880) / 8 * 4;
        last = (m - 0x1880) / 4 & 1;
        a[last] = f;
        a[2] = 0;
        a[3] = 1;
    } else if (m >= 0x1940 && m < 0x1980) {  // 4 bytes
        a += (m - 0x1940) / 4 * 4;
        for (int c = 0; c < 4; c++) a[c] = (v >> c * 8 & 0xFF) / 255.0f;
    } else if (m >= 0x1A00 && m < 0x1B00) {  // 4 floats
        a += (m - 0x1A00) / 16 * 4;
        last = ((m - 0x1A00) / 4 & 3) == 3;
        a[(m - 0x1A00) / 4 & 3] = f;
    } else if (m >= 0x1500 && m < 0x150C) {  // position, 3 floats and w = 1
        last = m == 0x1508;
        a[(m - 0x1500) / 4] = f;
        a[3] = 1;
    } else if (m >= 0x1518 && m < 0x1528) {  // position, 4 floats
        last = m == 0x1524;
        a[(m - 0x1518) / 4] = f;
    } else {
        return false;
    }
    if (!g_im_prim) return true;
    g_im_mask |= 1u << (a - g_im_attr) / 4;
    if (a == g_im_attr && last) g_im_vertices.insert(g_im_vertices.end(), g_im_attr, g_im_attr + 64);
    return true;
}

// Vertex constants a title pushes itself (007 does a skinned mesh's ambient and material colour so): a load
// register, then four dwords per register from it on
constexpr uint32_t kConstantLoad = 0x1EA4;
constexpr uint32_t kConstantData = 0x0B80;
constexpr uint32_t kConstantDataEnd = 0x0C00;
constexpr uint32_t kConstantRegisters = 192;
uint32_t g_constant_register = 0;
uint32_t g_constant_component = 0;

// a constant load or data method updates the vertex constants; false for any other method
bool ApplyConstant(uint32_t m, uint32_t v) {
    if (m == kConstantLoad) {
        g_constant_register = v;
        g_constant_component = 0;
        return true;
    }
    if (m < kConstantData || m >= kConstantDataEnd) return false;
    if (g_constant_register < kConstantRegisters) {
        std::memcpy(&g_state.vsc[g_constant_register][g_constant_component], &v, 4);
    }
    if (++g_constant_component == 4) {
        g_constant_component = 0;
        g_constant_register++;
    }
    return true;
}

// reads the commands pushed since the last call: vertex data between a begin and an end is drawn, visibility tests
// are run, constants are stored, the rest is skipped
void Walk(uint32_t end) {
    if (!g_walk || end < g_walk || end > g_scratch_push + g_scratch_size) return;
    for (uint32_t p = g_walk; p + 4 <= end;) {
        // count in bits 18 to 28, bit 30 keeps the method for every value
        uint32_t head = R32(p), method = head & 0x1FFC, n = (head >> 18) & 0x7FF;
        p += 4;
        if ((head & 0xA0030003) || n * 4 > end - p) break;  // anything but a method header
        for (uint32_t i = 0; i < n; i++, p += 4) {
            uint32_t m = head & 0x40000000 ? method : method + i * 4;
            uint32_t v = R32(p);
            ApplyVisibilityMethod(m, v);
            if (!ApplyConstant(m, v)) ApplyImmediate(m, v);
        }
    }
    g_walk = end;
}
}  // namespace
}  // namespace d3d

HLE_STDCALL(D3DDevice_DrawVerticesUP, 4) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Walk(Dev(kDevPush));
    DrawUp(a[0], a[1], HostPtr(a[2]), a[3]);
    return 0;
}

// BeginPush(dwords) hands out room for raw hardware commands, EndPush(end) runs what the title wrote there:
// a primitive between two begin/end writes with its vertices inline or as vertex data, other methods as simple states.
HLE_STDCALL(D3DDevice_BeginPush, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    g_push_begin = ScratchPush(a[0] * 4);
    return g_push_begin;
}

// a primitive whose vertices came as an inline array, in the bound vertex format
static void DrawInline(uint32_t prim, const std::vector<uint32_t>& vertices) {
    if (vertices.empty()) return;
    uint32_t stride = VertexBytes();
    uint32_t bytes = uint32_t(vertices.size()) * 4;
    if (stride && bytes % stride == 0) DrawUp(prim, bytes / stride, vertices.data(), stride);
    else LOG_FIRST(8, "d3d: EndPush primitive %u dropped, %u bytes of vertices of %u", prim, bytes, stride);
}

static void RunCommands(uint32_t begin, uint32_t end) {
    constexpr uint32_t kBeginEnd = 0x17FC, kInlineArray = 0x1818;
    // vertex array offsets and formats, then index elements and draw arrays up to the inline array
    constexpr uint32_t kArrayOffsets = 0x1720, kArrayFormatsEnd = 0x17A0, kArrayDraws = 0x1800;
    static std::vector<uint32_t> vertices;
    uint32_t prim = 0;
    for (uint32_t p = begin; begin && p + 4 <= end;) {
        // count in bits 18 to 28, bit 30 keeps the method for every value
        uint32_t head = R32(p), method = head & 0x1FFC, n = (head >> 18) & 0x7FF;
        p += 4;
        if ((head & 0xA0030003) || n * 4 > end - p) {  // anything but a method header
            LOG_FIRST(8, "d3d: pushed commands stop at %08X, %u bytes before the end", head, end - p);
            break;
        }
        for (uint32_t i = 0; i < n; i++, p += 4) {
            uint32_t m = head & 0x40000000 ? method : method + i * 4, v = R32(p);
            ApplyVisibilityMethod(m, v);
            if (m == kInlineArray) {
                if (prim) vertices.push_back(v);
            } else if (m == kBeginEnd) {
                if (!v && prim) DrawInline(prim, vertices);
                prim = v;
                vertices.clear();
                ApplyImmediate(m, v);
            } else if ((m >= kArrayOffsets && m < kArrayFormatsEnd) || (m >= kArrayDraws && m < kInlineArray)) {
                LOG_FIRST(16, "d3d: pushed commands draw from vertex arrays (method %04X), which is not run", m);
            } else if (!ApplyConstant(m, v) && !ApplyImmediate(m, v) && m >> 2 < g_state.simple.size()) {
                g_state.simple[m >> 2] = v;
            }
        }
    }
}

HLE_STDCALL(D3DDevice_EndPush, 1) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    RunCommands(g_push_begin, a[0]);
    g_push_begin = 0;
    ScratchPush();
    return a[0];
}

// (push buffer, fixup): its commands run as EndPush runs a title's, after the ones pushed before it. D3DPushBuffer is
// Common, Data, Lock, Size; the library runs Size less its last dword.
HLE_STDCALL(D3DDevice_RunPushBuffer, 2) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t data = R32(a[0] + 4), size = R32(a[0] + 12);
    LOG_FIRST(8, "d3d: RunPushBuffer %08X, %u bytes, first command %08X", data, size, size ? R32(data) : 0);
    if (a[1]) LOG_FIRST(1, "d3d: RunPushBuffer fixups are not applied");
    Walk(Dev(kDevPush));
    if (size >= 4) RunCommands(data, data + size - 4);
    return 0;
}

// frame buffer compression tiles are the console's memory controller's business
HLE_STDCALL(D3DDevice_SetTile, 2) { return 0; }

// D3DTILE: flags, memory, size, pitch, z start tag, z offset
constexpr uint32_t kTileMemory = 4;
constexpr uint32_t kTileSize = 8;
constexpr uint32_t kTilePitch = 12;
constexpr uint32_t kTileBytes = 24;
// tiles the library's CreateDevice sets
constexpr uint32_t kBackBufferTile = 0;
constexpr uint32_t kDepthTile = 1;
// surface header fields
constexpr uint32_t kSurfaceData = 4;
constexpr uint32_t kSurfaceSize = 16;

// (index, tile): the frame buffer memory a title wraps in its own textures, as 007 does for a depth texture
HLE_STDCALL(D3DDevice_GetTile, 2) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t tile = a[1];
    std::memset(HostPtr(tile), 0, kTileBytes);
    uint32_t surface = 0;
    if (a[0] == kBackBufferTile) surface = g_buffers[1];
    if (a[0] == kDepthTile) surface = g_depth;
    if (!surface) return 0;
    uint32_t size = R32(surface + kSurfaceSize);
    uint32_t pitch = ((size >> 24 & 0xFF) + 1) * 64;
    uint32_t height = (size >> 12 & 0xFFF) + 1;
    W32(tile + kTileMemory, mem::VirtualFromPhysical(R32(surface + kSurfaceData)));
    W32(tile + kTileSize, pitch * height);
    W32(tile + kTilePitch, pitch);
    return 0;
}

// the library's Begin pushes the start of the primitive, here it is opened
HLE_STDCALL(D3DDevice_Begin, 1) {
    XDK_REQUIRE("d3d", XDK_KEY(CDevice_Flags));
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Walk(Dev(kDevPush));
    g_im_prim = a[0];
    g_im_mask = 0;
    g_im_vertices.clear();
    SetDev(XDK_CDevice_Flags, Dev(XDK_CDevice_Flags) | 0x800);
    return 0;
}
// the library's End pushes the end of the primitive, here it is drawn
HLE_STDCALL(D3DDevice_End, 0) {
    XDK_REQUIRE("d3d", XDK_KEY(CDevice_Flags));
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Walk(Dev(kDevPush));
    EndPrimitive();
    SetDev(XDK_CDevice_Flags, Dev(XDK_CDevice_Flags) & ~0x1800u);
    return 0;
}

// [local change, The Suffering: Ties That Bind]
void gpu::SnapshotForStream() { d3d::SnapshotRenderTarget(); }

// [local change, The Suffering: Ties That Bind] even letter spacing, for the title (see LetterPlanNow)
void gpu::LetterBegin() { LetterBeginNow(); }
void gpu::LetterPlan() { LetterPlanNow(); }
