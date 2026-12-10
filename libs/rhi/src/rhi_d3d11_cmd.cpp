// DirectX 11 command list (deferred contexts). One deferred context per
// command list object; submit() finishes the list and executes it on the
// device's single immediate context, in submission order. D3D11 has no
// explicit resource barriers: state transitions are implicit, and the only
// hazard the backend must enforce itself is the SRV<->UAV aliasing rule
// (a resource may not be bound as both at once), handled in apply_bind_group
// and in the copy/resolve paths.
#include "rhi_d3d11_internal.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace shift::rhi {
namespace d3d11 {

namespace {

uint64_t fnv1a_hash_bytes(const void* data, size_t size,
                          uint64_t seed = 14695981039346656037ull) noexcept {
  const auto* p = static_cast<const uint8_t*>(data);
  uint64_t h = seed;
  for (size_t i = 0; i < size; ++i) {
    h ^= static_cast<uint64_t>(p[i]);
    h *= 1099511628211ull;
  }
  return h;
}

UINT calc_subresource_d3d11(UINT mip_slice, UINT array_slice, UINT plane_slice,
                            UINT mip_levels, UINT array_size) noexcept {
  return mip_slice + array_slice * mip_levels + plane_slice * mip_levels * array_size;
}

// The MSAA depth resolve compute shader (SM 5.0). D3D11 ResolveSubresource
// does not support depth formats, so MSAA depth is resolved by sampling
// subresource 0 (or averaging / taking the min over all samples) in a
// compute shader and writing the result through a UAV.
constexpr const char* kDepthResolveCsHlsl = R"HLSL(
Texture2DMS<float> srcDepth : register(t0);
RWTexture2D<float> dstDepth : register(u0);
cbuffer ResolveParams : register(b0) {
  uint g_width;
  uint g_height;
  uint g_sample_count;
  uint g_mode;  // 0 = sample zero, 1 = average, 2 = min
};
[numthreads(8, 8, 1)]
void main(uint3 tid : SV_DispatchThreadID) {
  if (tid.x >= g_width || tid.y >= g_height) return;
  float d = srcDepth.Load(int2(tid.xy), 0);
  if (g_mode == 1) {
    float sum = d;
    for (uint s = 1; s < g_sample_count; ++s) sum += srcDepth.Load(int2(tid.xy), s);
    d = sum / float(g_sample_count);
  } else if (g_mode == 2) {
    for (uint s = 1; s < g_sample_count; ++s) d = min(d, srcDepth.Load(int2(tid.xy), s));
  }
  dstDepth[tid.xy] = d;
}
)HLSL";

}  // namespace

// -----------------------------------------------------------------------------
// Lifecycle
// -----------------------------------------------------------------------------
D3D11CommandListImpl::D3D11CommandListImpl(D3D11DeviceImpl& device,
                                           ComPtr<ID3D11DeviceContext> deferred_ctx,
                                           QueueKind queue_kind)
    : device_(device), queue_kind_(queue_kind), deferred_(std::move(deferred_ctx)) {}

void D3D11CommandListImpl::reset_for_recording() {
  finished_.Reset();
  finish_hr_ = S_OK;
  recording_ = false;
  current_pipeline_ = {};
  current_layout_ = {};
  current_is_compute_ = false;
  bound_vbs_.fill(BoundVertexBuffer{});
  bound_vb_mask_ = 0;
  vb_dirty_ = false;
  active_resolves_.clear();
  in_render_pass_ = false;
  bound_groups_.fill(BindGroupHandle{});
  bound_bindless_set_ = UINT32_MAX;
  bound_bindless_group_ = {};
  bound_bindless_layout_ = {};
  blend_constants_[0] = blend_constants_[1] = blend_constants_[2] = blend_constants_[3] = 0.0f;
  bias_variant_cache_.clear();
  transient_uploads_.clear();
  pending_readbacks_.clear();
  bound_uavs_.clear();
  bound_srvs_.clear();
  push_const_staging_.clear();
  // The deferred context is reusable after FinishCommandList; no reset call
  // exists or is needed. Stale bindings are overwritten by re-applying state
  // in begin()/bind_pipeline().
}

void D3D11CommandListImpl::begin() {
  if (recording_) return;
  reset_for_recording();
  recording_ = true;
}

void D3D11CommandListImpl::end() {
  if (!recording_) return;
  // Unbind every UAV before finishing the list, so UAV writes made by this
  // list are flushed and visible to the NEXT command list. A UAV left bound
  // by a compute list (e.g. the cull writing indirect draw args) is not
  // reliably visible to a later list's indirect draw or SRV read on D3D11,
  // even though the lists execute in order on the immediate context.
  // (This was the VisRaster no-draw: the cull's draw-args UAV stayed bound
  // past the cull list, so the raster's indirect draw read stale zeros.)
  // Each pass re-binds its own UAVs at the start (bind_group), so unbinding
  // at list end is safe.
  {
    ID3D11UnorderedAccessView* null_uavs[8] = {};
    deferred_->CSSetUnorderedAccessViews(0, 8, null_uavs, nullptr);
    deferred_->OMSetRenderTargetsAndUnorderedAccessViews(
        D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL, nullptr, nullptr,
        0, 8, null_uavs, nullptr);
    bound_uavs_.clear();
  }
  finish_hr_ = deferred_->FinishCommandList(FALSE, &finished_);
  recording_ = false;
}

ID3D11CommandList* D3D11CommandListImpl::finish() {
  if (recording_) end();
  return finished_.Get();
}

ComPtr<ID3D11Buffer> D3D11CommandListImpl::allocate_transient_upload(uint64_t size) {
  D3D11_BUFFER_DESC bd{};
  bd.ByteWidth = static_cast<UINT>(std::max<uint64_t>(align_up(size, 16ull), 16ull));
  bd.Usage = D3D11_USAGE_DYNAMIC;
  bd.BindFlags = 0;
  bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
  ComPtr<ID3D11Buffer> buf;
  if (FAILED(device_.d3d_device()->CreateBuffer(&bd, nullptr, &buf))) return nullptr;
  transient_uploads_.push_back(buf);
  return buf;
}

// -----------------------------------------------------------------------------
// Barriers & timestamps (both largely implicit on D3D11)
// -----------------------------------------------------------------------------
void D3D11CommandListImpl::barrier(const BarrierDesc& desc) {
  // D3D11 tracks resource state implicitly; there is nothing to transition.
  // The one explicit hazard is UAV->read visibility: a compute UAV write must
  // be unbound before the same resource is read as an SRV, an indirect
  // argument buffer, or a render target. Unbind every UAV currently bound
  // on this list when the barrier asks for it, so the next bind re-reads
  // the resource.
  if (desc.global_compute_uav || desc.global_as_build_to_read) {
    for (const BoundUav& u : bound_uavs_) {
      ID3D11UnorderedAccessView* null_uav = nullptr;
      switch (u.stage) {
        case ShaderStage::Fragment:
          // D3D11 has no PSSetUnorderedAccessViews: pixel-shader UAVs are
          // bound at the output-merger stage. KEEP_RENDER_TARGETS leaves
          // the current RTVs/DSV untouched while replacing the UAV range.
          deferred_->OMSetRenderTargetsAndUnorderedAccessViews(
              D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL, nullptr, nullptr,
              u.slot, 1, &null_uav, nullptr);
          break;
        case ShaderStage::Compute:
          deferred_->CSSetUnorderedAccessViews(u.slot, 1, &null_uav, nullptr);
          break;
        default:
          break;
      }
    }
    bound_uavs_.clear();
  }
  // A resource leaving StorageReadWrite (UAV-write) for a read state
  // (IndirectArg, ShaderRead, CopySrc, RenderTarget, ...) must have its UAV
  // unbound before the read, or the read sees stale (pre-write) data. The
  // UAV was usually bound by an EARLIER command list (a different deferred
  // context, e.g. the cull's AsyncCompute list), so this list's bound_uavs_
  // does not track it and the global_compute_uav path above cannot reach it.
  // Unbind every compute and output-merger UAV slot so the immediate context
  // drops the stale binding before the next use. Each pass re-binds its own
  // UAVs at the start (bind_group), so unbinding between passes is safe.
  // (This was the VisRaster no-draw: the cull wrote the indirect draw args
  // via UAV, the raster's indirect draw read the zero-filled args because
  // the cull's UAV was never unbound.)
  bool leaves_uav_write = false;
  for (const BufferBarrier& bb : desc.buffers) {
    if (bb.before == ResourceState::StorageReadWrite &&
        bb.after != ResourceState::StorageReadWrite) {
      leaves_uav_write = true;
      break;
    }
  }
  if (!leaves_uav_write) {
    for (const TextureBarrier& tb : desc.textures) {
      if (tb.before == ResourceState::StorageReadWrite &&
          tb.after != ResourceState::StorageReadWrite) {
        leaves_uav_write = true;
        break;
      }
    }
  }
  if (leaves_uav_write) {
    ID3D11UnorderedAccessView* null_uavs[8] = {};
    deferred_->CSSetUnorderedAccessViews(0, 8, null_uavs, nullptr);
    deferred_->OMSetRenderTargetsAndUnorderedAccessViews(
        D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL, nullptr, nullptr,
        0, 8, null_uavs, nullptr);
    bound_uavs_.clear();
  }
  // Buffer/texture state transitions are no-ops on D3D11 (implicit tracking).
  (void)desc;
}

void D3D11CommandListImpl::reset_query_pool(QueryPoolHandle pool, uint32_t first, uint32_t count) {
  (void)pool;
  (void)first;
  (void)count;
  // D3D11 timestamp queries need no explicit reset; each End() overwrites.
}

void D3D11CommandListImpl::write_timestamp(QueryPoolHandle pool, uint32_t index,
                                           PipelineStage stage) {
  (void)stage;  // D3D11 has no per-stage timestamps; End() marks this point
  const QueryPoolEntry* qe = device_.lookup_query_pool(pool);
  if (!qe || qe->type != QueryType::Timestamp || index >= qe->count) return;
  if (index >= qe->queries.size() || !qe->queries[index]) return;
  deferred_->End(qe->queries[index].Get());
}

// -----------------------------------------------------------------------------
// Render passes (dynamic rendering emulated with OMSetRenderTargets)
// -----------------------------------------------------------------------------
void D3D11CommandListImpl::begin_render_pass(const RenderPassDesc& desc) {
  active_resolves_.clear();
  in_render_pass_ = true;

  ID3D11RenderTargetView* rtvs[8] = {};
  UINT rtv_count = 0;
  for (const ColorAttachmentDesc& ca : desc.color_attachments) {
    if (rtv_count >= 8) break;
    const TextureViewEntry* tv = device_.lookup_texture_view(ca.view);
    if (!tv || !tv->rtv) continue;
    rtvs[rtv_count++] = tv->rtv.Get();
    if (ca.load_op == LoadOp::Clear) {
      deferred_->ClearRenderTargetView(tv->rtv.Get(), ca.clear_color);
    }
    if (ca.resolve_view && ca.resolve_mode != ResolveMode::None) {
      const TextureViewEntry* rtv_dst = device_.lookup_texture_view(ca.resolve_view);
      const TextureEntry* src_tex = device_.lookup_texture(tv->texture);
      const TextureEntry* dst_tex = rtv_dst ? device_.lookup_texture(rtv_dst->texture) : nullptr;
      if (src_tex && dst_tex) {
        PendingResolve pr{};
        pr.src_tex = tv->texture;
        pr.dst_tex = rtv_dst->texture;
        pr.src_view = ca.view;
        pr.dst_view = ca.resolve_view;
        pr.src_subresource = calc_subresource_d3d11(tv->base_mip, tv->base_layer, 0,
                                                    src_tex->mip_levels, src_tex->array_layers);
        pr.dst_subresource = calc_subresource_d3d11(rtv_dst->base_mip, rtv_dst->base_layer, 0,
                                                    dst_tex->mip_levels, dst_tex->array_layers);
        pr.width = desc.width;
        pr.height = desc.height;
        pr.format = to_dxgi_format(dst_tex->format);
        pr.mode = ca.resolve_mode;
        pr.is_depth = false;
        active_resolves_.push_back(pr);
      }
    }
  }

  ID3D11DepthStencilView* dsv = nullptr;
  if (desc.depth_attachment && desc.depth_attachment->view) {
    const DepthAttachmentDesc& da = *desc.depth_attachment;
    const TextureViewEntry* dtv = device_.lookup_texture_view(da.view);
    if (dtv && dtv->dsv) {
      dsv = dtv->dsv.Get();
      if (da.load_op == LoadOp::Clear) {
        deferred_->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH, da.clear_depth, 0);
      }
      if (da.resolve_view && da.resolve_mode != ResolveMode::None) {
        const TextureViewEntry* rdv = device_.lookup_texture_view(da.resolve_view);
        const TextureEntry* src_tex = device_.lookup_texture(dtv->texture);
        const TextureEntry* dst_tex = rdv ? device_.lookup_texture(rdv->texture) : nullptr;
        if (src_tex && dst_tex) {
          PendingResolve pr{};
          pr.src_tex = dtv->texture;
          pr.dst_tex = rdv->texture;
          pr.src_view = da.view;
          pr.dst_view = da.resolve_view;
          pr.src_subresource = calc_subresource_d3d11(dtv->base_mip, dtv->base_layer, 0,
                                                      src_tex->mip_levels, src_tex->array_layers);
          pr.dst_subresource = calc_subresource_d3d11(rdv->base_mip, rdv->base_layer, 0,
                                                      dst_tex->mip_levels, dst_tex->array_layers);
          pr.width = desc.width;
          pr.height = desc.height;
          pr.format = to_dxgi_srv_format(dst_tex->format);
          pr.mode = da.resolve_mode;
          pr.is_depth = true;
          active_resolves_.push_back(pr);
        }
      }
    }
  }

  deferred_->OMSetRenderTargets(rtv_count, rtv_count > 0 ? rtvs : nullptr, dsv);

  // Default viewport/scissor cover the whole pass target; the engine
  // overrides them with set_viewport/set_scissor when it needs a sub-rect.
  if (desc.width > 0 && desc.height > 0) {
    D3D11_VIEWPORT vp{};
    vp.TopLeftX = 0.0f;
    vp.TopLeftY = 0.0f;
    vp.Width = static_cast<float>(desc.width);
    vp.Height = static_cast<float>(desc.height);
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    deferred_->RSSetViewports(1, &vp);
    D3D11_RECT rc{0, 0, static_cast<LONG>(desc.width), static_cast<LONG>(desc.height)};
    deferred_->RSSetScissorRects(1, &rc);
  }
}

void D3D11CommandListImpl::end_render_pass() {
  // Unbind the render targets FIRST: a resource still bound as RTV/DSV may
  // not be used as a resolve source or sampled afterwards on D3D11.
  deferred_->OMSetRenderTargets(0, nullptr, nullptr);
  in_render_pass_ = false;

  for (const PendingResolve& pr : active_resolves_) {
    const TextureEntry* src = device_.lookup_texture(pr.src_tex);
    const TextureEntry* dst = device_.lookup_texture(pr.dst_tex);
    if (!src || !dst || !src->resource || !dst->resource) continue;
    if (pr.is_depth) {
      const TextureViewEntry* src_v = device_.lookup_texture_view(pr.src_view);
      const TextureViewEntry* dst_v = device_.lookup_texture_view(pr.dst_view);
      if (src_v && dst_v) {
        resolve_depth_views(src_v, dst_v, pr.width, pr.height, pr.mode);
      }
      continue;
    }
    deferred_->ResolveSubresource(dst->resource.Get(), pr.dst_subresource,
                                  src->resource.Get(), pr.src_subresource, pr.format);
  }
  active_resolves_.clear();
}

// -----------------------------------------------------------------------------
// Dynamic state
// -----------------------------------------------------------------------------
void D3D11CommandListImpl::set_viewport(float x, float y, float width, float height,
                                        float min_depth, float max_depth) {
  D3D11_VIEWPORT vp{};
  vp.TopLeftX = x;
  vp.TopLeftY = y;
  vp.Width = width;
  vp.Height = height;
  vp.MinDepth = min_depth;
  vp.MaxDepth = max_depth;
  deferred_->RSSetViewports(1, &vp);
}

void D3D11CommandListImpl::set_scissor(int32_t x, int32_t y, uint32_t width, uint32_t height) {
  D3D11_RECT rc{x, y, x + static_cast<LONG>(width), y + static_cast<LONG>(height)};
  deferred_->RSSetScissorRects(1, &rc);
}

void D3D11CommandListImpl::set_depth_bias(float constant_factor, float clamp, float slope_factor) {
  PipelineEntry* pe = device_.lookup_pipeline(current_pipeline_);
  if (!pe || pe->is_compute || !pe->dynamic_depth_bias) return;
  // Quantized like the D3D12 bias PSO variants (constant as an integer,
  // slope x100, clamp x1000) so equal parameters share one rasterizer state.
  const int32_t c_q = static_cast<int32_t>(std::lround(constant_factor));
  const int32_t s_q = static_cast<int32_t>(std::lround(slope_factor * 100.0f));
  const int32_t cl_q = static_cast<int32_t>(std::lround(clamp * 1000.0f));
  if (c_q == 0 && s_q == 0 && cl_q == 0) {
    deferred_->RSSetState(pe->raster_state.Get());
    return;
  }
  const uint32_t parts[3] = {static_cast<uint32_t>(c_q), static_cast<uint32_t>(s_q),
                             static_cast<uint32_t>(cl_q)};
  const uint64_t key = fnv1a_hash_bytes(&current_pipeline_, sizeof(current_pipeline_),
                                        fnv1a_hash_bytes(parts, sizeof(parts)));
  auto it = bias_variant_cache_.find(key);
  if (it != bias_variant_cache_.end()) {
    deferred_->RSSetState(it->second.Get());
    return;
  }
  D3D11_RASTERIZER_DESC rd = pe->base_raster_desc;
  rd.DepthBias = c_q;
  rd.DepthBiasClamp = clamp;
  rd.SlopeScaledDepthBias = slope_factor;
  ComPtr<ID3D11RasterizerState> variant;
  if (FAILED(device_.d3d_device()->CreateRasterizerState(&rd, &variant))) {
    deferred_->RSSetState(pe->raster_state.Get());
    return;
  }
  ID3D11RasterizerState* raw = variant.Get();
  bias_variant_cache_.emplace(key, std::move(variant));
  deferred_->RSSetState(raw);
}

void D3D11CommandListImpl::set_blend_constants(const float rgba[4]) {
  if (!rgba) return;
  std::memcpy(blend_constants_, rgba, sizeof(blend_constants_));
  const PipelineEntry* pe = device_.lookup_pipeline(current_pipeline_);
  if (!pe || pe->is_compute) return;
  deferred_->OMSetBlendState(pe->blend_state.Get(), blend_constants_, pe->sample_mask);
}

void D3D11CommandListImpl::set_shading_rate(uint32_t width, uint32_t height) {
  (void)width;
  (void)height;
  // No variable-rate shading on FL 11_0; the engine gates this behind
  // caps().fragment_shading_rate, which is false on this backend.
}

// -----------------------------------------------------------------------------
// Pipeline & bindings
// -----------------------------------------------------------------------------
void D3D11CommandListImpl::bind_pipeline(PipelineHandle pipeline) {
  const PipelineEntry* pe = device_.lookup_pipeline(pipeline);
  if (!pe) return;
  current_pipeline_ = pipeline;
  current_layout_ = pe->layout_handle;
  current_is_compute_ = pe->is_compute;

  if (pe->is_compute) {
    deferred_->VSSetShader(nullptr, nullptr, 0);
    deferred_->PSSetShader(nullptr, nullptr, 0);
    deferred_->CSSetShader(pe->cs.Get(), nullptr, 0);
  } else {
    deferred_->CSSetShader(nullptr, nullptr, 0);
    deferred_->VSSetShader(pe->vs.Get(), nullptr, 0);
    deferred_->PSSetShader(pe->ps.Get(), nullptr, 0);
    deferred_->IASetInputLayout(pe->input_layout.Get());
    deferred_->IASetPrimitiveTopology(pe->topology);
    deferred_->RSSetState(pe->raster_state.Get());
    deferred_->OMSetBlendState(pe->blend_state.Get(), blend_constants_, pe->sample_mask);
    deferred_->OMSetDepthStencilState(pe->depth_state.Get(), 0);
    if (bound_vb_mask_ != 0) vb_dirty_ = true;
  }

  // The new pipeline may remap registers differently; re-apply every bound
  // group so bindings land on the slots this pipeline's shaders expect.
  reapply_bound_groups();
}

void D3D11CommandListImpl::reapply_bound_groups() {
  const PipelineEntry* pe = device_.lookup_pipeline(current_pipeline_);
  if (!pe) return;
  for (uint32_t set = 0; set < bound_groups_.size(); ++set) {
    if (!bound_groups_[set]) continue;
    const BindGroupEntry* ge = device_.lookup_bind_group(bound_groups_[set]);
    if (!ge) continue;
    const BindGroupLayoutEntry* layout = device_.lookup_bind_group_layout(ge->layout);
    if (!layout) continue;
    apply_bind_group(*ge, *layout, pe, current_is_compute_);
  }
  if (bound_bindless_set_ != UINT32_MAX && bound_bindless_group_) {
    const BindGroupEntry* ge = device_.lookup_bind_group(bound_bindless_group_);
    if (ge) {
      const BindGroupLayoutEntry* layout =
          device_.lookup_bind_group_layout(bound_bindless_layout_);
      if (layout) apply_bind_group(*ge, *layout, pe, current_is_compute_);
    }
  }
  // Re-apply push constants: the push-constant cbuffer slot is per-pipeline.
  if (!push_const_staging_.empty() && pe->push_const_cb_slot != UINT32_MAX) {
    push_constants(ShaderStage::All, 0, static_cast<uint32_t>(push_const_staging_.size()),
                   push_const_staging_.data());
  }
}

void D3D11CommandListImpl::bind_group(uint32_t set_index, BindGroupHandle group) {
  if (set_index < bound_groups_.size()) bound_groups_[set_index] = group;
  const PipelineEntry* pe = device_.lookup_pipeline(current_pipeline_);
  if (!pe) return;  // applied when a pipeline is bound
  const BindGroupEntry* ge = device_.lookup_bind_group(group);
  if (!ge) return;
  const BindGroupLayoutEntry* layout = device_.lookup_bind_group_layout(ge->layout);
  if (!layout) return;
  apply_bind_group(*ge, *layout, pe, current_is_compute_);
}

void D3D11CommandListImpl::bind_bindless(uint32_t set_index, const BindlessTable& table) {
  const auto* d3d_table = dynamic_cast<const D3D11BindlessTableImpl*>(&table);
  if (!d3d_table) return;
  bound_bindless_set_ = set_index;
  bound_bindless_group_ = d3d_table->bind_group();
  bound_bindless_layout_ = d3d_table->layout();
  if (set_index < bound_groups_.size()) bound_groups_[set_index] = bound_bindless_group_;
  const PipelineEntry* pe = device_.lookup_pipeline(current_pipeline_);
  if (!pe) return;
  const BindGroupEntry* ge = device_.lookup_bind_group(bound_bindless_group_);
  if (!ge) return;
  const BindGroupLayoutEntry* layout = device_.lookup_bind_group_layout(bound_bindless_layout_);
  if (!layout) return;
  apply_bind_group(*ge, *layout, pe, current_is_compute_);
}

void D3D11CommandListImpl::apply_bind_group(const BindGroupEntry& ge,
                                            const BindGroupLayoutEntry& layout,
                                            const PipelineEntry* pe, bool is_compute) {
  if (is_compute) {
    apply_bind_group_for_stage(ge, layout, pe, ShaderStage::Compute, pe->cs_srv_regs,
                               pe->cs_uav_regs_orig);
    return;
  }
  // Graphics: VS and PS each get exactly the bindings their own stage
  // declares. (A register a stage does not declare is skipped there, which
  // is what keeps a storage buffer from being bound as both SRV and UAV on
  // one stage.)
  apply_bind_group_for_stage(ge, layout, pe, ShaderStage::Vertex, pe->vs_srv_regs,
                             pe->vs_uav_regs_orig);
  apply_bind_group_for_stage(ge, layout, pe, ShaderStage::Fragment, pe->ps_srv_regs,
                             pe->ps_uav_regs_orig);
}

void D3D11CommandListImpl::apply_bind_group_for_stage(
    const BindGroupEntry& ge, const BindGroupLayoutEntry& layout, const PipelineEntry* pe,
    ShaderStage bind_stage, const std::unordered_set<uint32_t>& declared_srv,
    const std::unordered_set<uint32_t>& declared_uav_orig) {
  auto remap_uav = [&](uint32_t reg) -> uint32_t {
    const auto it = pe->uav_remap.find(reg);
    return it != pe->uav_remap.end() ? it->second : reg;
  };
  auto remap_srv = [&](uint32_t reg) -> uint32_t {
    const auto it = pe->srv_remap.find(reg);
    return it != pe->srv_remap.end() ? it->second : reg;
  };
  auto remap_sam = [&](uint32_t reg) -> uint32_t {
    const auto it = pe->sampler_remap.find(reg);
    return it != pe->sampler_remap.end() ? it->second : reg;
  };

  // Per-stage bind lambdas (VS cannot take UAVs in SM 5.0).
  auto set_cbvs = [&](UINT start, UINT count, ID3D11Buffer* const* cbvs) {
    switch (bind_stage) {
      case ShaderStage::Vertex: deferred_->VSSetConstantBuffers(start, count, cbvs); break;
      case ShaderStage::Fragment: deferred_->PSSetConstantBuffers(start, count, cbvs); break;
      case ShaderStage::Compute: deferred_->CSSetConstantBuffers(start, count, cbvs); break;
      default: break;
    }
  };
  auto set_srvs = [&](UINT start, UINT count, ID3D11ShaderResourceView* const* srvs) {
    switch (bind_stage) {
      case ShaderStage::Vertex: deferred_->VSSetShaderResources(start, count, srvs); break;
      case ShaderStage::Fragment: deferred_->PSSetShaderResources(start, count, srvs); break;
      case ShaderStage::Compute: deferred_->CSSetShaderResources(start, count, srvs); break;
      default: break;
    }
  };
  auto set_sams = [&](UINT start, UINT count, ID3D11SamplerState* const* sams) {
    switch (bind_stage) {
      case ShaderStage::Vertex: deferred_->VSSetSamplers(start, count, sams); break;
      case ShaderStage::Fragment: deferred_->PSSetSamplers(start, count, sams); break;
      case ShaderStage::Compute: deferred_->CSSetSamplers(start, count, sams); break;
      default: break;
    }
  };
  auto set_uavs = [&](UINT start, UINT count, ID3D11UnorderedAccessView* const* uavs) {
    switch (bind_stage) {
      // D3D11 has no PSSetUnorderedAccessViews: pixel-shader UAVs are bound
      // at the output-merger stage (KEEP_RENDER_TARGETS leaves RTVs alone).
      case ShaderStage::Fragment: deferred_->OMSetRenderTargetsAndUnorderedAccessViews(D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL, nullptr, nullptr, start, count, uavs, nullptr); break;
      case ShaderStage::Compute: deferred_->CSSetUnorderedAccessViews(start, count, uavs, nullptr); break;
      default: break;  // VS takes no UAVs
    }
  };

  for (const BindGroupLayoutSlotInfo& slot : layout.slots) {
    const uint32_t count = slot.count;
    switch (slot.type) {
      case DescriptorType::UniformBuffer: {
        if (slot.cbv_offset == UINT32_MAX) break;
        std::vector<ID3D11Buffer*> cbvs(count, nullptr);
        for (uint32_t i = 0; i < count; ++i) {
          const uint32_t idx = slot.cbv_offset + i;
          if (idx < ge.cbvs.size()) cbvs[i] = ge.cbvs[idx];
        }
        set_cbvs(slot.shader_reg, count, cbvs.data());
        break;
      }
      case DescriptorType::SampledTexture:
      case DescriptorType::CombinedTextureSampler: {
        if (slot.srv_offset != UINT32_MAX) {
          std::vector<ID3D11ShaderResourceView*> srvs(count, nullptr);
          for (uint32_t i = 0; i < count; ++i) {
            const uint32_t idx = slot.srv_offset + i;
            if (idx < ge.srvs.size()) srvs[i] = ge.srvs[idx];
          }
          for (ID3D11ShaderResourceView* srv : srvs) {
            if (!srv) continue;
            ComPtr<ID3D11Resource> res;
            srv->GetResource(&res);
            if (res) unbind_uavs_of_resource(res.Get());
          }
          const UINT start = remap_srv(slot.shader_reg);
          set_srvs(start, count, srvs.data());
          for (uint32_t i = 0; i < count; ++i) {
            if (!srvs[i]) continue;
            ComPtr<ID3D11Resource> res;
            srvs[i]->GetResource(&res);
            if (res) {
              bound_srvs_.push_back(BoundSrv{res.Get(), bind_stage, start + i});
            }
          }
        }
        if (slot.type == DescriptorType::CombinedTextureSampler &&
            slot.sampler_offset != UINT32_MAX) {
          std::vector<ID3D11SamplerState*> sams(count, nullptr);
          for (uint32_t i = 0; i < count; ++i) {
            const uint32_t idx = slot.sampler_offset + i;
            if (idx < ge.samplers.size()) sams[i] = ge.samplers[idx];
          }
          set_sams(remap_sam(slot.shader_reg), count, sams.data());
        }
        break;
      }
      case DescriptorType::StorageBuffer: {
        // SRV view: only where this stage declares the t register.
        if (slot.srv_offset != UINT32_MAX) {
          std::vector<ID3D11ShaderResourceView*> srvs(count, nullptr);
          bool any = false;
          for (uint32_t i = 0; i < count; ++i) {
            const uint32_t reg = remap_srv(slot.shader_reg + i);
            if (!declared_srv.count(reg)) continue;
            const uint32_t idx = slot.srv_offset + i;
            if (idx < ge.srvs.size()) srvs[i] = ge.srvs[idx];
            if (srvs[i]) any = true;
          }
          if (any) {
            for (ID3D11ShaderResourceView* srv : srvs) {
              if (!srv) continue;
              ComPtr<ID3D11Resource> res;
              srv->GetResource(&res);
              if (res) unbind_uavs_of_resource(res.Get());
            }
            const UINT start = remap_srv(slot.shader_reg);
            set_srvs(start, count, srvs.data());
            for (uint32_t i = 0; i < count; ++i) {
              if (!srvs[i]) continue;
              ComPtr<ID3D11Resource> res;
              srvs[i]->GetResource(&res);
              if (res) {
                bound_srvs_.push_back(BoundSrv{res.Get(), bind_stage, start + i});
              }
            }
          }
        }
        // UAV view: only where this stage declares a UAV at THIS binding's
        // original u register (single element; StorageBuffer UAV slots are
        // only allocated for count==1). The check must use the pre-remap
        // numbers: a remapped UAV from another binding (e.g. gbuf u13 -> u2)
        // must not make this binding look UAV-declared, or binding it as a
        // UAV unbinds the SRV the shader actually reads (VisMaterialShade
        // tile_lists t2 read zeros until this was fixed).
        if (slot.uav_offset != UINT32_MAX && bind_stage != ShaderStage::Vertex) {
          const uint32_t reg = remap_uav(slot.shader_reg);
          if (declared_uav_orig.count(slot.shader_reg)) {
            const uint32_t idx = slot.uav_offset;
            ID3D11UnorderedAccessView* uav = (idx < ge.uavs.size()) ? ge.uavs[idx] : nullptr;
            if (uav) {
              ComPtr<ID3D11Resource> res;
              uav->GetResource(&res);
              if (res) unbind_srvs_of_resource(res.Get());
              set_uavs(reg, 1, &uav);
              if (res) {
                bound_uavs_.push_back(BoundUav{res.Get(), bind_stage, reg});
              }
            }
          }
        }
        break;
      }
      case DescriptorType::StorageTexture: {
        if (slot.uav_offset == UINT32_MAX || bind_stage == ShaderStage::Vertex) break;
        std::vector<ID3D11UnorderedAccessView*> uavs(count, nullptr);
        for (uint32_t i = 0; i < count; ++i) {
          const uint32_t idx = slot.uav_offset + i;
          if (idx < ge.uavs.size()) uavs[i] = ge.uavs[idx];
        }
        for (ID3D11UnorderedAccessView* uav : uavs) {
          if (!uav) continue;
          ComPtr<ID3D11Resource> res;
          uav->GetResource(&res);
          if (res) unbind_srvs_of_resource(res.Get());
        }
        const UINT start = remap_uav(slot.shader_reg);
        set_uavs(start, count, uavs.data());
        for (uint32_t i = 0; i < count; ++i) {
          if (!uavs[i]) continue;
          ComPtr<ID3D11Resource> res;
          uavs[i]->GetResource(&res);
          if (res) {
            bound_uavs_.push_back(BoundUav{res.Get(), bind_stage, start + i});
          }
        }
        break;
      }
      case DescriptorType::Sampler: {
        if (slot.sampler_offset == UINT32_MAX) break;
        std::vector<ID3D11SamplerState*> sams(count, nullptr);
        for (uint32_t i = 0; i < count; ++i) {
          const uint32_t idx = slot.sampler_offset + i;
          if (idx < ge.samplers.size()) sams[i] = ge.samplers[idx];
        }
        set_sams(remap_sam(slot.shader_reg), count, sams.data());
        break;
      }
      case DescriptorType::AccelStruct:
        // No ray tracing on FL 11_0; the slot stays unbound.
        break;
    }
  }
}

void D3D11CommandListImpl::unbind_uavs_of_resource(ID3D11Resource* resource) {
  if (!resource) return;
  for (auto it = bound_uavs_.begin(); it != bound_uavs_.end();) {
    if (it->resource != resource) {
      ++it;
      continue;
    }
    ID3D11UnorderedAccessView* null_uav = nullptr;
    switch (it->stage) {
      case ShaderStage::Fragment:
        // D3D11 has no PSSetUnorderedAccessViews: pixel-shader UAVs are
        // bound at the output-merger stage (KEEP_RENDER_TARGETS leaves the
        // current RTVs/DSV untouched).
        deferred_->OMSetRenderTargetsAndUnorderedAccessViews(
            D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL, nullptr, nullptr,
            it->slot, 1, &null_uav, nullptr);
        break;
      case ShaderStage::Compute:
        deferred_->CSSetUnorderedAccessViews(it->slot, 1, &null_uav, nullptr);
        break;
      default:
        break;
    }
    it = bound_uavs_.erase(it);
  }
}

void D3D11CommandListImpl::unbind_srvs_of_resource(ID3D11Resource* resource) {
  if (!resource) return;
  for (auto it = bound_srvs_.begin(); it != bound_srvs_.end();) {
    if (it->resource != resource) {
      ++it;
      continue;
    }
    ID3D11ShaderResourceView* null_srv = nullptr;
    switch (it->stage) {
      case ShaderStage::Vertex:
        deferred_->VSSetShaderResources(it->slot, 1, &null_srv);
        break;
      case ShaderStage::Fragment:
        deferred_->PSSetShaderResources(it->slot, 1, &null_srv);
        break;
      case ShaderStage::Compute:
        deferred_->CSSetShaderResources(it->slot, 1, &null_srv);
        break;
      default:
        break;
    }
    it = bound_srvs_.erase(it);
  }
}

// -----------------------------------------------------------------------------
// Push constants (emulated with a small DYNAMIC constant buffer)
// -----------------------------------------------------------------------------
void D3D11CommandListImpl::push_constants(ShaderStage stages, uint32_t offset, uint32_t size,
                                          const void* data) {
  if (!data || size == 0) return;
  const PipelineEntry* pe = device_.lookup_pipeline(current_pipeline_);
  if (!pe || pe->push_const_cb_slot == UINT32_MAX) return;
  const PipelineLayoutEntry* pl = device_.lookup_pipeline_layout(pe->layout_handle);
  if (!pl || pl->push_const_bytes == 0) return;

  if (push_const_staging_.size() < pl->push_const_bytes) {
    push_const_staging_.resize(pl->push_const_bytes, 0);
  }
  const uint32_t copy_size = std::min(size, pl->push_const_bytes - std::min(offset, pl->push_const_bytes));
  if (copy_size == 0) return;
  std::memcpy(push_const_staging_.data() + offset, data, copy_size);

  const uint32_t buf_bytes = static_cast<uint32_t>(align_up(pl->push_const_bytes, 16u));
  if (!push_const_buffer_ || push_const_buffer_bytes_ < buf_bytes) {
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = buf_bytes;
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device_.d3d_device()->CreateBuffer(&bd, nullptr, &push_const_buffer_))) return;
    push_const_buffer_bytes_ = buf_bytes;
  }
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(deferred_->Map(push_const_buffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
    return;
  }
  std::memcpy(mapped.pData, push_const_staging_.data(), pl->push_const_bytes);
  deferred_->Unmap(push_const_buffer_.Get(), 0);

  ID3D11Buffer* cb = push_const_buffer_.Get();
  const UINT slot = pe->push_const_cb_slot;
  if (has_flag(stages, ShaderStage::Vertex)) {
    deferred_->VSSetConstantBuffers(slot, 1, &cb);
  }
  if (has_flag(stages, ShaderStage::Fragment)) {
    deferred_->PSSetConstantBuffers(slot, 1, &cb);
  }
  if (has_flag(stages, ShaderStage::Compute)) {
    deferred_->CSSetConstantBuffers(slot, 1, &cb);
  }
}

// -----------------------------------------------------------------------------
// Vertex / index buffers
// -----------------------------------------------------------------------------
void D3D11CommandListImpl::bind_vertex_buffers(uint32_t first_binding,
                                               std::span<const BufferHandle> buffers,
                                               std::span<const uint64_t> offsets) {
  for (size_t i = 0; i < buffers.size(); ++i) {
    const uint32_t slot = first_binding + static_cast<uint32_t>(i);
    if (slot >= bound_vbs_.size()) break;
    bound_vbs_[slot].handle = buffers[i];
    bound_vbs_[slot].offset = (i < offsets.size()) ? offsets[i] : 0ull;
    bound_vb_mask_ |= (1u << slot);
  }
  vb_dirty_ = true;
}

void D3D11CommandListImpl::flush_vertex_buffers() {
  if (!vb_dirty_ || bound_vb_mask_ == 0) return;
  const PipelineEntry* pe = device_.lookup_pipeline(current_pipeline_);
  for (uint32_t slot = 0; slot < static_cast<uint32_t>(bound_vbs_.size()); ++slot) {
    if (!(bound_vb_mask_ & (1u << slot))) continue;
    const BufferEntry* be = device_.lookup_buffer(bound_vbs_[slot].handle);
    if (!be || !be->buffer) continue;
    const uint64_t off = std::min(bound_vbs_[slot].offset, be->allocated_size);
    ID3D11Buffer* buf = be->buffer.Get();
    const UINT stride = pe ? pe->vertex_strides[slot] : 0u;
    const UINT offset = static_cast<UINT>(off);
    deferred_->IASetVertexBuffers(slot, 1, &buf, &stride, &offset);
  }
  vb_dirty_ = false;
}

void D3D11CommandListImpl::bind_index_buffer(BufferHandle buffer, uint64_t offset, IndexType type) {
  const BufferEntry* be = device_.lookup_buffer(buffer);
  if (!be || !be->buffer) return;
  const uint64_t off = std::min(offset, be->allocated_size);
  deferred_->IASetIndexBuffer(be->buffer.Get(),
                              (type == IndexType::Uint16) ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT,
                              static_cast<UINT>(off));
}

// -----------------------------------------------------------------------------
// Draws & dispatches
// -----------------------------------------------------------------------------
void D3D11CommandListImpl::draw(uint32_t vertex_count, uint32_t instance_count,
                                uint32_t first_vertex, uint32_t first_instance) {
  flush_vertex_buffers();
  deferred_->DrawInstanced(vertex_count, instance_count, first_vertex, first_instance);
}

void D3D11CommandListImpl::draw_indexed(uint32_t index_count, uint32_t instance_count,
                                        uint32_t first_index, int32_t vertex_offset,
                                        uint32_t first_instance) {
  flush_vertex_buffers();
  deferred_->DrawIndexedInstanced(index_count, instance_count, first_index, vertex_offset,
                                  first_instance);
}

void D3D11CommandListImpl::draw_indirect(BufferHandle arg_buffer, uint64_t arg_offset,
                                         uint32_t draw_count, uint32_t stride) {
  if (draw_count == 0) return;
  const BufferEntry* arg = device_.lookup_buffer(arg_buffer);
  if (!arg || !arg->buffer) return;
  // GPU indirect draw: the DRAWINDIRECT_ARGS flag (see create_buffer) makes
  // DrawInstancedIndirect read GPU-written (UAV) args correctly. The
  // CPU-read workaround was removed: a CPU read during recording cannot see
  // same-frame GPU writes (the writer is in a deferred list not yet
  // submitted), so it read zeros and skipped the draws.
  const uint32_t eff_stride = std::max(stride, 16u);
  flush_vertex_buffers();
  for (uint32_t i = 0; i < draw_count; ++i) {
    deferred_->DrawInstancedIndirect(arg->buffer.Get(),
                                    static_cast<UINT>(arg_offset + uint64_t(i) * eff_stride));
  }
}

void D3D11CommandListImpl::draw_indexed_indirect_count(BufferHandle arg_buffer, uint64_t arg_offset,
                                                       BufferHandle count_buffer, uint64_t count_offset,
                                                       uint32_t max_draw_count, uint32_t stride) {
  (void)count_buffer;
  (void)count_offset;
  if (max_draw_count == 0) return;
  const BufferEntry* arg = device_.lookup_buffer(arg_buffer);
  if (!arg || !arg->buffer) return;
  // D3D11 has no indirect-count draw. The engine zero-fills the draw command
  // buffer when caps().indirect_count is false (same fallback as MoltenVK),
  // so issuing all max_draw_count indirect draws is correct: the real draws
  // run and the zero-filled tail draws are no-ops (IndexCountPerInstance 0).
  // The 20-byte D3D11_DRAW_INDEXED_INSTANCED_INDIRECT_ARGS layout matches
  // the engine's indexed draw arguments. The count buffer is not read.
  // NOTE (2026-12-09): reverted to GPU indirect to test the
  // DRAWINDIRECT_ARGS flag. The CPU-read version is saved in
  // rhi_d3d11_cmd.cpp.cpuread-backup; restore it if the flag does not fix
  // the indirect draw.
  const uint32_t eff_stride = std::max(stride, 20u);
  flush_vertex_buffers();
  for (uint32_t i = 0; i < max_draw_count; ++i) {
    deferred_->DrawIndexedInstancedIndirect(
        arg->buffer.Get(), static_cast<UINT>(arg_offset + static_cast<uint64_t>(i) * eff_stride));
  }
}

void D3D11CommandListImpl::dispatch(uint32_t group_x, uint32_t group_y, uint32_t group_z) {
  deferred_->Dispatch(group_x, group_y, group_z);
}

void D3D11CommandListImpl::dispatch_indirect(BufferHandle arg_buffer, uint64_t arg_offset) {
  const BufferEntry* arg = device_.lookup_buffer(arg_buffer);
  if (!arg || !arg->buffer) return;
  // GPU indirect dispatch: the DRAWINDIRECT_ARGS flag (see create_buffer)
  // makes DispatchIndirect read GPU-written (UAV) args correctly. The
  // CPU-read workaround was removed: a CPU read during recording cannot see
  // same-frame GPU writes (the classify is in a deferred list not yet
  // submitted when the shade records), so it read zeros and dispatched 0
  // groups, leaving the shade unrun and exposure at 0. The GPU reads the
  // args on the GPU after the classify, with the render-graph barrier.
  deferred_->DispatchIndirect(arg->buffer.Get(), static_cast<UINT>(arg_offset));
}

// -----------------------------------------------------------------------------
// Transfers, clears, blits, and explicit depth resolve
// -----------------------------------------------------------------------------
void D3D11CommandListImpl::update_buffer(BufferHandle dst, uint64_t offset, uint64_t size,
                                         const void* data) {
  if (!data || size == 0) return;
  const BufferEntry* dst_e = device_.lookup_buffer(dst);
  if (!dst_e || !dst_e->buffer) return;
  ComPtr<ID3D11Buffer> staging = allocate_transient_upload(size);
  if (!staging) return;
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(deferred_->Map(staging.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
  std::memcpy(mapped.pData, data, static_cast<size_t>(size));
  deferred_->Unmap(staging.Get(), 0);
  // CopyBufferRegion is a D3D11.1 method; the D3D11.0 equivalent is
  // CopySubresourceRegion with a 1D box over the byte range.
  D3D11_BOX src_box{};
  src_box.left = 0;
  src_box.right = static_cast<UINT>(size);
  src_box.top = 0;
  src_box.bottom = 1;
  src_box.front = 0;
  src_box.back = 1;
  deferred_->CopySubresourceRegion(dst_e->buffer.Get(), 0, static_cast<UINT>(offset), 0, 0,
                                   staging.Get(), 0, &src_box);
}

void D3D11CommandListImpl::fill_buffer(BufferHandle dst, uint64_t offset, uint64_t size,
                                       uint32_t value) {
  if (size == 0) return;
  const BufferEntry* dst_e = device_.lookup_buffer(dst);
  if (!dst_e || !dst_e->buffer || offset >= dst_e->allocated_size) return;
  const uint64_t max_bytes = dst_e->allocated_size - offset;
  const uint64_t eff_size = (size == UINT64_MAX) ? max_bytes : std::min(size, max_bytes);
  if (eff_size == 0) return;
  const uint64_t aligned_size = align_up(eff_size, 4ull);
  ComPtr<ID3D11Buffer> staging = allocate_transient_upload(aligned_size);
  if (!staging) return;
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(deferred_->Map(staging.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
  auto* words = static_cast<uint32_t*>(mapped.pData);
  const size_t count = static_cast<size_t>(aligned_size / 4ull);
  for (size_t i = 0; i < count; ++i) words[i] = value;
  deferred_->Unmap(staging.Get(), 0);
  // CopyBufferRegion is a D3D11.1 method; the D3D11.0 equivalent is
  // CopySubresourceRegion with a 1D box over the byte range.
  D3D11_BOX src_box{};
  src_box.left = 0;
  src_box.right = static_cast<UINT>(eff_size);
  src_box.top = 0;
  src_box.bottom = 1;
  src_box.front = 0;
  src_box.back = 1;
  deferred_->CopySubresourceRegion(dst_e->buffer.Get(), 0, static_cast<UINT>(offset), 0, 0,
                                   staging.Get(), 0, &src_box);
}

void D3D11CommandListImpl::copy_buffer(BufferHandle src, uint64_t src_offset, BufferHandle dst,
                                       uint64_t dst_offset, uint64_t size) {
  if (size == 0) return;
  const BufferEntry* s = device_.lookup_buffer(src);
  const BufferEntry* d = device_.lookup_buffer(dst);
  if (!s || !d || !s->buffer || !d->buffer) return;
  // CopyBufferRegion is a D3D11.1 method; the D3D11.0 equivalent is
  // CopySubresourceRegion with a 1D box over the byte range.
  D3D11_BOX src_box{};
  src_box.left = static_cast<UINT>(src_offset);
  src_box.right = src_box.left + static_cast<UINT>(size);
  src_box.top = 0;
  src_box.bottom = 1;
  src_box.front = 0;
  src_box.back = 1;
  deferred_->CopySubresourceRegion(d->buffer.Get(), 0, static_cast<UINT>(dst_offset), 0, 0,
                                   s->buffer.Get(), 0, &src_box);
}

void D3D11CommandListImpl::copy_buffer_to_texture(BufferHandle src, TextureHandle dst,
                                                  std::span<const BufferTextureCopy> regions) {
  const BufferEntry* s = device_.lookup_buffer(src);
  const TextureEntry* d = device_.lookup_texture(dst);
  if (!s || !d || !s->buffer || !d->resource) return;

  // CPU source pointer for the upload buffer: the persistent map when the
  // buffer has one (the engine's staging buffers are persistently mapped),
  // else the shadow refreshed by unmap_buffer. D3D11 cannot copy buffer ->
  // texture on the GPU, so the upload goes through UpdateSubresource, which
  // copies the data into the deferred command list at record time. The
  // caller must have finished writing (unmapped) before recording the copy.
  const uint8_t* src_cpu = nullptr;
  if (s->persistent_map) {
    src_cpu = static_cast<const uint8_t*>(s->persistent_map);
  } else if (!s->cpu_shadow.empty()) {
    src_cpu = s->cpu_shadow.data();
  }
  if (!src_cpu) return;  // no CPU-visible data (GPU-filled buffer); not uploadable on D3D11

  const uint32_t bpb = format_bytes_per_block(d->format);
  const uint32_t bext = format_block_extent(d->format);
  if (bpb == 0 || bext == 0) return;

  for (const BufferTextureCopy& r : regions) {
    // Engine mip L lives at created mip L - mip_base; mips below mip_base
    // were capped away, so their upload data is dropped (that is the cap).
    if (r.mip_level < d->mip_base) continue;
    const uint32_t created_mip = r.mip_level - d->mip_base;
    if (created_mip >= d->mip_levels) continue;
    const uint32_t w = r.width ? r.width : std::max(d->width >> r.mip_level, 1u);
    const uint32_t h = r.height ? r.height : std::max(d->height >> r.mip_level, 1u);
    const uint32_t depth = std::max(r.depth, 1u);
    const uint32_t row_pixels = r.buffer_row_length ? r.buffer_row_length : w;
    const uint32_t blocks_x = (row_pixels + bext - 1u) / bext;
    const uint32_t blocks_y = (h + bext - 1u) / bext;
    const uint64_t src_row_pitch = static_cast<uint64_t>(blocks_x) * bpb;
    const uint64_t slice_bytes = src_row_pitch * blocks_y * depth;
    const uint32_t layer_count = std::max(r.layer_count, 1u);

    for (uint32_t layer = 0; layer < layer_count; ++layer) {
      const uint64_t slice_src_offset =
          r.buffer_offset + static_cast<uint64_t>(layer) * slice_bytes;
      const UINT sub = calc_subresource_d3d11(created_mip, r.base_layer + layer, 0,
                                              d->mip_levels, d->array_layers);
      D3D11_BOX box{};
      box.left = static_cast<UINT>(r.tex_x);
      box.top = static_cast<UINT>(r.tex_y);
      box.front = static_cast<UINT>(r.tex_z);
      box.right = static_cast<UINT>(r.tex_x) + w;
      box.bottom = static_cast<UINT>(r.tex_y) + h;
      box.back = static_cast<UINT>(r.tex_z) + depth;
      const bool is_3d = (d->type == TextureType::Tex3D);
      const uint64_t src_slice_pitch = src_row_pitch * blocks_y;
      deferred_->UpdateSubresource(d->resource.Get(), sub, &box,
                                   src_cpu + slice_src_offset,
                                   static_cast<UINT>(src_row_pitch),
                                   is_3d ? static_cast<UINT>(src_slice_pitch) : 0u);
    }
  }
}

void D3D11CommandListImpl::copy_texture_to_buffer(TextureHandle src, BufferHandle dst,
                                                  std::span<const BufferTextureCopy> regions) {
  const TextureEntry* s = device_.lookup_texture(src);
  const BufferEntry* d = device_.lookup_buffer(dst);
  if (!s || !d || !s->resource || !d->buffer) return;

  const uint32_t bpb = format_bytes_per_block(s->format);
  const uint32_t bext = format_block_extent(s->format);
  if (bpb == 0 || bext == 0) return;

  // D3D11 cannot copy texture -> buffer on the GPU and cannot Map for read
  // on a deferred context. The copy into a STAGING texture is recorded here;
  // the CPU readback into the destination buffer is deferred to
  // drain_pending_readbacks() after the list executes.
  for (const BufferTextureCopy& r : regions) {
    if (r.mip_level < s->mip_base) continue;
    const uint32_t created_mip = r.mip_level - s->mip_base;
    if (created_mip >= s->mip_levels) continue;
    const uint32_t w = r.width ? r.width : std::max(s->width >> r.mip_level, 1u);
    const uint32_t h = r.height ? r.height : std::max(s->height >> r.mip_level, 1u);
    const uint32_t depth = std::max(r.depth, 1u);
    const uint32_t row_pixels = r.buffer_row_length ? r.buffer_row_length : w;
    const uint32_t blocks_x = (row_pixels + bext - 1u) / bext;
    const uint32_t blocks_y = (h + bext - 1u) / bext;
    const uint64_t dst_row_pitch = static_cast<uint64_t>(blocks_x) * bpb;
    const uint64_t slice_bytes = dst_row_pitch * blocks_y * depth;
    const uint32_t layer_count = std::max(r.layer_count, 1u);
    const uint32_t mw = std::max(s->width >> r.mip_level, 1u);
    const uint32_t mh = std::max(s->height >> r.mip_level, 1u);

    for (uint32_t layer = 0; layer < layer_count; ++layer) {
      // One STAGING texture per layer slice (mip-sized, single subresource).
      ComPtr<ID3D11Resource> staging_tex;
      if (s->type == TextureType::Tex3D) {
        D3D11_TEXTURE3D_DESC td{};
        td.Width = mw;
        td.Height = mh;
        td.Depth = std::max(s->depth >> r.mip_level, 1u);
        td.MipLevels = 1;
        td.Format = s->resource_format;
        td.Usage = D3D11_USAGE_STAGING;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture3D> t3d;
        if (FAILED(device_.d3d_device()->CreateTexture3D(&td, nullptr, &t3d))) continue;
        staging_tex = t3d;
      } else {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = mw;
        td.Height = mh;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = s->resource_format;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_STAGING;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> t2d;
        if (FAILED(device_.d3d_device()->CreateTexture2D(&td, nullptr, &t2d))) continue;
        staging_tex = t2d;
      }

      const UINT src_sub = calc_subresource_d3d11(created_mip, r.base_layer + layer, 0,
                                                  s->mip_levels, s->array_layers);
      D3D11_BOX box{};
      box.left = static_cast<UINT>(r.tex_x);
      box.top = static_cast<UINT>(r.tex_y);
      box.front = static_cast<UINT>(r.tex_z);
      box.right = static_cast<UINT>(r.tex_x) + w;
      box.bottom = static_cast<UINT>(r.tex_y) + h;
      box.back = static_cast<UINT>(r.tex_z) + depth;
      deferred_->CopySubresourceRegion(staging_tex.Get(), 0, 0, 0, 0, s->resource.Get(),
                                       src_sub, &box);

      PendingReadback rb{};
      rb.staging_tex = staging_tex;
      rb.dst_buffer = dst;
      rb.dst_offset = r.buffer_offset + static_cast<uint64_t>(layer) * slice_bytes;
      rb.dst_row_pitch = dst_row_pitch;
      rb.src_x_blocks = static_cast<uint32_t>(r.tex_x) / bext;
      rb.src_y_blocks = static_cast<uint32_t>(r.tex_y) / bext;
      rb.src_z = static_cast<uint32_t>(r.tex_z);
      rb.row_blocks = blocks_y;
      rb.depth = depth;
      rb.bytes_per_block = bpb;
      pending_readbacks_.push_back(std::move(rb));
    }
  }
}

void D3D11CommandListImpl::drain_pending_readbacks() {
  if (pending_readbacks_.empty()) return;
  device_.gpu_wait_idle();
  for (const PendingReadback& rb : pending_readbacks_) {
    const BufferEntry* dst = device_.lookup_buffer(rb.dst_buffer);
    if (!dst || !dst->buffer || !rb.staging_tex) continue;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(device_.immediate()->Map(rb.staging_tex.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
      continue;
    }
    uint8_t* dst_ptr = nullptr;
    bool dst_mapped_here = false;
    if (dst->persistent_map) {
      dst_ptr = static_cast<uint8_t*>(dst->persistent_map);
    } else if (dst->d3d_usage == D3D11_USAGE_STAGING) {
      D3D11_MAPPED_SUBRESOURCE dmapped{};
      if (SUCCEEDED(device_.immediate()->Map(dst->buffer.Get(), 0, D3D11_MAP_WRITE, 0,
                                              &dmapped))) {
        dst_ptr = static_cast<uint8_t*>(dmapped.pData);
        dst_mapped_here = true;
      }
    }
    if (dst_ptr) {
      const uint8_t* src_base = static_cast<const uint8_t*>(mapped.pData);
      for (uint32_t z = 0; z < rb.depth; ++z) {
        for (uint32_t row = 0; row < rb.row_blocks; ++row) {
          const uint8_t* src_row = src_base + (rb.src_z + z) * mapped.DepthPitch +
                                   (rb.src_y_blocks + row) * mapped.RowPitch +
                                   rb.src_x_blocks * rb.bytes_per_block;
          uint8_t* dst_row = dst_ptr + rb.dst_offset +
                             (static_cast<uint64_t>(z) * rb.row_blocks + row) * rb.dst_row_pitch;
          std::memcpy(dst_row, src_row, static_cast<size_t>(rb.dst_row_pitch));
        }
      }
    }
    if (dst_mapped_here) device_.immediate()->Unmap(dst->buffer.Get(), 0);
    device_.immediate()->Unmap(rb.staging_tex.Get(), 0);
  }
  pending_readbacks_.clear();
}

void D3D11CommandListImpl::copy_texture(TextureHandle src, TextureHandle dst,
                                        const TextureCopyRegion& region) {
  const TextureEntry* s = device_.lookup_texture(src);
  const TextureEntry* d = device_.lookup_texture(dst);
  if (!s || !d || !s->resource || !d->resource) return;

  D3D11_BOX box{};
  box.left = static_cast<UINT>(region.src_x);
  box.top = static_cast<UINT>(region.src_y);
  box.front = 0;
  box.right = static_cast<UINT>(region.src_x) + region.width;
  box.bottom = static_cast<UINT>(region.src_y) + region.height;
  box.back = 1;

  for (uint32_t layer = 0; layer < std::max(region.layer_count, 1u); ++layer) {
    // Engine mips map to created mips by subtracting mip_base; skip mips
    // that were capped away on either side.
    if (region.src_mip < s->mip_base || region.dst_mip < d->mip_base) continue;
    const uint32_t src_mip = region.src_mip - s->mip_base;
    const uint32_t dst_mip = region.dst_mip - d->mip_base;
    if (src_mip >= s->mip_levels || dst_mip >= d->mip_levels) continue;
    const UINT src_sub = calc_subresource_d3d11(src_mip, region.src_layer + layer, 0,
                                                s->mip_levels, s->array_layers);
    const UINT dst_sub = calc_subresource_d3d11(dst_mip, region.dst_layer + layer, 0,
                                                d->mip_levels, d->array_layers);
    deferred_->CopySubresourceRegion(d->resource.Get(), dst_sub, static_cast<UINT>(region.dst_x),
                                     static_cast<UINT>(region.dst_y), 0, s->resource.Get(),
                                     src_sub, &box);
  }
}

void D3D11CommandListImpl::blit(TextureHandle src, TextureHandle dst,
                                const TextureBlitRegion& region, Filter filter) {
  (void)filter;  // D3D11 has no filtered blit between textures; copy the overlap
  const TextureEntry* s = device_.lookup_texture(src);
  const TextureEntry* d = device_.lookup_texture(dst);
  if (!s || !d || !s->resource || !d->resource) return;

  const uint32_t sw = static_cast<uint32_t>(std::max(region.src_x1 - region.src_x0, 0));
  const uint32_t sh = static_cast<uint32_t>(std::max(region.src_y1 - region.src_y0, 0));
  const uint32_t dw = static_cast<uint32_t>(std::max(region.dst_x1 - region.dst_x0, 0));
  const uint32_t dh = static_cast<uint32_t>(std::max(region.dst_y1 - region.dst_y0, 0));
  const uint32_t cw = std::min(sw, dw);
  const uint32_t ch = std::min(sh, dh);
  if (cw == 0 || ch == 0) return;

  TextureCopyRegion cr{};
  cr.src_mip = region.src_mip;
  cr.src_layer = region.src_layer;
  cr.src_x = region.src_x0;
  cr.src_y = region.src_y0;
  cr.dst_mip = region.dst_mip;
  cr.dst_layer = region.dst_layer;
  cr.dst_x = region.dst_x0;
  cr.dst_y = region.dst_y0;
  cr.width = cw;
  cr.height = ch;
  cr.layer_count = region.layer_count;
  cr.is_depth = region.is_depth;
  copy_texture(src, dst, cr);
}

void D3D11CommandListImpl::clear_color_texture(TextureHandle dst, const float rgba[4]) {
  if (!rgba) return;
  const TextureEntry* te = device_.lookup_texture(dst);
  if (!te || !te->resource || !has_flag(te->usage, TextureUsage::ColorAttachment)) return;
  // Build a temporary RTV for mip 0 / layer 0 (the engine clears whole
  // textures; per-mip clears are not used by the render graph).
  D3D11_RENDER_TARGET_VIEW_DESC rtv{};
  rtv.Format = to_dxgi_format(te->format);
  if (te->sample_count > 1) {
    rtv.ViewDimension = (te->array_layers > 1) ? D3D11_RTV_DIMENSION_TEXTURE2DMSARRAY
                                               : D3D11_RTV_DIMENSION_TEXTURE2DMS;
    if (te->array_layers > 1) {
      rtv.Texture2DMSArray.FirstArraySlice = 0;
      rtv.Texture2DMSArray.ArraySize = te->array_layers;
    }
  } else if (te->type == TextureType::Tex3D) {
    rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE3D;
    rtv.Texture3D.MipSlice = 0;
    rtv.Texture3D.FirstWSlice = 0;
    rtv.Texture3D.WSize = te->depth;
  } else if (te->array_layers > 1) {
    rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
    rtv.Texture2DArray.MipSlice = 0;
    rtv.Texture2DArray.FirstArraySlice = 0;
    rtv.Texture2DArray.ArraySize = te->array_layers;
  } else {
    rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    rtv.Texture2D.MipSlice = 0;
  }
  ComPtr<ID3D11RenderTargetView> view;
  if (FAILED(device_.d3d_device()->CreateRenderTargetView(te->resource.Get(), &rtv, &view))) {
    return;
  }
  deferred_->ClearRenderTargetView(view.Get(), rgba);
}

void D3D11CommandListImpl::clear_depth_texture(TextureHandle dst, float depth) {
  const TextureEntry* te = device_.lookup_texture(dst);
  if (!te || !te->resource || !has_flag(te->usage, TextureUsage::DepthAttachment)) return;
  D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
  dsv.Format = to_dxgi_dsv_format(te->format);
  if (te->sample_count > 1) {
    dsv.ViewDimension = (te->array_layers > 1) ? D3D11_DSV_DIMENSION_TEXTURE2DMSARRAY
                                               : D3D11_DSV_DIMENSION_TEXTURE2DMS;
    if (te->array_layers > 1) {
      dsv.Texture2DMSArray.FirstArraySlice = 0;
      dsv.Texture2DMSArray.ArraySize = te->array_layers;
    }
  } else if (te->array_layers > 1) {
    dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
    dsv.Texture2DArray.MipSlice = 0;
    dsv.Texture2DArray.FirstArraySlice = 0;
    dsv.Texture2DArray.ArraySize = te->array_layers;
  } else {
    dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    dsv.Texture2D.MipSlice = 0;
  }
  ComPtr<ID3D11DepthStencilView> view;
  if (FAILED(device_.d3d_device()->CreateDepthStencilView(te->resource.Get(), &dsv, &view))) {
    return;
  }
  deferred_->ClearDepthStencilView(view.Get(), D3D11_CLEAR_DEPTH, depth, 0);
}

// -----------------------------------------------------------------------------
// Explicit depth resolve (compute shader; D3D11 ResolveSubresource has no
// depth support)
// -----------------------------------------------------------------------------
ID3D11ComputeShader* D3D11CommandListImpl::depth_resolve_cs() {
  if (depth_resolve_cs_) return depth_resolve_cs_.Get();
  ComPtr<ID3DBlob> blob;
  ComPtr<ID3DBlob> errors;
  HRESULT hr = D3DCompile(kDepthResolveCsHlsl, std::strlen(kDepthResolveCsHlsl), nullptr,
                          nullptr, nullptr, "main", "cs_5_0",
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &errors);
  if (FAILED(hr)) return nullptr;
  if (FAILED(device_.d3d_device()->CreateComputeShader(blob->GetBufferPointer(),
                                                       blob->GetBufferSize(), nullptr,
                                                       &depth_resolve_cs_))) {
    return nullptr;
  }
  D3D11_BUFFER_DESC bd{};
  bd.ByteWidth = 16;  // 4 x uint32: width, height, sample_count, mode
  bd.Usage = D3D11_USAGE_DYNAMIC;
  bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
  if (FAILED(device_.d3d_device()->CreateBuffer(&bd, nullptr, &depth_resolve_params_))) {
    depth_resolve_cs_.Reset();
    return nullptr;
  }
  return depth_resolve_cs_.Get();
}

void D3D11CommandListImpl::resolve_depth_views(const TextureViewEntry* src_v,
                                               const TextureViewEntry* dst_v,
                                               uint32_t width, uint32_t height,
                                               ResolveMode mode) {
  if (!src_v || !dst_v || !src_v->srv || !dst_v->uav) return;
  const TextureEntry* src_t = device_.lookup_texture(src_v->texture);
  if (!src_t || src_t->sample_count <= 1) return;
  ID3D11ComputeShader* cs = depth_resolve_cs();
  if (!cs || !depth_resolve_params_) return;

  // Mode mapping matches the D3D12 backend: Average averages the samples,
  // anything else takes the minimum sample (closest depth).
  const uint32_t cs_mode = (mode == ResolveMode::Average) ? 1u : 2u;
  const uint32_t params[4] = {width, height, src_t->sample_count, cs_mode};
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(deferred_->Map(depth_resolve_params_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0,
                            &mapped))) {
    return;
  }
  std::memcpy(mapped.pData, params, sizeof(params));
  deferred_->Unmap(depth_resolve_params_.Get(), 0);

  // The source must not be bound as DSV while it is sampled; end_render_pass
  // already unbound the render targets before calling this.
  unbind_uavs_of_resource(src_t->resource.Get());
  ID3D11ShaderResourceView* srv = src_v->srv.Get();
  ID3D11UnorderedAccessView* uav = dst_v->uav.Get();
  ID3D11Buffer* cb = depth_resolve_params_.Get();
  deferred_->CSSetShader(cs, nullptr, 0);
  deferred_->CSSetShaderResources(0, 1, &srv);
  deferred_->CSSetUnorderedAccessViews(0, 1, &uav, nullptr);
  deferred_->CSSetConstantBuffers(0, 1, &cb);
  deferred_->Dispatch((width + 7u) / 8u, (height + 7u) / 8u, 1u);
  // Unbind so the next pass can use these resources without aliasing errors.
  ID3D11ShaderResourceView* null_srv = nullptr;
  ID3D11UnorderedAccessView* null_uav = nullptr;
  deferred_->CSSetShaderResources(0, 1, &null_srv);
  deferred_->CSSetUnorderedAccessViews(0, 1, &null_uav, nullptr);
  deferred_->CSSetShader(nullptr, nullptr, 0);
}

void D3D11CommandListImpl::resolve_depth(TextureViewHandle msaa_depth,
                                         TextureViewHandle resolved_depth, uint32_t width,
                                         uint32_t height, ResolveMode mode) {
  const TextureViewEntry* src_v = device_.lookup_texture_view(msaa_depth);
  const TextureViewEntry* dst_v = device_.lookup_texture_view(resolved_depth);
  if (!src_v || !dst_v) return;
  resolve_depth_views(src_v, dst_v, width, height, mode);
}

// -----------------------------------------------------------------------------
// Hardware ray tracing commands (unsupported on FL 11_0; no-ops)
// -----------------------------------------------------------------------------
void D3D11CommandListImpl::cmd_build_blas(const BlasBuildDesc& desc) {
  (void)desc;
  // No ray tracing on FL 11_0 (caps.rt_pipeline is false; the engine must
  // never issue these commands on this backend).
}

void D3D11CommandListImpl::cmd_write_blas_compacted_size(AccelStructHandle blas,
                                                         QueryPoolHandle pool,
                                                         uint32_t query_index) {
  (void)blas;
  (void)pool;
  (void)query_index;
}

void D3D11CommandListImpl::cmd_copy_compact_blas(AccelStructHandle src, AccelStructHandle dst) {
  (void)src;
  (void)dst;
}

void D3D11CommandListImpl::cmd_build_tlas(const TlasBuildDesc& desc) {
  (void)desc;
}

}  // namespace d3d11
}  // namespace shift::rhi
