// DirectX 11 RHI backend (Feature Level 11_0) for shift-engine.
//
// Target: GTX 570 (Fermi, ~1.25 GiB VRAM). DX11 is the card's native API; it
// cannot run Vulkan 1.3 or DirectX 12. This backend mirrors the D3D12 backend's
// structure and implements the same shift::rhi::Device interface, with
// FL 11_0-compatible fallbacks documented inline wherever the engine asks for
// something the hardware cannot do.
#include "rhi_d3d11_internal.h"

#include <d3dcompiler.h>

#ifdef SHIFT_RHI_HAS_SDL3
#include <SDL3/SDL.h>
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

namespace shift::rhi {
namespace d3d11 {

namespace {

std::string hr_err(const char* what, HRESULT hr) {
  char buf[64];
  std::snprintf(buf, sizeof(buf), "0x%08X", static_cast<unsigned int>(hr));
  return std::string(what) + " failed (HRESULT " + buf + ")";
}

std::string wide_to_utf8(const wchar_t* wstr) {
  if (!wstr || !*wstr) return {};
  const int len = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
  if (len <= 1) return {};
  std::string out(static_cast<size_t>(len - 1), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out.data(), len, nullptr, nullptr);
  return out;
}

// Case-insensitive substring match for DeviceDesc::preferred_adapter.
bool name_contains_ci(const std::string& name, const std::string& needle) {
  if (needle.empty()) return true;
  std::string hay = name, ndl = needle;
  for (char& c : hay) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  for (char& c : ndl) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return hay.find(ndl) != std::string::npos;
}

void set_d3d11_debug_name(ID3D11DeviceChild* obj, const char* name) {
  if (!obj || !name || !*name) return;
  obj->SetPrivateData(WKPDID_D3DDebugObjectName, static_cast<UINT>(std::strlen(name)), name);
}

uint64_t fnv1a_hash(const void* data, size_t size, uint64_t seed = 14695981039346656037ull) noexcept {
  const auto* p = static_cast<const uint8_t*>(data);
  uint64_t h = seed;
  for (size_t i = 0; i < size; ++i) {
    h ^= static_cast<uint64_t>(p[i]);
    h *= 1099511628211ull;
  }
  return h;
}

UINT calc_subresource(UINT mip_slice, UINT array_slice, UINT plane_slice,
                      UINT mip_levels, UINT array_size) noexcept {
  return mip_slice + array_slice * mip_levels + plane_slice * mip_levels * array_size;
}

// D3D11 has no D3D11_SHADER_COMPONENT_MAPPING enum: those names are
// D3D12-only. D3D11_SHADER_RESOURCE_VIEW_DESC1.Shader4ComponentMapping is a
// plain UINT using the same 3-bits-per-component encoding as D3D12
// (component i in bits [3i, 3i+3), bit 12 always set), so define it here.
constexpr UINT kShaderCompFrom0 = 0;
constexpr UINT kShaderCompFrom1 = 1;
constexpr UINT kShaderCompFrom2 = 2;
constexpr UINT kShaderCompFrom3 = 3;
constexpr UINT kShaderCompForce0 = 4;
constexpr UINT kShaderCompForce1 = 5;

UINT map_component(ComponentSwizzle s, UINT identity) noexcept {
  switch (s) {
    case ComponentSwizzle::Identity: return identity;
    case ComponentSwizzle::Zero: return kShaderCompForce0;
    case ComponentSwizzle::One: return kShaderCompForce1;
    case ComponentSwizzle::R: return kShaderCompFrom0;
    case ComponentSwizzle::G: return kShaderCompFrom1;
    case ComponentSwizzle::B: return kShaderCompFrom2;
    case ComponentSwizzle::A: return kShaderCompFrom3;
  }
  return identity;
}

}  // namespace

// -----------------------------------------------------------------------------
// Format & state translators (DXGI formats are shared with D3D12)
// -----------------------------------------------------------------------------
DXGI_FORMAT to_dxgi_format(Format fmt) noexcept {
  switch (fmt) {
    case Format::Undefined:    return DXGI_FORMAT_UNKNOWN;
    case Format::R8Unorm:      return DXGI_FORMAT_R8_UNORM;
    case Format::Rgba8Unorm:   return DXGI_FORMAT_R8G8B8A8_UNORM;
    case Format::Rgba8Srgb:    return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    case Format::Rgba8Snorm:   return DXGI_FORMAT_R8G8B8A8_SNORM;
    case Format::Bgra8Unorm:   return DXGI_FORMAT_B8G8R8A8_UNORM;
    case Format::Bgra8Srgb:    return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    case Format::Rgb10A2Unorm: return DXGI_FORMAT_R10G10B10A2_UNORM;
    case Format::Rg16Unorm:    return DXGI_FORMAT_R16G16_UNORM;
    case Format::Rg16Sfloat:   return DXGI_FORMAT_R16G16_FLOAT;
    case Format::Rgba16Sfloat: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case Format::Rgba16Snorm:  return DXGI_FORMAT_R16G16B16A16_SNORM;
    case Format::Rgba16Sint:   return DXGI_FORMAT_R16G16B16A16_SINT;
    case Format::R32Sfloat:    return DXGI_FORMAT_R32_FLOAT;
    case Format::R32Uint:      return DXGI_FORMAT_R32_UINT;
    case Format::Rg32Sfloat:   return DXGI_FORMAT_R32G32_FLOAT;
    case Format::Rg32Uint:     return DXGI_FORMAT_R32G32_UINT;
    case Format::Rgb32Sfloat:  return DXGI_FORMAT_R32G32B32_FLOAT;
    case Format::Rgba32Sfloat: return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case Format::Rgba32Uint:   return DXGI_FORMAT_R32G32B32A32_UINT;
    case Format::D32Sfloat:    return DXGI_FORMAT_D32_FLOAT;
    case Format::D16Unorm:     return DXGI_FORMAT_D16_UNORM;
    case Format::Bc1RgbaUnorm: return DXGI_FORMAT_BC1_UNORM;
    case Format::Bc1RgbaSrgb:  return DXGI_FORMAT_BC1_UNORM_SRGB;
    case Format::Bc2Unorm:     return DXGI_FORMAT_BC2_UNORM;
    case Format::Bc2Srgb:      return DXGI_FORMAT_BC2_UNORM_SRGB;
    case Format::Bc3Unorm:     return DXGI_FORMAT_BC3_UNORM;
    case Format::Bc3Srgb:      return DXGI_FORMAT_BC3_UNORM_SRGB;
    case Format::Bc4Unorm:     return DXGI_FORMAT_BC4_UNORM;
    case Format::Bc5Unorm:     return DXGI_FORMAT_BC5_UNORM;
    case Format::Count:        return DXGI_FORMAT_UNKNOWN;
  }
  return DXGI_FORMAT_UNKNOWN;
}

DXGI_FORMAT to_dxgi_resource_format(Format fmt, TextureUsage usage) noexcept {
  (void)usage;
  // Depth textures are always created typeless so both a DSV (D32_FLOAT /
  // D16_UNORM) and an SRV (R32_FLOAT / R16_UNORM, needed for the MSAA depth
  // resolve path and for sampling depth as a texture) can be created.
  if (format_is_depth(fmt)) {
    if (fmt == Format::D32Sfloat) return DXGI_FORMAT_R32_TYPELESS;
    if (fmt == Format::D16Unorm) return DXGI_FORMAT_R16_TYPELESS;
  }
  return to_dxgi_format(fmt);
}

DXGI_FORMAT to_dxgi_srv_format(Format fmt) noexcept {
  if (fmt == Format::D32Sfloat) return DXGI_FORMAT_R32_FLOAT;
  if (fmt == Format::D16Unorm) return DXGI_FORMAT_R16_UNORM;
  return to_dxgi_format(fmt);
}

DXGI_FORMAT to_dxgi_dsv_format(Format fmt) noexcept {
  if (fmt == Format::D32Sfloat) return DXGI_FORMAT_D32_FLOAT;
  if (fmt == Format::D16Unorm) return DXGI_FORMAT_D16_UNORM;
  return to_dxgi_format(fmt);
}

Format from_dxgi_format(DXGI_FORMAT fmt) noexcept {
  switch (fmt) {
    case DXGI_FORMAT_R8_UNORM:               return Format::R8Unorm;
    case DXGI_FORMAT_R8G8B8A8_UNORM:         return Format::Rgba8Unorm;
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:    return Format::Rgba8Srgb;
    case DXGI_FORMAT_R8G8B8A8_SNORM:         return Format::Rgba8Snorm;
    case DXGI_FORMAT_B8G8R8A8_UNORM:         return Format::Bgra8Unorm;
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:    return Format::Bgra8Srgb;
    case DXGI_FORMAT_R10G10B10A2_UNORM:      return Format::Rgb10A2Unorm;
    case DXGI_FORMAT_R16G16_UNORM:           return Format::Rg16Unorm;
    case DXGI_FORMAT_R16G16_FLOAT:           return Format::Rg16Sfloat;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:     return Format::Rgba16Sfloat;
    case DXGI_FORMAT_R16G16B16A16_SNORM:     return Format::Rgba16Snorm;
    case DXGI_FORMAT_R16G16B16A16_SINT:      return Format::Rgba16Sint;
    case DXGI_FORMAT_R32_FLOAT:              return Format::R32Sfloat;
    case DXGI_FORMAT_R32_UINT:               return Format::R32Uint;
    case DXGI_FORMAT_R32G32_FLOAT:           return Format::Rg32Sfloat;
    case DXGI_FORMAT_R32G32_UINT:            return Format::Rg32Uint;
    case DXGI_FORMAT_R32G32B32_FLOAT:        return Format::Rgb32Sfloat;
    case DXGI_FORMAT_R32G32B32A32_FLOAT:     return Format::Rgba32Sfloat;
    case DXGI_FORMAT_R32G32B32A32_UINT:      return Format::Rgba32Uint;
    case DXGI_FORMAT_D32_FLOAT:              return Format::D32Sfloat;
    case DXGI_FORMAT_D16_UNORM:              return Format::D16Unorm;
    case DXGI_FORMAT_BC1_UNORM:              return Format::Bc1RgbaUnorm;
    case DXGI_FORMAT_BC1_UNORM_SRGB:         return Format::Bc1RgbaSrgb;
    case DXGI_FORMAT_BC2_UNORM:              return Format::Bc2Unorm;
    case DXGI_FORMAT_BC2_UNORM_SRGB:         return Format::Bc2Srgb;
    case DXGI_FORMAT_BC3_UNORM:              return Format::Bc3Unorm;
    case DXGI_FORMAT_BC3_UNORM_SRGB:         return Format::Bc3Srgb;
    case DXGI_FORMAT_BC4_UNORM:              return Format::Bc4Unorm;
    case DXGI_FORMAT_BC5_UNORM:              return Format::Bc5Unorm;
    default:                                 return Format::Undefined;
  }
}

UINT to_dxgi_swizzle_mapping(const SwizzleMapping& s) noexcept {
  const UINT r = map_component(s.r, kShaderCompFrom0);
  const UINT g = map_component(s.g, kShaderCompFrom1);
  const UINT b = map_component(s.b, kShaderCompFrom2);
  const UINT a = map_component(s.a, kShaderCompFrom3);
  return (r & 0x7u) | ((g & 0x7u) << 3) | ((b & 0x7u) << 6) | ((a & 0x7u) << 9) |
         (1u << 12);
}

D3D11_FILTER to_d3d11_filter(Filter min_f, Filter mag_f, Filter mip_f,
                             bool compare, bool aniso) noexcept {
  if (aniso) {
    return compare ? D3D11_FILTER_COMPARISON_ANISOTROPIC : D3D11_FILTER_ANISOTROPIC;
  }
  const bool min_lin = (min_f == Filter::Linear);
  const bool mag_lin = (mag_f == Filter::Linear);
  const bool mip_lin = (mip_f == Filter::Linear);
  if (compare) {
    if (min_lin && mag_lin && mip_lin) return D3D11_FILTER_COMPARISON_MIN_MAG_MIP_LINEAR;
    if (min_lin && mag_lin) return D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    if (min_lin) return D3D11_FILTER_COMPARISON_MIN_LINEAR_MAG_MIP_POINT;
    if (mag_lin) return D3D11_FILTER_COMPARISON_MIN_POINT_MAG_LINEAR_MIP_POINT;
    return D3D11_FILTER_COMPARISON_MIN_MAG_MIP_POINT;
  }
  if (min_lin && mag_lin && mip_lin) return D3D11_FILTER_MIN_MAG_MIP_LINEAR;
  if (min_lin && mag_lin) return D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
  if (min_lin) return D3D11_FILTER_MIN_LINEAR_MAG_MIP_POINT;
  if (mag_lin) return D3D11_FILTER_MIN_POINT_MAG_LINEAR_MIP_POINT;
  return D3D11_FILTER_MIN_MAG_MIP_POINT;
}

D3D11_TEXTURE_ADDRESS_MODE to_d3d11_address_mode(AddressMode m) noexcept {
  switch (m) {
    case AddressMode::Repeat:         return D3D11_TEXTURE_ADDRESS_WRAP;
    case AddressMode::MirroredRepeat: return D3D11_TEXTURE_ADDRESS_MIRROR;
    case AddressMode::ClampToEdge:    return D3D11_TEXTURE_ADDRESS_CLAMP;
    case AddressMode::ClampToBorder:  return D3D11_TEXTURE_ADDRESS_BORDER;
  }
  return D3D11_TEXTURE_ADDRESS_WRAP;
}

D3D11_COMPARISON_FUNC to_d3d11_compare_op(CompareOp op) noexcept {
  switch (op) {
    case CompareOp::Never:          return D3D11_COMPARISON_NEVER;
    case CompareOp::Less:           return D3D11_COMPARISON_LESS;
    case CompareOp::Equal:          return D3D11_COMPARISON_EQUAL;
    case CompareOp::LessOrEqual:    return D3D11_COMPARISON_LESS_EQUAL;
    case CompareOp::Greater:        return D3D11_COMPARISON_GREATER;
    case CompareOp::NotEqual:       return D3D11_COMPARISON_NOT_EQUAL;
    case CompareOp::GreaterOrEqual: return D3D11_COMPARISON_GREATER_EQUAL;
    case CompareOp::Always:         return D3D11_COMPARISON_ALWAYS;
  }
  return D3D11_COMPARISON_GREATER_EQUAL;
}

D3D11_BLEND to_d3d11_blend_factor(BlendFactor f) noexcept {
  switch (f) {
    case BlendFactor::Zero:                  return D3D11_BLEND_ZERO;
    case BlendFactor::One:                   return D3D11_BLEND_ONE;
    case BlendFactor::SrcColor:              return D3D11_BLEND_SRC_COLOR;
    case BlendFactor::OneMinusSrcColor:      return D3D11_BLEND_INV_SRC_COLOR;
    case BlendFactor::DstColor:              return D3D11_BLEND_DEST_COLOR;
    case BlendFactor::OneMinusDstColor:      return D3D11_BLEND_INV_DEST_COLOR;
    case BlendFactor::SrcAlpha:              return D3D11_BLEND_SRC_ALPHA;
    case BlendFactor::OneMinusSrcAlpha:      return D3D11_BLEND_INV_SRC_ALPHA;
    case BlendFactor::DstAlpha:              return D3D11_BLEND_DEST_ALPHA;
    case BlendFactor::OneMinusDstAlpha:      return D3D11_BLEND_INV_DEST_ALPHA;
    case BlendFactor::ConstantColor:         return D3D11_BLEND_BLEND_FACTOR;
    case BlendFactor::OneMinusConstantColor: return D3D11_BLEND_INV_BLEND_FACTOR;
  }
  return D3D11_BLEND_ONE;
}

D3D11_BLEND_OP to_d3d11_blend_op(BlendOp op) noexcept {
  switch (op) {
    case BlendOp::Add:             return D3D11_BLEND_OP_ADD;
    case BlendOp::Subtract:        return D3D11_BLEND_OP_SUBTRACT;
    case BlendOp::ReverseSubtract: return D3D11_BLEND_OP_REV_SUBTRACT;
    case BlendOp::Min:             return D3D11_BLEND_OP_MIN;
    case BlendOp::Max:             return D3D11_BLEND_OP_MAX;
  }
  return D3D11_BLEND_OP_ADD;
}

D3D11_CULL_MODE to_d3d11_cull_mode(CullMode c) noexcept {
  switch (c) {
    case CullMode::None:  return D3D11_CULL_NONE;
    case CullMode::Front: return D3D11_CULL_FRONT;
    case CullMode::Back:  return D3D11_CULL_BACK;
  }
  return D3D11_CULL_BACK;
}

D3D11_PRIMITIVE_TOPOLOGY to_d3d11_topology(PrimitiveTopology t) noexcept {
  switch (t) {
    case PrimitiveTopology::TriangleList:  return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    case PrimitiveTopology::TriangleStrip: return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
    case PrimitiveTopology::LineList:      return D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
  }
  return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
}

// -----------------------------------------------------------------------------
// D3D11BindlessTableImpl
// -----------------------------------------------------------------------------
D3D11BindlessTableImpl::D3D11BindlessTableImpl(D3D11DeviceImpl& device,
                                               BindGroupLayoutHandle layout_handle,
                                               BindGroupHandle group_handle,
                                               uint32_t max_textures,
                                               uint32_t max_storage_buffers)
    : device_(device),
      layout_handle_(layout_handle),
      group_handle_(group_handle),
      max_textures_(max_textures),
      max_storage_buffers_(max_storage_buffers) {}

D3D11BindlessTableImpl::~D3D11BindlessTableImpl() {
  if (group_handle_) device_.destroy_bind_group(group_handle_);
  if (layout_handle_) device_.destroy_bind_group_layout(layout_handle_);
}

void D3D11BindlessTableImpl::set_sampler(SamplerHandle sampler) {
  BindGroupEntry* ge = nullptr;
  {
    // Copy the entry's slot arrays out under lock; the group itself is only
    // mutated here (single writer: the table owns this group).
    const BindGroupEntry* cge = device_.lookup_bind_group(group_handle_);
    if (!cge) return;
    ge = const_cast<BindGroupEntry*>(cge);
  }
  const BindGroupLayoutEntry* layout = device_.lookup_bind_group_layout(layout_handle_);
  if (!layout || layout->slots.empty()) return;
  // Sampler is binding 0 in the bindless layout.
  for (const BindGroupLayoutSlotInfo& s : layout->slots) {
    if (s.type != DescriptorType::Sampler || s.sampler_offset == UINT32_MAX) continue;
    const SamplerEntry* se = device_.lookup_sampler(sampler);
    if (s.sampler_offset < ge->samplers.size()) {
      ge->samplers[s.sampler_offset] = se ? se->state.Get() : nullptr;
    }
  }
}

void D3D11BindlessTableImpl::set_texture(uint32_t slot, TextureViewHandle view) {
  if (slot >= max_textures_) return;
  const BindGroupEntry* cge = device_.lookup_bind_group(group_handle_);
  if (!cge) return;
  BindGroupEntry* ge = const_cast<BindGroupEntry*>(cge);
  const BindGroupLayoutEntry* layout = device_.lookup_bind_group_layout(layout_handle_);
  if (!layout) return;
  for (const BindGroupLayoutSlotInfo& s : layout->slots) {
    if (s.type != DescriptorType::SampledTexture || s.srv_offset == UINT32_MAX) continue;
    const uint32_t idx = s.srv_offset + slot;
    if (idx >= ge->srvs.size()) return;
    const TextureViewEntry* tv = device_.lookup_texture_view(view);
    ge->srvs[idx] = (tv && view) ? tv->srv.Get() : nullptr;
  }
}

void D3D11BindlessTableImpl::set_storage_buffer(uint32_t slot, BufferHandle buffer,
                                                uint64_t offset, uint64_t size) {
  if (slot >= max_storage_buffers_) return;
  const BindGroupEntry* cge = device_.lookup_bind_group(group_handle_);
  if (!cge) return;
  BindGroupEntry* ge = const_cast<BindGroupEntry*>(cge);
  const BindGroupLayoutEntry* layout = device_.lookup_bind_group_layout(layout_handle_);
  if (!layout) return;
  for (const BindGroupLayoutSlotInfo& s : layout->slots) {
    if (s.type != DescriptorType::StorageBuffer || s.srv_offset == UINT32_MAX) continue;
    const uint32_t idx = s.srv_offset + slot;
    if (idx >= ge->srvs.size()) return;
    ID3D11ShaderResourceView* srv = nullptr;
    if (buffer) srv = device_.get_or_create_buffer_srv(buffer, offset, size);
    ge->srvs[idx] = srv;
  }
}

// -----------------------------------------------------------------------------
// D3D11DeviceImpl lifecycle
// -----------------------------------------------------------------------------
D3D11DeviceImpl::~D3D11DeviceImpl() {
  wait_idle();
  {
    std::lock_guard<std::mutex> lock(resource_mutex_);
    pipelines_.clear();
    pipeline_layouts_.clear();
    bind_groups_.clear();
    bind_group_layouts_.clear();
    samplers_.clear();
    texture_views_.clear();
    textures_.clear();
    buffers_.clear();
    query_pools_.clear();
    timeline_semaphores_.clear();
  }
  immediate_.Reset();
  device_.Reset();
  adapter_.Reset();
  factory_.Reset();
}

bool D3D11DeviceImpl::create_factory_and_adapter(const DeviceDesc& desc, std::string& error) {
  HRESULT hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&factory_));
  if (FAILED(hr)) {
    error = hr_err("CreateDXGIFactory2", hr);
    return false;
  }

  // Probe tearing support via IDXGIFactory5.
  ComPtr<IDXGIFactory5> factory5;
  if (SUCCEEDED(factory_.As(&factory5))) {
    BOOL tearing = FALSE;
    if (SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,
                                                &tearing, sizeof(tearing)))) {
      allow_tearing_ = (tearing == TRUE);
    }
  }

  // Prefer high-performance hardware adapters first; require FL 11_0.
  // When desc.preferred_adapter is set, only an adapter whose name
  // contains it (case-insensitive) is accepted; there is no silent
  // fallback to a different GPU or to WARP in that case.
  static const D3D_FEATURE_LEVEL kLevels[] = {D3D_FEATURE_LEVEL_11_0};
  for (UINT i = 0;; ++i) {
    ComPtr<IDXGIAdapter> cand;
    if (factory_->EnumAdapters(i, &cand) == DXGI_ERROR_NOT_FOUND) break;
    DXGI_ADAPTER_DESC ad{};
    if (FAILED(cand->GetDesc(&ad))) continue;
    if (ad.VendorId == 0x1414) continue;  // Skip Microsoft Basic Render Driver.
    if (!name_contains_ci(wide_to_utf8(ad.Description), desc.preferred_adapter)) continue;
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    const HRESULT dhr = D3D11CreateDevice(cand.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
                                          kLevels, 1, D3D11_SDK_VERSION,
                                          &dev, nullptr, &ctx);
    if (FAILED(dhr)) continue;
    adapter_ = cand;
    device_ = dev;
    // SRV component mapping needs the D3D11.3 device (Windows 10+); the
    // GTX 570 target runs Windows 10/11, so this always succeeds there.
    // A runtime without it cannot run this backend, so try the next adapter.
    if (FAILED(dev.As(&device3_))) continue;
    immediate_ = ctx;
    return true;
  }

  // Fallback to WARP software adapter if no hardware adapter succeeded.
  // Skipped when a preferred adapter was requested: silently running on
  // software rendering instead of the requested GPU would hide the miss.
  if (desc.preferred_adapter.empty()) {
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    const HRESULT dhr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                                          kLevels, 1, D3D11_SDK_VERSION,
                                          &dev, nullptr, &ctx);
    if (SUCCEEDED(dhr)) {
      device_ = dev;
      if (FAILED(dev.As(&device3_))) {
        error = "ID3D11Device3 not available (requires Windows 10 or later)";
        return false;
      }
      immediate_ = ctx;
      return true;
    }
  }

  if (!desc.preferred_adapter.empty()) {
    error = "no DirectX 11 (Feature Level 11_0) adapter matching '" + desc.preferred_adapter +
            "' was found";
    return false;
  }
  error = "no DirectX 11 (Feature Level 11_0) adapter available";
  return false;
}

bool D3D11DeviceImpl::probe_capabilities(const DeviceDesc& desc, std::string& error) {
  (void)error;
  DXGI_ADAPTER_DESC ad{};
  if (adapter_) {
    adapter_->GetDesc(&ad);
  }

  caps_ = {};
  caps_.backend = BackendKind::D3D11;
  caps_.device_name = wide_to_utf8(ad.Description);
  caps_.driver_name = "Direct3D 11";
  caps_.vendor_id = ad.VendorId;
  caps_.device_id = ad.DeviceId;
  caps_.device_local_bytes = static_cast<uint64_t>(ad.DedicatedVideoMemory);
  caps_.is_software = (adapter_ == nullptr);
  caps_.is_discrete = !caps_.is_software && ad.DedicatedVideoMemory >= (256ull << 20);
  caps_.is_integrated = !caps_.is_software && !caps_.is_discrete;

  // Deterministic 16-byte pipeline cache UUID from AdapterLuid.
  if (adapter_) {
    std::memcpy(caps_.pipeline_cache_uuid.data(), &ad.AdapterLuid, sizeof(LUID));
  }

  // FL 11_0 feature set: SM 5.0, no mesh shaders, no ray tracing, no wave ops
  // intrinsic support in HLSL (WaveOps need SM 6.0+), no bindless beyond the
  // 128-slot SM 5.0 SRV limit, no indirect-count draws.
  caps_.api_version = 0x50000u;  // Shader Model 5.0
  caps_.dynamic_rendering = true;   // emulated with OMSetRenderTargets
  caps_.synchronization2 = false;
  caps_.timeline_semaphores = true;  // emulated on CPU + event queries
  caps_.dedicated_async_compute = false;
  caps_.dedicated_transfer_queue = false;
  caps_.subgroup_ops = false;
  caps_.mesh_shaders = false;
  caps_.bindless = true;
  caps_.max_bindless_textures = kD3D11MaxBindlessTextures;
  caps_.indirect_count = false;  // engine zero-fills + max-draw loop instead
  caps_.multi_draw_indirect = true;  // via per-draw loop in draw_indirect
  caps_.depth_resolve_sample_zero = true;  // via compute-shader resolve
  caps_.fragment_shading_rate = false;
  caps_.timestamps = true;  // D3D11 timestamp queries
  caps_.timestamp_period_ns = 0.0;  // filled in below from disjoint query frequency
  caps_.max_anisotropy = 16.0f;
  caps_.lazy_memory = false;

  // MSAA sample counts (probe R8G8B8A8_UNORM like the D3D12 backend).
  uint32_t msaa_mask = 1u;
  for (uint32_t s : {2u, 4u, 8u}) {
    UINT levels = 0;
    if (SUCCEEDED(device_->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM, s,
                                                         &levels)) &&
        levels > 0) {
      msaa_mask |= s;
    }
  }
  caps_.supported_msaa_mask = msaa_mask;

  // Timestamp frequency from a disjoint query (frequency is per-adapter).
  {
    D3D11_QUERY_DESC qd{};
    qd.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
    ComPtr<ID3D11Query> disjoint;
    if (SUCCEEDED(device_->CreateQuery(&qd, &disjoint)) && disjoint) {
      immediate_->Begin(disjoint.Get());
      immediate_->End(disjoint.Get());
      immediate_->Flush();
      D3D11_QUERY_DATA_TIMESTAMP_DISJOINT data{};
      // Best effort: if the GPU has not finished yet this stays 0 and the
      // first real timestamp pool read will fill it in.
      if (SUCCEEDED(immediate_->GetData(disjoint.Get(), &data, sizeof(data), 0)) &&
          data.Frequency > 0) {
        caps_.timestamp_period_ns = 1e9 / static_cast<double>(data.Frequency);
      }
    }
  }

  caps_.hdr10 = false;  // FL 11_0 swapchain path stays SDR (Bgra8Unorm)
  caps_.scrgb = false;
  caps_.edr = false;
  caps_.buffer_device_address = false;
  caps_.ray_query = false;
  caps_.rt_pipeline = false;
  caps_.rt_maintenance1 = false;
  caps_.max_anisotropy = std::clamp(desc.max_anisotropy, 1.0f, 16.0f);

  // VRAM mip cap (light by design). Measured baseline: 1.49 GB VRAM at
  // 864x540 render on the RX 5700 XT (Seth, 2026-12-08, Vulkan build
  // d0d2ec44, 60 FPS). The GTX 570's ~1.25 GB needs only about 0.25 GB
  // shaved, so the cap skips exactly one top mip level on large sampled
  // textures at upload time; a slightly lower render scale is the fallback
  // if that is not enough.
  mip_cap_skip_ = (caps_.device_local_bytes > 0 &&
                   caps_.device_local_bytes <= kD3D11SmallVramThreshold)
                      ? kD3D11MipCapSkipSmallVram
                      : 0u;
  return true;
}

bool D3D11DeviceImpl::init(const DeviceDesc& desc, std::string& error) {
  if (!create_factory_and_adapter(desc, error)) return false;
  if (!probe_capabilities(desc, error)) return false;
  return true;
}

VramStats D3D11DeviceImpl::vram_stats() const {
  VramStats s{};
  s.allocation_count = live_alloc_count_.load();
  s.block_count = s.allocation_count;
  s.allocation_bytes = live_alloc_bytes_.load();
  s.block_bytes = s.allocation_bytes;
  if (adapter_) {
    DXGI_QUERY_VIDEO_MEMORY_INFO vmi{};
    ComPtr<IDXGIAdapter3> adapter3;
    if (SUCCEEDED(adapter_.As(&adapter3)) &&
        SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &vmi))) {
      s.device_local_usage = vmi.CurrentUsage;
      s.device_local_budget = vmi.Budget;
    } else {
      s.device_local_budget = caps_.device_local_bytes;
    }
  }
  return s;
}

bool D3D11DeviceImpl::save_pipeline_cache(std::string& error) {
  (void)error;
  // D3D11 has no pipeline library; shaders compile from HLSL text each run.
  return true;
}

void D3D11DeviceImpl::flush_immediate() {
  std::lock_guard<std::mutex> lock(immediate_mutex_);
  if (immediate_) immediate_->Flush();
}

void D3D11DeviceImpl::gpu_wait_idle() {
  if (!immediate_) return;
  D3D11_QUERY_DESC qd{};
  qd.Query = D3D11_QUERY_EVENT;
  ComPtr<ID3D11Query> event_query;
  if (FAILED(device_->CreateQuery(&qd, &event_query)) || !event_query) {
    flush_immediate();
    return;
  }
  {
    std::lock_guard<std::mutex> lock(immediate_mutex_);
    immediate_->End(event_query.Get());
    immediate_->Flush();
    BOOL done = FALSE;
    while (immediate_->GetData(event_query.Get(), &done, sizeof(done), 0) == S_FALSE) {
      SwitchToThread();
    }
  }
}

void D3D11DeviceImpl::wait_idle() {
  gpu_wait_idle();
}

// -----------------------------------------------------------------------------
// Resource lookups
// -----------------------------------------------------------------------------
BufferEntry* D3D11DeviceImpl::lookup_buffer(BufferHandle h) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return buffers_.get(h);
}
const BufferEntry* D3D11DeviceImpl::lookup_buffer(BufferHandle h) const {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return buffers_.get(h);
}
TextureEntry* D3D11DeviceImpl::lookup_texture(TextureHandle h) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return textures_.get(h);
}
const TextureEntry* D3D11DeviceImpl::lookup_texture(TextureHandle h) const {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return textures_.get(h);
}
const TextureViewEntry* D3D11DeviceImpl::lookup_texture_view(TextureViewHandle h) const {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return texture_views_.get(h);
}
const SamplerEntry* D3D11DeviceImpl::lookup_sampler(SamplerHandle h) const {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return samplers_.get(h);
}
const BindGroupLayoutEntry* D3D11DeviceImpl::lookup_bind_group_layout(BindGroupLayoutHandle h) const {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return bind_group_layouts_.get(h);
}
const BindGroupEntry* D3D11DeviceImpl::lookup_bind_group(BindGroupHandle h) const {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return bind_groups_.get(h);
}
const PipelineLayoutEntry* D3D11DeviceImpl::lookup_pipeline_layout(PipelineLayoutHandle h) const {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return pipeline_layouts_.get(h);
}
PipelineEntry* D3D11DeviceImpl::lookup_pipeline(PipelineHandle h) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return pipelines_.get(h);
}
const PipelineEntry* D3D11DeviceImpl::lookup_pipeline(PipelineHandle h) const {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return pipelines_.get(h);
}
const QueryPoolEntry* D3D11DeviceImpl::lookup_query_pool(QueryPoolHandle h) const {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return query_pools_.get(h);
}

// -----------------------------------------------------------------------------
// Buffers
// -----------------------------------------------------------------------------
BufferHandle D3D11DeviceImpl::create_buffer(const BufferDesc& desc, std::string& error) {
  if (desc.size == 0) {
    error = "create_buffer: size must be > 0";
    return {};
  }

  D3D11_USAGE usage = D3D11_USAGE_DEFAULT;
  UINT cpu_access = 0;
  UINT bind_flags = 0;
  UINT misc_flags = 0;
  bool allow_uav = false;
  bool fixed_state = false;

  uint64_t alloc_size = desc.size;
  if (has_flag(desc.usage, BufferUsage::Uniform)) {
    alloc_size = align_up(alloc_size, 256ull);
  } else {
    alloc_size = align_up(alloc_size, 4ull);
  }

  switch (desc.memory) {
    case MemoryHint::CpuToGpu:
      usage = D3D11_USAGE_DYNAMIC;
      cpu_access = D3D11_CPU_ACCESS_WRITE;
      fixed_state = true;
      break;
    case MemoryHint::GpuToCpu:
      usage = D3D11_USAGE_STAGING;
      cpu_access = D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE;
      fixed_state = true;
      break;
    case MemoryHint::GpuOnly:
    case MemoryHint::Transient:
      usage = D3D11_USAGE_DEFAULT;
      break;
  }

  if (has_flag(desc.usage, BufferUsage::Vertex)) bind_flags |= D3D11_BIND_VERTEX_BUFFER;
  if (has_flag(desc.usage, BufferUsage::Index)) bind_flags |= D3D11_BIND_INDEX_BUFFER;
  if (has_flag(desc.usage, BufferUsage::Uniform)) bind_flags |= D3D11_BIND_CONSTANT_BUFFER;
  if (has_flag(desc.usage, BufferUsage::Storage)) {
    bind_flags |= D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
    allow_uav = true;
    // A buffer with a UAV bind flag must be created raw or structured;
    // MiscFlags 0 is E_INVALIDARG. The engine only uses ByteAddressBuffer,
    // so raw views are the right shape (the SRV/UAV views are created RAW).
    misc_flags |= D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
  }
  if (has_flag(desc.usage, BufferUsage::Indirect)) {
    // Indirect args are read by Draw*Indirect / DispatchIndirect. D3D11
    // REQUIRES D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS on a buffer used as
    // indirect args; without it the draw/dispatch silently reads zeros
    // (the earlier comment claiming no flag is needed was wrong).
    // NOTE: a structured (RWStructuredBuffer) conversion was tried and
    // reverted 2026-12-09: STRUCTURED | DRAWINDIRECT_ARGS buffers failed
    // CreateBuffer with E_INVALIDARG (non-deterministically, first the
    // 60-byte tile_indirect then the 16-byte cull_stats). So indirect
    // buffers stay RAW ByteAddressBuffer with DRAWINDIRECT_ARGS added.
    misc_flags |= D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS;
  }
  if (has_flag(desc.usage, BufferUsage::TransferSrc) ||
      has_flag(desc.usage, BufferUsage::TransferDst)) {
    // CopySource/CopyDest need no bind flags on D3D11.
  }
  // Buffers that are only ever copied need no bind flags at all; D3D11 still
  // requires a non-zero BindFlags only for shader-visible resources.
  if (bind_flags == 0 && usage == D3D11_USAGE_DEFAULT) {
    // Keep it a plain DEFAULT buffer (CopyResource-compatible).
  }
  if (bind_flags == 0 && usage == D3D11_USAGE_DYNAMIC) {
    // A DYNAMIC buffer with no bind flags is E_INVALIDARG (a DYNAMIC
    // resource must be bindable). A pure upload buffer (TransferSrc only)
    // has no pipeline use, so make it a write-only STAGING buffer instead:
    // STAGING requires BindFlags 0 and is a legal copy source.
    usage = D3D11_USAGE_STAGING;
    cpu_access = D3D11_CPU_ACCESS_WRITE;
  }

  // Persistently-mapped buffers are the engine's per-frame UBOs: the engine
  // writes through the persistent pointer every frame and never calls
  // unmap, so they are published from a CPU shadow with UpdateSubresource
  // in submit(). UpdateSubresource is not reliable on DYNAMIC resources
  // (the previous DYNAMIC + UpdateSubresource flush left every UBO reading
  // zero), so make these DEFAULT usage, the canonical UpdateSubresource
  // target. The shadow is the only CPU write path, so no Map is needed.
  bool persistent_shadow = false;
  if (desc.persistently_mapped && usage == D3D11_USAGE_DYNAMIC) {
    usage = D3D11_USAGE_DEFAULT;
    cpu_access = 0;
    persistent_shadow = true;
  }

  D3D11_BUFFER_DESC bd{};
  bd.ByteWidth = static_cast<UINT>(alloc_size);
  bd.Usage = usage;
  bd.BindFlags = bind_flags;
  bd.CPUAccessFlags = cpu_access;
  bd.MiscFlags = misc_flags;
  bd.StructureByteStride = 0;

  BufferEntry entry{};
  HRESULT hr = device_->CreateBuffer(&bd, nullptr, &entry.buffer);
  if (FAILED(hr)) {
    error = hr_err("CreateBuffer", hr) + " (size=" + std::to_string(desc.size) +
            " usage_flags=" + std::to_string(static_cast<uint32_t>(desc.usage)) +
            " memory=" + std::to_string(static_cast<int>(desc.memory)) +
            " bind=" + std::to_string(bind_flags) +
            " d3d_usage=" + std::to_string(static_cast<int>(usage)) +
            " cpu_access=" + std::to_string(cpu_access) +
            " misc=" + std::to_string(misc_flags) + ")";
    return {};
  }

  set_d3d11_debug_name(entry.buffer.Get(), desc.debug_name);
  entry.size = desc.size;
  entry.allocated_size = alloc_size;
  entry.usage = desc.usage;
  entry.memory = desc.memory;
  entry.d3d_usage = usage;
  entry.allow_uav = allow_uav;
  entry.fixed_state = fixed_state;

  if (persistent_shadow) {
    // Per-frame UBOs: the engine writes through the persistent pointer
    // every frame and never calls unmap. A WRITE_DISCARD mapping acquired
    // once at creation never publishes (the GPU keeps reading the
    // discarded, zero contents until Unmap), so keep a CPU shadow
    // instead; submit() publishes it with UpdateSubresource before the
    // recorded lists execute. map_buffer returns the shadow.
    entry.cpu_shadow.assign(static_cast<size_t>(alloc_size), 0);
    entry.persistent_map = entry.cpu_shadow.data();
    entry.persistent_shadow = true;
  } else if (desc.persistently_mapped && usage == D3D11_USAGE_STAGING) {
    D3D11_MAPPED_SUBRESOURCE mapped{};
    // STAGING readback buffers map READ; write-only staging (upload) buffers
    // map WRITE (MAP_READ on a WRITE-only buffer fails).
    const D3D11_MAP map_type =
        (desc.memory == MemoryHint::GpuToCpu ? D3D11_MAP_READ : D3D11_MAP_WRITE);
    if (SUCCEEDED(immediate_->Map(entry.buffer.Get(), 0, map_type, 0, &mapped))) {
      entry.persistent_map = mapped.pData;
    }
  }

  ++live_alloc_count_;
  live_alloc_bytes_ += alloc_size;

  std::lock_guard<std::mutex> lock(resource_mutex_);
  return buffers_.allocate(std::move(entry));
}

void D3D11DeviceImpl::destroy_buffer(BufferHandle handle) {
  BufferEntry entry{};
  {
    std::lock_guard<std::mutex> lock(resource_mutex_);
    if (!buffers_.remove(handle, &entry)) return;
  }
  if (entry.persistent_map && entry.buffer && entry.d3d_usage == D3D11_USAGE_STAGING) {
    // Only STAGING persistent buffers hold a live Map; DYNAMIC persistent
    // buffers use a CPU shadow instead (see create_buffer), so there is
    // nothing to Unmap for them.
    immediate_->Unmap(entry.buffer.Get(), 0);
    entry.persistent_map = nullptr;
  }
  if (entry.buffer) {
    --live_alloc_count_;
    live_alloc_bytes_ -= entry.allocated_size;
    entry.buffer.Reset();
  }
}

void* D3D11DeviceImpl::map_buffer(BufferHandle handle) {
  // A readback map must see the results of GPU copies submitted just before
  // it: readback_telemetry / readback_exposure submit a copy and then map
  // with no wait in between, and Map(READ) alone does not reliably wait for
  // work recorded on a deferred context. The texture readback path already
  // waits (drain_pending_readbacks calls gpu_wait_idle before mapping); do
  // the same here for STAGING GpuToCpu buffers mapped for read. The wait
  // runs outside resource_mutex_ (gpu_wait_idle takes immediate_mutex_).
  bool need_read_wait = false;
  {
    std::lock_guard<std::mutex> lock(resource_mutex_);
    const BufferEntry* peek = buffers_.get(handle);
    need_read_wait = peek && peek->buffer && !peek->persistent_map &&
                     peek->d3d_usage == D3D11_USAGE_STAGING &&
                     peek->memory == MemoryHint::GpuToCpu;
  }
  if (need_read_wait) gpu_wait_idle();

  std::lock_guard<std::mutex> lock(resource_mutex_);
  BufferEntry* be = buffers_.get(handle);
  if (!be || !be->buffer) return nullptr;
  if (be->persistent_map) return be->persistent_map;
  if (be->d3d_usage != D3D11_USAGE_DYNAMIC && be->d3d_usage != D3D11_USAGE_STAGING) {
    return nullptr;
  }
  D3D11_MAPPED_SUBRESOURCE mapped{};
  const D3D11_MAP map_type =
      (be->d3d_usage == D3D11_USAGE_DYNAMIC)
          ? D3D11_MAP_WRITE_DISCARD
          : (be->memory == MemoryHint::GpuToCpu ? D3D11_MAP_READ : D3D11_MAP_WRITE);
  if (FAILED(immediate_->Map(be->buffer.Get(), 0, map_type, 0, &mapped))) return nullptr;
  be->active_map = mapped.pData;
  return mapped.pData;
}

void D3D11DeviceImpl::unmap_buffer(BufferHandle handle) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  BufferEntry* be = buffers_.get(handle);
  if (!be || !be->buffer || be->persistent_map) return;
  // Refresh the CPU shadow for upload buffers: the engine just wrote through
  // active_map, and copy_buffer_to_texture reads uploads from the shadow
  // (D3D11 cannot copy buffer -> texture on the GPU).
  if (be->memory == MemoryHint::CpuToGpu && be->active_map && be->allocated_size > 0) {
    be->cpu_shadow.assign(static_cast<const uint8_t*>(be->active_map),
                          static_cast<const uint8_t*>(be->active_map) + be->allocated_size);
  }
  be->active_map = nullptr;
  immediate_->Unmap(be->buffer.Get(), 0);
}

uint64_t D3D11DeviceImpl::buffer_device_address(BufferHandle handle) const {
  (void)handle;
  // D3D11 has no GPU virtual addresses; the engine must not use device
  // addresses on this backend (caps.buffer_device_address is false).
  return 0ull;
}

// Lazily created ByteAddressBuffer SRV/UAV views for storage buffers.
ID3D11ShaderResourceView* D3D11DeviceImpl::get_or_create_buffer_srv(BufferHandle buf_h,
                                                                    uint64_t offset,
                                                                    uint64_t range) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  BufferEntry* be = buffers_.get(buf_h);
  if (!be || !be->buffer || !be->allow_uav) return nullptr;
  const uint64_t eff_range = (range == UINT64_MAX) ? (be->allocated_size - std::min(offset, be->allocated_size)) : range;
  for (BufferViewCache& v : be->views) {
    if (v.offset == offset && v.range == eff_range && v.srv) return v.srv.Get();
  }
  D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
  srv.Format = DXGI_FORMAT_R32_TYPELESS;
  srv.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
  srv.BufferEx.FirstElement = static_cast<UINT>(offset / 4ull);
  srv.BufferEx.NumElements = static_cast<UINT>(eff_range / 4ull);
  srv.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
  ComPtr<ID3D11ShaderResourceView> view;
  if (FAILED(device_->CreateShaderResourceView(be->buffer.Get(), &srv, &view))) return nullptr;
  BufferViewCache cache{};
  cache.offset = offset;
  cache.range = eff_range;
  cache.srv = view;
  be->views.push_back(std::move(cache));
  return be->views.back().srv.Get();
}

ID3D11UnorderedAccessView* D3D11DeviceImpl::get_or_create_buffer_uav(BufferHandle buf_h,
                                                                     uint64_t offset,
                                                                     uint64_t range) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  BufferEntry* be = buffers_.get(buf_h);
  if (!be || !be->buffer || !be->allow_uav) return nullptr;
  const uint64_t eff_range = (range == UINT64_MAX) ? (be->allocated_size - std::min(offset, be->allocated_size)) : range;
  for (BufferViewCache& v : be->views) {
    if (v.offset == offset && v.range == eff_range && v.uav) return v.uav.Get();
  }
  D3D11_UNORDERED_ACCESS_VIEW_DESC uav{};
  uav.Format = DXGI_FORMAT_R32_TYPELESS;
  uav.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
  uav.Buffer.FirstElement = static_cast<UINT>(offset / 4ull);
  uav.Buffer.NumElements = static_cast<UINT>(eff_range / 4ull);
  uav.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
  ComPtr<ID3D11UnorderedAccessView> view;
  if (FAILED(device_->CreateUnorderedAccessView(be->buffer.Get(), &uav, &view))) return nullptr;
  // Reuse an existing cache slot for this offset/range if one exists.
  for (BufferViewCache& v : be->views) {
    if (v.offset == offset && v.range == eff_range) {
      v.uav = view;
      return v.uav.Get();
    }
  }
  BufferViewCache cache{};
  cache.offset = offset;
  cache.range = eff_range;
  cache.uav = view;
  be->views.push_back(std::move(cache));
  return be->views.back().uav.Get();
}

// -----------------------------------------------------------------------------
// Textures & Texture Views (with VRAM mip cap)
// -----------------------------------------------------------------------------
TextureHandle D3D11DeviceImpl::create_texture(const TextureDesc& desc, std::string& error) {
  const DXGI_FORMAT res_fmt = to_dxgi_resource_format(desc.format, desc.usage);
  if (res_fmt == DXGI_FORMAT_UNKNOWN) {
    error = "create_texture: unsupported format";
    return {};
  }

  UINT bind_flags = 0;
  if (has_flag(desc.usage, TextureUsage::Sampled)) bind_flags |= D3D11_BIND_SHADER_RESOURCE;
  if (has_flag(desc.usage, TextureUsage::Storage)) {
    bind_flags |= D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
  }
  if (has_flag(desc.usage, TextureUsage::ColorAttachment)) bind_flags |= D3D11_BIND_RENDER_TARGET;
  if (has_flag(desc.usage, TextureUsage::DepthAttachment)) bind_flags |= D3D11_BIND_DEPTH_STENCIL;
  // All depth textures also get the SRV bind flag: every depth view creates
  // an SRV (the resolve samples the MSAA source, resolved depth is sampled
  // as a texture afterwards). Do NOT add a UAV bind flag here: D3D11 forbids
  // DSV + UAV on the same resource (E_INVALIDARG). The resolved-depth
  // texture (the resolve shader's UAV target) is a separate texture the
  // engine marks with Storage usage, which already gets UAV from the Storage
  // branch above. Same contract as the D3D12 backend, which only adds
  // ALLOW_UNORDERED_ACCESS for Storage.
  if (format_is_depth(desc.format)) {
    bind_flags |= D3D11_BIND_SHADER_RESOURCE;
  }

  // VRAM mip cap (light by design). Measured: the game uses 1.49 GB VRAM
  // at 864x540 render on the RX 5700 XT (Seth, 2026-12-08, Vulkan build
  // d0d2ec44, 60 FPS), so the GTX 570's ~1.25 GB needs only about 0.25 GB
  // shaved. Skip exactly one top mip level on large sampled textures
  // (never render targets / depth / storage / MSAA). FH1 textures already
  // ship full mip chains; we upload fewer levels, not generate them.
  // Fallback if this is not enough is a slightly lower render scale.
  uint32_t mip_base = 0;
  uint32_t mip_levels = std::max(desc.mip_levels, 1u);
  const bool mip_cappable = has_flag(desc.usage, TextureUsage::Sampled) &&
                            !has_flag(desc.usage, TextureUsage::ColorAttachment) &&
                            !has_flag(desc.usage, TextureUsage::DepthAttachment) &&
                            !has_flag(desc.usage, TextureUsage::Storage) &&
                            desc.sample_count <= 1 && mip_cap_skip_ > 0 &&
                            (desc.width > 512 || desc.height > 512) && mip_levels > 1;
  if (mip_cappable) {
    mip_base = std::min(mip_cap_skip_, mip_levels - 1u);
    mip_levels -= mip_base;
  }

  // The mip cap shrinks the whole texture: created mip 0 is the engine's mip
  // mip_base (dimensions halved per skipped level), so created mip k holds
  // engine mip k + mip_base. Entry width/height/depth keep the engine's
  // dimensions (copy regions use engine mip numbering); the D3D11 texture
  // itself is created at the capped dimensions.
  const uint32_t created_width = std::max(desc.width >> mip_base, 1u);
  const uint32_t created_height = std::max(desc.height >> mip_base, 1u);
  const uint32_t created_depth =
      (desc.type == TextureType::Tex3D) ? std::max(desc.depth >> mip_base, 1u)
                                        : std::max(desc.depth, 1u);
  const UINT16 depth_or_array =
      (desc.type == TextureType::Tex3D)
          ? static_cast<UINT16>(created_depth)
          : static_cast<UINT16>(std::max(desc.array_layers, 1u));
  const uint32_t sample_count = std::max(desc.sample_count, 1u);

  TextureEntry entry{};
  HRESULT hr = E_FAIL;
  if (desc.type == TextureType::Tex3D) {
    D3D11_TEXTURE3D_DESC td{};
    td.Width = created_width;
    td.Height = created_height;
    td.Depth = created_depth;
    td.MipLevels = mip_levels;
    td.Format = res_fmt;
    td.BindFlags = bind_flags;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.CPUAccessFlags = 0;
    td.MiscFlags = 0;
    ComPtr<ID3D11Texture3D> tex3d;
    hr = device_->CreateTexture3D(&td, nullptr, &tex3d);
    if (SUCCEEDED(hr)) entry.resource = tex3d;
  } else {
    D3D11_TEXTURE2D_DESC td{};
    td.Width = created_width;
    td.Height = created_height;
    td.MipLevels = mip_levels;
    td.ArraySize = depth_or_array;
    td.Format = res_fmt;
    td.SampleDesc.Count = sample_count;
    td.SampleDesc.Quality = 0;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = bind_flags;
    td.CPUAccessFlags = 0;
    td.MiscFlags = (desc.type == TextureType::TexCube)
                       ? D3D11_RESOURCE_MISC_TEXTURECUBE
                       : 0;
    ComPtr<ID3D11Texture2D> tex2d;
    hr = device_->CreateTexture2D(&td, nullptr, &tex2d);
    if (SUCCEEDED(hr)) entry.resource = tex2d;
  }
  if (FAILED(hr) || !entry.resource) {
    error = hr_err(("CreateTexture (mip_base=" + std::to_string(mip_base) + ")").c_str(), hr) +
            " (fmt=" + std::to_string(static_cast<int>(desc.format)) +
            " res_fmt=" + std::to_string(static_cast<int>(res_fmt)) +
            " type=" + std::to_string(static_cast<int>(desc.type)) +
            " w=" + std::to_string(desc.width) + " h=" + std::to_string(desc.height) +
            " d=" + std::to_string(desc.depth) +
            " layers=" + std::to_string(desc.array_layers) +
            " mips=" + std::to_string(desc.mip_levels) +
            " samples=" + std::to_string(desc.sample_count) +
            " usage_flags=" + std::to_string(static_cast<uint32_t>(desc.usage)) +
            " bind=" + std::to_string(bind_flags) + ")";
    return {};
  }

  set_d3d11_debug_name(entry.resource.Get(), desc.debug_name);
  entry.resource_format = res_fmt;
  entry.copy_format = (res_fmt == DXGI_FORMAT_R32_TYPELESS) ? DXGI_FORMAT_R32_FLOAT
                      : (res_fmt == DXGI_FORMAT_R16_TYPELESS) ? DXGI_FORMAT_R16_UNORM
                                                              : res_fmt;
  entry.format = desc.format;
  entry.type = desc.type;
  entry.usage = desc.usage;
  entry.width = std::max(desc.width, 1u);
  entry.height = std::max(desc.height, 1u);
  entry.depth = std::max(desc.depth, 1u);
  entry.mip_levels = mip_levels;
  entry.array_layers = std::max(desc.array_layers, 1u);
  entry.sample_count = sample_count;
  entry.mip_base = mip_base;
  // Approximate allocation size from the format, using the CREATED (capped)
  // dimensions (used for VRAM telemetry).
  entry.allocated_size = format_image_bytes(desc.format, created_width, created_height, created_depth) *
                         std::max(entry.array_layers, 1u);
  entry.owned = true;

  ++live_alloc_count_;
  live_alloc_bytes_ += entry.allocated_size;

  std::lock_guard<std::mutex> lock(resource_mutex_);
  return textures_.allocate(std::move(entry));
}

void D3D11DeviceImpl::destroy_texture(TextureHandle handle) {
  TextureEntry entry{};
  {
    std::lock_guard<std::mutex> lock(resource_mutex_);
    if (!textures_.remove(handle, &entry)) return;
  }
  if (entry.owned && entry.resource) {
    --live_alloc_count_;
    live_alloc_bytes_ -= entry.allocated_size;
  }
  entry.resource.Reset();
}

TextureViewHandle D3D11DeviceImpl::create_texture_view(const TextureViewDesc& desc, std::string& error) {
  TextureEntry tex_copy{};
  {
    std::lock_guard<std::mutex> lock(resource_mutex_);
    const TextureEntry* te = textures_.get(desc.texture);
    if (!te || !te->resource) {
      error = "create_texture_view: invalid TextureHandle";
      return {};
    }
    tex_copy = *te;
  }

  const Format view_fmt = (desc.format == Format::Undefined) ? tex_copy.format : desc.format;
  const bool is_depth = format_is_depth(view_fmt);

  // Apply the texture's mip cap: view mips use the ENGINE's mip numbering,
  // created mip k holds engine mip k + mip_base. Intersect the requested
  // engine range with the mips that actually exist; if the whole range was
  // capped away, fall back to the finest available level (blurrier, but a
  // valid view).
  const uint32_t orig_mip_levels = tex_copy.mip_levels + tex_copy.mip_base;
  uint32_t eff_base_mip = 0;
  uint32_t eff_mip_count = 0;
  if (desc.base_mip < orig_mip_levels) {
    const uint32_t first_engine_mip = std::max(desc.base_mip, tex_copy.mip_base);
    const uint32_t last_engine_mip =
        std::min(desc.base_mip + std::max(desc.mip_count, 1u), orig_mip_levels);
    eff_base_mip = first_engine_mip - tex_copy.mip_base;
    eff_mip_count = last_engine_mip - first_engine_mip;
  }
  if (eff_mip_count == 0) {
    eff_base_mip = 0;
    eff_mip_count = 1;
  }

  TextureViewEntry entry{};
  entry.texture = desc.texture;
  entry.format = view_fmt;
  entry.type = desc.type;
  entry.base_mip = eff_base_mip;
  entry.mip_count = eff_mip_count;
  entry.base_layer = desc.base_layer;
  entry.layer_count = std::max(desc.layer_count, 1u);
  entry.swizzle = desc.swizzle;
  entry.is_depth = is_depth;

  // SRV (sampled / storage-readable views). Depth views also get an SRV:
  // the MSAA depth resolve samples the source depth, and resolved depth is
  // sampled as a texture afterwards. (Depth resources are created typeless,
  // so the R32_FLOAT / R16_UNORM SRV format is valid.)
  if ((!is_depth && has_flag(tex_copy.usage, TextureUsage::Sampled | TextureUsage::Storage)) ||
      is_depth) {
    // D3D11 has no SRV component mapping: D3D11_SHADER_RESOURCE_VIEW_DESC1
    // (D3D11.3) only adds PlaneSlice for planar video formats; there is no
    // Shader4ComponentMapping field (that is D3D12-only). The guest swizzle
    // (entry.swizzle) is therefore dropped here and textures sample with
    // the identity mapping. A non-identity swizzle will need a shader-side
    // swizzle to render with correct components; to_dxgi_swizzle_mapping
    // is kept for that. The view is stored as the base
    // ID3D11ShaderResourceView, which SRV1 derives from.
    D3D11_SHADER_RESOURCE_VIEW_DESC1 srv{};
    srv.Format = to_dxgi_srv_format(view_fmt);
    if (tex_copy.type == TextureType::TexCube) {
      srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
      srv.TextureCube.MostDetailedMip = eff_base_mip;
      srv.TextureCube.MipLevels = eff_mip_count;
    } else if (tex_copy.type == TextureType::Tex3D) {
      srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
      srv.Texture3D.MostDetailedMip = eff_base_mip;
      srv.Texture3D.MipLevels = eff_mip_count;
    } else if (tex_copy.sample_count > 1) {
      if (tex_copy.array_layers > 1 || desc.base_layer > 0) {
        srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMSARRAY;
        srv.Texture2DMSArray.FirstArraySlice = desc.base_layer;
        srv.Texture2DMSArray.ArraySize = entry.layer_count;
      } else {
        srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
      }
    } else if (tex_copy.array_layers > 1 || desc.base_layer > 0) {
      srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
      srv.Texture2DArray.MostDetailedMip = eff_base_mip;
      srv.Texture2DArray.MipLevels = eff_mip_count;
      srv.Texture2DArray.FirstArraySlice = desc.base_layer;
      srv.Texture2DArray.ArraySize = entry.layer_count;
    } else {
      srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
      srv.Texture2D.MostDetailedMip = eff_base_mip;
      srv.Texture2D.MipLevels = eff_mip_count;
    }
    ComPtr<ID3D11ShaderResourceView1> srv1;
    HRESULT hr = device3_->CreateShaderResourceView1(tex_copy.resource.Get(), &srv, &srv1);
    if (SUCCEEDED(hr)) entry.srv = srv1;
    if (FAILED(hr)) {
      error = hr_err("CreateShaderResourceView", hr);
      return {};
    }
  }

  // UAV (storage textures only). The compute-shader depth resolve writes
  // the resolved depth through a UAV on the separate resolved-depth
  // texture, which the engine marks with Storage usage. Depth textures
  // used as render targets have no UAV bind flag (D3D11 forbids DSV + UAV
  // on one resource), so creating a UAV view for them fails E_INVALIDARG.
  if (has_flag(tex_copy.usage, TextureUsage::Storage)) {
    D3D11_UNORDERED_ACCESS_VIEW_DESC uav{};
    uav.Format = is_depth ? to_dxgi_srv_format(view_fmt) : to_dxgi_format(view_fmt);
    if (tex_copy.type == TextureType::Tex3D) {
      uav.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE3D;
      uav.Texture3D.MipSlice = eff_base_mip;
      uav.Texture3D.FirstWSlice = desc.base_layer;
      uav.Texture3D.WSize = entry.layer_count;
    } else if (tex_copy.array_layers > 1 || desc.base_layer > 0) {
      uav.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY;
      uav.Texture2DArray.MipSlice = eff_base_mip;
      uav.Texture2DArray.FirstArraySlice = desc.base_layer;
      uav.Texture2DArray.ArraySize = entry.layer_count;
    } else {
      uav.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
      uav.Texture2D.MipSlice = eff_base_mip;
    }
    HRESULT hr = device_->CreateUnorderedAccessView(tex_copy.resource.Get(), &uav, &entry.uav);
    if (FAILED(hr)) {
      error = hr_err("CreateUnorderedAccessView", hr) +
              " (fmt=" + std::to_string(static_cast<int>(tex_copy.format)) +
              " res_fmt=" + std::to_string(static_cast<int>(tex_copy.resource_format)) +
              " is_depth=" + std::to_string(is_depth ? 1 : 0) +
              " w=" + std::to_string(tex_copy.width) + " h=" + std::to_string(tex_copy.height) +
              " layers=" + std::to_string(tex_copy.array_layers) +
              " mips=" + std::to_string(tex_copy.mip_levels) +
              " samples=" + std::to_string(tex_copy.sample_count) +
              " usage_flags=" + std::to_string(static_cast<uint32_t>(tex_copy.usage)) + ")";
      return {};
    }
  }

  // RTV (color attachments).
  if (!is_depth && has_flag(tex_copy.usage, TextureUsage::ColorAttachment)) {
    D3D11_RENDER_TARGET_VIEW_DESC rtv{};
    rtv.Format = to_dxgi_format(view_fmt);
    if (tex_copy.sample_count > 1) {
      if (tex_copy.array_layers > 1 || desc.base_layer > 0) {
        rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMSARRAY;
        rtv.Texture2DMSArray.FirstArraySlice = desc.base_layer;
        rtv.Texture2DMSArray.ArraySize = entry.layer_count;
      } else {
        rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS;
      }
    } else if (tex_copy.type == TextureType::Tex3D) {
      rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE3D;
      rtv.Texture3D.MipSlice = eff_base_mip;
      rtv.Texture3D.FirstWSlice = desc.base_layer;
      rtv.Texture3D.WSize = entry.layer_count;
    } else if (tex_copy.array_layers > 1 || desc.base_layer > 0) {
      rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
      rtv.Texture2DArray.MipSlice = eff_base_mip;
      rtv.Texture2DArray.FirstArraySlice = desc.base_layer;
      rtv.Texture2DArray.ArraySize = entry.layer_count;
    } else {
      rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
      rtv.Texture2D.MipSlice = eff_base_mip;
    }
    HRESULT hr = device_->CreateRenderTargetView(tex_copy.resource.Get(), &rtv, &entry.rtv);
    if (FAILED(hr)) {
      error = hr_err("CreateRenderTargetView", hr);
      return {};
    }
  }

  // DSV (depth attachments).
  if (is_depth && has_flag(tex_copy.usage, TextureUsage::DepthAttachment)) {
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
    dsv.Format = to_dxgi_dsv_format(view_fmt);
    dsv.Flags = 0;
    if (tex_copy.sample_count > 1) {
      if (tex_copy.array_layers > 1 || desc.base_layer > 0) {
        dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMSARRAY;
        dsv.Texture2DMSArray.FirstArraySlice = desc.base_layer;
        dsv.Texture2DMSArray.ArraySize = entry.layer_count;
      } else {
        dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS;
      }
    } else if (tex_copy.array_layers > 1 || desc.base_layer > 0) {
      dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
      dsv.Texture2DArray.MipSlice = eff_base_mip;
      dsv.Texture2DArray.FirstArraySlice = desc.base_layer;
      dsv.Texture2DArray.ArraySize = entry.layer_count;
    } else {
      dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
      dsv.Texture2D.MipSlice = eff_base_mip;
    }
    HRESULT hr = device_->CreateDepthStencilView(tex_copy.resource.Get(), &dsv, &entry.dsv);
    if (FAILED(hr)) {
      error = hr_err("CreateDepthStencilView", hr);
      return {};
    }
  }

  std::lock_guard<std::mutex> lock(resource_mutex_);
  return texture_views_.allocate(std::move(entry));
}

void D3D11DeviceImpl::destroy_texture_view(TextureViewHandle handle) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  texture_views_.remove(handle);
}

TextureHandle D3D11DeviceImpl::register_external_texture(ComPtr<ID3D11Texture2D> tex,
                                                         DXGI_FORMAT fmt,
                                                         uint32_t w, uint32_t h) {
  TextureEntry entry{};
  entry.resource = std::move(tex);
  entry.resource_format = fmt;
  entry.copy_format = fmt;
  entry.format = from_dxgi_format(fmt);
  entry.type = TextureType::Tex2D;
  entry.usage = TextureUsage::ColorAttachment | TextureUsage::TransferDst | TextureUsage::TransferSrc;
  entry.width = w;
  entry.height = h;
  entry.owned = false;
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return textures_.allocate(std::move(entry));
}

TextureViewHandle D3D11DeviceImpl::register_external_texture_view(TextureHandle tex, DXGI_FORMAT fmt) {
  std::string err;
  TextureViewDesc desc{};
  desc.texture = tex;
  desc.type = TextureType::Tex2D;
  desc.format = from_dxgi_format(fmt);
  return create_texture_view(desc, err);
}

void D3D11DeviceImpl::unregister_external_texture_view(TextureViewHandle h) {
  destroy_texture_view(h);
}

void D3D11DeviceImpl::unregister_external_texture(TextureHandle h) {
  destroy_texture(h);
}

// -----------------------------------------------------------------------------
// Samplers
// -----------------------------------------------------------------------------
SamplerHandle D3D11DeviceImpl::create_sampler(const SamplerDesc& desc, std::string& error) {
  SamplerEntry entry{};
  const bool aniso = desc.max_anisotropy > 1.0f;
  entry.desc.Filter = to_d3d11_filter(desc.min_filter, desc.mag_filter, desc.mip_filter,
                                      desc.compare_enabled, aniso);
  entry.desc.AddressU = to_d3d11_address_mode(desc.address_u);
  entry.desc.AddressV = to_d3d11_address_mode(desc.address_v);
  entry.desc.AddressW = to_d3d11_address_mode(desc.address_w);
  entry.desc.MipLODBias = desc.mip_lod_bias;
  entry.desc.MaxAnisotropy = static_cast<UINT>(std::clamp(desc.max_anisotropy, 1.0f, caps_.max_anisotropy));
  entry.desc.ComparisonFunc = desc.compare_enabled ? to_d3d11_compare_op(desc.compare_op)
                                                   : D3D11_COMPARISON_NEVER;
  switch (desc.border_color) {
    case BorderColor::TransparentBlack:
      entry.desc.BorderColor[0] = 0.0f; entry.desc.BorderColor[1] = 0.0f;
      entry.desc.BorderColor[2] = 0.0f; entry.desc.BorderColor[3] = 0.0f;
      break;
    case BorderColor::OpaqueBlack:
      entry.desc.BorderColor[0] = 0.0f; entry.desc.BorderColor[1] = 0.0f;
      entry.desc.BorderColor[2] = 0.0f; entry.desc.BorderColor[3] = 1.0f;
      break;
    case BorderColor::OpaqueWhite:
      entry.desc.BorderColor[0] = 1.0f; entry.desc.BorderColor[1] = 1.0f;
      entry.desc.BorderColor[2] = 1.0f; entry.desc.BorderColor[3] = 1.0f;
      break;
  }
  entry.desc.MinLOD = desc.min_lod;
  entry.desc.MaxLOD = desc.max_lod;

  HRESULT hr = device_->CreateSamplerState(&entry.desc, &entry.state);
  if (FAILED(hr)) {
    error = hr_err("CreateSamplerState", hr);
    return {};
  }

  std::lock_guard<std::mutex> lock(resource_mutex_);
  return samplers_.allocate(std::move(entry));
}

void D3D11DeviceImpl::destroy_sampler(SamplerHandle handle) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  samplers_.remove(handle);
}

// -----------------------------------------------------------------------------
// Bind group layouts & bind groups
// -----------------------------------------------------------------------------
BindGroupLayoutHandle D3D11DeviceImpl::create_bind_group_layout(
    const BindGroupLayoutDesc& desc, std::string& error) {
  (void)error;
  BindGroupLayoutEntry entry{};
  entry.update_after_bind = desc.update_after_bind_pool;
  entry.slots.reserve(desc.bindings.size());

  for (const BindGroupLayoutBinding& b : desc.bindings) {
    const uint32_t cnt = std::max(b.count, 1u);
    BindGroupLayoutSlotInfo info{};
    info.binding = b.binding;
    info.type = b.type;
    info.count = cnt;
    info.stages = b.stages;
    info.partially_bound = b.partially_bound;
    info.update_after_bind = b.update_after_bind;
    // D3D11 binding rule: binding number == shader register number, in the
    // matching register class (b/t/u/s). Register-space collisions (the D3D12
    // backend moves them to space 16) are resolved at pipeline creation by
    // the shader-text register remap instead.
    info.shader_reg = b.binding;

    switch (b.type) {
      case DescriptorType::UniformBuffer:
        info.cbv_offset = entry.cbv_count;
        entry.cbv_count += cnt;
        break;
      case DescriptorType::SampledTexture:
      case DescriptorType::AccelStruct:  // accel structs are unsupported; slot stays null
        info.srv_offset = entry.srv_count;
        entry.srv_count += cnt;
        break;
      case DescriptorType::StorageBuffer:
        info.srv_offset = entry.srv_count;
        entry.srv_count += cnt;
        // Single-element StorageBuffers also get a UAV slot (u<binding>) so
        // compute shaders can access them read-only (t#) OR read-write (u#).
        if (cnt == 1) {
          info.uav_offset = entry.uav_count;
          entry.uav_count += 1;
        }
        break;
      case DescriptorType::StorageTexture:
        info.uav_offset = entry.uav_count;
        entry.uav_count += cnt;
        break;
      case DescriptorType::Sampler:
        info.sampler_offset = entry.sampler_count;
        entry.sampler_count += cnt;
        break;
      case DescriptorType::CombinedTextureSampler:
        info.srv_offset = entry.srv_count;
        entry.srv_count += cnt;
        info.sampler_offset = entry.sampler_count;
        entry.sampler_count += cnt;
        break;
    }
    entry.slots.push_back(info);
  }

  std::lock_guard<std::mutex> lock(resource_mutex_);
  return bind_group_layouts_.allocate(std::move(entry));
}

void D3D11DeviceImpl::destroy_bind_group_layout(BindGroupLayoutHandle handle) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  bind_group_layouts_.remove(handle);
}

BindGroupHandle D3D11DeviceImpl::create_bind_group(const BindGroupDesc& desc, std::string& error) {
  (void)error;
  BindGroupLayoutEntry layout{};
  {
    std::lock_guard<std::mutex> lock(resource_mutex_);
    const BindGroupLayoutEntry* lp = bind_group_layouts_.get(desc.layout);
    if (!lp) {
      error = "create_bind_group: invalid BindGroupLayoutHandle";
      return {};
    }
    layout = *lp;
  }

  BindGroupEntry entry{};
  entry.layout = desc.layout;
  entry.cbvs.assign(layout.cbv_count, nullptr);
  entry.srvs.assign(layout.srv_count, nullptr);
  entry.uavs.assign(layout.uav_count, nullptr);
  entry.samplers.assign(layout.sampler_count, nullptr);

  for (const shift::rhi::BindGroupEntry& e : desc.entries) {
    const BindGroupLayoutSlotInfo* found = nullptr;
    for (const BindGroupLayoutSlotInfo& s : layout.slots) {
      if (s.binding == e.binding) {
        found = &s;
        break;
      }
    }
    if (!found || e.array_element >= found->count) continue;

    switch (e.type) {
      case DescriptorType::UniformBuffer: {
        if (found->cbv_offset == UINT32_MAX) break;
        const BufferEntry* be = lookup_buffer(e.buffer);
        if (!be || !be->buffer) break;
        // Uniform buffers are bound whole on D3D11 (no offset ranges for CBVs
        // except via the 16-byte aligned offset in VSSetConstantBuffers1,
        // which needs D3D11.1; the engine uses offset 0 for uniform buffers).
        entry.cbvs[found->cbv_offset + e.array_element] = be->buffer.Get();
        break;
      }
      case DescriptorType::StorageBuffer: {
        if (found->srv_offset != UINT32_MAX) {
          entry.srvs[found->srv_offset + e.array_element] =
              get_or_create_buffer_srv(e.buffer, e.buffer_offset, e.buffer_range);
        }
        if (found->uav_offset != UINT32_MAX) {
          entry.uavs[found->uav_offset + e.array_element] =
              get_or_create_buffer_uav(e.buffer, e.buffer_offset, e.buffer_range);
        }
        break;
      }
      case DescriptorType::SampledTexture: {
        if (found->srv_offset == UINT32_MAX) break;
        const TextureViewEntry* tv = lookup_texture_view(e.texture_view);
        entry.srvs[found->srv_offset + e.array_element] = tv ? tv->srv.Get() : nullptr;
        break;
      }
      case DescriptorType::StorageTexture: {
        if (found->uav_offset == UINT32_MAX) break;
        const TextureViewEntry* tv = lookup_texture_view(e.texture_view);
        entry.uavs[found->uav_offset + e.array_element] = tv ? tv->uav.Get() : nullptr;
        break;
      }
      case DescriptorType::Sampler: {
        if (found->sampler_offset == UINT32_MAX) break;
        const SamplerEntry* se = lookup_sampler(e.sampler);
        entry.samplers[found->sampler_offset + e.array_element] =
            se ? se->state.Get() : nullptr;
        break;
      }
      case DescriptorType::CombinedTextureSampler: {
        if (found->srv_offset != UINT32_MAX) {
          const TextureViewEntry* tv = lookup_texture_view(e.texture_view);
          entry.srvs[found->srv_offset + e.array_element] = tv ? tv->srv.Get() : nullptr;
        }
        if (found->sampler_offset != UINT32_MAX) {
          const SamplerEntry* se = lookup_sampler(e.sampler);
          entry.samplers[found->sampler_offset + e.array_element] =
              se ? se->state.Get() : nullptr;
        }
        break;
      }
      case DescriptorType::AccelStruct:
        // No ray tracing on FL 11_0; leave the slot null.
        break;
    }
  }

  std::lock_guard<std::mutex> lock(resource_mutex_);
  return bind_groups_.allocate(std::move(entry));
}

void D3D11DeviceImpl::destroy_bind_group(BindGroupHandle handle) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  bind_groups_.remove(handle);
}

std::unique_ptr<BindlessTable> D3D11DeviceImpl::create_bindless_table(
    const BindlessTableDesc& desc, std::string& error) {
  if (!caps_.bindless) {
    error = "bindless descriptor tables are not supported on this device";
    return nullptr;
  }
  // SM 5.0 caps the table at 128 SRV slots; the storage-buffer array shares
  // the same t-space, so it is capped to what fits after the textures.
  const uint32_t max_tex = std::min({desc.max_textures, caps_.max_bindless_textures,
                                     kD3D11MaxSrvSlots - 1u});
  if (max_tex == 0) {
    error = "create_bindless_table: max_textures must be > 0";
    return nullptr;
  }
  const uint32_t max_sb =
      std::min(desc.max_storage_buffers, kD3D11MaxSrvSlots - 1u - max_tex);

  std::vector<BindGroupLayoutBinding> bindings;
  bindings.push_back({0, DescriptorType::Sampler, 1, desc.stages, false, false});
  bindings.push_back({1, DescriptorType::SampledTexture, max_tex, desc.stages, true, true});
  if (max_sb > 0) {
    bindings.push_back({2, DescriptorType::StorageBuffer, max_sb,
                        desc.stages, true, false});
  }

  BindGroupLayoutDesc ldesc{};
  ldesc.bindings = bindings;
  ldesc.update_after_bind_pool = true;
  BindGroupLayoutHandle layout_h = create_bind_group_layout(ldesc, error);
  if (!layout_h) return nullptr;

  BindGroupDesc gdesc{};
  gdesc.layout = layout_h;
  BindGroupHandle group_h = create_bind_group(gdesc, error);
  if (!group_h) {
    destroy_bind_group_layout(layout_h);
    return nullptr;
  }

  auto table = std::make_unique<D3D11BindlessTableImpl>(
      *this, layout_h, group_h, max_tex, max_sb);
  if (desc.default_sampler) table->set_sampler(desc.default_sampler);
  if (desc.fallback_texture) {
    for (uint32_t i = 0; i < max_tex; ++i) {
      table->set_texture(i, desc.fallback_texture);
    }
  }
  if (desc.fallback_buffer && max_sb > 0) {
    for (uint32_t i = 0; i < max_sb; ++i) {
      table->set_storage_buffer(i, desc.fallback_buffer, 0, UINT64_MAX);
    }
  }
  return table;
}

// -----------------------------------------------------------------------------
// Pipeline Layout
// -----------------------------------------------------------------------------
PipelineLayoutHandle D3D11DeviceImpl::create_pipeline_layout(
    const PipelineLayoutDesc& desc, std::string& error) {
  (void)error;
  PipelineLayoutEntry entry{};
  entry.set_layouts.assign(desc.bind_group_layouts.begin(), desc.bind_group_layouts.end());
  entry.push_constants.assign(desc.push_constants.begin(), desc.push_constants.end());
  for (const PushConstantRange& r : desc.push_constants) {
    entry.push_const_bytes = std::max(entry.push_const_bytes, r.offset + r.size);
  }
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return pipeline_layouts_.allocate(std::move(entry));
}

void D3D11DeviceImpl::destroy_pipeline_layout(PipelineLayoutHandle handle) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  pipeline_layouts_.remove(handle);
}

// -----------------------------------------------------------------------------
// Shader compilation (HLSL text -> SM 5.0 DXBC with FL 11_0 register remap)
// -----------------------------------------------------------------------------
namespace {

struct RegisterAnnotation {
  char cls = 0;  // 't' | 'u' | 'b' | 's'
  uint32_t num = 0;
  uint32_t space = 0;
  bool has_space = false;
  size_t begin = 0;  // offset of "register(" in the source
  size_t end = 0;    // offset just past ')'
};

// Collect every register(...) annotation in the HLSL source text.
std::vector<RegisterAnnotation> collect_registers(const std::string& src) {
  std::vector<RegisterAnnotation> out;
  size_t pos = 0;
  while (pos < src.size()) {
    const size_t reg = src.find("register(", pos);
    if (reg == std::string::npos) break;
    const size_t close = src.find(')', reg);
    if (close == std::string::npos) break;
    RegisterAnnotation a{};
    a.begin = reg;
    a.end = close + 1;
    std::string inner = src.substr(reg + 9, close - (reg + 9));
    inner.erase(std::remove_if(inner.begin(), inner.end(),
                               [](unsigned char c) { return std::isspace(c); }),
                inner.end());
    if (!inner.empty() && (inner[0] == 't' || inner[0] == 'u' || inner[0] == 'b' ||
                           inner[0] == 's')) {
      a.cls = inner[0];
      size_t i = 1;
      while (i < inner.size() && std::isdigit(static_cast<unsigned char>(inner[i]))) ++i;
      a.num = static_cast<uint32_t>(std::stoul(inner.substr(1, i - 1)));
      const size_t sp = inner.find("space", i);
      if (sp != std::string::npos) {
        a.has_space = true;
        a.space = static_cast<uint32_t>(std::stoul(inner.substr(sp + 5)));
      }
    }
    out.push_back(a);
    pos = close + 1;
  }
  return out;
}

struct ShaderRemap {
  bool ok = true;
  std::string error;
  std::unordered_map<uint32_t, uint32_t> uav_map;      // orig u -> new u (< 8)
  std::unordered_map<uint32_t, uint32_t> srv_map;      // (unused: SRVs keep slots)
  std::unordered_map<uint32_t, uint32_t> sampler_map;  // (unused: samplers keep slots)
  uint32_t push_cb_slot = UINT32_MAX;  // new b slot for push constants (b0 space15)
};

// Build the FL 11_0 register remap for one shader stage from its register
// annotations. Rules (binding number == shader register number):
//   - Push constants (b0, space15) move to the lowest free b slot <= b13.
//   - UAV registers >= u8 move to free u slots < 8 (FL 11_0 CS/PS UAV limit).
//   - Non-zero-space registers (the D3D12 backend's space16 layout) keep
//     their slot number; the space qualifier is stripped by the rewrite.
//   - CBV/SRV/sampler slots already outside FL 11_0 limits cannot be fixed.
ShaderRemap build_shader_remap(const std::vector<RegisterAnnotation>& regs) {
  ShaderRemap r;
  std::unordered_set<uint32_t> used_b, used_u, used_t, used_s;
  bool has_push = false;
  for (const RegisterAnnotation& a : regs) {
    if (!a.cls) continue;
    if (a.has_space && a.space == 15) {
      // Push-constant cbuffer: only b0 space15 is the engine convention.
      if (a.cls == 'b' && a.num == 0) {
        has_push = true;
        continue;
      }
      r.ok = false;
      r.error = "D3D11 FL 11_0: unsupported register space15 annotation (only b0 space15 push constants are supported)";
      return r;
    }
    if (!a.has_space || a.space == 0) {
      switch (a.cls) {
        case 'b': used_b.insert(a.num); break;
        case 'u': used_u.insert(a.num); break;
        case 't': used_t.insert(a.num); break;
        case 's': used_s.insert(a.num); break;
        default: break;
      }
    }
    // Other non-zero spaces (e.g. space16): slot number is kept, the space
    // qualifier is stripped by the rewrite; they do not occupy space0 slots.
  }

  if (has_push) {
    uint32_t slot = UINT32_MAX;
    for (uint32_t s = 0; s < kD3D11MaxCbSlots; ++s) {
      if (!used_b.count(s)) {
        slot = s;
        break;
      }
    }
    if (slot == UINT32_MAX) {
      r.ok = false;
      r.error = "D3D11 FL 11_0: no free cbuffer slot for push constants (all 14 CB slots in use)";
      return r;
    }
    r.push_cb_slot = slot;
  }

  for (const RegisterAnnotation& a : regs) {
    if (!a.cls || a.cls != 'u') continue;
    if (a.has_space && a.space != 0) continue;
    if (a.num < kD3D11MaxUavSlots) continue;
    if (r.uav_map.count(a.num)) continue;
    uint32_t free_slot = UINT32_MAX;
    for (uint32_t s = 0; s < kD3D11MaxUavSlots; ++s) {
      if (!used_u.count(s)) {
        free_slot = s;
        break;
      }
    }
    if (free_slot == UINT32_MAX) {
      r.ok = false;
      r.error = "D3D11 FL 11_0: no free UAV slot for u" + std::to_string(a.num) +
                " (only 8 UAV slots per stage)";
      return r;
    }
    r.uav_map[a.num] = free_slot;
    used_u.insert(free_slot);
  }

  for (uint32_t b : used_b) {
    if (b >= kD3D11MaxCbSlots) {
      r.ok = false;
      r.error = "D3D11 FL 11_0: cbuffer slot b" + std::to_string(b) +
                " exceeds the 14 CB slots per stage";
      return r;
    }
  }
  for (uint32_t t : used_t) {
    if (t >= kD3D11MaxSrvSlots) {
      r.ok = false;
      r.error = "D3D11 FL 11_0: SRV slot t" + std::to_string(t) +
                " exceeds the 128 SRV slots per stage";
      return r;
    }
  }
  for (uint32_t s : used_s) {
    if (s >= kD3D11MaxSamplerSlots) {
      r.ok = false;
      r.error = "D3D11 FL 11_0: sampler slot s" + std::to_string(s) +
                " exceeds the 16 sampler slots per stage";
      return r;
    }
  }
  return r;
}

// Rewrite the register(...) annotations in the source according to the remap.
std::string rewrite_registers(const std::string& src,
                              const std::vector<RegisterAnnotation>& regs,
                              const ShaderRemap& remap) {
  std::string out;
  out.reserve(src.size());
  size_t pos = 0;
  for (const RegisterAnnotation& a : regs) {
    if (!a.cls) {
      continue;
    }
    out.append(src, pos, a.begin - pos);
    if (a.has_space && a.space == 15 && a.cls == 'b' && a.num == 0) {
      // Push-constant cbuffer -> allocated free b slot.
      out += "register(b";
      out += std::to_string(remap.push_cb_slot);
      out += ")";
    } else if (a.has_space && a.space != 0) {
      // Non-zero space (space16 layout): keep the slot, strip the space.
      out += "register(";
      out += a.cls;
      out += std::to_string(a.num);
      out += ")";
    } else if (a.cls == 'u') {
      const auto it = remap.uav_map.find(a.num);
      out += "register(u";
      out += std::to_string(it != remap.uav_map.end() ? it->second : a.num);
      out += ")";
    } else {
      // SM 5.0 rejects ANY `space` qualifier in a register annotation
      // (even space0, error X3721), so always re-emit the slot without it.
      out += "register(";
      out += a.cls;
      out += std::to_string(a.num);
      out += ")";
    }
    pos = a.end;
  }
  out.append(src, pos);
  return out;
}

// Merge a second stage's remap into the pipeline's remap. Both stages must
// agree on every shared slot, otherwise the bind group cannot be bound at
// one slot for both stages; that is a hard error, not a silent fallback.
bool merge_stage_remap(std::unordered_map<uint32_t, uint32_t>& dst,
                       const std::unordered_map<uint32_t, uint32_t>& src,
                       const char* kind, std::string& error) {
  for (const auto& [k, v] : src) {
    const auto it = dst.find(k);
    if (it != dst.end() && it->second != v) {
      error = std::string("D3D11 FL 11_0: ") + kind + " register remap disagreement "
              "between shader stages for register " + std::to_string(k);
      return false;
    }
    dst[k] = v;
  }
  return true;
}

}  // namespace

bool D3D11DeviceImpl::extract_or_compile_shader(
    const ShaderModuleDesc& mod, std::vector<uint8_t>& out_bytecode,
    std::unordered_map<uint32_t, uint32_t>& out_uav_remap,
    std::unordered_map<uint32_t, uint32_t>& out_srv_remap,
    std::unordered_map<uint32_t, uint32_t>& out_sampler_remap,
    uint32_t& out_push_cb_slot, std::string& error) const {
  out_bytecode.clear();
  out_uav_remap.clear();
  out_srv_remap.clear();
  out_sampler_remap.clear();
  out_push_cb_slot = UINT32_MAX;

  // The HLSL header's make_shader() puts HLSL source text in the `dxil` span
  // for D3D backends (the D3D12 backend compiles the same text with DXC to
  // SM 6.6 DXIL). D3D11 compiles it with D3DCompile to SM 5.0 DXBC.
  if (mod.dxil.empty()) {
    error = "D3D11 extract_or_compile_shader: shader module has no HLSL payload "
            "(dxil span is empty; this backend cannot consume SPIR-V directly)";
    return false;
  }
  const std::string source(reinterpret_cast<const char*>(mod.dxil.data()), mod.dxil.size());

  const std::vector<RegisterAnnotation> regs = collect_registers(source);
  const ShaderRemap remap = build_shader_remap(regs);
  if (!remap.ok) {
    error = remap.error;
    return false;
  }
  const std::string rewritten = rewrite_registers(source, regs, remap);

  const char* target = nullptr;
  switch (mod.stage) {
    case ShaderStage::Vertex: target = "vs_5_0"; break;
    case ShaderStage::Fragment: target = "ps_5_0"; break;
    case ShaderStage::Compute: target = "cs_5_0"; break;
    default:
      error = "D3D11 extract_or_compile_shader: unsupported shader stage "
              "(only Vertex/Fragment/Compute exist in this engine's ShaderStage)";
      return false;
  }

  const char* entry_point = (mod.entry_point && mod.entry_point[0]) ? mod.entry_point : "main";
  ComPtr<ID3DBlob> blob;
  ComPtr<ID3DBlob> errors_blob;
  const UINT flags = D3DCOMPILE_OPTIMIZATION_LEVEL3 | D3DCOMPILE_ENABLE_STRICTNESS;
  const HRESULT hr = D3DCompile(rewritten.data(), rewritten.size(), nullptr, nullptr, nullptr,
                                entry_point, target, flags, 0, &blob, &errors_blob);
  if (FAILED(hr)) {
    std::string msg = std::string("D3DCompile failed for ") + target + " (entry " + entry_point + ")";
    if (errors_blob && errors_blob->GetBufferPointer()) {
      msg += ": ";
      msg += static_cast<const char*>(errors_blob->GetBufferPointer());
    } else {
      msg += " (HRESULT " + std::to_string(static_cast<unsigned int>(hr)) + ")";
    }
    error = msg;
    return false;
  }

  out_bytecode.assign(static_cast<const uint8_t*>(blob->GetBufferPointer()),
                      static_cast<const uint8_t*>(blob->GetBufferPointer()) + blob->GetBufferSize());
  out_uav_remap = remap.uav_map;
  out_srv_remap = remap.srv_map;
  out_sampler_remap = remap.sampler_map;
  out_push_cb_slot = remap.push_cb_slot;
  return true;
}

namespace {
// Collect the SRV/UAV registers a shader stage actually declares, for the
// bind-group SRV/UAV conflict rule in the command list. srv_out holds the
// declared t numbers (SRVs are never remapped); uav_out holds the declared
// u numbers AFTER the remap (for diagnostics); uav_orig_out holds them
// BEFORE the remap. The StorageBuffer UAV decision must use the pre-remap
// numbers: a remapped UAV from another binding can numerically collide with
// this binding's number and make an SRV-only buffer look UAV-declared.
void collect_declared_registers(const ShaderModuleDesc& mod,
                                const std::unordered_map<uint32_t, uint32_t>& uav_map,
                                std::unordered_set<uint32_t>& srv_out,
                                std::unordered_set<uint32_t>& uav_out,
                                std::unordered_set<uint32_t>& uav_orig_out) {
  if (mod.dxil.empty()) return;
  const std::string src(reinterpret_cast<const char*>(mod.dxil.data()), mod.dxil.size());
  for (const RegisterAnnotation& a : collect_registers(src)) {
    if (!a.cls) continue;
    if (a.has_space && a.space == 15) continue;  // push-constant cbuffer
    if (a.cls == 't') {
      srv_out.insert(a.num);
    } else if (a.cls == 'u') {
      uav_orig_out.insert(a.num);
      const auto it = uav_map.find(a.num);
      uav_out.insert(it != uav_map.end() ? it->second : a.num);
    }
  }
}
}  // namespace

PipelineHandle D3D11DeviceImpl::create_graphics_pipeline(const GraphicsPipelineDesc& desc,
                                                         std::string& error) {
  {
    std::lock_guard<std::mutex> lock(resource_mutex_);
    if (!pipeline_layouts_.get(desc.layout)) {
      error = "create_graphics_pipeline: invalid PipelineLayoutHandle";
      return {};
    }
  }

  PipelineEntry entry{};
  entry.layout_handle = desc.layout;
  entry.is_compute = false;
  entry.topology = to_d3d11_topology(desc.raster.topology);
  entry.sample_count = std::max(desc.raster.sample_count, 1u);
  entry.dynamic_depth_bias = desc.raster.dynamic_depth_bias;

  // Vertex shader (required).
  std::vector<uint8_t> vs_bytes;
  std::unordered_map<uint32_t, uint32_t> vs_uav, vs_srv, vs_sam;
  uint32_t vs_push = UINT32_MAX;
  if (!extract_or_compile_shader(desc.vertex_shader, vs_bytes, vs_uav, vs_srv, vs_sam,
                                 vs_push, error)) {
    return {};
  }
  HRESULT hr = device_->CreateVertexShader(vs_bytes.data(), vs_bytes.size(), nullptr, &entry.vs);
  if (FAILED(hr)) {
    error = hr_err("CreateVertexShader", hr);
    return {};
  }

  // Fragment shader (optional: an empty payload means a depth-only pass).
  std::vector<uint8_t> ps_bytes;
  std::unordered_map<uint32_t, uint32_t> ps_uav, ps_srv, ps_sam;
  uint32_t ps_push = UINT32_MAX;
  if (desc.fragment_shader.has_payload()) {
    if (!extract_or_compile_shader(desc.fragment_shader, ps_bytes, ps_uav, ps_srv, ps_sam,
                                   ps_push, error)) {
      return {};
    }
    hr = device_->CreatePixelShader(ps_bytes.data(), ps_bytes.size(), nullptr, &entry.ps);
    if (FAILED(hr)) {
      error = hr_err("CreatePixelShader", hr);
      return {};
    }
  }

  // Merge the per-stage remaps; both stages must agree on shared slots, and
  // on the push-constant slot, or the bind group cannot be bound once.
  entry.uav_remap = vs_uav;
  entry.srv_remap = vs_srv;
  entry.sampler_remap = vs_sam;
  entry.push_const_cb_slot = vs_push;
  if (!merge_stage_remap(entry.uav_remap, ps_uav, "UAV", error)) return {};
  if (!merge_stage_remap(entry.srv_remap, ps_srv, "SRV", error)) return {};
  if (!merge_stage_remap(entry.sampler_remap, ps_sam, "sampler", error)) return {};
  if (vs_push != UINT32_MAX && ps_push != UINT32_MAX && vs_push != ps_push) {
    error = "D3D11 FL 11_0: push-constant slot disagreement between vertex shader (b" +
            std::to_string(vs_push) + ") and pixel shader (b" + std::to_string(ps_push) + ")";
    return {};
  }
  if (entry.push_const_cb_slot == UINT32_MAX) entry.push_const_cb_slot = ps_push;

  // Remapped UAV slots must be distinct across stages (two bindings landing
  // on one u slot would overwrite each other when bound).
  {
    std::unordered_set<uint32_t> seen;
    for (const auto& [k, v] : entry.uav_remap) {
      if (!seen.insert(v).second) {
        error = "D3D11 FL 11_0: UAV register remap collision between shader stages "
                "for u" + std::to_string(k) + " (both map to u" + std::to_string(v) + ")";
        return {};
      }
    }
  }

  collect_declared_registers(desc.vertex_shader, entry.uav_remap,
                             entry.vs_srv_regs, entry.vs_uav_regs, entry.vs_uav_regs_orig);
  if (desc.fragment_shader.has_payload()) {
    collect_declared_registers(desc.fragment_shader, entry.uav_remap,
                               entry.ps_srv_regs, entry.ps_uav_regs, entry.ps_uav_regs_orig);
  }

  // Input layout ("TEXCOORD" + location matches the SPIRV-Cross HLSL
  // convention, same as the D3D12 backend).
  for (const VertexBindingDesc& vb : desc.vertex_bindings) {
    if (vb.binding < entry.vertex_strides.size()) {
      entry.vertex_strides[vb.binding] = vb.stride;
    }
  }
  entry.semantic_names.reserve(desc.vertex_attributes.size());
  entry.input_elements.reserve(desc.vertex_attributes.size());
  for (const VertexAttributeDesc& attr : desc.vertex_attributes) {
    bool per_instance = false;
    for (const VertexBindingDesc& vb : desc.vertex_bindings) {
      if (vb.binding == attr.binding) {
        per_instance = vb.per_instance;
        break;
      }
    }
    entry.semantic_names.emplace_back("TEXCOORD");
    D3D11_INPUT_ELEMENT_DESC el{};
    el.SemanticName = entry.semantic_names.back().c_str();
    el.SemanticIndex = attr.location;
    el.Format = to_dxgi_format(attr.format);
    el.InputSlot = attr.binding;
    el.AlignedByteOffset = attr.offset;
    el.InputSlotClass = per_instance ? D3D11_INPUT_PER_INSTANCE_DATA
                                     : D3D11_INPUT_PER_VERTEX_DATA;
    el.InstanceDataStepRate = per_instance ? 1u : 0u;
    entry.input_elements.push_back(el);
  }
  if (!entry.input_elements.empty()) {
    // Fix the SemanticName pointers before CreateInputLayout: vector growth
    // above may have reallocated semantic_names, so re-point each element.
    for (size_t i = 0; i < entry.input_elements.size(); ++i) {
      entry.input_elements[i].SemanticName = entry.semantic_names[i].c_str();
    }
    hr = device_->CreateInputLayout(entry.input_elements.data(),
                                    static_cast<UINT>(entry.input_elements.size()),
                                    vs_bytes.data(), vs_bytes.size(), &entry.input_layout);
    if (FAILED(hr)) {
      error = hr_err("CreateInputLayout", hr);
      return {};
    }
    // CreateInputLayout copies the semantic names; clear the pointers so a
    // later move of this entry (HandlePool) cannot leave dangling pointers.
    for (D3D11_INPUT_ELEMENT_DESC& el : entry.input_elements) {
      el.SemanticName = nullptr;
    }
  }

  // Rasterizer state. Depth-bias constants are not in RasterState; they come
  // from set_depth_bias at command time (dynamic_depth_bias). The base state
  // uses zero bias and is cached for building variants in the command list.
  entry.base_raster_desc = {};
  entry.base_raster_desc.FillMode = D3D11_FILL_SOLID;
  entry.base_raster_desc.CullMode = to_d3d11_cull_mode(desc.raster.cull_mode);
  entry.base_raster_desc.FrontCounterClockwise =
      (desc.raster.front_face == FrontFace::CounterClockwise) ? TRUE : FALSE;
  entry.base_raster_desc.DepthBias = 0;
  entry.base_raster_desc.DepthBiasClamp = 0.0f;
  entry.base_raster_desc.SlopeScaledDepthBias = 0.0f;
  entry.base_raster_desc.DepthClipEnable = desc.raster.depth_clamp ? FALSE : TRUE;
  entry.base_raster_desc.ScissorEnable = FALSE;
  entry.base_raster_desc.MultisampleEnable = entry.sample_count > 1 ? TRUE : FALSE;
  entry.base_raster_desc.AntialiasedLineEnable = FALSE;
  hr = device_->CreateRasterizerState(&entry.base_raster_desc, &entry.raster_state);
  if (FAILED(hr)) {
    error = hr_err("CreateRasterizerState", hr);
    return {};
  }

  // Blend state (per-RT blend with write mask; alpha-to-coverage lives here
  // on D3D11, like D3D12's BlendState).
  {
    D3D11_BLEND_DESC bd{};
    bd.AlphaToCoverageEnable = desc.raster.alpha_to_coverage ? TRUE : FALSE;
    bd.IndependentBlendEnable = (desc.color_blends.size() > 1) ? TRUE : FALSE;
    for (size_t i = 0; i < 8; ++i) {
      const BlendState b = (i < desc.color_blends.size()) ? desc.color_blends[i]
                                                          : BlendState::opaque();
      D3D11_RENDER_TARGET_BLEND_DESC& rt = bd.RenderTarget[i];
      rt.BlendEnable = b.enabled ? TRUE : FALSE;
      rt.SrcBlend = to_d3d11_blend_factor(b.src_color);
      rt.DestBlend = to_d3d11_blend_factor(b.dst_color);
      rt.BlendOp = to_d3d11_blend_op(b.color_op);
      rt.SrcBlendAlpha = to_d3d11_blend_factor(b.src_alpha);
      rt.DestBlendAlpha = to_d3d11_blend_factor(b.dst_alpha);
      rt.BlendOpAlpha = to_d3d11_blend_op(b.alpha_op);
      // ColorWriteMask bits match D3D11_COLOR_WRITE_ENABLE exactly (R=1,G=2,B=4,A=8).
      rt.RenderTargetWriteMask = static_cast<UINT8>(b.write_mask);
    }
    hr = device_->CreateBlendState(&bd, &entry.blend_state);
    if (FAILED(hr)) {
      error = hr_err("CreateBlendState", hr);
      return {};
    }
  }

  // Depth-stencil state.
  {
    D3D11_DEPTH_STENCIL_DESC dd{};
    dd.DepthEnable = desc.depth.test_enabled ? TRUE : FALSE;
    dd.DepthWriteMask = desc.depth.write_enabled ? D3D11_DEPTH_WRITE_MASK_ALL
                                                 : D3D11_DEPTH_WRITE_MASK_ZERO;
    dd.DepthFunc = to_d3d11_compare_op(desc.depth.compare_op);
    dd.StencilEnable = FALSE;
    dd.StencilReadMask = 0xFF;
    dd.StencilWriteMask = 0xFF;
    dd.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
    dd.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
    dd.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
    dd.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
    dd.BackFace = dd.FrontFace;
    hr = device_->CreateDepthStencilState(&dd, &entry.depth_state);
    if (FAILED(hr)) {
      error = hr_err("CreateDepthStencilState", hr);
      return {};
    }
  }

  std::lock_guard<std::mutex> lock(resource_mutex_);
  return pipelines_.allocate(std::move(entry));
}

PipelineHandle D3D11DeviceImpl::create_compute_pipeline(const ComputePipelineDesc& desc,
                                                        std::string& error) {
  {
    std::lock_guard<std::mutex> lock(resource_mutex_);
    if (!pipeline_layouts_.get(desc.layout)) {
      error = "create_compute_pipeline: invalid PipelineLayoutHandle";
      return {};
    }
  }

  PipelineEntry entry{};
  entry.layout_handle = desc.layout;
  entry.is_compute = true;

  std::vector<uint8_t> cs_bytes;
  if (!extract_or_compile_shader(desc.compute_shader, cs_bytes, entry.uav_remap,
                                 entry.srv_remap, entry.sampler_remap,
                                 entry.push_const_cb_slot, error)) {
    return {};
  }
  collect_declared_registers(desc.compute_shader, entry.uav_remap,
                             entry.cs_srv_regs, entry.cs_uav_regs, entry.cs_uav_regs_orig);
  HRESULT hr = device_->CreateComputeShader(cs_bytes.data(), cs_bytes.size(), nullptr, &entry.cs);
  if (FAILED(hr)) {
    std::string uavs, srvs;
    for (uint32_t u : entry.cs_uav_regs) { uavs += std::to_string(u); uavs += ","; }
    for (uint32_t t : entry.cs_srv_regs) { srvs += std::to_string(t); srvs += ","; }
    error = hr_err("CreateComputeShader", hr) +
            " (cs_bytes=" + std::to_string(cs_bytes.size()) +
            " entry=" + (desc.compute_shader.entry_point ? desc.compute_shader.entry_point : "?") +
            " uav_regs=[" + uavs + "] srv_regs=[" + srvs + "]" +
            " push_cb_slot=" + std::to_string(entry.push_const_cb_slot) + ")";
    return {};
  }

  std::lock_guard<std::mutex> lock(resource_mutex_);
  return pipelines_.allocate(std::move(entry));
}

void D3D11DeviceImpl::destroy_pipeline(PipelineHandle handle) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  pipelines_.remove(handle);
}

// -----------------------------------------------------------------------------
// Query pools & timeline semaphores
// -----------------------------------------------------------------------------
QueryPoolHandle D3D11DeviceImpl::create_query_pool(const QueryPoolDesc& desc, std::string& error) {
  if (desc.type != QueryType::Timestamp) {
    // The only other QueryType is AccelStructCompactedSize, which needs ray
    // tracing; there is no RT on FL 11_0 (caps.rt_pipeline is false, so the
    // engine must never ask for one on this backend).
    error = "create_query_pool: only Timestamp query pools are supported on D3D11 (no ray tracing)";
    return {};
  }
  QueryPoolEntry entry{};
  entry.type = desc.type;
  entry.count = desc.count;
  entry.queries.resize(desc.count);
  for (uint32_t i = 0; i < desc.count; ++i) {
    D3D11_QUERY_DESC qd{};
    qd.Query = D3D11_QUERY_TIMESTAMP;
    if (FAILED(device_->CreateQuery(&qd, &entry.queries[i]))) {
      error = "create_query_pool: CreateQuery failed";
      return {};
    }
  }
  // One disjoint query per pool: the command list brackets timestamp writes
  // with it so get_query_pool_results can calibrate the tick frequency.
  {
    D3D11_QUERY_DESC qd{};
    qd.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
    if (FAILED(device_->CreateQuery(&qd, &entry.disjoint_query))) {
      error = "create_query_pool: CreateQuery (disjoint) failed";
      return {};
    }
  }
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return query_pools_.allocate(std::move(entry));
}

void D3D11DeviceImpl::destroy_query_pool(QueryPoolHandle handle) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  query_pools_.remove(handle);
}

TimelineSemaphoreHandle D3D11DeviceImpl::create_timeline_semaphore(uint64_t initial_value,
                                                                   std::string& error) {
  (void)error;
  // No GPU timeline semaphores on D3D11; emulate with a CPU counter and
  // event queries. The render graph submits batches sequentially, so the
  // CPU-side value is always coherent with GPU completion at batch ends.
  TimelineSemaphoreEntry entry{};
  entry.value = initial_value;
  std::lock_guard<std::mutex> lock(resource_mutex_);
  return timeline_semaphores_.allocate(std::move(entry));
}

void D3D11DeviceImpl::destroy_timeline_semaphore(TimelineSemaphoreHandle handle) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  timeline_semaphores_.remove(handle);
}

uint64_t D3D11DeviceImpl::timeline_semaphore_value(TimelineSemaphoreHandle handle) const {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  const TimelineSemaphoreEntry* e = timeline_semaphores_.get(handle);
  return e ? e->value : 0ull;
}

// -----------------------------------------------------------------------------
// Query results, ray tracing stubs, timeline semaphores, submission, swapchain
// -----------------------------------------------------------------------------
bool D3D11DeviceImpl::get_query_pool_results(QueryPoolHandle pool, uint32_t first,
                                            uint32_t count, std::span<uint64_t> out_values,
                                            bool wait) {
  if (count == 0 || out_values.size() < count) return false;
  std::vector<ComPtr<ID3D11Query>> queries;
  ComPtr<ID3D11Query> disjoint;
  {
    std::lock_guard<std::mutex> lock(resource_mutex_);
    const QueryPoolEntry* qe = query_pools_.get(pool);
    if (!qe || first + count > qe->count) return false;
    queries.assign(qe->queries.begin() + first, qe->queries.begin() + first + count);
    disjoint = qe->disjoint_query;
  }

  // Raw timestamp ticks, like the D3D12 backend; the caller converts with
  // caps().timestamp_period_ns.
  for (uint32_t i = 0; i < count; ++i) {
    uint64_t value = 0;
    HRESULT hr = S_OK;
    if (wait) {
      // Bounded spin: GetData with no flags blocks in the driver, so poll
      // with DONOTFLUSH instead and give up after ~5 s (a query that was
      // never issued must not hang the engine forever).
      const uint64_t deadline = GetTickCount64() + 5000ull;
      do {
        hr = immediate_->GetData(queries[i].Get(), &value, sizeof(value),
                                 D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if (hr == S_OK) break;
        if (GetTickCount64() >= deadline) return false;
        SwitchToThread();
      } while (true);
    } else {
      hr = immediate_->GetData(queries[i].Get(), &value, sizeof(value),
                               D3D11_ASYNC_GETDATA_DONOTFLUSH);
      if (hr != S_OK) return false;
    }
    out_values[i] = value;
  }

  // Lazily calibrate the timestamp period if the init probe did not get it.
  // The pool's disjoint query is issued here on the immediate context (a
  // balanced Begin/End pair), so no command-list cooperation is needed.
  if (caps_.timestamp_period_ns == 0.0 && disjoint) {
    immediate_->Begin(disjoint.Get());
    immediate_->End(disjoint.Get());
    immediate_->Flush();
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT data{};
    const uint64_t deadline = GetTickCount64() + 1000ull;
    HRESULT dhr = S_FALSE;
    while ((dhr = immediate_->GetData(disjoint.Get(), &data, sizeof(data),
                                      D3D11_ASYNC_GETDATA_DONOTFLUSH)) == S_FALSE) {
      if (GetTickCount64() >= deadline) break;
      SwitchToThread();
    }
    if (dhr == S_OK && !data.Disjoint && data.Frequency > 0) {
      caps_.timestamp_period_ns = 1e9 / static_cast<double>(data.Frequency);
    }
  }
  return true;
}

bool D3D11DeviceImpl::query_blas_sizes(std::span<const BlasTriangleGeometryDesc> geometries,
                                       AccelStructBuildFlags flags,
                                       AccelStructBuildSizes& out_sizes) const {
  (void)geometries;
  (void)flags;
  out_sizes = {};
  // No ray tracing on FL 11_0 (caps.rt_pipeline is false).
  return false;
}

bool D3D11DeviceImpl::query_tlas_sizes(uint32_t max_instances, AccelStructBuildFlags flags,
                                       AccelStructBuildSizes& out_sizes) const {
  (void)max_instances;
  (void)flags;
  out_sizes = {};
  return false;
}

AccelStructHandle D3D11DeviceImpl::create_blas(const AccelStructDesc& desc, std::string& error) {
  (void)desc;
  error = "create_blas: ray tracing is not supported on D3D11 Feature Level 11_0";
  return {};
}

AccelStructHandle D3D11DeviceImpl::create_tlas(const AccelStructDesc& desc, std::string& error) {
  (void)desc;
  error = "create_tlas: ray tracing is not supported on D3D11 Feature Level 11_0";
  return {};
}

void D3D11DeviceImpl::destroy_accel_struct(AccelStructHandle handle) {
  (void)handle;
  // No acceleration structures exist on this backend; nothing to destroy.
}

uint64_t D3D11DeviceImpl::accel_struct_device_address(AccelStructHandle handle) const {
  (void)handle;
  return 0ull;
}

bool D3D11DeviceImpl::wait_timeline_semaphore(TimelineSemaphoreHandle handle, uint64_t value,
                                              uint64_t timeout_ns) {
  const uint64_t deadline_ms =
      (timeout_ns == UINT64_MAX) ? UINT64_MAX : (timeout_ns / 1000000ull);
  const uint64_t start = GetTickCount64();
  while (true) {
    uint64_t current = 0;
    {
      std::lock_guard<std::mutex> lock(resource_mutex_);
      const TimelineSemaphoreEntry* e = timeline_semaphores_.get(handle);
      if (!e) return false;
      current = e->value;
    }
    if (current >= value) return true;
    if (deadline_ms != UINT64_MAX && (GetTickCount64() - start) >= deadline_ms) return false;
    Sleep(1);
  }
}

bool D3D11DeviceImpl::signal_timeline_semaphore(TimelineSemaphoreHandle handle, uint64_t value) {
  std::lock_guard<std::mutex> lock(resource_mutex_);
  TimelineSemaphoreEntry* e = timeline_semaphores_.get(handle);
  if (!e) return false;
  if (value > e->value) e->value = value;
  return true;
}

std::unique_ptr<CommandList> D3D11DeviceImpl::create_command_list(QueueKind queue,
                                                                  std::string& error) {
  ComPtr<ID3D11DeviceContext> deferred;
  const HRESULT hr = device_->CreateDeferredContext(0, &deferred);
  if (FAILED(hr)) {
    error = hr_err("CreateDeferredContext", hr);
    return nullptr;
  }
  return std::make_unique<D3D11CommandListImpl>(*this, std::move(deferred), queue);
}

bool D3D11DeviceImpl::submit(QueueKind queue, std::span<CommandList* const> lists,
                             std::span<const TimelineWait> waits,
                             std::span<const TimelineSignal> signals, std::string& error) {
  (void)queue;  // single immediate context; AsyncCompute/Transfer fall back to it

  // Waits: spin briefly for each waited value. Under the render graph's
  // sequential batch submission the waited value is already signalled by an
  // earlier submit on this thread; the spin is only a safety net, and the
  // single immediate context orders all GPU work after prior submissions
  // anyway, so a wait that is still pending after the spin cannot reorder
  // anything.
  for (const TimelineWait& w : waits) {
    const uint64_t start = GetTickCount64();
    while (true) {
      uint64_t current = 0;
      bool valid = false;
      {
        std::lock_guard<std::mutex> lock(resource_mutex_);
        const TimelineSemaphoreEntry* e = timeline_semaphores_.get(w.semaphore);
        valid = (e != nullptr);
        if (valid) current = e->value;
      }
      if (!valid) {
        error = "submit: invalid TimelineWait semaphore handle";
        return false;
      }
      if (current >= w.value) break;
      if (GetTickCount64() - start >= 10ull) break;  // safety net only; see above
      SwitchToThread();
    }
  }

  // Publish persistently-mapped buffers (per-frame UBOs): the engine
  // writes through the persistent pointer and never calls unmap, and those
  // buffers keep a CPU shadow (see create_buffer). Push the shadow with
  // UpdateSubresource on the immediate context, before the recorded lists
  // execute, so the GPU reads this frame's uniforms. The buffers are
  // DEFAULT usage, the canonical UpdateSubresource target.
  {
    std::lock_guard<std::mutex> lock(resource_mutex_);
    buffers_.for_each_alive([&](BufferHandle, BufferEntry& e) {
      if (e.persistent_map && e.persistent_shadow && e.buffer) {
        immediate_->UpdateSubresource(e.buffer.Get(), 0, nullptr, e.persistent_map, 0, 0);
      }
    });
  }

  std::vector<ID3D11CommandList*> raw_lists;
  raw_lists.reserve(lists.size());
  for (CommandList* cl : lists) {
    if (!cl) continue;
    auto* dcl = static_cast<D3D11CommandListImpl*>(cl);
    if (FAILED(dcl->last_finish_hr())) {
      error = hr_err("ID3D11DeviceContext::FinishCommandList", dcl->last_finish_hr());
      return false;
    }
    ID3D11CommandList* raw = dcl->finish();
    if (raw) raw_lists.push_back(raw);
  }

  if (!raw_lists.empty()) {
    std::lock_guard<std::mutex> lock(immediate_mutex_);
    immediate_->ExecuteCommandList(raw_lists[0], FALSE);
    // ExecuteCommandList takes one list per call on D3D11 (no batch array).
    for (size_t i = 1; i < raw_lists.size(); ++i) {
      immediate_->ExecuteCommandList(raw_lists[i], FALSE);
    }
  }

  // Drain texture readbacks recorded in the submitted lists (waits for the
  // GPU, then copies staged mip data into the destination buffers on CPU).
  for (CommandList* cl : lists) {
    if (!cl) continue;
    static_cast<D3D11CommandListImpl*>(cl)->drain_pending_readbacks();
  }

  for (const TimelineSignal& s : signals) {
    if (!signal_timeline_semaphore(s.semaphore, s.value)) {
      error = "submit: invalid TimelineSignal semaphore handle";
      return false;
    }
  }
  return true;
}

bool D3D11DeviceImpl::submit_once(const std::function<void(CommandList&)>& record_fn,
                                  std::string& error, bool prefer_transfer_queue) {
  (void)prefer_transfer_queue;  // no dedicated transfer queue on this backend
  std::unique_ptr<CommandList> list = create_command_list(QueueKind::Graphics, error);
  if (!list) return false;
  list->begin();
  record_fn(*list);
  list->end();
  CommandList* raw = list.get();
  std::span<CommandList* const> lists(&raw, 1);
  return submit(QueueKind::Graphics, lists, {}, {}, error);
}

std::unique_ptr<Swapchain> D3D11DeviceImpl::create_swapchain(const SwapchainDesc& desc,
                                                             std::string& error) {
  auto sc = std::make_unique<D3D11SwapchainImpl>(*this);
  if (!sc->init(desc, error)) return nullptr;
  return sc;
}

// -----------------------------------------------------------------------------
// D3D11SwapchainImpl (flip-discard, SDR only; FL 11_0 has no HDR swapchain path)
// -----------------------------------------------------------------------------
D3D11SwapchainImpl::D3D11SwapchainImpl(D3D11DeviceImpl& device) : device_(device) {}

D3D11SwapchainImpl::~D3D11SwapchainImpl() {
  release_backbuffer_handles();
}

void D3D11SwapchainImpl::release_backbuffer_handles() {
  for (TextureViewHandle vh : view_handles_) {
    device_.unregister_external_texture_view(vh);
  }
  for (TextureHandle th : texture_handles_) {
    device_.unregister_external_texture(th);
  }
  view_handles_.clear();
  texture_handles_.clear();
}

bool D3D11SwapchainImpl::create_backbuffer_handles(std::string& error) {
  release_backbuffer_handles();
  texture_handles_.reserve(buffer_count_);
  view_handles_.reserve(buffer_count_);
  for (UINT i = 0; i < buffer_count_; ++i) {
    ComPtr<ID3D11Texture2D> bb;
    const HRESULT hr = swapchain_->GetBuffer(i, IID_PPV_ARGS(&bb));
    if (FAILED(hr)) {
      error = hr_err("IDXGISwapChain::GetBuffer", hr);
      return false;
    }
    TextureHandle th = device_.register_external_texture(bb, dxgi_format_, width_, height_);
    TextureViewHandle vh = device_.register_external_texture_view(th, dxgi_format_);
    texture_handles_.push_back(th);
    view_handles_.push_back(vh);
  }
  return true;
}

bool D3D11SwapchainImpl::init(const SwapchainDesc& desc, std::string& error) {
  sdl_window_ = desc.sdl_window;
#ifdef SHIFT_RHI_HAS_SDL3
  if (sdl_window_) {
    hwnd_ = static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(sdl_window_), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  }
#endif
  if (!hwnd_) {
    error = "create_swapchain(d3d11): valid Win32 HWND from SDL3 window is required";
    return false;
  }

  width_ = desc.width;
  height_ = desc.height;
#ifdef SHIFT_RHI_HAS_SDL3
  if ((width_ == 0 || height_ == 0) && sdl_window_) {
    int sw = 0, sh = 0;
    SDL_GetWindowSizeInPixels(sdl_window_, &sw, &sh);
    width_ = static_cast<uint32_t>(std::max(sw, 1));
    height_ = static_cast<uint32_t>(std::max(sh, 1));
  }
#endif
  width_ = std::max(width_, 1u);
  height_ = std::max(height_, 1u);

  buffer_count_ = std::clamp(desc.frames_in_flight, 2u, 3u);
  allow_tearing_ = device_.allow_tearing();
  active_present_mode_ = desc.present_mode;
  if (active_present_mode_ == PresentMode::Immediate && !allow_tearing_) {
    active_present_mode_ = PresentMode::Mailbox;
  }

  // SDR only: caps.hdr10/scrgb are false on FL 11_0.
  // Rgba8Unorm (not Bgra8Unorm) so the RHI blit path can copy the postfx
  // LDR output (Rgba8Unorm) straight into the back buffer: D3D11 has no
  // format-converting blit, CopySubresourceRegion needs identical formats.
  dxgi_format_ = DXGI_FORMAT_R8G8B8A8_UNORM;
  format_ = Format::Rgba8Unorm;

  DXGI_SWAP_CHAIN_DESC scd{};
  scd.BufferDesc.Width = width_;
  scd.BufferDesc.Height = height_;
  scd.BufferDesc.Format = dxgi_format_;
  scd.BufferDesc.RefreshRate.Numerator = 0;
  scd.BufferDesc.RefreshRate.Denominator = 0;
  scd.BufferDesc.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
  scd.BufferDesc.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
  scd.SampleDesc.Count = 1;
  scd.SampleDesc.Quality = 0;
  scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  scd.BufferCount = buffer_count_;
  scd.OutputWindow = hwnd_;
  scd.Windowed = TRUE;
  scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  scd.Flags = allow_tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u;

  ComPtr<IDXGISwapChain> sc;
  HRESULT hr = device_.dxgi_factory()->CreateSwapChain(device_.d3d_device(), &scd, &sc);
  if (FAILED(hr)) {
    error = hr_err("IDXGIFactory2::CreateSwapChain", hr);
    return false;
  }
  device_.dxgi_factory()->MakeWindowAssociation(hwnd_, DXGI_MWA_NO_ALT_ENTER);
  swapchain_ = sc;

  {
    D3D11_QUERY_DESC qd{};
    qd.Query = D3D11_QUERY_EVENT;
    hr = device_.d3d_device()->CreateQuery(&qd, &frame_event_query_);
    if (FAILED(hr)) {
      error = hr_err("CreateQuery(swapchain frame event)", hr);
      return false;
    }
  }

  frames_.resize(buffer_count_);
  for (uint32_t i = 0; i < buffer_count_; ++i) {
    std::string list_err;
    std::unique_ptr<CommandList> list =
        device_.create_command_list(QueueKind::Graphics, list_err);
    if (!list) {
      error = "create_swapchain(d3d11): " + list_err;
      return false;
    }
    frames_[i].cmd_list =
        std::unique_ptr<D3D11CommandListImpl>(static_cast<D3D11CommandListImpl*>(list.release()));
  }

  return create_backbuffer_handles(error);
}

bool D3D11SwapchainImpl::resize(uint32_t width, uint32_t height, PresentMode mode,
                                bool want_hdr, std::string& error) {
  (void)want_hdr;  // SDR only on this backend
  device_.wait_idle();
  release_backbuffer_handles();

  width_ = std::max(width, 1u);
  height_ = std::max(height, 1u);
  active_present_mode_ = mode;
  if (active_present_mode_ == PresentMode::Immediate && !allow_tearing_) {
    active_present_mode_ = PresentMode::Mailbox;
  }

  const UINT flags = allow_tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u;
  const HRESULT hr = swapchain_->ResizeBuffers(buffer_count_, width_, height_, dxgi_format_, flags);
  if (FAILED(hr)) {
    error = hr_err("IDXGISwapChain::ResizeBuffers", hr);
    return false;
  }
  return create_backbuffer_handles(error);
}

bool D3D11SwapchainImpl::acquire_next_frame(SwapchainFrame& out_frame, uint64_t timeout_ns,
                                            bool& out_of_date, std::string& error) {
  out_of_date = false;
  if (!swapchain_ || width_ == 0 || height_ == 0) {
    out_of_date = true;
    return true;
  }

  // Wait for the previous frame's GPU work to finish before its deferred
  // command list is reset and reused (bounded by the caller's timeout).
  if (frame_event_query_) {
    const uint64_t deadline = GetTickCount64() +
                              ((timeout_ns == UINT64_MAX)
                                   ? 10000ull
                                   : std::min<uint64_t>(timeout_ns / 1000000ull, 10000ull));
    BOOL done = FALSE;
    HRESULT hr = S_OK;
    do {
      hr = device_.immediate()->GetData(frame_event_query_.Get(), &done, sizeof(done),
                                        D3D11_ASYNC_GETDATA_DONOTFLUSH);
      if (hr == S_OK) break;
      if (GetTickCount64() >= deadline) break;
      SwitchToThread();
    } while (true);
  }

  FrameSlot& slot = frames_[current_slot_];
  slot.cmd_list->reset_for_recording();

  // GetCurrentBackBufferIndex lives on IDXGISwapChain3 (Windows 10+); the
  // flip-model chain used here always provides it. Fall back to 0 for
  // pre-Win10 / blit-model chains, where the back buffer index is always 0.
  UINT bb_index = 0;
  ComPtr<IDXGISwapChain3> sc3;
  if (SUCCEEDED(swapchain_.As(&sc3))) {
    bb_index = sc3->GetCurrentBackBufferIndex();
  }
  if (bb_index >= texture_handles_.size()) {
    error = "acquire_next_frame: backbuffer index out of bounds";
    return false;
  }

  out_frame.image_index = bb_index;
  out_frame.frame_slot = current_slot_;
  out_frame.texture = texture_handles_[bb_index];
  out_frame.view = view_handles_[bb_index];
  out_frame.format = format_;
  out_frame.width = width_;
  out_frame.height = height_;
  out_frame.suboptimal = false;
  return true;
}

CommandList& D3D11SwapchainImpl::frame_command_list(uint32_t frame_slot) {
  return *frames_[frame_slot % frames_.size()].cmd_list;
}

bool D3D11SwapchainImpl::submit_and_present(const SwapchainFrame& frame, bool& out_of_date,
                                            std::string& error) {
  out_of_date = false;
  FrameSlot& slot = frames_[frame.frame_slot % frames_.size()];
  ID3D11CommandList* raw = slot.cmd_list->finish();
  if (FAILED(slot.cmd_list->last_finish_hr())) {
    error = hr_err("ID3D11DeviceContext::FinishCommandList", slot.cmd_list->last_finish_hr());
    return false;
  }

  {
    std::lock_guard<std::mutex> lock(device_.immediate_mutex());
    if (raw) device_.immediate()->ExecuteCommandList(raw, FALSE);
    // Mark this frame's completion for the next acquire.
    if (frame_event_query_) device_.immediate()->End(frame_event_query_.Get());
  }

  UINT sync_interval = 1;
  UINT present_flags = 0;
  if (active_present_mode_ == PresentMode::Immediate && allow_tearing_) {
    sync_interval = 0;
    present_flags = DXGI_PRESENT_ALLOW_TEARING;
  } else if (active_present_mode_ == PresentMode::Mailbox) {
    sync_interval = 0;
  }

  const HRESULT hr = swapchain_->Present(sync_interval, present_flags);
  slot.fence_value = next_fence_value_++;
  current_slot_ = (current_slot_ + 1u) % static_cast<uint32_t>(frames_.size());

  // Drain texture readbacks recorded in the frame list (no-op normally).
  slot.cmd_list->drain_pending_readbacks();

  if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
    error = hr_err("IDXGISwapChain::Present", hr);
    return false;
  }
  if (hr == DXGI_STATUS_OCCLUDED) {
    return true;
  }
  if (FAILED(hr)) {
    out_of_date = true;
    error = hr_err("IDXGISwapChain::Present", hr);
    return false;
  }
  return true;
}

}  // namespace d3d11

// -----------------------------------------------------------------------------
// Factory entry points exposed to rhi_factory.cpp
// -----------------------------------------------------------------------------
void enumerate_d3d11_adapters(std::vector<AdapterInfo>& out) {
  using namespace d3d11;
  ComPtr<IDXGIFactory2> factory;
  if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)))) return;

  for (UINT i = 0;; ++i) {
    ComPtr<IDXGIAdapter> adapter;
    if (factory->EnumAdapters(i, &adapter) == DXGI_ERROR_NOT_FOUND) break;
    DXGI_ADAPTER_DESC ad{};
    if (FAILED(adapter->GetDesc(&ad))) continue;
    if (ad.VendorId == 0x1414) continue;  // Skip Microsoft Basic Render Driver.

    // Probe FL 11_0 support; skip adapters that cannot create a D3D11 device.
    static const D3D_FEATURE_LEVEL kLevels[] = {D3D_FEATURE_LEVEL_11_0};
    ComPtr<ID3D11Device> probe_dev;
    ComPtr<ID3D11DeviceContext> probe_ctx;
    if (FAILED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
                                 kLevels, 1, D3D11_SDK_VERSION,
                                 &probe_dev, nullptr, &probe_ctx))) {
      continue;
    }

    AdapterInfo info{};
    info.backend = BackendKind::D3D11;
    info.name = wide_to_utf8(ad.Description);
    info.vendor_id = ad.VendorId;
    info.device_id = ad.DeviceId;
    info.device_local_bytes = static_cast<uint64_t>(ad.DedicatedVideoMemory);
    info.is_discrete = ad.DedicatedVideoMemory >= (256ull << 20);
    info.is_integrated = !info.is_discrete;
    info.is_software = false;
    info.supports_ray_query = false;
    out.push_back(std::move(info));
  }
}

std::unique_ptr<Device> create_d3d11_device(const DeviceDesc& desc, std::string& error) {
  auto dev = std::make_unique<d3d11::D3D11DeviceImpl>();
  if (!dev->init(desc, error)) return nullptr;
  return dev;
}

}  // namespace shift::rhi
