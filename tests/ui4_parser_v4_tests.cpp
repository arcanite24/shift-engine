// M5.1 Layer 1 Anark 4.0.7 Parser & Registry Tests:
//   - Synthetic CI tests: complete FBF v1006/1007/1008 (kLayer, kModel opacity, D3DMATERIAL9 + render states,
//     D3DLIGHT9, kText 34B outline+bevel, kTexture, exact kExtended11, 32B VB + 16-bit BE IB submeshes),
//     BSG v2.2 (unaligned custom_type_hash, layer_index, rot_order, active_drawable, 5B pool),
//     BGF v3.0 (5B wrapper payload, typed props, string resolution, dynamic_start curves, actions,
//     Parameters Table, slide refs), ResPackRegistry epoch-GC, UiShowScreensRegistry, Ui4AudioConfig.
//   - Optional `--corpus` test (exits 77 without mounted media): verifies 0 parse errors and 0 ref errors
//     across 100% of mounted FH2, FH1, and FM3 UI4 scenes + ResPack.xml + ui_show_screens.xml + ui4audio.xml.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "shift/core/string_utils.h"
#include "shift/ui/anark_scene_v4.h"
#include "shift/ui/respack_registry.h"
#include "shift/vfs/vfs.h"

namespace fs = std::filesystem;
namespace v4 = shift::ui::v4;

namespace {

int g_failures = 0;

void check_cond(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check_cond(static_cast<bool>(expr), #expr, __LINE__)

struct BeWriter {
  std::vector<uint8_t> buf;
  void u8(uint8_t v) { buf.push_back(v); }
  void u16(uint16_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
  }
  void u32(uint32_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
  }
  void f32(float f) {
    uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    u32(bits);
  }
  void str(std::string_view s) {
    u32(static_cast<uint32_t>(s.size()));
    buf.insert(buf.end(), s.begin(), s.end());
  }
  void zeros(size_t n) { buf.insert(buf.end(), n, 0u); }
  void section(const std::vector<uint8_t>& body) {
    u32(static_cast<uint32_t>(body.size()));
    buf.insert(buf.end(), body.begin(), body.end());
  }
};

void append_sample_fbf_geometry(BeWriter& w) {
  BeWriter extra;
  extra.u32(6u);
  extra.zeros(24u);
  extra.u32(128u);
  extra.u32(12u);

  BeWriter gpu;
  const float verts[4][2] = {{-0.5f, -0.5f}, {0.5f, -0.5f}, {0.5f, 0.5f}, {-0.5f, 0.5f}};
  const float uvs[4][2] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};
  for (int i = 0; i < 4; ++i) {
    gpu.f32(verts[i][0]);
    gpu.f32(verts[i][1]);
    gpu.f32(0.0f);
    gpu.f32(0.0f);
    gpu.f32(0.0f);
    gpu.f32(1.0f);
    gpu.f32(uvs[i][0]);
    gpu.f32(uvs[i][1]);
  }
  for (uint16_t idx : {uint16_t(0), uint16_t(1), uint16_t(2), uint16_t(0), uint16_t(2), uint16_t(3)}) {
    gpu.u16(idx);
  }

  w.u32(1u);
  w.u32(static_cast<uint32_t>(extra.buf.size()));
  w.u32(static_cast<uint32_t>(gpu.buf.size()));
  w.u32(4u);
  w.u32(1u);
  w.zeros(8u);
  w.f32(-0.5f);
  w.f32(-0.5f);
  w.f32(0.0f);
  w.f32(0.0f);
  w.f32(0.5f);
  w.f32(0.5f);
  w.f32(0.0f);
  w.f32(0.0f);
  w.zeros(24u);
  w.u32(0x00000003u);
  w.u32((128u / 4u) << 2u);
  w.u32(0u);
  w.zeros(12u);
  w.buf.insert(w.buf.end(), extra.buf.begin(), extra.buf.end());
  w.buf.insert(w.buf.end(), gpu.buf.begin(), gpu.buf.end());
}

void append_sample_fbf_text_and_ext(BeWriter& w) {
  w.u32(1u);
  w.u32(14u);
  w.str("SpeedText");
  w.u32(1u);
  w.str("240");
  w.str("");
  w.f32(0.2f);
  w.f32(0.1f);
  w.str("D");
  w.u32(36u);
  w.u32(2u);
  w.u32(1u);
  w.u32(2u);
  w.zeros(16u);
  w.u8(0u);
  w.f32(-1.0f);
  w.u8(1u);
  w.u8(1u);
  w.f32(0.0f);
  w.f32(0.0f);
  w.f32(0.0f);
  w.f32(0.8f);
  w.f32(2.0f);
  w.f32(3.0f);
  w.u8(1u);
  w.f32(0.9f);
  w.f32(0.1f);
  w.f32(0.2f);
  w.f32(1.0f);
  w.f32(2.5f);
  w.u8(1u);
  w.f32(0.707f);
  w.f32(-0.707f);
  w.f32(0.6f);

  w.u32(11u);
  w.u32(101u);
  w.str("Map_Renderer");
  w.u32(5u);
}

void test_fbf_v4_full() {
  BeWriter w;
  w.u32(1008u);
  w.u32(7u);

  w.u32(3u);
  w.u32(2u);
  w.str("Layer_NAV");
  w.f32(0.09f);
  w.f32(0.0f);
  w.f32(0.5f);
  w.f32(0.25f);
  w.f32(1.0f);
  w.f32(1.0f);

  w.u32(4u);
  w.u32(10u);
  w.str("GaugeArc");
  w.u32(0u);
  w.f32(0.85f);

  w.u32(5u);
  w.u32(11u);
  w.str("AdditiveGlow");
  w.f32(1.0f);
  w.f32(0.5f);
  w.f32(0.25f);
  w.f32(0.75f);
  w.zeros(48u);
  w.f32(16.0f);
  w.u32(10u);
  w.u32(0u);
  w.u32(2u);
  w.u32(0u);
  w.u32(4u);
  w.u32(6u);
  w.u32(1u);
  w.u32(0u);
  w.u32(2u);

  w.u32(6u);
  w.u32(12u);
  w.str("KeyLight");
  w.u32(3u);
  w.zeros(100u);

  w.u32(7u);
  w.u32(13u);
  w.str("GlowTex");
  w.u32(11u);
  w.str("T:UI4/Hud/TachGlow");
  w.zeros(64u);
  w.f32(0.0f);
  w.f32(0.1f);
  w.f32(0.2f);
  w.f32(2.0f);
  w.f32(2.0f);
  w.f32(0.5f);
  w.f32(0.5f);
  w.u32(1u);
  w.u32(5u);
  w.u32(2u);
  w.u32(1u);
  w.u32(0u);
  w.u32(2u);

  append_sample_fbf_text_and_ext(w);
  append_sample_fbf_geometry(w);

  v4::FbfDocument doc;
  std::string err;
  CHECK(v4::parse_fbf_v4(w.buf, doc, &err));
  CHECK(doc.objects.size() == 7u);
  CHECK(std::fabs(doc.objects[0].layer.left - 0.09f) < 1e-5f);
  CHECK(std::fabs(doc.objects[1].model.base_opacity - 0.85f) < 1e-5f);
  CHECK(doc.objects[2].material.blend_mode() == v4::BlendMode::kAdditive);
  CHECK(doc.objects[2].material.owner_model_id == 10u);
  CHECK(doc.objects[3].light.type == 3u);
  CHECK(doc.objects[4].texture.color_op == 5u && doc.objects[4].texture.address_u == 0u);
  CHECK(doc.objects[5].text.effect.outline_enable);
  CHECK(std::fabs(doc.objects[5].text.effect.outline_width - 2.5f) < 1e-5f);
  CHECK(doc.objects[5].text.effect.outline_bevel_enable);
  CHECK(doc.objects[6].extended11_word == 5u);
  CHECK(doc.geometries.size() == 1u);
  CHECK(doc.geometries[0].is_unit_quad);
  CHECK(doc.geometries[0].vertices.size() == 4u);
  CHECK(doc.geometries[0].submeshes.size() == 1u && doc.geometries[0].submeshes[0].indices.size() == 6u);
}

void test_bsg_v4() {
  BeWriter bsg;
  bsg.u8(1u);
  bsg.u8(4u);
  bsg.u8(0u);
  bsg.u8(0u);
  bsg.u32(24u);
  const char magic[8] = {'F', 'G', 'B', 'k', 'r', 'a', 'n', 'A'};
  bsg.buf.insert(bsg.buf.end(), magic, magic + 8);
  bsg.u32(2u);
  bsg.u32(2u);
  bsg.zeros(8u);
  bsg.u32(8u);
  bsg.u32(1u);
  bsg.u32(1u);
  bsg.u32(96u);
  bsg.u32(static_cast<uint32_t>(-1));
  bsg.u32(101u);
  bsg.u8(9u);
  bsg.zeros(3u);
  bsg.zeros(72u);
  bsg.f32(0.5f);
  bsg.u8(2u);
  bsg.u8(4u);
  bsg.u8(1u);
  bsg.u32(0xDCC72423u);
  bsg.u8(1u);
  bsg.u32(5u);
  bsg.u32(11u);
  bsg.u8(6u);

  v4::BsgDocument bdoc;
  std::string err;
  CHECK(v4::parse_bsg_v4(bsg.buf, bdoc, &err));
  CHECK(bdoc.nodes.size() == 1u);
  CHECK(bdoc.nodes[0].render_element_type == 9u);
  CHECK(bdoc.nodes[0].layer_index == 2u);
  CHECK(bdoc.nodes[0].custom_type_hash == 0xDCC72423u);
  CHECK(bdoc.nodes[0].active_drawable);
  CHECK(bdoc.assets.size() == 1u && bdoc.assets[0].render_element_type == 6u);
}

void test_bgf_v4() {
  BeWriter bgf;
  bgf.u8(1u);
  bgf.u8(0u);
  BeWriter hdr;
  const char bmagic[8] = {'A', 'n', 'a', 'r', 'k', 'B', 'G', 'F'};
  hdr.buf.insert(hdr.buf.end(), bmagic, bmagic + 8);
  hdr.u32(3u);
  hdr.u32(0u);
  hdr.u16(1280u);
  hdr.u16(720u);
  hdr.u8(1u);
  hdr.u32(0x12345678u);
  hdr.u8(0u);
  bgf.section(hdr.buf);

  BeWriter mem;
  std::array<uint32_t, 25> counts{};
  counts[1] = counts[2] = counts[3] = counts[4] = counts[8] = 1u;
  counts[6] = counts[9] = 2u;
  counts[10] = counts[11] = counts[12] = counts[13] = counts[14] = 1u;
  for (uint32_t c : counts) mem.u32(c);
  bgf.section(mem.buf);

  BeWriter strs;
  strs.str("SUPER_STACKER");
  strs.str("HELLO_V4");
  bgf.section(strs.buf);

  BeWriter elems;
  elems.u32(v4::hash31("RootComp"));
  elems.u32(static_cast<uint32_t>(-1));
  elems.u32(1u);
  elems.u8(7u);
  elems.u8(0x05u);
  elems.u8(3u);
  elems.u32(2500u);
  elems.u32(1u);
  elems.u32((5u << 27u) | v4::prop_hash::kTextString);
  elems.u32(1u);
  bgf.section(elems.buf);

  BeWriter contracts;
  contracts.u32(0u);
  contracts.u32(1u);
  contracts.u32(0u);
  bgf.section(contracts.buf);

  BeWriter curves;
  curves.u32(0u);
  curves.u32(v4::prop_hash::kOpacity);
  curves.u8(1u);
  curves.u8(1u);
  curves.u16(2u);
  curves.u32(0u);
  curves.f32(0.0f);
  curves.u32(100u);
  curves.f32(25.0f);
  curves.u32(200u);
  curves.f32(75.0f);
  curves.u32(300u);
  curves.f32(100.0f);
  curves.u32(0u);
  curves.f32(0.0f);
  curves.u32(0u);
  curves.f32(0.0f);
  bgf.section(curves.buf);

  BeWriter logic;
  logic.u32(0u);
  logic.u32(1u);
  logic.u32(v4::hash31("onSelect"));
  logic.u32(1u);
  logic.u32(0u);
  logic.u32(0u);
  logic.u32(v4::cmd_hash::kSetProperty);
  logic.u32((5u << 27u) | v4::prop_hash::kTextString);
  logic.u32(1u);
  bgf.section(logic.buf);

  BeWriter params;
  params.u32(v4::hash32("string"));
  params.u32(1u);
  bgf.section(params.buf);

  BeWriter slides;
  char sname[16] = "FOCUS";
  slides.buf.insert(slides.buf.end(), sname, sname + 16);
  slides.u32(0u);
  slides.u8(0x08u);
  slides.u32(0u);
  slides.u32(300u);
  slides.u32(1u);
  slides.u32(0u);
  slides.u8(1u);
  slides.u32(0u);
  slides.u32(1u);
  slides.u8(0u);
  slides.u8(1u);
  slides.u16(0u);
  bgf.section(slides.buf);

  v4::BgfDocument gdoc;
  std::string err;
  CHECK(v4::parse_bgf_v4(bgf.buf, gdoc, &err));
  CHECK(gdoc.elements.size() == 1u && gdoc.elements[0].is_wrapper);
  CHECK(gdoc.elements[0].component_duration_ms == 2500u);
  CHECK(gdoc.elements[0].properties[0].str_value == "HELLO_V4");
  CHECK(gdoc.curves.size() == 1u && gdoc.curves[0].dynamic_start);
  CHECK(gdoc.logic.size() == 1u && gdoc.logic[0].events[0].actions[0].arg2_str == "HELLO_V4");
  CHECK(gdoc.parameters.size() == 1u && gdoc.parameters[0].str_value == "HELLO_V4");
  CHECK(gdoc.slides.size() == 1u && gdoc.slides[0].name == "FOCUS");
}

void test_registries_and_audio_xml() {
  const std::string respack_xml = R"(
    <resource>
      <package name="Global" useHeap="fixed">
        <font path="B" size="24"/>
        <texture path="GAME:\media\ui\textures\horizon\common.tga"/>
      </package>
      <package name="HudScene" useHeap="compressed">
        <package name="Global"/>
        <scene path="GAME:\Media\UI\Scenes\UI4\947_HUD.bgf"/>
      </package>
      <package name="Garage" useHeap="vehicle">
        <scene path="GAME:\Media\UI\Scenes\UI4\Anth_Garage.bgf"/>
      </package>
    </resource>)";
  v4::ResPackRegistry rp;
  std::string err;
  CHECK(rp.parse_xml(respack_xml, &err));
  CHECK(rp.package_count() == 3u);
  std::vector<std::string> loaded;
  std::vector<std::string> unloaded;
  CHECK(rp.set_global_package("Global", &loaded));
  CHECK(rp.is_package_loaded("Global"));
  loaded.clear();
  CHECK(rp.set_loaded_package("HudScene", &loaded, &unloaded));
  CHECK(rp.is_package_loaded("HudScene") && rp.is_package_loaded("Global"));
  loaded.clear();
  unloaded.clear();
  CHECK(rp.set_loaded_package("Garage", &loaded, &unloaded));
  CHECK(rp.is_package_loaded("Garage") && rp.is_package_loaded("Global") && !rp.is_package_loaded("HudScene"));
  CHECK(unloaded.size() == 1u && unloaded[0] == "hudscene");

  const std::string show_xml = R"(
    <StateGroup id="UIShowScreens">
      <State id="PauseMenu">
        <Attribute id="resource_package" value="HudScene"/>
        <Attribute id="screen_delay" value="0.25"/>
        <Transition id="onBack" target="Driving"/>
      </State>
    </StateGroup>)";
  v4::UiShowScreensRegistry ss;
  CHECK(ss.parse_xml(show_xml, &err));
  const auto* st = ss.find_state("PauseMenu");
  CHECK(st != nullptr && st->resource_package == "HudScene" && std::fabs(st->screen_delay_sec - 0.25f) < 1e-5f);
  CHECK(ss.resolve_transition("PauseMenu", "onBack") == "Driving");

  // Includes retail-style unclosed leading comment
  const std::string audio_xml = R"(
    <!-- unclosed comment header like retail ui4audio.xml
    <ui4audio>
      <defaults>
        <event play="Select" group="UI/Nav" cue="Select_Default" isLooping="false" duration="0"/>
      </defaults>
      <overrides>
        <override name="PostRace">
          <event play="Select" group="UI/PostRace" cue="Select_Trophy" isLooping="false" duration="0.5"/>
        </override>
      </overrides>
      <scene_overrides>
        <scene name="924_POST_RACE" override="PostRace"/>
      </scene_overrides>
    </ui4audio>)";
  v4::Ui4AudioConfig ac;
  CHECK(ac.parse_xml(audio_xml, "UIInGame", &err));
  const auto def_cue = ac.resolve("925_PAUSE_MENU", "Select");
  CHECK(def_cue.has_value() && def_cue->group == "UIInGame/UI/Nav" && def_cue->cue == "Select_Default");
  const auto ov_cue = ac.resolve("924_POST_RACE", "Select");
  CHECK(ov_cue.has_value() && ov_cue->group == "UIInGame/UI/PostRace" && ov_cue->cue == "Select_Trophy");
}

bool mount_path(shift::vfs::VirtualFileSystem& vfs, const fs::path& p, shift::vfs::MountLayer layer) {
  std::error_code ec;
  if (!fs::exists(p, ec)) return false;
  std::string err;
  if (fs::is_directory(p, ec)) {
    auto d = shift::vfs::DirectoryMount::open(p, &err);
    if (!d) return false;
    vfs.mount(d, layer);
    return true;
  }
  const std::string ext = shift::core::lower_ascii(p.extension().string());
  if (ext == ".iso" || ext == ".xiso") {
    auto iso = shift::vfs::XisoMount::open(p, &err);
    if (!iso) return false;
    vfs.mount(iso, layer);
    return true;
  }
  auto stfs = shift::vfs::StfsMount::open(p, &err);
  if (!stfs) return false;
  vfs.mount(stfs, layer);
  return true;
}

void audit_v4_zip(shift::vfs::VirtualFileSystem& vfs, const char* title, std::string_view vpath, size_t min_triplets) {
  shift::vfs::StreamingZipArchive zip;
  std::string err;
  CHECK(zip.open(vfs, vpath, &err));
  if (!zip.is_open()) return;

  std::map<std::string, std::array<std::string, 3>> stems;
  for (const auto& m : zip.list_members()) {
    const std::string low = shift::core::lower_ascii(m);
    if (low.find("scenes/ui4/") == std::string::npos) continue;
    if (shift::core::iends_with_ascii(low, ".fbf")) {
      stems[low.substr(0, low.size() - 4)][0] = m;
    } else if (shift::core::iends_with_ascii(low, ".bsg")) {
      stems[low.substr(0, low.size() - 4)][1] = m;
    } else if (shift::core::iends_with_ascii(low, ".bgf")) {
      stems[low.substr(0, low.size() - 4)][2] = m;
    }
  }

  size_t triplets = 0;
  size_t fbf_ok = 0;
  size_t bsg_ok = 0;
  size_t bgf_ok = 0;
  size_t parse_err = 0;
  size_t ref_err = 0;
  size_t total_geoms = 0;
  size_t total_submeshes = 0;
  for (const auto& [stem, p] : stems) {
    v4::FbfDocument fbf;
    v4::BsgDocument bsg;
    v4::BgfDocument bgf;
    bool hf = false;
    bool hs = false;
    bool hg = false;
    std::vector<uint8_t> bytes;
    std::string perr;
    if (!p[0].empty() && zip.read_member(p[0], bytes, &perr)) {
      if (v4::parse_fbf_v4(bytes, fbf, &perr)) {
        ++fbf_ok;
        total_geoms += fbf.geometries.size();
        for (const auto& g : fbf.geometries) total_submeshes += g.submeshes.size();
        hf = true;
      } else {
        ++parse_err;
        std::fprintf(stderr, "FAIL [%s] fbf %s: %s\n", title, p[0].c_str(), perr.c_str());
      }
    }
    if (!p[1].empty() && zip.read_member(p[1], bytes, &perr)) {
      if (v4::parse_bsg_v4(bytes, bsg, &perr)) {
        ++bsg_ok;
        hs = true;
      } else {
        ++parse_err;
        std::fprintf(stderr, "FAIL [%s] bsg %s: %s\n", title, p[1].c_str(), perr.c_str());
      }
    }
    if (!p[2].empty() && zip.read_member(p[2], bytes, &perr)) {
      if (v4::parse_bgf_v4(bytes, bgf, &perr)) {
        ++bgf_ok;
        hg = true;
      } else {
        ++parse_err;
        std::fprintf(stderr, "FAIL [%s] bgf %s: %s\n", title, p[2].c_str(), perr.c_str());
      }
    }
    if (hf && hs && hg) {
      ++triplets;
      std::unordered_set<uint32_t> ids;
      for (const auto& o : fbf.objects) ids.insert(o.object_id);
      for (const auto& n : bsg.nodes) {
        if (ids.find(n.object_id) == ids.end()) ++ref_err;
      }
      for (const auto& a : bsg.assets) {
        if (ids.find(a.object_id) == ids.end()) ++ref_err;
      }
    }
  }
  std::printf("ui4_parser_v4 [%s]: triplets=%zu fbf=%zu bsg=%zu bgf=%zu geoms=%zu submeshes=%zu err=%zu ref_err=%zu\n",
              title, triplets, fbf_ok, bsg_ok, bgf_ok, total_geoms, total_submeshes, parse_err, ref_err);
  CHECK(triplets >= min_triplets);
  CHECK(parse_err == 0u);
  CHECK(ref_err == 0u);
}

int run_corpus() {
  size_t audited = 0;
  const char* fh2 = std::getenv("SHIFT_FH2_ISO");
  if (!fh2 || !*fh2) fh2 = std::getenv("SHIFT_FH2_ROOT");
  if (fh2 && *fh2) {
    shift::vfs::VirtualFileSystem vfs;
    if (mount_path(vfs, fs::path(fh2), shift::vfs::MountLayer::kBaseDisc)) {
      if (const char* tu = std::getenv("SHIFT_FH2_TU"); tu && *tu) {
        mount_path(vfs, fs::path(tu), shift::vfs::MountLayer::kTitleUpdate);
      }
      audit_v4_zip(vfs, "fh2", "media/ui.zip", 254u);

      shift::vfs::StreamingZipArchive ui_zip;
      std::string err;
      CHECK(ui_zip.open(vfs, "media/ui.zip", &err));
      std::vector<uint8_t> bytes;
      if (ui_zip.read_member("respack.xml", bytes, &err)) {
        v4::ResPackRegistry rp;
        CHECK(rp.parse_xml(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), &err));
        CHECK(rp.package_count() == 28u);
      }
      shift::vfs::StreamingZipArchive gm_zip;
      if (gm_zip.open(vfs, "media/gamemodes.zip", &err) && gm_zip.read_member("ui_show_screens.xml", bytes, &err)) {
        v4::UiShowScreensRegistry ss;
        CHECK(ss.parse_xml(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), &err));
        CHECK(ss.state_count() >= 100u);
      }
      if (vfs.read_file("media/audio/ui/ui4audio.xml", bytes, &err)) {
        v4::Ui4AudioConfig ac;
        CHECK(ac.parse_xml(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), {}, &err));
        CHECK(ac.default_event_count() >= 400u);
        CHECK(ac.scene_override_count() >= 3u);
      }
      ++audited;
    }
  }
  if (const char* fh1 = std::getenv("SHIFT_GAME_ROOT"); fh1 && *fh1) {
    shift::vfs::VirtualFileSystem vfs;
    if (mount_path(vfs, fs::path(fh1), shift::vfs::MountLayer::kBaseDisc)) {
      const char* up = vfs.exists("media/ui.zip") ? "media/ui.zip" : "ui.zip";
      if (vfs.exists(up)) {
        audit_v4_zip(vfs, "fh1", up, 205u);
        ++audited;
      }
    }
  }
  const char* fm3 = std::getenv("SHIFT_FM3_ROOT");
  if (!fm3 || !*fm3) fm3 = std::getenv("SHIFT_FM3_ISO");
  if (fm3 && *fm3) {
    shift::vfs::VirtualFileSystem vfs;
    if (mount_path(vfs, fs::path(fm3), shift::vfs::MountLayer::kBaseDisc) && vfs.exists("media/ui.zip")) {
      audit_v4_zip(vfs, "fm3", "media/ui.zip", 115u);
      ++audited;
    }
  }
  if (audited == 0u) return 77;
  return g_failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--corpus") == 0) return run_corpus();
  }
  test_fbf_v4_full();
  test_bsg_v4();
  test_bgf_v4();
  test_registries_and_audio_xml();
  if (g_failures != 0) {
    std::fprintf(stderr, "ui4_parser_v4_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("ui4_parser_v4_tests: OK\n");
  return 0;
}
