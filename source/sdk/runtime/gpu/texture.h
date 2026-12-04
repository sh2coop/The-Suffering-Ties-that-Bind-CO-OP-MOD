#pragma once
#include <cstdint>
#include <vector>

#include "gpu/state.h"

namespace gpu {

// What the renderer uploads a console texture format as
enum class Host : uint8_t { BGRA8, BC1, BC2, BC3, R32F, R16Unorm, None };

struct FormatInfo {
    const char* name;
    uint8_t bits;      // per texel, 4 or 8 bytes per block for the DXT formats
    bool swizzled;     // Morton order in memory
    bool compressed;   // 4x4 blocks
    bool depth;
    Host host;
};

const FormatInfo& Format(uint32_t xbox_format);

// a D3DPixelContainer decoded
struct TextureDesc {
    uint32_t data = 0;  // guest virtual address of level 0
    uint32_t format = 0;
    uint32_t width = 1, height = 1, depth = 1, levels = 1;
    uint32_t pitch = 0;  // linear formats only
    bool cube = false;
    bool linear = false;
};

bool Describe(uint32_t header, TextureDesc& out);
bool DescribeSurface(const Surface& s, TextureDesc& out);
uint32_t LevelSize(const TextureDesc& d, uint32_t level);
uint32_t LevelOffset(const TextureDesc& d, uint32_t level);
uint32_t FaceSize(const TextureDesc& d);  // cube face stride
uint32_t TotalSize(const TextureDesc& d);

// converts one level (one face) from guest memory into what Host describes, rows tightly packed
void DecodeLevel(const TextureDesc& d, uint32_t level, uint32_t face, const uint8_t* guest, const uint32_t* palette,
                 std::vector<uint8_t>& out, uint32_t& row_pitch);

// [local change, The Suffering: Ties That Bind] each movie picture once decoded (BGRA rows of w pixels, the
// picture in the top left): the game may change it (src/game/menuart.cpp, the main menu's background)
extern void (*g_movie_picture)(uint8_t* bgra, uint32_t w, uint32_t h);

// [local change, The Suffering: Ties That Bind] A surface's format and size in one number (never 0): what the title
// is locking, for a read-back to know whether it is still the surface the render target was made for (Backend::Sync)
inline uint32_t SurfaceKey(uint32_t format, uint32_t width, uint32_t height) {
    return 0x80000000u | (format & 0x7F) | ((width - 1) & 0xFFF) << 7 | ((height - 1) & 0xFFF) << 19;
}

// [local change, The Suffering: Ties That Bind] BGRA pixels (rows of width * 4 bytes, src_pitch apart) into a colour
// surface's own memory: in its own format (32 bit, 565, 1555 or 4444) and its own order (plain rows at its pitch, or
// Morton order), and not a byte beyond what the surface has. What a read-back of a render target leaves in the
// title's memory. False for a format this does not write: nothing is written then.
bool EncodeSurface(const TextureDesc& d, const uint8_t* bgra, uint32_t src_pitch, uint8_t* guest);

uint32_t LinearColorFormat(uint32_t fmt);
uint32_t LinearDepthFormat(uint32_t fmt);
void SurfaceSize(const Surface& s, uint32_t& w, uint32_t& h);

// CopyRects done in guest memory, false when the formats do not allow it
bool CopySurfaceMemory(const Surface& src, const Surface& dst, uint32_t count, uint32_t rects, uint32_t points);

// the title locked a resource, the next bind re-uploads it
void MarkDirty(uint32_t resource);
uint64_t DirtyEpoch(uint32_t data_va);

// vertex declarations and pixel shader constant routing, both follow the XDK's definitions
void ParseDeclaration(VertexShader& vs);
// SetPixelShaderConstant: the stages of the current shader mapped to these registers take the values
void ApplyPixelConstants(State& s, uint32_t first, uint32_t count);
uint32_t PackColor(const std::array<float, 4>& c);

}  // namespace gpu
