// Clean-room binary command-record wire format for ShiftUi4FixedFuncCommandStream::command_bytes (ABI v27 / Stream v1).
// Every record starts with an 8-byte ShiftUi4CmdHeader followed by fixed fields and optional variable payload bytes.
#pragma once

#include <stdint.h>

#include "shift/forzatech_ui4_stream_api.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SHIFT_UI4_MAX_LIGHTS 8u
#define SHIFT_UI4_MAX_STAGES 8u
#define SHIFT_UI4_MAX_UPLOAD_DIM 2048u

// Bitmask for ShiftUi4CmdBeginPass::clear_flags.
#define SHIFT_UI4_CLEAR_COLOR (1u << 0)
#define SHIFT_UI4_CLEAR_DEPTH (1u << 1)
#define SHIFT_UI4_CLEAR_STENCIL (1u << 2)

// Bitmask for ShiftUi4CmdDrawFfMesh::flags.
#define SHIFT_UI4_FF_FLAG_BIG_PANE01 (1u << 0)
#define SHIFT_UI4_FF_FLAG_INDEX32 (1u << 1)
#define SHIFT_UI4_FF_FLAG_GAMMA2_ENCODE (1u << 2)
#define SHIFT_UI4_FF_FLAG_FM3_PIXEL_SNAP (1u << 3)
#define SHIFT_UI4_FF_FLAG_OVERRIDE_PASS_MODES (1u << 4)

// D3D9 primitive types matching ShiftUi4CmdDrawFfMesh::prim_type.
typedef enum ShiftUi4PrimType {
  SHIFT_UI4_PRIM_POINTLIST = 1,
  SHIFT_UI4_PRIM_LINELIST = 2,
  SHIFT_UI4_PRIM_LINESTRIP = 3,
  SHIFT_UI4_PRIM_TRIANGLELIST = 4,
  SHIFT_UI4_PRIM_TRIANGLESTRIP = 5,
  SHIFT_UI4_PRIM_TRIANGLEFAN = 6,
} ShiftUi4PrimType;

typedef struct ShiftUi4CmdHeader {
  uint32_t opcode;       // ShiftUi4CmdOpcode (1..8)
  uint32_t total_bytes;  // Total byte length of this record including header (4-byte aligned)
} ShiftUi4CmdHeader;

// Opcode 1: SHIFT_UI4_CMD_BEGIN_PASS
typedef struct ShiftUi4CmdBeginPass {
  ShiftUi4CmdHeader hdr;
  uint64_t rt_target_id;          // 0 = active swapchain/main target; nonzero = pooled offscreen RTT handle
  uint32_t rt_width;              // Explicit RTT width (e.g. 512 for FM3 DigitalGaugeTexture)
  uint32_t rt_height;             // Explicit RTT height (e.g. 288 for FM3 DigitalGaugeTexture)
  uint32_t clear_flags;           // SHIFT_UI4_CLEAR_* bitmask
  uint32_t clear_argb;            // 0xAARRGGBB clear color
  uint8_t ortho_half_pixel_mode;  // 0 = D3D9 half-pixel exact (oracle), 1 = native scaling
  uint8_t gamma2_encode;          // 1 = FH1/FH2 sqrt(abs(...)) + sRGB decode, 0 = FM3 linear/gamma-space
  uint8_t fm3_pixel_snap;         // 1 = FM3 VS viewportSize pixel-snap (#363)
  uint8_t pass_mode;              // 0 = main UI4 pass, 1 = FM3 passMode==1 DigitalGauge RTT
} ShiftUi4CmdBeginPass;

// Opcode 2: SHIFT_UI4_CMD_END_PASS
typedef struct ShiftUi4CmdEndPass {
  ShiftUi4CmdHeader hdr;
  uint64_t rt_target_id;
} ShiftUi4CmdEndPass;

// Opcode 3: SHIFT_UI4_CMD_DRAW_FF_MESH
// Variable payload immediately following this header:
//   1. ShiftUi4FixedFuncLight lights[light_count]
//   2. ShiftUi4TexStageState stages[stage_count] (stages[s].tex.vfs_path is ignored if stage_path_bytes[s] > 0)
//   3. uint32_t stage_path_bytes[stage_count] + concatenated UTF-8 VFS paths (4-byte padded)
//   4. vertex_count * vertex_stride vertex bytes (32B: float pos[3], float norm[3], float uv[2])
//   5. index_count * (INDEX32 ? 4 : 2) index bytes (when index_count > 0)
typedef struct ShiftUi4CmdDrawFfMesh {
  ShiftUi4CmdHeader hdr;
  float world[16];
  float view[16];
  float proj[16];
  ShiftUi4FixedFuncMaterial material;
  ShiftUi4RenderState rs;
  uint32_t light_count;
  uint32_t stage_count;
  uint32_t prim_type;
  int32_t base_vertex;
  uint32_t start_index;
  uint32_t prim_count;
  uint32_t vertex_count;
  uint32_t index_count;
  uint32_t vertex_stride;  // 32 bytes (POS3+NORM3+UV2)
  uint32_t flags;          // SHIFT_UI4_FF_FLAG_*
  float big_pane_u0;       // BigPane01 local X scale/shift crop parameter
  uint32_t reserved;
} ShiftUi4CmdDrawFfMesh;

// Opcode 4: SHIFT_UI4_CMD_DRAW_TEXT
// Variable payload immediately following this header:
//   1. char font_name[font_name_bytes] (UTF-8, padded to 4 bytes)
//   2. uint16_t utf16_text[utf16_chars] (little-endian UTF-16 code units, padded to 4 bytes)
typedef struct ShiftUi4CmdDrawText {
  ShiftUi4CmdHeader hdr;
  float world[16];
  float view[16];
  float proj[16];
  ShiftUi4RenderState rs;
  ShiftUi4TextEffects effects;
  uint32_t font_style_id;
  int32_t box_w;
  int32_t box_h;
  float explicit_w;
  float explicit_h;
  uint32_t box_mode;
  uint32_t horz_align;
  uint32_t vert_align;
  float size_px;
  float tracking;
  float leading;
  float scroll_h;
  float scroll_v;
  uint32_t color_argb;
  int32_t xy_offset[2];
  uint32_t font_name_bytes;
  uint32_t utf16_chars;
} ShiftUi4CmdDrawText;

// Opcode 5: SHIFT_UI4_CMD_DRAW_OVERLAY
// Variable payload immediately following this header:
//   1. char tex_path[tex_path_bytes] (UTF-8, padded to 4 bytes)
//   2. vertex_count * vertex_stride vertex bytes:
//      - 32 bytes (FH1/FH2): float pos[3], uint32_t argb, float uv[2], uint32_t pad[2]
//      - 16 bytes (FM3):     float pos[3], uint32_t argb
typedef struct ShiftUi4CmdDrawOverlay {
  ShiftUi4CmdHeader hdr;
  uint32_t prim_type;  // 0=line, 1=quad, 2=circle, 3=rounded_line, 4=line_strip
  uint32_t vertex_count;
  uint32_t vertex_stride;  // 32 (FH1/FH2) or 16 (FM3)
  uint32_t tex_path_bytes;
  float transform[16];
  float transform_wit[12];
  float uv_scale[2];
  float uv_offset[2];
  float diffuse_color[4];
  float diffuse_color_weight;
  float texture_weight;
  float override_tex_alpha;
  float override_tex_alpha_weight;
  float ambient_color[4];
  float global_alpha;
  uint32_t reserved[3];
  ShiftUi4TextureRef tex;
  ShiftUi4RenderState rs;
} ShiftUi4CmdDrawOverlay;

// Opcode 6: SHIFT_UI4_CMD_CUSTOM_MAP
typedef struct ShiftUi4CmdCustomMap {
  ShiftUi4CmdHeader hdr;
  float viewport[4];  // x, y, w, h
  uint32_t map_id;
  uint32_t profile_id;
  float alpha;
  uint32_t reserved;
  ShiftUi4RenderState rs;
} ShiftUi4CmdCustomMap;

// Opcode 7: SHIFT_UI4_CMD_CUSTOM_MOVIE
typedef struct ShiftUi4CmdCustomMovie {
  ShiftUi4CmdHeader hdr;
  uint64_t movie_id;
  float rect[4];  // x, y, w, h
  float alpha;
  uint32_t reserved;
  ShiftUi4RenderState rs;
} ShiftUi4CmdCustomMovie;

// Opcode 8: SHIFT_UI4_CMD_CUSTOM_PRESENT
typedef struct ShiftUi4CmdCustomPresent {
  ShiftUi4CmdHeader hdr;
  uint64_t view_id;
  float rect[4];  // x, y, w, h
  float alpha;
  uint32_t reserved;
  ShiftUi4RenderState rs;
} ShiftUi4CmdCustomPresent;

// Optional trailing Wave P2-3 extension payloads appended immediately after opcodes 6/7/8
// when hdr.total_bytes >= sizeof(ShiftUi4CmdCustom*) + sizeof(ShiftUi4Custom*Ext).
// Backward-compatible with 96-byte v1 records (zero ABI bump, Render ABI v27 / stream ABI v1).
typedef struct ShiftUi4CustomMapExt {
  uint64_t rtt_stable_id;   // Guest CTexture* for kind=6 map RT (e.g. 0x2e09b3c0).
  uint8_t use_material_vp;  // 1 = snap viewport down to multiples of 8 px & render to RTT; 0 = inline map.
  uint8_t reserved[3];
  float viewport[6];    // x, y, w, h, min_z, max_z
  float view[16];       // CMapCamera View
  float proj[16];       // CMapCamera Proj
  float view_proj[16];  // CMapCamera ViewProj
  float focus_xyz[3];   // CMapCamera focus XYZ
  float heading_rad;    // CMapCamera heading (rad)
} ShiftUi4CustomMapExt;

typedef struct ShiftUi4CustomMovieExt {
  uint64_t tex_stable_id;  // Guest CTexture* for kind=5 movie_yuv binding.
  char vfs_path[128];      // Retail WMV9 VFS path (e.g. media/ui/videos/...).
  float grade[7];          // VIDEOALPHA, VIDEOSATURATION, VIDEOBIAS[3], VIDEOBRIGHTNESS, VIDEOCONTRAST.
  uint8_t loop;
  uint8_t autoplay;
  uint8_t playing;
  uint8_t reserved;
} ShiftUi4CustomMovieExt;

// Optional backward-compatible trailing sync payload appended immediately after ShiftUi4CustomMovieExt
// when hdr.total_bytes >= sizeof(ShiftUi4CmdCustomMovie) + sizeof(ShiftUi4CustomMovieExt) + sizeof(this).
typedef struct ShiftUi4CustomMovieSyncExt {
  uint32_t guest_frame_index;  // Guest CWMVMovie::rendered_frame_count (tex_va + 156); 0 = unknown.
  float guest_pts_sec;         // Explicit guest PTS in seconds (< 0 = derive from guest_frame_index / fps).
} ShiftUi4CustomMovieSyncExt;

typedef struct ShiftUi4CustomPresentExt {
  uint64_t target_rtt_id;  // Guest target CTexture* (kind=2/3/4).
  uint64_t mask_tex_id;    // Optional alpha-mask CTexture*.
  uint32_t lighting_preset_id;
  uint32_t target_w;  // e.g. 288 (UIThumbnail) or 608 (UIThumBig)
  uint32_t target_h;  // e.g. 160 (UIThumbnail) or 288 (UIThumBig)
  uint8_t rotate_90;
  uint8_t is_rtt;
  uint8_t reserved[2];
  float camera_mat[16];
  float fov;
  float near_z;
  float far_z;
  float viewport[6];
} ShiftUi4CustomPresentExt;

// Opcode 9: SHIFT_UI4_CMD_UPLOAD_RGBA_TEX (alias SHIFT_UI4_OP_UPLOAD_RGBA_TEX, Wave P2-3D, zero ABI bump).
// Uploads raw RGBA8 pixels into the executor's per-slot ring under stable_id for SHIFT_UI4_TEX_RAW_RGBA (kind=7).
// Variable payload immediately following this 24-byte header: width * height * 4 RGBA8 bytes (4-byte padded).
typedef struct ShiftUi4CmdUploadRgbaTex {
  ShiftUi4CmdHeader hdr;  // opcode = 9, total_bytes >= 24 + width * height * 4
  uint64_t stable_id;     // Guest CTexture* key bound by subsequent kind=7 draws (nonzero)
  uint16_t width;         // 1..SHIFT_UI4_MAX_UPLOAD_DIM
  uint16_t height;        // 1..SHIFT_UI4_MAX_UPLOAD_DIM
  uint8_t is_srgb;        // 1 = Xenos PWL sRGB decode on gamma2 passes; 0 = linear
  uint8_t pad[3];         // Reserved, must be 0
} ShiftUi4CmdUploadRgbaTex;

// Opcode 10: SHIFT_UI4_CMD_CLEAR_DEPTH (alias SHIFT_UI4_OP_CLEAR_DEPTH, Wave P2-5C, zero ABI bump).
// In-pass depth (and optional stencil) clear matching CFixedFunctionRendererX360::ClearZBuffer.
typedef struct ShiftUi4CmdClearDepth {
  ShiftUi4CmdHeader hdr;  // [0..7]   opcode = 10, total_bytes = 16
  float depth_value;      // [8..11]  0.0f (FM3 Reverse-Z) or 1.0f
  uint8_t clear_stencil;  // [12]     1 = also clear stencil to stencil_value
  uint8_t stencil_value;  // [13]     0
  uint8_t pad[2];         // [14..15] 0
} ShiftUi4CmdClearDepth;

// Tightly packed 24-byte vertex matching guest CMapMesh VB layout (Render ABI v29).
// rgba_u32 is unpacked R=bits[0..7], G=bits[8..15], B=bits[16..23], A=bits[24..31] (VK_FORMAT_R8G8B8A8_UNORM).
typedef struct ShiftUi4MapVertex {
  float pos[3];
  float uv[2];
  uint32_t rgba_u32;
} ShiftUi4MapVertex;

// Opcode 11: SHIFT_UI4_CMD_MAP_PASS_BEGIN (Render ABI v29).
// Opens a guest-authoritative CMapRenderer pass targeting pooled RTT rtt_stable_id.
typedef struct ShiftUi4CmdMapPassBegin {
  ShiftUi4CmdHeader hdr;   // opcode = 11
  uint64_t rtt_stable_id;  // Guest CTexture* bound later by kind=6 DRAW_FF_MESH
  uint32_t width;          // Full RTT width (e.g. 1280 for embedded minimap RTT, 0 -> canvas_w)
  uint32_t height;         // Full RTT height (e.g. 720 for embedded minimap RTT, 0 -> canvas_h)
  uint32_t clear_argb;     // 0xAARRGGBB clear color (0x00000000 for minimap RTT)
  uint8_t use_rtt;         // 1 = minimap sub-viewport RTT, 0 = full-screen World Map
  uint8_t pad[3];
  float viewport[6];    // x, y, w, h, min_z, max_z
  float view_proj[16];  // Row-major CMapCamera::ViewProj (camera+272)
} ShiftUi4CmdMapPassBegin;

// Opcode 12: SHIFT_UI4_CMD_MAP_DRAW (Render ABI v29).
// Variable payload immediately following this header (4-byte aligned segments):
//   1. char tex_path[tex_path_bytes] (UTF-8, padded to 4 bytes)
//   2. ShiftUi4MapVertex vertices[vertex_count]
//   3. uint16_t indices[index_count] (padded to 4 bytes)
typedef struct ShiftUi4CmdMapDraw {
  ShiftUi4CmdHeader hdr;  // opcode = 12
  uint8_t shader_mode;    // 0=road_fade, 1=road_solid, 2=icon_quad
  uint8_t blend_mode;     // 0=0x01610706, 1=0x01600706, 2=0x01610100, 3=0x01600100
  uint8_t pad[2];
  float chunk_alpha;  // c0.x = ctx.alpha * chunk.alpha
  uint32_t vertex_count;
  uint32_t index_count;
  uint32_t tex_path_bytes;
  ShiftUi4TextureRef tex;
} ShiftUi4CmdMapDraw;

// Opcode 13: SHIFT_UI4_CMD_MAP_PASS_END (Render ABI v29).
typedef struct ShiftUi4CmdMapPassEnd {
  ShiftUi4CmdHeader hdr;  // opcode = 13, total_bytes = 16
  uint64_t rtt_stable_id;
} ShiftUi4CmdMapPassEnd;

#ifdef __cplusplus
}
#endif
