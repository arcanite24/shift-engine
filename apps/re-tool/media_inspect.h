#pragma once

#include <cstdint>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "audio/event_configs.h"
#include "audio/fev.h"
#include "audio/fsb4.h"
#include "audio/snapshots.h"
#include "fh1data/ui_scene.h"
#include "shift/core/string_utils.h"

namespace re_tool {

template <class Container, class Write>
void media_array(std::ostream& out, const Container& list, Write write) {
  out << '[';
  bool first = true;
  for (const auto& value : list) {
    if (!first) out << ',';
    first = false;
    write(value);
  }
  out << ']';
}

inline void media_strings(std::ostream& out, const std::vector<std::string>& list) {
  media_array(out, list, [&out](const auto& s) { out << '"' << shift::core::json_escape(s) << '"'; });
}

inline std::string inspect_ui4(std::string_view name, std::span<const uint8_t> bytes) {
  using shift::core::json_escape;
  std::ostringstream out;
  std::string error;
  fh1::UiScene scene;
  if (name.ends_with(".fbf")) {
    if (!fh1::parse_ui_fbf(bytes, scene, &error)) throw std::runtime_error(error);
    out << "{\"version\":" << scene.version << ",\"objects\":";
    media_array(out, scene.objects, [&out](const auto& obj) {
      out << "{\"id\":" << obj.id << ",\"name\":\"" << json_escape(obj.name) << "\",\"kind\":" << int(obj.kind);
      if (obj.kind == fh1::UiObjectKind::kTexture) out << ",\"texture\":\"" << json_escape(obj.path) << '"';
      if (obj.kind == fh1::UiObjectKind::kText)
        out << ",\"font\":\"" << json_escape(obj.font) << "\",\"size\":" << obj.text_size;
      out << '}';
    });
  } else if (name.ends_with(".bsg")) {
    if (!fh1::parse_ui_bsg(bytes, scene, &error)) throw std::runtime_error(error);
    out << "{\"nodes\":";
    media_array(out, scene.nodes, [&out](const auto& n) {
      out << "{\"parent\":" << n.parent << ",\"object\":" << n.object << ",\"position\":[" << n.position[0] << ','
          << n.position[1] << ',' << n.position[2] << "]}";
    });
    out << ",\"pool\":";
    media_array(out, scene.pool, [&out](uint32_t id) { out << id; });
  } else if (name.ends_with(".bgf")) {
    auto& doc = scene.bgf;
    if (!fh1::parse_ui_bgf(bytes, doc, &error)) throw std::runtime_error(error);
    out << "{\"has_timeline\":" << (doc.has_timeline ? "true" : "false") << ",\"slides\":" << doc.slides.size()
        << ",\"items\":";
    media_array(out, doc.items, [&out](const auto& item) {
      out << "{\"kind\":" << int(item.kind) << ",\"name_hash\":" << item.name_hash
          << ",\"parent_hash\":" << item.parent_hash << ",\"value\":" << item.value << '}';
    });
    out << ",\"contracts\":";
    media_array(out, doc.contracts, [&out](const auto& c) {
      out << "{\"item\":" << c.item_index << ",\"owner_hash\":" << c.owner_hash << ",\"type\":\"" << json_escape(c.type)
          << "\",\"initial_state\":\"" << json_escape(c.initial_state) << "\",\"bindings\":";
      media_strings(out, c.bindings);
      out << ",\"events\":";
      media_strings(out, c.events);
      out << '}';
    });
    out << ",\"actions\":";
    media_array(out, doc.actions, [&out](const auto& a) {
      out << "{\"owner\":" << a.owner << ",\"event\":" << a.event << ",\"handler\":" << a.handler
          << ",\"source\":" << a.source << ",\"target\":" << a.target << ",\"arg_tag\":" << a.arg_tag
          << ",\"arg\":" << a.arg << '}';
    });
  } else {
    throw std::runtime_error("UI4 inspection needs an FBF, BSG or BGF member");
  }
  out << '}';
  return out.str();
}

inline std::string inspect_fev(std::string_view name, std::span<const uint8_t> bytes) {
  using shift::core::json_escape;
  if (!name.ends_with(".fev")) throw std::runtime_error("FEV inspection needs a .fev project");
  audio::FevProject project;
  std::string error;
  if (!audio::parse_fev(bytes, project, &error)) throw std::runtime_error(error);
  std::ostringstream out;
  out << "{\"project\":\"" << json_escape(project.name) << "\",\"version\":" << project.version << ",\"banks\":";
  media_array(out, project.wavebanks, [&out](const auto& bank) { out << '"' << json_escape(bank.name) << '"'; });
  out << ",\"events\":";
  media_array(out, project.events, [&out](const auto& event) {
    out << "{\"path\":\"" << json_escape(event.path) << "\",\"mode\":" << event.mode << ",\"categories\":";
    media_strings(out, event.categories);
    out << ",\"parameters\":";
    media_array(out, event.params, [&out](const auto& p) { out << '"' << json_escape(p.name) << '"'; });
    std::vector<uint16_t> defs;
    for (const auto& i : event.simple_instances) defs.push_back(i.sound_def_index);
    for (const auto& layer : event.layers)
      for (const auto& i : layer.instances) defs.push_back(i.sound_def_index);
    out << ",\"sound_defs\":";
    media_array(out, defs, [&out](uint16_t id) { out << id; });
    out << '}';
  });
  out << ",\"sound_defs\":";
  media_array(out, project.sound_defs, [&out](const auto& def) {
    out << "{\"name\":\"" << json_escape(def.name) << "\",\"entries\":";
    media_array(out, def.entries, [&out](const auto& e) {
      out << "{\"bank\":\"" << json_escape(e.wavebank_name) << "\",\"type\":" << e.entry_type
          << ",\"subsound\":" << e.subsound_index << '}';
    });
    out << '}';
  });
  out << '}';
  return out.str();
}

inline std::string inspect_fsb(std::string_view name, std::span<const uint8_t> bytes) {
  if (!name.ends_with(".fsb")) throw std::runtime_error("FSB inspection needs a .fsb sound bank");
  std::vector<audio::FsbSample> samples;
  std::string error;
  if (!audio::read_fsb4(bytes, samples, &error)) throw std::runtime_error(error);
  std::ostringstream out;
  out << "{\"samples\":";
  media_array(out, samples, [&out](const auto& sample) {
    out << "{\"name\":\"" << shift::core::json_escape(sample.name) << "\",\"frames\":" << sample.frames
        << ",\"loop_start\":" << sample.loop_start << ",\"loop_end\":" << sample.loop_end << ",\"rate\":" << sample.rate
        << ",\"channels\":" << sample.channels << ",\"mode\":" << sample.mode << ",\"offset\":" << sample.offset
        << ",\"bytes\":" << sample.bytes << '}';
  });
  out << '}';
  return out.str();
}

inline std::string inspect_snapshots(std::string_view name, std::span<const uint8_t> bytes) {
  if (!name.ends_with("audiomixersnapshots.xml")) throw std::runtime_error("expected AudioMixerSnapshots.xml");
  audio::SnapshotMatrix matrix;
  std::string error;
  if (!matrix.parse({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, &error))
    throw std::runtime_error(error);
  std::ostringstream out;
  out << "{\"snapshots\":[";
  for (int i = 0; i < matrix.snapshot_count(); ++i) {
    const auto& def = *matrix.def(i);
    if (i) out << ',';
    out << "{\"name\":\"" << shift::core::json_escape(def.name) << "\",\"group\":\""
        << audio::snapshot_group_name(def.group) << "\",\"group_index\":" << int(def.group) << ",\"categories\":{";
    for (int j = 0; j < matrix.category_count(); ++j) {
      const auto& c = def.categories.at(j);
      if (j) out << ',';
      out << '"' << audio::category_name(audio::Category(j)) << "\":{\"active\":" << (c.active ? "true" : "false")
          << ",\"destvolume\":" << c.dest_volume << ",\"fadetime\":" << c.fade_time
          << ",\"returntime\":" << c.return_time << ",\"returnfadetime\":" << c.return_fade_time << '}';
    }
    out << "}}";
  }
  out << "]}";
  return out.str();
}

inline std::string inspect_ui_audio(std::string_view name, std::span<const uint8_t> bytes) {
  if (!name.ends_with("ui4audio.xml")) throw std::runtime_error("expected UI4Audio.xml");
  audio::UiAudioMap cues;
  std::string error;
  if (!cues.parse({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, &error)) throw std::runtime_error(error);
  std::ostringstream out;
  const auto emit = [&out](const audio::UiAudioEntry& entry) {
    out << "{\"play\":\"" << shift::core::json_escape(entry.play) << "\",\"path\":\""
        << shift::core::json_escape(entry.full_path()) << "\",\"looping\":" << (entry.is_looping ? "true" : "false")
        << '}';
  };
  out << "{\"defaults\":";
  media_array(out, cues.defaults, emit);
  out << ",\"overrides\":";
  media_array(out, cues.overrides, [&out, &emit](const auto& pair) {
    out << "{\"name\":\"" << shift::core::json_escape(pair.first) << "\",\"entries\":";
    media_array(out, pair.second, emit);
    out << '}';
  });
  out << ",\"scenes\":";
  media_array(out, cues.scene_overrides, [&out](const auto& pair) {
    out << "{\"scene\":\"" << shift::core::json_escape(pair.first) << "\",\"override\":\""
        << shift::core::json_escape(pair.second) << "\"}";
  });
  out << '}';
  return out.str();
}

}  // namespace re_tool
