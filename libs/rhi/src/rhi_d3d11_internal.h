// Internal DirectX 11 RHI structures shared across rhi_d3d11_device.cpp,
// rhi_d3d11_cmd.cpp, and rhi_d3d11_rt.cpp. Never exposed outside libs/rhi/src/.
//
// D3D11 FL 11_0 backend notes (GTX 570 / Fermi target):
//   - Single immediate context; AsyncCompute and Transfer queues fall back to it.
//   - No mesh shaders, no ray tracing, no bindless beyond 128 SRV slots (SM 5.0).
//   - No timeline semaphores in hardware; emulated with CPU counters + event queries.
//   - No DrawIndexedInstancedIndirectCount; the engine zero-fills the indirect
//     arg buffer when caps().indirect_count is false (same fallback as MoltenVK),
//     and this backend issues max_draw_count indirect draws instead.
//   - HLSL authored for SM 6.6 is rewritten at compile time for SM 5.0:
//     register spaces are stripped/remapped, push constants (b0, space15) move
//     to a free b-slot, and UAV registers >= u8 move to free u-slots < 8.
//     The per-pipeline register remap is stored in PipelineEntry and honoured
//     by bind_group() so binding numbers stay consistent with the shader.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <d3d11.h>
#include <d3d11_1.h>
#include <d3d11_3.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <dxgi1_3.h>
#include <dxgi1_4.h>
#include <dxgi1_5.h>
#include <wrl/client.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "rhi/rhi.h"

namespace shift::rhi::d3d11 {

using Microsoft::WRL::ComPtr;

// D3D11 FL 11_0 hard limits (SM 5.0, D3D11.0).
inline constexpr uint32_t kD3D11MaxSrvSlots = 128;   // t0..t127 per shader stage
inline constexpr uint32_t kD3D11MaxCbSlots = 14;    // b0..b13 per shader stage
inline constexpr uint32_t kD3D11MaxUavSlots = 8;    // u0..u7 (CS/PS)
inline constexpr uint32_t kD3D11MaxSamplerSlots = 16;  // s0..s15 per shader stage
// Bindless table size this backend can actually honour (SM 5.0 SRV limit).
inline constexpr uint32_t kD3D11MaxBindlessTextures = 128;
// Mip cap (kept deliberately light). Measured baseline, Seth 2026-12-08:
// shift-engine on the RX 5700 XT, Vulkan 1.3, build d0d2ec44 Release, 60 FPS
// at 864x540 render (51 percent, upscaled to 1680x1050), uses only 1.49 GB
// VRAM. The GTX 570 has about 1.25 GB, so only roughly 0.25 GB needs
// shaving. On <= 1.5 GiB cards skip exactly this many top mip levels for
// large sampled textures at upload time (same idea as the GTA 6 mip cap).
// A slightly lower render scale is the fallback if the cap is not enough.
inline constexpr uint32_t kD3D11MipCapSkipSmallVram = 1;
inline constexpr uint64_t kD3D11SmallVramThreshold = 1536ull << 20;

// -----------------------------------------------------------------------------
// Resource pool entries
// -----------------------------------------------------------------------------
struct BufferViewCache {
  uint64_t offset = 0;
  uint64_t range = UINT64_MAX;
  ComPtr<ID3D11ShaderResourceView> srv;
  ComPtr<ID3D11UnorderedAccessView> uav;
};

struct BufferEntry {
  ComPtr<ID3D11Buffer> buffer;
  uint64_t size = 0;            // logical size requested by caller
  uint64_t allocated_size = 0;  // aligned size allocated in D3D11
  BufferUsage usage = BufferUsage::None;
  MemoryHint memory = MemoryHint::GpuOnly;
  D3D11_USAGE d3d_usage = D3D11_USAGE_DEFAULT;
  bool allow_uav = false;
  bool fixed_state = false;  // UPLOAD (DYNAMIC) or READBACK (STAGING)
  void* persistent_map = nullptr;
  // True when persistent_map points at cpu_shadow (not a live Map) and the
  // contents are published with UpdateSubresource in submit(). Set for
  // persistently-mapped buffers, which are created DEFAULT usage because
  // UpdateSubresource is not reliable on DYNAMIC resources.
  bool persistent_shadow = false;
  // Last pointer returned by map_buffer for a non-persistent mapping
  // (cleared by unmap_buffer); used to refresh cpu_shadow on unmap.
  void* active_map = nullptr;
  // CPU-side shadow of the last unmapped contents (CpuToGpu buffers only).
  // D3D11 cannot copy buffer -> texture on the GPU, so texture uploads go
  // through UpdateSubresource from a CPU pointer: the persistent map when
  // the buffer has one, else this shadow (refreshed in unmap_buffer).
  std::vector<uint8_t> cpu_shadow;
  // Lazily created SRV/UAV views (ByteAddressBuffer) keyed by offset/range.
  std::vector<BufferViewCache> views;
};

struct TextureEntry {
  ComPtr<ID3D11Resource> resource;  // ID3D11Texture2D or ID3D11Texture3D
  DXGI_FORMAT resource_format = DXGI_FORMAT_UNKNOWN;
  DXGI_FORMAT copy_format = DXGI_FORMAT_UNKNOWN;
  Format format = Format::Undefined;
  TextureType type = TextureType::Tex2D;
  TextureUsage usage = TextureUsage::None;
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t depth = 1;
  uint32_t mip_levels = 1;    // levels actually created (after mip cap)
  uint32_t array_layers = 1;
  uint32_t sample_count = 1;
  uint32_t mip_base = 0;      // top mip levels skipped by the VRAM mip cap
  uint64_t allocated_size = 0;
  bool owned = true;
};

struct TextureViewEntry {
  TextureHandle texture;
  Format format = Format::Undefined;
  TextureType type = TextureType::Tex2D;
  uint32_t base_mip = 0;      // effective base mip (includes mip_base)
  uint32_t mip_count = 1;
  uint32_t base_layer = 0;
  uint32_t layer_count = 1;
  SwizzleMapping swizzle{};
  bool is_depth = false;
  ComPtr<ID3D11ShaderResourceView> srv;
  ComPtr<ID3D11UnorderedAccessView> uav;
  ComPtr<ID3D11RenderTargetView> rtv;
  ComPtr<ID3D11DepthStencilView> dsv;
};

struct SamplerEntry {
  ComPtr<ID3D11SamplerState> state;
  D3D11_SAMPLER_DESC desc{};
};

struct BindGroupLayoutSlotInfo {
  uint32_t binding = 0;
  DescriptorType type = DescriptorType::UniformBuffer;
  uint32_t count = 1;
  ShaderStage stages = ShaderStage::All;
  bool partially_bound = false;
  bool update_after_bind = false;
  // Offsets within the BindGroup's contiguous slot arrays.
  uint32_t cbv_offset = UINT32_MAX;
  uint32_t srv_offset = UINT32_MAX;
  uint32_t uav_offset = UINT32_MAX;      // StorageBuffer (count==1) also exposes a UAV slot
  uint32_t sampler_offset = UINT32_MAX;
  uint32_t shader_reg = 0;               // register number the shader expects (== binding, unless remapped)
  uint32_t remapped_reg = UINT32_MAX;    // filled in at pipeline creation if the shader remaps this binding
};

struct BindGroupLayoutEntry {
  std::vector<BindGroupLayoutSlotInfo> slots;
  uint32_t cbv_count = 0;
  uint32_t srv_count = 0;
  uint32_t uav_count = 0;
  uint32_t sampler_count = 0;
  bool update_after_bind = false;
};

// One slot's worth of resolved native objects. BindGroup stores these arrays;
// bind_group() pushes them to the context (VS/PS/CS) for the current pipeline.
struct BindGroupEntry {
  BindGroupLayoutHandle layout;
  std::vector<ID3D11Buffer*> cbvs;              // size cbv_count (may hold nullptr)
  std::vector<ID3D11ShaderResourceView*> srvs;  // size srv_count
  std::vector<ID3D11UnorderedAccessView*> uavs; // size uav_count
  std::vector<ID3D11SamplerState*> samplers;    // size sampler_count
  // Per-slot CPU-side staging for push-constant emulation is handled by the
  // pipeline, not the bind group.
};

struct PipelineLayoutEntry {
  // Per-set slot info is resolved through the BindGroupLayoutEntry at bind time.
  std::vector<BindGroupLayoutHandle> set_layouts;
  // Push-constant ranges from the desc (offsets/sizes in bytes).
  std::vector<PushConstantRange> push_constants;
  uint32_t push_const_bytes = 0;
};

struct PipelineEntry {
  ComPtr<ID3D11VertexShader> vs;
  ComPtr<ID3D11PixelShader> ps;
  ComPtr<ID3D11ComputeShader> cs;
  ComPtr<ID3D11InputLayout> input_layout;  // created from VS bytecode + input_elements
  PipelineLayoutHandle layout_handle;
  bool is_compute = false;
  D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
  std::vector<D3D11_INPUT_ELEMENT_DESC> input_elements;
  std::vector<std::string> semantic_names;
  std::array<uint32_t, 16> vertex_strides{};
  // Rasterizer / blend / depth state objects (base + dynamic depth-bias variants).
  ComPtr<ID3D11RasterizerState> raster_state;
  ComPtr<ID3D11BlendState> blend_state;
  ComPtr<ID3D11DepthStencilState> depth_state;
  uint32_t sample_count = 1;
  uint32_t sample_mask = UINT_MAX;
  float blend_factor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  bool dynamic_depth_bias = false;
  // Cached parameters for creating dynamic depth-bias rasterizer variants.
  D3D11_RASTERIZER_DESC base_raster_desc{};
  std::unordered_map<uint64_t, ComPtr<ID3D11RasterizerState>> bias_variants;
  // Shader register remap computed at pipeline creation from the HLSL text:
  // binding number -> final register actually used by the compiled shader.
  // Only bindings that needed remapping (UAV >= u8, space != 0, push-constant
  // CB slot) appear here. Empty means binding == register.
  std::unordered_map<uint32_t, uint32_t> uav_remap;   // binding -> u-register
  std::unordered_map<uint32_t, uint32_t> srv_remap;   // binding -> t-register
  std::unordered_map<uint32_t, uint32_t> sampler_remap;  // binding -> s-register
  // Registers each shader stage actually declares (post-remap). A storage
  // buffer is bound as SRV only where the stage declares the t register and
  // as UAV only where it declares the u register, so the same buffer is
  // never bound as both on one stage.
  std::unordered_set<uint32_t> vs_srv_regs;
  std::unordered_set<uint32_t> vs_uav_regs;
  std::unordered_set<uint32_t> ps_srv_regs;
  std::unordered_set<uint32_t> ps_uav_regs;
  std::unordered_set<uint32_t> cs_srv_regs;
  std::unordered_set<uint32_t> cs_uav_regs;
  // UAV registers each stage declares BEFORE the remap (original u numbers).
  // The StorageBuffer UAV decision must use these, not the post-remap set:
  // a remapped UAV from another binding (e.g. gbuf u13 -> u2) lands in the
  // post-remap set and would make an unrelated SRV-only binding look
  // UAV-declared, so binding it as a UAV unbinds the SRV the shader reads.
  // (VisMaterialShade tile_lists t2 read zeros until this was fixed.)
  std::unordered_set<uint32_t> vs_uav_regs_orig;
  std::unordered_set<uint32_t> ps_uav_regs_orig;
  std::unordered_set<uint32_t> cs_uav_regs_orig;
  // Push-constant constant-buffer slot chosen for this pipeline (b-register
  // in space0, or UINT32_MAX if the pipeline has no push constants).
  uint32_t push_const_cb_slot = UINT32_MAX;
  // Bytecode kept for the dynamic depth-bias variant path is not needed on
  // D3D11 (rasterizer state is independent of the shader), so no bytecode cache.
};

struct QueryPoolEntry {
  ComPtr<ID3D11Query> timestamp_queries;  // unused; timestamps use per-index queries
  std::vector<ComPtr<ID3D11Query>> queries;  // one D3D11_QUERY_TIMESTAMP per index
  ComPtr<ID3D11Query> disjoint_query;
  ComPtr<ID3D11Buffer> readback;          // STAGING buffer of count * sizeof(uint64_t)
  QueryType type = QueryType::Timestamp;
  uint32_t count = 0;
  bool disjoint_valid = false;
};

struct TimelineSemaphoreEntry {
  // Plain counter guarded by the device's resource_mutex_ (std::atomic is
  // neither copyable nor movable, and entries move through the HandlePool).
  uint64_t value = 0;
  ComPtr<ID3D11Query> event_query;  // ID3D11Query(D3D11_QUERY_EVENT) for GPU completion
  bool event_armed = false;
};

// -----------------------------------------------------------------------------
// Format & flag translation helpers (DXGI formats are shared with D3D12)
// -----------------------------------------------------------------------------
DXGI_FORMAT to_dxgi_format(Format fmt) noexcept;
DXGI_FORMAT to_dxgi_resource_format(Format fmt, TextureUsage usage) noexcept;
DXGI_FORMAT to_dxgi_srv_format(Format fmt) noexcept;
DXGI_FORMAT to_dxgi_dsv_format(Format fmt) noexcept;
Format from_dxgi_format(DXGI_FORMAT fmt) noexcept;
UINT to_dxgi_swizzle_mapping(const SwizzleMapping& s) noexcept;
D3D11_FILTER to_d3d11_filter(Filter min_f, Filter mag_f, Filter mip_f,
                             bool compare, bool aniso) noexcept;
D3D11_TEXTURE_ADDRESS_MODE to_d3d11_address_mode(AddressMode m) noexcept;
D3D11_COMPARISON_FUNC to_d3d11_compare_op(CompareOp op) noexcept;
D3D11_BLEND to_d3d11_blend_factor(BlendFactor f) noexcept;
D3D11_BLEND_OP to_d3d11_blend_op(BlendOp op) noexcept;
D3D11_CULL_MODE to_d3d11_cull_mode(CullMode c) noexcept;
D3D11_PRIMITIVE_TOPOLOGY to_d3d11_topology(PrimitiveTopology t) noexcept;

// Utility: align up to power of two.
inline uint64_t align_up(uint64_t v, uint64_t a) noexcept {
  return (v + a - 1ull) & ~(a - 1ull);
}

// -----------------------------------------------------------------------------
// Forward declarations of DirectX 11 backend classes
// -----------------------------------------------------------------------------
class D3D11DeviceImpl;

class D3D11BindlessTableImpl final : public BindlessTable {
 public:
  D3D11BindlessTableImpl(D3D11DeviceImpl& device, BindGroupLayoutHandle layout_handle,
                         BindGroupHandle group_handle, uint32_t max_textures,
                         uint32_t max_storage_buffers);
  ~D3D11BindlessTableImpl() override;

  BindGroupLayoutHandle layout() const override { return layout_handle_; }
  BindGroupHandle bind_group() const override { return group_handle_; }
  uint32_t max_textures() const override { return max_textures_; }
  uint32_t max_storage_buffers() const override { return max_storage_buffers_; }
  void set_sampler(SamplerHandle sampler) override;
  void set_texture(uint32_t slot, TextureViewHandle view) override;
  void set_storage_buffer(uint32_t slot, BufferHandle buffer,
                          uint64_t offset, uint64_t size) override;

 private:
  D3D11DeviceImpl& device_;
  BindGroupLayoutHandle layout_handle_;
  BindGroupHandle group_handle_;
  uint32_t max_textures_ = 0;
  uint32_t max_storage_buffers_ = 0;
};

class D3D11CommandListImpl final : public CommandList {
 public:
  D3D11CommandListImpl(D3D11DeviceImpl& device,
                       ComPtr<ID3D11DeviceContext> deferred_ctx,
                       QueueKind queue_kind = QueueKind::Graphics);
  ~D3D11CommandListImpl() override = default;

  QueueKind queue_kind() const override { return queue_kind_; }

  void reset_for_recording();
  ID3D11CommandList* finish();  // returns the finished command list (or nullptr)
  ID3D11DeviceContext* deferred() const noexcept { return deferred_.Get(); }
  HRESULT last_finish_hr() const noexcept { return finish_hr_; }
  // Drain texture readbacks recorded in this list (after the list executed):
  // waits for the GPU, then copies the staged mip data into the destination
  // buffers on the CPU. No-op when the list recorded no readbacks.
  void drain_pending_readbacks();

  void begin() override;
  void end() override;
  void barrier(const BarrierDesc& desc) override;
  void reset_query_pool(QueryPoolHandle pool, uint32_t first, uint32_t count) override;
  void write_timestamp(QueryPoolHandle pool, uint32_t index, PipelineStage stage) override;

  void begin_render_pass(const RenderPassDesc& desc) override;
  void end_render_pass() override;

  void set_viewport(float x, float y, float width, float height,
                    float min_depth, float max_depth) override;
  void set_scissor(int32_t x, int32_t y, uint32_t width, uint32_t height) override;
  void set_depth_bias(float constant_factor, float clamp, float slope_factor) override;
  void set_blend_constants(const float rgba[4]) override;
  void set_shading_rate(uint32_t width, uint32_t height) override;

  void bind_pipeline(PipelineHandle pipeline) override;
  void bind_group(uint32_t set_index, BindGroupHandle group) override;
  void bind_bindless(uint32_t set_index, const BindlessTable& table) override;
  void push_constants(ShaderStage stages, uint32_t offset, uint32_t size, const void* data) override;
  void bind_vertex_buffers(uint32_t first_binding, std::span<const BufferHandle> buffers,
                           std::span<const uint64_t> offsets) override;
  void bind_index_buffer(BufferHandle buffer, uint64_t offset, IndexType type) override;

  void draw(uint32_t vertex_count, uint32_t instance_count,
            uint32_t first_vertex, uint32_t first_instance) override;
  void draw_indexed(uint32_t index_count, uint32_t instance_count,
                    uint32_t first_index, int32_t vertex_offset, uint32_t first_instance) override;
  void draw_indirect(BufferHandle arg_buffer, uint64_t arg_offset,
                     uint32_t draw_count, uint32_t stride) override;
  void draw_indexed_indirect_count(BufferHandle arg_buffer, uint64_t arg_offset,
                                   BufferHandle count_buffer, uint64_t count_offset,
                                   uint32_t max_draw_count, uint32_t stride) override;

  void dispatch(uint32_t group_x, uint32_t group_y, uint32_t group_z) override;
  void dispatch_indirect(BufferHandle arg_buffer, uint64_t arg_offset) override;

  void update_buffer(BufferHandle dst, uint64_t offset, uint64_t size, const void* data) override;
  void fill_buffer(BufferHandle dst, uint64_t offset, uint64_t size, uint32_t value) override;
  void copy_buffer(BufferHandle src, uint64_t src_offset,
                   BufferHandle dst, uint64_t dst_offset, uint64_t size) override;
  void copy_buffer_to_texture(BufferHandle src, TextureHandle dst,
                              std::span<const BufferTextureCopy> regions) override;
  void copy_texture_to_buffer(TextureHandle src, BufferHandle dst,
                              std::span<const BufferTextureCopy> regions) override;
  void copy_texture(TextureHandle src, TextureHandle dst, const TextureCopyRegion& region) override;
  void blit(TextureHandle src, TextureHandle dst,
            const TextureBlitRegion& region, Filter filter) override;
  void clear_color_texture(TextureHandle dst, const float rgba[4]) override;
  void clear_depth_texture(TextureHandle dst, float depth) override;
  void resolve_depth(TextureViewHandle msaa_depth, TextureViewHandle resolved_depth,
                     uint32_t width, uint32_t height, ResolveMode mode) override;

  void cmd_build_blas(const BlasBuildDesc& desc) override;
  void cmd_write_blas_compacted_size(AccelStructHandle blas, QueryPoolHandle pool,
                                     uint32_t query_index) override;
  void cmd_copy_compact_blas(AccelStructHandle src, AccelStructHandle dst) override;
  void cmd_build_tlas(const TlasBuildDesc& desc) override;

 private:
  struct PendingResolve {
    TextureHandle src_tex;
    TextureHandle dst_tex;
    TextureViewHandle src_view;
    TextureViewHandle dst_view;
    uint32_t src_subresource = 0;
    uint32_t dst_subresource = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    ResolveMode mode = ResolveMode::Average;
    bool is_depth = false;
  };
  struct BoundVertexBuffer {
    BufferHandle handle;
    uint64_t offset = 0;
  };

  // Unbind any UAV currently bound that aliases `resource` (D3D11 forbids a
  // resource being bound as SRV and UAV at the same time).
  void unbind_uavs_of_resource(ID3D11Resource* resource);
  void unbind_srvs_of_resource(ID3D11Resource* resource);
  // Apply one bind group's resolved slots to the deferred context, honouring
  // the current pipeline's register remap. `stage_declared_srv` is the
  // current pipeline stage's declared SRV set (post-remap t numbers; SRVs
  // are never remapped) and `stage_declared_uav_orig` is its declared UAV
  // set in PRE-remap numbers: a storage buffer is bound as SRV only where
  // the shader declares the t register, and as UAV only where it declares
  // the u register for that binding, so the same buffer is never bound as
  // both on one stage. The UAV check must use pre-remap numbers because a
  // remapped UAV from another binding can numerically collide with this
  // binding's number.
  void apply_bind_group(const BindGroupEntry& ge, const BindGroupLayoutEntry& layout,
                        const PipelineEntry* pe, bool is_compute);
  void apply_bind_group_for_stage(const BindGroupEntry& ge,
                                  const BindGroupLayoutEntry& layout,
                                  const PipelineEntry* pe, ShaderStage bind_stage,
                                  const std::unordered_set<uint32_t>& declared_srv,
                                  const std::unordered_set<uint32_t>& declared_uav_orig);
  // Re-apply all currently bound groups after a pipeline change (the new
  // pipeline may remap registers differently).
  void reapply_bound_groups();
  // (Re)bind vertex buffers after a pipeline change.
  void flush_vertex_buffers();
  ComPtr<ID3D11Buffer> allocate_transient_upload(uint64_t size);
  // Lazily compiled compute shader that resolves an MSAA depth texture by
  // sampling subresource 0 (D3D11 ResolveSubresource does not support depth).
  ID3D11ComputeShader* depth_resolve_cs();
  // Execute one MSAA depth resolve through the compute shader, using the
  // source view's SRV and the destination view's UAV.
  void resolve_depth_views(const TextureViewEntry* src_v, const TextureViewEntry* dst_v,
                           uint32_t width, uint32_t height, ResolveMode mode);

  D3D11DeviceImpl& device_;
  QueueKind queue_kind_ = QueueKind::Graphics;
  ComPtr<ID3D11DeviceContext> deferred_;
  ComPtr<ID3D11CommandList> finished_;
  bool recording_ = false;
  HRESULT finish_hr_ = S_OK;
  PipelineHandle current_pipeline_;
  PipelineLayoutHandle current_layout_;
  bool current_is_compute_ = false;
  std::array<BoundVertexBuffer, 16> bound_vbs_{};
  uint32_t bound_vb_mask_ = 0;
  bool vb_dirty_ = false;
  std::vector<PendingResolve> active_resolves_;
  bool in_render_pass_ = false;
  // Bind groups currently bound per set (re-applied on pipeline change,
  // because the new pipeline may remap registers differently).
  std::array<BindGroupHandle, 8> bound_groups_{};
  uint32_t bound_bindless_set_ = UINT32_MAX;
  BindGroupHandle bound_bindless_group_{};
  BindGroupLayoutHandle bound_bindless_layout_{};
  float blend_constants_[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  // Per-list depth-bias rasterizer variants (keyed by pipeline + quantized
  // bias params); the PipelineEntry's bias_variants map is unused on D3D11
  // because variant creation must not race across recording threads.
  std::unordered_map<uint64_t, ComPtr<ID3D11RasterizerState>> bias_variant_cache_;
  // Transient staging buffers (update_buffer / fill_buffer / texture upload)
  // kept alive until the list is finished and executed.
  std::vector<ComPtr<ID3D11Buffer>> transient_uploads_;
  // Texture readbacks recorded in this list. D3D11 cannot copy texture ->
  // buffer on the GPU and cannot Map for read on a deferred context, so the
  // copy into a STAGING texture is recorded here and the CPU readback is
  // deferred to drain_pending_readbacks() after the list executes.
  struct PendingReadback {
    ComPtr<ID3D11Resource> staging_tex;  // STAGING texture holding the copied mip
    BufferHandle dst_buffer;
    uint64_t dst_offset = 0;
    uint64_t dst_row_pitch = 0;  // bytes per row in the destination buffer
    uint32_t src_x_blocks = 0;   // block offset within the staging texture row
    uint32_t src_y_blocks = 0;   // block row offset within the staging texture
    uint32_t src_z = 0;          // slice offset within the staging texture
    uint32_t row_blocks = 0;     // rows (in blocks) per slice to copy
    uint32_t depth = 0;          // slices to copy
    uint32_t bytes_per_block = 0;
  };
  std::vector<PendingReadback> pending_readbacks_;
  // Resources currently bound as UAVs / SRVs on this list, with the stage and
  // slot they occupy (hazard tracking for SRV<->UAV transitions).
  struct BoundUav {
    ID3D11Resource* resource = nullptr;
    ShaderStage stage = ShaderStage::Vertex;
    uint32_t slot = 0;
  };
  struct BoundSrv {
    ID3D11Resource* resource = nullptr;
    ShaderStage stage = ShaderStage::Vertex;
    uint32_t slot = 0;
  };
  std::vector<BoundUav> bound_uavs_;
  std::vector<BoundSrv> bound_srvs_;
  // Push-constant staging buffer (updated by push_constants, bound at the
  // pipeline's push_const_cb_slot).
  ComPtr<ID3D11Buffer> push_const_buffer_;
  uint32_t push_const_buffer_bytes_ = 0;
  std::vector<uint8_t> push_const_staging_;
  ComPtr<ID3D11ComputeShader> depth_resolve_cs_;
  ComPtr<ID3D11Buffer> depth_resolve_params_;  // DYNAMIC cbuffer for the resolve CS
};

class D3D11SwapchainImpl final : public Swapchain {
 public:
  explicit D3D11SwapchainImpl(D3D11DeviceImpl& device);
  ~D3D11SwapchainImpl() override;

  bool init(const SwapchainDesc& desc, std::string& error);

  bool resize(uint32_t width, uint32_t height, PresentMode mode,
              bool want_hdr, std::string& error) override;
  bool acquire_next_frame(SwapchainFrame& out_frame, uint64_t timeout_ns,
                          bool& out_of_date, std::string& error) override;
  CommandList& frame_command_list(uint32_t frame_slot) override;
  bool submit_and_present(const SwapchainFrame& frame, bool& out_of_date,
                          std::string& error) override;

  Format format() const override { return format_; }
  uint32_t width() const override { return width_; }
  uint32_t height() const override { return height_; }
  PresentMode active_present_mode() const override { return active_present_mode_; }
  HdrMode active_hdr_mode() const override { return active_hdr_mode_; }
  uint32_t image_count() const override { return static_cast<uint32_t>(texture_handles_.size()); }

 private:
  struct FrameSlot {
    std::unique_ptr<D3D11CommandListImpl> cmd_list;
    uint64_t fence_value = 0;
  };

  bool create_backbuffer_handles(std::string& error);
  void release_backbuffer_handles();
  // Fetch (once) the texture/view handle for one back buffer index.
  // Flip-model chains only let GetBuffer retrieve the CURRENT back
  // buffer, so handles are created lazily for the current index.
  bool ensure_backbuffer_handle(UINT index, std::string& error);
  UINT current_backbuffer_index() const;

  D3D11DeviceImpl& device_;
  SDL_Window* sdl_window_ = nullptr;
  HWND hwnd_ = nullptr;
  ComPtr<IDXGISwapChain> swapchain_;
  ComPtr<ID3D11Query> frame_event_query_;
  uint64_t next_fence_value_ = 1;

  uint32_t width_ = 0;
  uint32_t height_ = 0;
  uint32_t buffer_count_ = 2;
  DXGI_FORMAT dxgi_format_ = DXGI_FORMAT_B8G8R8A8_UNORM;
  Format format_ = Format::Bgra8Unorm;
  PresentMode active_present_mode_ = PresentMode::Fifo;
  HdrMode active_hdr_mode_ = HdrMode::Off;
  bool allow_tearing_ = false;

  std::vector<TextureHandle> texture_handles_;
  std::vector<TextureViewHandle> view_handles_;
  std::vector<FrameSlot> frames_;
  uint32_t current_slot_ = 0;
};

class D3D11DeviceImpl final : public Device {
 public:
  D3D11DeviceImpl() = default;
  ~D3D11DeviceImpl() override;

  bool init(const DeviceDesc& desc, std::string& error);

  BackendKind backend() const override { return BackendKind::D3D11; }
  const BackendCaps& caps() const override { return caps_; }
  VramStats vram_stats() const override;
  uint32_t validation_message_count() const override { return validation_errors_.load(); }
  bool pipeline_cache_loaded() const override { return false; }
  bool save_pipeline_cache(std::string& error) override;
  void wait_idle() override;

  BufferHandle create_buffer(const BufferDesc& desc, std::string& error) override;
  void destroy_buffer(BufferHandle handle) override;
  void* map_buffer(BufferHandle handle) override;
  void unmap_buffer(BufferHandle handle) override;
  uint64_t buffer_device_address(BufferHandle handle) const override;

  TextureHandle create_texture(const TextureDesc& desc, std::string& error) override;
  void destroy_texture(TextureHandle handle) override;
  TextureViewHandle create_texture_view(const TextureViewDesc& desc, std::string& error) override;
  void destroy_texture_view(TextureViewHandle handle) override;

  SamplerHandle create_sampler(const SamplerDesc& desc, std::string& error) override;
  void destroy_sampler(SamplerHandle handle) override;

  BindGroupLayoutHandle create_bind_group_layout(const BindGroupLayoutDesc& desc,
                                                 std::string& error) override;
  void destroy_bind_group_layout(BindGroupLayoutHandle handle) override;
  BindGroupHandle create_bind_group(const BindGroupDesc& desc, std::string& error) override;
  void destroy_bind_group(BindGroupHandle handle) override;
  std::unique_ptr<BindlessTable> create_bindless_table(const BindlessTableDesc& desc,
                                                       std::string& error) override;

  PipelineLayoutHandle create_pipeline_layout(const PipelineLayoutDesc& desc,
                                              std::string& error) override;
  void destroy_pipeline_layout(PipelineLayoutHandle handle) override;
  PipelineHandle create_graphics_pipeline(const GraphicsPipelineDesc& desc,
                                          std::string& error) override;
  PipelineHandle create_compute_pipeline(const ComputePipelineDesc& desc,
                                         std::string& error) override;
  void destroy_pipeline(PipelineHandle handle) override;

  QueryPoolHandle create_query_pool(const QueryPoolDesc& desc, std::string& error) override;
  void destroy_query_pool(QueryPoolHandle handle) override;
  bool get_query_pool_results(QueryPoolHandle pool, uint32_t first, uint32_t count,
                              std::span<uint64_t> out_values, bool wait) override;

  bool query_blas_sizes(std::span<const BlasTriangleGeometryDesc> geometries,
                        AccelStructBuildFlags flags,
                        AccelStructBuildSizes& out_sizes) const override;
  bool query_tlas_sizes(uint32_t max_instances, AccelStructBuildFlags flags,
                        AccelStructBuildSizes& out_sizes) const override;
  AccelStructHandle create_blas(const AccelStructDesc& desc, std::string& error) override;
  AccelStructHandle create_tlas(const AccelStructDesc& desc, std::string& error) override;
  void destroy_accel_struct(AccelStructHandle handle) override;
  uint64_t accel_struct_device_address(AccelStructHandle handle) const override;

  TimelineSemaphoreHandle create_timeline_semaphore(uint64_t initial_value,
                                                    std::string& error) override;
  void destroy_timeline_semaphore(TimelineSemaphoreHandle handle) override;
  uint64_t timeline_semaphore_value(TimelineSemaphoreHandle handle) const override;
  bool wait_timeline_semaphore(TimelineSemaphoreHandle handle, uint64_t value,
                               uint64_t timeout_ns) override;
  bool signal_timeline_semaphore(TimelineSemaphoreHandle handle, uint64_t value) override;

  std::unique_ptr<CommandList> create_command_list(QueueKind queue,
                                                   std::string& error) override;
  bool submit(QueueKind queue,
              std::span<CommandList* const> lists,
              std::span<const TimelineWait> waits,
              std::span<const TimelineSignal> signals,
              std::string& error) override;

  bool submit_once(const std::function<void(CommandList&)>& record_fn,
                   std::string& error, bool prefer_transfer_queue) override;
  std::unique_ptr<Swapchain> create_swapchain(const SwapchainDesc& desc,
                                              std::string& error) override;

  // Internal accessors
  IDXGIFactory2* dxgi_factory() const noexcept { return factory_.Get(); }
  ID3D11Device* d3d_device() const noexcept { return device_.Get(); }
  ID3D11DeviceContext* immediate() const noexcept { return immediate_.Get(); }
  std::mutex& immediate_mutex() noexcept { return immediate_mutex_; }
  bool allow_tearing() const noexcept { return allow_tearing_; }
  uint32_t mip_cap_skip() const noexcept { return mip_cap_skip_; }

  BufferEntry* lookup_buffer(BufferHandle h);
  const BufferEntry* lookup_buffer(BufferHandle h) const;
  TextureEntry* lookup_texture(TextureHandle h);
  const TextureEntry* lookup_texture(TextureHandle h) const;
  const TextureViewEntry* lookup_texture_view(TextureViewHandle h) const;
  const SamplerEntry* lookup_sampler(SamplerHandle h) const;
  const BindGroupLayoutEntry* lookup_bind_group_layout(BindGroupLayoutHandle h) const;
  const BindGroupEntry* lookup_bind_group(BindGroupHandle h) const;
  const PipelineLayoutEntry* lookup_pipeline_layout(PipelineLayoutHandle h) const;
  PipelineEntry* lookup_pipeline(PipelineHandle h);
  const PipelineEntry* lookup_pipeline(PipelineHandle h) const;
  const QueryPoolEntry* lookup_query_pool(QueryPoolHandle h) const;

  // View creation helpers (used by BindGroup and BindlessTable)
  ID3D11ShaderResourceView* get_or_create_buffer_srv(BufferHandle buf_h, uint64_t offset, uint64_t range);
  ID3D11UnorderedAccessView* get_or_create_buffer_uav(BufferHandle buf_h, uint64_t offset, uint64_t range);

  // Swapchain external backbuffer registration
  TextureHandle register_external_texture(ComPtr<ID3D11Texture2D> tex, DXGI_FORMAT fmt,
                                          uint32_t w, uint32_t h);
  TextureViewHandle register_external_texture_view(TextureHandle tex, DXGI_FORMAT fmt);
  void unregister_external_texture_view(TextureViewHandle h);
  void unregister_external_texture(TextureHandle h);

  // Helper to compile HLSL source text (or pass through a DXBC container) to
  // SM 5.0 bytecode, applying the FL 11_0 register rewrites. Fills `remap`
  // with the register mapping the compiled shader actually uses.
  bool extract_or_compile_shader(const ShaderModuleDesc& mod,
                                 std::vector<uint8_t>& out_bytecode,
                                 std::unordered_map<uint32_t, uint32_t>& out_uav_remap,
                                 std::unordered_map<uint32_t, uint32_t>& out_srv_remap,
                                 std::unordered_map<uint32_t, uint32_t>& out_sampler_remap,
                                 uint32_t& out_push_cb_slot,
                                 std::string& error) const;

  // GPU completion helper (event query on the immediate context).
  void gpu_wait_idle();
  void flush_immediate();

 private:
  bool create_factory_and_adapter(const DeviceDesc& desc, std::string& error);
  bool probe_capabilities(const DeviceDesc& desc, std::string& error);

  ComPtr<IDXGIFactory2> factory_;
  ComPtr<IDXGIAdapter> adapter_;
  ComPtr<ID3D11Device> device_;
  ComPtr<ID3D11Device3> device3_;  // QI'd from device_; SRV component mapping needs D3D11.3
  ComPtr<ID3D11DeviceContext> immediate_;
  std::mutex immediate_mutex_;

  BackendCaps caps_{};
  bool allow_tearing_ = false;
  uint32_t mip_cap_skip_ = 0;
  std::atomic<uint32_t> validation_errors_{0};
  std::atomic<uint32_t> live_alloc_count_{0};
  std::atomic<uint64_t> live_alloc_bytes_{0};

  mutable std::mutex resource_mutex_;
  HandlePool<BufferHandle, BufferEntry> buffers_;
  HandlePool<TextureHandle, TextureEntry> textures_;
  HandlePool<TextureViewHandle, TextureViewEntry> texture_views_;
  HandlePool<SamplerHandle, SamplerEntry> samplers_;
  HandlePool<BindGroupLayoutHandle, BindGroupLayoutEntry> bind_group_layouts_;
  HandlePool<BindGroupHandle, BindGroupEntry> bind_groups_;
  HandlePool<PipelineLayoutHandle, PipelineLayoutEntry> pipeline_layouts_;
  HandlePool<PipelineHandle, PipelineEntry> pipelines_;
  HandlePool<QueryPoolHandle, QueryPoolEntry> query_pools_;
  HandlePool<TimelineSemaphoreHandle, TimelineSemaphoreEntry> timeline_semaphores_;
};

}  // namespace shift::rhi::d3d11
