#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "shift/ui/anark_hash_v4.h"

namespace shift::ui::v4 {

// ---------------- FBF (Render Data) ----------------

enum class ObjectKind : uint32_t {
  kGroup = 0,
  kText = 1,
  kCamera = 2,
  kLayer = 3,
  kModel = 4,
  kMaterial = 5,
  kLight = 6,
  kTexture = 7,
  kExtended11 = 11,
};

enum class BlendMode : uint8_t {
  kAlpha = 0,
  kPremul = 1,
  kAdditive = 2,
  kMultiply = 3,
  kSubtract = 4,
  kScreen = 5,
};

struct TextEffect {
  bool has_effects = false;
  bool drop_shadow_enable = false;
  std::array<float, 4> drop_shadow_rgba{0.0f, 0.0f, 0.0f, 0.0f};
  std::array<float, 2> drop_shadow_offset{0.0f, 0.0f};
  bool outline_enable = false;
  std::array<float, 4> outline_rgba{0.0f, 0.0f, 0.0f, 0.0f};
  float outline_width = 0.0f;
  bool outline_bevel_enable = false;
  std::array<float, 2> outline_bevel_dir{0.0f, 0.0f};
  float outline_bevel_strength = 0.0f;
};

struct FbfText {
  uint32_t flags = 0;
  std::string default_text;
  std::string style;
  float box_width = 0.0f;
  float box_height = 0.0f;
  std::string font_name;
  uint32_t font_size = 0;
  uint32_t horz_align = 0;
  uint32_t vert_align = 0;
  uint32_t render_style = 0;
  float leading = 0.0f;
  float tracking = 0.0f;
  float horz_scroll = 0.0f;
  float vert_scroll = 0.0f;
  bool word_wrap = false;
  float wrap_width = -1.0f;
  TextEffect effect{};
};

struct FbfLayer {
  float left = 0.0f;
  float top = 0.0f;
  float anchor_x = 0.0f;
  float anchor_y = 0.0f;
  float width = 1.0f;
  float height = 1.0f;
};

struct FbfModel {
  uint32_t geometry_index = 0;
  float base_opacity = 1.0f;
};

struct FbfMaterial {
  std::array<float, 4> diffuse{1.0f, 1.0f, 1.0f, 1.0f};
  std::array<float, 4> ambient{0.0f, 0.0f, 0.0f, 0.0f};
  std::array<float, 4> specular{0.0f, 0.0f, 0.0f, 0.0f};
  std::array<float, 4> emissive{0.0f, 0.0f, 0.0f, 0.0f};
  float power = 0.0f;
  uint32_t owner_model_id = 0;
  uint32_t material_slot = 0;
  uint32_t cull_mode = 2;
  uint32_t reserved_rs1 = 0;
  uint32_t z_func = 4;
  uint32_t src_blend = 6;
  uint32_t dst_blend = 7;
  uint32_t alpha_test_enable = 0;
  uint32_t transparency_mode = 2;

  BlendMode blend_mode() const {
    if (dst_blend == 1u) return BlendMode::kAdditive;
    if (src_blend == 9u || dst_blend == 3u) return BlendMode::kMultiply;
    return BlendMode::kAlpha;
  }
};

struct FbfLight {
  uint32_t type = 3;
  std::array<float, 4> diffuse{1.0f, 1.0f, 1.0f, 1.0f};
  std::array<float, 4> specular{0.0f, 0.0f, 0.0f, 0.0f};
  std::array<float, 4> ambient{0.0f, 0.0f, 0.0f, 0.0f};
  std::array<float, 3> position{0.0f, 0.0f, 0.0f};
  std::array<float, 3> direction{0.0f, 0.0f, -1.0f};
  float range = 0.0f;
  float falloff = 0.0f;
  float atten0 = 1.0f;
  float atten1 = 0.0f;
  float atten2 = 0.0f;
  float theta = 0.0f;
  float phi = 0.0f;
};

struct FbfTexture {
  uint32_t owner_material_id = 0;
  std::string path;
  std::array<float, 16> uv_matrix{};
  float rotation_uv = 0.0f;
  float position_u = 0.0f;
  float position_v = 0.0f;
  float scale_u = 1.0f;
  float scale_v = 1.0f;
  float pivot_u = 0.5f;
  float pivot_v = 0.5f;
  uint32_t uv_mode = 0;
  uint32_t color_op = 4;
  uint32_t color_arg1 = 2;
  uint32_t color_arg2 = 1;
  uint32_t address_u = 2;
  uint32_t address_v = 2;
};

struct FbfObject {
  uint32_t kind = 0;
  uint32_t object_id = 0;
  std::string name;
  FbfText text{};
  std::array<float, 16> camera_matrix{};
  FbfLayer layer{};
  FbfModel model{};
  FbfMaterial material{};
  FbfLight light{};
  FbfTexture texture{};
  uint32_t extended11_word = 0;
};

struct Vertex3D {
  std::array<float, 3> pos{0.0f, 0.0f, 0.0f};
  std::array<float, 3> normal{0.0f, 0.0f, 1.0f};
  std::array<float, 2> uv{0.0f, 0.0f};
};

struct Submesh {
  uint32_t index_count = 0;
  uint32_t ib_gpu_offset = 0;
  std::vector<uint16_t> indices;
};

struct Geometry {
  uint32_t index = 0;
  uint32_t vertex_count = 0;
  std::array<float, 3> aabb_min{0.0f, 0.0f, 0.0f};
  std::array<float, 3> aabb_max{0.0f, 0.0f, 0.0f};
  uint32_t vb_gpu_offset = 0;
  uint32_t vb_byte_size = 0;
  uint32_t extra_offset = 0;
  bool is_unit_quad = false;
  std::vector<Vertex3D> vertices;
  std::vector<Submesh> submeshes;
};

struct FbfDocument {
  uint32_t version = 0;
  std::vector<FbfObject> objects;
  std::vector<Geometry> geometries;

  int find_object(uint32_t id) const;
};

// ---------------- BSG (Scene Graph) ----------------

struct BsgNode {
  int32_t parent_index = -1;
  uint32_t object_id = 0;
  uint8_t render_element_type = 0;
  std::array<float, 3> pos{0.0f, 0.0f, 0.0f};
  std::array<float, 3> rot{0.0f, 0.0f, 0.0f};
  std::array<float, 3> scale{1.0f, 1.0f, 1.0f};
  std::array<float, 3> pivot{0.0f, 0.0f, 0.0f};
  std::array<float, 3> bbox_min{0.0f, 0.0f, 0.0f};
  std::array<float, 3> bbox_max{0.0f, 0.0f, 0.0f};
  float opacity = 1.0f;
  uint8_t layer_index = 0xFFu;
  uint8_t rotation_order = 4u;
  uint8_t rotation_handedness = 0u;
  uint32_t custom_type_hash = 0;
  bool active_drawable = false;
};

struct BsgAssetEntry {
  uint32_t object_id = 0;
  uint8_t render_element_type = 0;
};

struct BsgDocument {
  uint32_t major = 0;
  uint32_t minor = 0;
  std::vector<BsgNode> nodes;
  std::vector<BsgAssetEntry> assets;
};

// ---------------- BGF (Behavior / Slide / Animation Graph) ----------------

struct BgfElement {
  uint32_t name_hash = 0;
  int32_t parent_index = -1;
  uint32_t native_id = 0;
  uint8_t kind = 0;
  uint8_t flags = 0;
  bool initially_active = false;
  bool is_wrapper = false;
  uint8_t wrapper_reserved = 0;
  uint32_t component_duration_ms = 0;
  std::vector<PropertyValue> properties;
};

struct BgfContract {
  uint32_t element_index = 0;
  std::vector<std::string> entries;
};

struct BgfKeyframe {
  uint32_t time_ms = 0;
  float value = 0.0f;
  uint32_t c1_time_ms = 0;
  float c1_value = 0.0f;
  uint32_t c2_time_ms = 0;
  float c2_value = 0.0f;
};

struct BgfCurve {
  uint32_t element_index = 0;
  uint32_t attr_hash = 0;
  bool enabled = true;
  bool dynamic_start = false;
  std::vector<BgfKeyframe> keys;
};

struct BgfAction {
  uint32_t target_elem_idx = 0;
  uint32_t secondary_elem_idx = 0;
  uint32_t command_hash = 0;
  uint32_t arg1 = 0;
  uint32_t arg2 = 0;
  std::string arg2_str;
};

struct BgfEventHandler {
  uint32_t event_hash = 0;
  std::vector<BgfAction> actions;
};

struct BgfLogicOwner {
  uint32_t owner_elem_idx = 0;
  std::vector<BgfEventHandler> events;
};

struct BgfParameter {
  uint32_t key_hash = 0;
  uint32_t raw_value = 0;
  std::string str_value;
};

struct BgfSlideRef {
  uint8_t ref_type = 0;  // 0 = curve, 1 = logic/action
  bool enabled = true;
  uint16_t ref_index = 0;
};

struct BgfSlideTrack {
  uint32_t target_elem_idx = 0;
  bool active = false;
  std::vector<PropertyValue> overrides;
  std::vector<BgfSlideRef> refs;
};

struct BgfSlide {
  std::array<uint8_t, 16> guid{};
  uint32_t owner_elem_idx = 0;
  uint8_t flags = 0;
  uint32_t start_ms = 0;
  uint32_t duration_ms = 0;
  std::string name;
  std::vector<BgfSlideTrack> tracks;
};

struct BgfDocument {
  uint32_t major = 0;
  uint32_t minor = 0;
  uint16_t width = 1280;
  uint16_t height = 720;
  uint8_t pres_flag = 1;
  uint32_t scene_uid = 0;
  std::vector<std::string> strings;
  std::vector<BgfElement> elements;
  std::vector<BgfContract> contracts;
  std::vector<BgfCurve> curves;
  std::vector<BgfLogicOwner> logic;
  std::vector<BgfParameter> parameters;
  std::vector<BgfSlide> slides;

  int find_element_by_native_id(uint32_t native_id) const;
  std::vector<int> slides_of(uint32_t owner_elem_idx) const;
  int find_slide(uint32_t owner_elem_idx, std::string_view slide_name) const;
};

struct AnarkSceneV4 {
  FbfDocument fbf;
  BsgDocument bsg;
  BgfDocument bgf;
  bool has_fbf = false;
  bool has_bsg = false;
  bool has_bgf = false;
};

bool parse_fbf_v4(std::span<const uint8_t> data, FbfDocument& out, std::string* error = nullptr);
bool parse_bsg_v4(std::span<const uint8_t> data, BsgDocument& out, std::string* error = nullptr);
bool parse_bgf_v4(std::span<const uint8_t> data, BgfDocument& out, std::string* error = nullptr);

}  // namespace shift::ui::v4
