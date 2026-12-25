// Collision/UI/burble/opponent/showcase/rally bank loading and async FSB4 decoder workers.
#include "sfx/sfx_internal.h"

#include <algorithm>
#include <memory>
#include <system_error>

#include "audio/bake.h"
#include "audio/fsb4.h"
#include "audio/vfs_audio_bridge.h"
#include "audio/xma_decode.h"
#include "cars/mods.h"
#include "shift/core/string_utils.h"
#include "shift/core/xbox_content_paths.h"

namespace audio {
namespace {

using DecodeJob = SfxEngineOps::DecodeJob;

SmashMaterial classify_smash_material(const std::string& s) {
  if (s.find("glass") != std::string::npos || s.find("window") != std::string::npos) return SmashMaterial::kGlass;
  if (s.find("fence") != std::string::npos || s.find("gate") != std::string::npos ||
      s.find("chainlink") != std::string::npos) {
    return SmashMaterial::kFence;
  }
  if (s.find("plastic") != std::string::npos || s.find("cone") != std::string::npos ||
      s.find("bollard") != std::string::npos || s.find("rubber") != std::string::npos) {
    return SmashMaterial::kPlastic;
  }
  if (s.find("bush") != std::string::npos || s.find("foliage") != std::string::npos ||
      s.find("shrub") != std::string::npos || s.find("cactus") != std::string::npos ||
      s.find("hedge") != std::string::npos || s.find("tree") != std::string::npos ||
      s.find("plant") != std::string::npos) {
    return SmashMaterial::kFoliage;
  }
  if (s.find("stone") != std::string::npos || s.find("rock") != std::string::npos ||
      s.find("brick") != std::string::npos || s.find("concrete") != std::string::npos ||
      s.find("pot") != std::string::npos) {
    return SmashMaterial::kStone;
  }
  if (s.find("metal") != std::string::npos || s.find("sign") != std::string::npos ||
      s.find("pole") != std::string::npos || s.find("steel") != std::string::npos ||
      s.find("bin") != std::string::npos) {
    return SmashMaterial::kMetal;
  }
  if (s.find("wood") != std::string::npos || s.find("crate") != std::string::npos ||
      s.find("post") != std::string::npos || s.find("barrel") != std::string::npos ||
      s.find("hay") != std::string::npos) {
    return SmashMaterial::kWood;
  }
  return SmashMaterial::kDefault;
}

}  // namespace

bool sfx_jobs_contain(const std::vector<SfxEngineOps::DecodeJob>& jobs, SfxSoundId id) {
  for (const auto& j : jobs) {
    if (j.id == id) return true;
  }
  return false;
}

void sfx_partition_burble_bank(const std::filesystem::path& bpath, int burble_count, int backfire_count,
                               std::vector<SfxEngineOps::DecodeJob>& jobs) {
  std::vector<FsbSample> fsb_s;
  const uint32_t total = read_fsb4_file_headers(bpath, fsb_s, nullptr) ? uint32_t(fsb_s.size()) : 1u;
  std::vector<uint32_t> burble_subs;
  std::vector<uint32_t> backfire_subs;
  for (uint32_t si = 0; si < fsb_s.size(); ++si) {
    const std::string nm = shift::core::lower_ascii(fsb_s[si].name);
    if (nm.find("burble") != std::string::npos || nm.find("overrun") != std::string::npos ||
        nm.find("crackle") != std::string::npos) {
      burble_subs.push_back(si);
    } else if (nm.find("backfire") != std::string::npos || nm.find("pop") != std::string::npos ||
               nm.find("bang") != std::string::npos || nm.find("shift") != std::string::npos) {
      backfire_subs.push_back(si);
    }
  }
  if (burble_subs.empty() && backfire_subs.empty()) {
    if (burble_count > 0 && backfire_count > 0 && total > 1) {
      const uint32_t nb = std::min<uint32_t>(uint32_t(burble_count), total - 1);
      const uint32_t nf = std::min<uint32_t>(uint32_t(backfire_count), total - nb);
      for (uint32_t si = 0; si < nb; ++si) burble_subs.push_back(si);
      for (uint32_t si = nb; si < nb + nf; ++si) backfire_subs.push_back(si);
    } else if (total >= 2) {
      const uint32_t split = total / 2;
      for (uint32_t si = 0; si < split; ++si) burble_subs.push_back(si);
      for (uint32_t si = split; si < total; ++si) backfire_subs.push_back(si);
    } else {
      burble_subs.push_back(0);
      backfire_subs.push_back(0);
    }
  } else {
    if (burble_subs.empty()) burble_subs = backfire_subs;
    if (backfire_subs.empty()) backfire_subs = burble_subs;
  }
  static constexpr SfxSoundId kBurbleIds[12] = {
      SfxSoundId::kBurblePop0, SfxSoundId::kBurblePop1, SfxSoundId::kBurblePop2,  SfxSoundId::kBurblePop3,
      SfxSoundId::kBurblePop4, SfxSoundId::kBurblePop5, SfxSoundId::kBurblePop6,  SfxSoundId::kBurblePop7,
      SfxSoundId::kBurblePop8, SfxSoundId::kBurblePop9, SfxSoundId::kBurblePop10, SfxSoundId::kBurblePop11};
  static constexpr SfxSoundId kBackfireIds[12] = {
      SfxSoundId::kBackfirePop,  SfxSoundId::kBackfirePop1, SfxSoundId::kBackfirePop2,  SfxSoundId::kBackfirePop3,
      SfxSoundId::kBackfirePop4, SfxSoundId::kBackfirePop5, SfxSoundId::kBackfirePop6,  SfxSoundId::kBackfirePop7,
      SfxSoundId::kBackfirePop8, SfxSoundId::kBackfirePop9, SfxSoundId::kBackfirePop10, SfxSoundId::kBackfirePop11};
  for (uint32_t i = 0; i < std::min<uint32_t>(12u, uint32_t(burble_subs.size())); ++i) {
    jobs.push_back({kBurbleIds[i], bpath, burble_subs[i]});
  }
  for (uint32_t i = 0; i < std::min<uint32_t>(12u, uint32_t(backfire_subs.size())); ++i) {
    jobs.push_back({kBackfireIds[i], bpath, backfire_subs[i]});
  }
}

namespace {

void queue_two_band_opponent_bank(const std::filesystem::path& bank, SfxSoundId lo_id, SfxSoundId hi_id,
                                  std::vector<DecodeJob>& jobs) {
  if (bank.empty()) return;
  std::vector<FsbSample> fsb_s;
  const uint32_t n = read_fsb4_file_headers(bank, fsb_s, nullptr) ? uint32_t(fsb_s.size()) : 0u;
  if (n == 0) {
    jobs.push_back({lo_id, bank, 0u});
    return;
  }
  const uint32_t lo_sub = (n <= 1u) ? 0u : std::min<uint32_t>(n - 1u, std::max<uint32_t>(1u, n / 3u));
  const uint32_t hi_sub = (n <= 2u) ? (n - 1u) : std::min<uint32_t>(n - 1u, (n * 3u) / 4u);
  jobs.push_back({lo_id, bank, lo_sub});
  if (hi_sub != lo_sub) jobs.push_back({hi_id, bank, hi_sub});
}

void load_glass_and_whoosh_banks(const std::filesystem::path& audio_dir, std::vector<DecodeJob>& jobs) {
  FevProject glass_fev;
  if (load_fev(audio_dir / "collisions/Glass.fev", glass_fev, nullptr)) {
    bool h_ws = false, h_side = false, h_rear = false, h_tail = false, h_lex = false, h_first = false;
    std::filesystem::path first_bank;
    uint32_t first_sub = 0;
    for (const auto& ev : glass_fev.events) {
      std::filesystem::path bank;
      uint32_t sub = 0;
      if (!sfx_resolve_event_sample(glass_fev, ev.path, bank, sub)) continue;
      if (!h_first) {
        first_bank = bank;
        first_sub = sub;
        h_first = true;
      }
      const std::string lp = shift::core::lower_ascii(ev.path);
      if (!h_ws && lp.find("windshield") != std::string::npos) {
        jobs.push_back({SfxSoundId::kGlassShatter, bank, sub});
        h_ws = true;
      } else if (!h_side &&
                 (lp.find("sidewindow") != std::string::npos || lp.find("side_window") != std::string::npos)) {
        jobs.push_back({SfxSoundId::kGlassSideWindow, bank, sub});
        h_side = true;
      } else if (!h_rear &&
                 (lp.find("rearwindow") != std::string::npos || lp.find("rear_window") != std::string::npos)) {
        jobs.push_back({SfxSoundId::kGlassRearWindow, bank, sub});
        h_rear = true;
      } else if (!h_tail && (lp.find("taillight") != std::string::npos || lp.find("tail_light") != std::string::npos)) {
        jobs.push_back({SfxSoundId::kGlassTaillight, bank, sub});
        h_tail = true;
      } else if (!h_lex && lp.find("lexan") != std::string::npos) {
        jobs.push_back({SfxSoundId::kGlassLexan, bank, sub});
        h_lex = true;
      }
    }
    if (!h_ws && h_first) jobs.push_back({SfxSoundId::kGlassShatter, first_bank, first_sub});
  }
  if (!sfx_jobs_contain(jobs, SfxSoundId::kWhoosh3d)) {
    FevProject wproj;
    std::filesystem::path bank;
    uint32_t sub = 0;
    if (load_fev(audio_dir / "cars/Whoosh/Whoosh.fev", wproj, nullptr) &&
        sfx_resolve_event_sample(wproj, "Whoosh/Whoosh/Whoosh_3D", bank, sub)) {
      jobs.push_back({SfxSoundId::kWhoosh3d, bank, sub});
    }
  }
}

constexpr std::pair<SfxSoundId, const char*> kUiFsbStemMatches[] = {
    {SfxSoundId::kRewindTapeStop, "tapestop"},
    {SfxSoundId::kUiCountdownTick, "countdown_tick"},
    {SfxSoundId::kUiCountdownTick, "countdowntick"},
    {SfxSoundId::kUiCountdownTick, "countdown_beep"},
    {SfxSoundId::kUiCountdownTick, "countdown_321"},
    {SfxSoundId::kUiCountdownGo, "countdowngo"},
    {SfxSoundId::kUiCheckpoint, "hud_checkpointpassed"},
    {SfxSoundId::kUiLap, "hud_lap"},
    {SfxSoundId::kUiLap, "lapcomplete"},
    {SfxSoundId::kUiWristbandUnlock, "wristband"},
    {SfxSoundId::kUiRaceFinish, "racefinishstreet_st"},
    {SfxSoundId::kUiSkillMulti, "driving_skills_multi_slam"},
    {SfxSoundId::kUiSkillBank, "ds_bankpoints"},
    {SfxSoundId::kUiSkillBreak, "missionfail"},
    {SfxSoundId::kUiRankUp, "skills_tracker_level_up"},
    {SfxSoundId::kUiPhotoShutter, "ui_camera_photo"},
    {SfxSoundId::kUiPurchase, "hud_buy"},
    {SfxSoundId::kUiCarAdded, "caraddedtogarage"},
    {SfxSoundId::kUiH2hGo, "hud_raceencounter_go"},
    {SfxSoundId::kUiH2hLoss, "hud_raceencounter_lost"},
    {SfxSoundId::kAchievementReward, "hz2_sfx_ui_perks_unlock"},
    {SfxSoundId::kSignSmash, "hz2_sfx_hud_notification_boar"},
    {SfxSoundId::kUiSpeedCamera, "hz2_sfx_hud_notification_spee"},
    {SfxSoundId::kUiSkillMulti, "hz2_sfx_hud_drivingskills_mul"},
    {SfxSoundId::kUiSkillAward, "hz2_sfx_hud_drivingskills_poi"},
    {SfxSoundId::kUiSkillBank, "hz2_sfx_hud_drivingskills_ski"},
    {SfxSoundId::kUiRankUp, "hz2_sfx_hud_drivingskills_xpe"},
    {SfxSoundId::kUiSkillBreak, "hz2_sfx_hud_drivingskills_fai"},
    {SfxSoundId::kUiSkillBreak, "hz2_sfx_ui_pausemenu_fail"},
    {SfxSoundId::kUiCountdownGo, "countdown_go"},
    {SfxSoundId::kUiCountdownGo, "hz2_sfx_ui_countdown_end"},
    {SfxSoundId::kUiCountdownTick, "countdown_1"},
    {SfxSoundId::kUiCountdownTick, "countdown_2"},
    {SfxSoundId::kUiCountdownTick, "countdown_3"},
    {SfxSoundId::kUiCountdownTick, "hz2_sfx_ui_countdown_low"},
    {SfxSoundId::kUiCountdownTick, "hz2_sfx_ui_countdown_high"},
    {SfxSoundId::kCountdown321, "countdown_3"},
    {SfxSoundId::kCountdown321, "hz2_sfx_ui_countdown_low"},
    {SfxSoundId::kUiAccept, "hz2_sfx_ui_pausemenu_select"},
    {SfxSoundId::kUiCancel, "hz2_sfx_ui_pausemenu_back"},
    {SfxSoundId::kUiMove, "hz2_sfx_ui_pausemenu_move"},
    {SfxSoundId::kUiPause, "hz2_sfx_ui_pausemenu_open"},
    {SfxSoundId::kUiUnPause, "hz2_sfx_ui_pausemenu_close"},
    {SfxSoundId::kUiError, "hz2_sfx_ui_pausemenu_fail"},
    {SfxSoundId::kUiVscroll, "hz2_sfx_ui_pausemenu_changeta"},
    {SfxSoundId::kUiMenuOpen, "hz2_sfx_ui_pausemenu_popupope"},
    {SfxSoundId::kUiMenuOpen, "hz2_sfx_ui_pausemenu_submenuo"},
    {SfxSoundId::kUiMenuOpen, "hz2_sfx_ui_pausemenu_open"},
    {SfxSoundId::kUiRaceFinish, "hz2_sfx_hud_post race_cashrew"},
    {SfxSoundId::kUiPurchase, "hz2_sfx_hud_post race_cashrew"},
    {SfxSoundId::kUiH2hGo, "countdown_go"},
    {SfxSoundId::kUiH2hLoss, "hz2_sfx_hud_checkpoint_missed"},
};

void load_ui_fsb_and_countdowns(const std::filesystem::path& audio_dir, const FevProject& ui_fev,
                                std::vector<DecodeJob>& jobs) {
  const auto ui_fsb = cars::mods::resolve(audio_dir / "UI/UIInGame/UIInGame.fsb");
  std::vector<FsbSample> fsb_s;
  if (read_fsb4_file_headers(ui_fsb, fsb_s, nullptr)) {
    for (const auto& [id, needle] : kUiFsbStemMatches) {
      if (sfx_jobs_contain(jobs, id)) continue;
      const bool stereo_fanfare =
          (id == SfxSoundId::kCountdown321 || id == SfxSoundId::kUiRaceFinish || id == SfxSoundId::kUiWristbandUnlock);
      for (uint32_t si = 0; si < fsb_s.size(); ++si) {
        if (shift::core::icontains_ascii(fsb_s[si].name, needle)) {
          jobs.push_back({id, ui_fsb, si, -1, -1, stereo_fanfare});
          break;
        }
      }
    }
  }

  static constexpr struct {
    SfxSoundId id;
    const char* rel_fsb;
    const char* prefer;
  } kHubAmbs[] = {
      {SfxSoundId::kHubAmbAutoshow, "tracks/uiautoshow/AMB_FA_Autoshow.fsb", "cheers"},
      {SfxSoundId::kHubAmbPaintshop, "tracks/uipaintshop/AMB_FA_Paintshop.fsb", "ambience"},
      {SfxSoundId::kHubAmbWorkshop, "tracks/uiworkshop/AMB_FA_Workshop.fsb", "ambience"},
  };
  for (const auto& h : kHubAmbs) {
    const auto p = cars::mods::resolve(audio_dir / h.rel_fsb);
    std::vector<FsbSample> h_s;
    if (!read_fsb4_file_headers(p, h_s, nullptr) || h_s.empty()) continue;
    uint32_t pick = 0;
    for (uint32_t si = 0; si < h_s.size(); ++si) {
      if (shift::core::icontains_ascii(h_s[si].name, h.prefer)) {
        pick = si;
        break;
      }
    }
    jobs.push_back({h.id, p, pick});
  }

  bool has_cd = sfx_jobs_contain(jobs, SfxSoundId::kCountdown321);
  bool has_tick = sfx_jobs_contain(jobs, SfxSoundId::kUiCountdownTick);
  bool has_go = sfx_jobs_contain(jobs, SfxSoundId::kUiCountdownGo);
  bool has_rew_loop = sfx_jobs_contain(jobs, SfxSoundId::kRewindLoop);
  bool has_rew_stop = sfx_jobs_contain(jobs, SfxSoundId::kRewindTapeStop);
  for (const auto& ev : ui_fev.events) {
    const std::string lp = shift::core::lower_ascii(ev.path);
    std::filesystem::path bank;
    uint32_t sub = 0;
    if (!has_cd && lp == "uiingame/ui/321/321ambience" && sfx_resolve_event_sample(ui_fev, ev.path, bank, sub)) {
      jobs.push_back({SfxSoundId::kCountdown321, bank, sub, -1, -1, true});
      has_cd = true;
    } else if (!has_tick && lp == "uiingame/ui/321/countbeep" && sfx_resolve_event_sample(ui_fev, ev.path, bank, sub)) {
      jobs.push_back({SfxSoundId::kUiCountdownTick, bank, sub});
      has_tick = true;
    } else if (!has_go && lp == "uiingame/ui/321/gobeep" && sfx_resolve_event_sample(ui_fev, ev.path, bank, sub)) {
      jobs.push_back({SfxSoundId::kUiCountdownGo, bank, sub});
      has_go = true;
    } else if (lp.find("horizoncountdowns/") != std::string::npos) {
      const bool looks_tick = (lp.find("tick") != std::string::npos || lp.find("beep") != std::string::npos ||
                               lp.find("blip") != std::string::npos);
      const auto multi = sfx_resolve_event_samples(ui_fev, ev.path, 4);
      if (multi.empty()) continue;
      if (looks_tick && !has_tick) {
        jobs.push_back({SfxSoundId::kUiCountdownTick, multi[0].first, multi[0].second});
        has_tick = true;
      } else if (!has_cd) {
        jobs.push_back({SfxSoundId::kCountdown321, multi[0].first, multi[0].second});
        has_cd = true;
        if (!has_tick && multi.size() > 1) {
          jobs.push_back({SfxSoundId::kUiCountdownTick, multi[1].first, multi[1].second});
          has_tick = true;
        }
      } else if (!has_tick) {
        jobs.push_back({SfxSoundId::kUiCountdownTick, multi[0].first, multi[0].second});
        has_tick = true;
      }
    } else if (!has_rew_stop && lp.find("mulligan") != std::string::npos && lp.find("tapestop") != std::string::npos &&
               sfx_resolve_event_sample(ui_fev, ev.path, bank, sub)) {
      jobs.push_back({SfxSoundId::kRewindTapeStop, bank, sub});
      has_rew_stop = true;
    } else if (!has_rew_loop && lp.find("mulligan") != std::string::npos && lp.find("tapestart") == std::string::npos &&
               lp.find("tapestop") == std::string::npos && sfx_resolve_event_sample(ui_fev, ev.path, bank, sub)) {
      jobs.push_back({SfxSoundId::kRewindLoop, bank, sub});
      has_rew_loop = true;
    }
  }
  if (!has_tick && has_cd) {
    for (const auto& j : jobs) {
      if (j.id == SfxSoundId::kCountdown321) {
        jobs.push_back({SfxSoundId::kUiCountdownTick, j.bank_path, j.subsound});
        break;
      }
    }
  }
}

}  // namespace

void SfxEngineOps::build_ui_catalog_jobs(SfxEngine& eng, const std::filesystem::path& audio_dir,
                                         const FevProject& ui_fev, std::vector<DecodeJob>& ui_jobs) {
  FevProject gen_fev;
  FevProject fe_fev;
  std::vector<const FevProject*> projects{&ui_fev};
  if (load_fev(audio_dir / "UI/UIFrontEnd/UIFrontEnd.fev", fe_fev, nullptr)) projects.push_back(&fe_fev);
  if (load_fev(audio_dir / "gamemodes/General.fev", gen_fev, nullptr)) projects.push_back(&gen_fev);
  auto cat = std::make_shared<UiAudioCatalog>();
  cat->build(eng.ui_map_, projects);
  const auto& evs = cat->events();
  std::vector<char> fired(evs.size(), 0);
  std::vector<std::string> scenes{std::string{}};
  for (const auto& [scene, block] : eng.ui_map_.scene_overrides) scenes.push_back(scene);
  for (const auto& name : engine_ui_play_names()) {
    for (const auto& scene : scenes) {
      if (const int at = cat->resolve(name, scene); at >= 0) fired[size_t(at)] = 1;
    }
  }
  for (size_t i = 0; i < evs.size(); ++i) {
    if (is_cutscene_ui_event(evs[i].path) || shift::core::icontains_ascii(evs[i].path, "shuttersound") ||
        shift::core::icontains_ascii(evs[i].path, "averagestart") ||
        shift::core::icontains_ascii(evs[i].path, "averageend")) {
      fired[i] = 1;
    }
  }
  eng.ui_var_groups_.assign(size_t(std::clamp(cat->sample_count(), 0, SfxEngine::kMaxUiSamples)),
                            SfxEngine::UiVarGroup{});
  for (size_t i = 0; i < evs.size(); ++i) {
    const bool stereo_fanfare = UiAudioCatalog::is_stereo_fanfare_path(evs[i].path);
    const bool is_countdown = shift::core::icontains_ascii(evs[i].path, "321momentstart") ||
                              shift::core::icontains_ascii(evs[i].path, "321count") ||
                              shift::core::icontains_ascii(evs[i].path, "horizoncountdowns");
    for (const auto& l : evs[i].layers) {
      if (l.sample < 0 || l.sample >= SfxEngine::kMaxUiSamples || size_t(l.sample) >= eng.ui_var_groups_.size()) {
        continue;
      }
      auto& vg = eng.ui_var_groups_[size_t(l.sample)];
      vg.count = 0;
      vg.last_slot = -1;
      vg.is_countdown = is_countdown;
      if (!l.variations.empty()) {
        for (const auto& v : l.variations) {
          if (v.sample < 0 || v.sample >= SfxEngine::kMaxUiSamples) continue;
          if (vg.count < int(vg.slots.size())) {
            vg.slots[size_t(vg.count)] = int16_t(v.sample);
            vg.weights[size_t(vg.count)] = std::max(1.0f, v.weight);
            ++vg.count;
          }
          const bool streamed = shift::core::lower_ascii(v.bank.stem().string()).find("_streams") != std::string::npos;
          if (!streamed || fired[i]) {
            ui_jobs.push_back({SfxSoundId::kUiAccept, v.bank, v.subsound, v.sample, -1, stereo_fanfare});
          }
        }
      } else {
        const bool streamed = shift::core::lower_ascii(l.bank.stem().string()).find("_streams") != std::string::npos;
        if (!streamed || fired[i]) {
          ui_jobs.push_back({SfxSoundId::kUiAccept, l.bank, l.subsound, l.sample, -1, stereo_fanfare});
        }
      }
    }
  }
  eng.ui_catalog_ = std::move(cat);
}

void SfxEngineOps::load_collisions_and_glass(const SfxEngine& eng, const std::filesystem::path& audio_dir,
                                             std::vector<DecodeJob>& jobs) {
  if (!sfx_jobs_contain(jobs, SfxSoundId::kEngineLfeLoop)) {
    FevProject lfe_fev;
    if (load_fev(audio_dir / "cars/EngineLFE/EngineLFE.fev", lfe_fev, nullptr)) {
      for (const auto& ev : lfe_fev.events) {
        if (shift::core::icontains_ascii(ev.path, "backfire")) continue;
        std::filesystem::path bank;
        uint32_t sub = 0;
        if (sfx_resolve_event_sample(lfe_fev, ev.path, bank, sub)) {
          jobs.push_back({SfxSoundId::kEngineLfeLoop, bank, sub});
          break;
        }
      }
    }
  }

  FevProject coll_fev;
  if (load_fev(audio_dir / "collisions/Collisions.fev", coll_fev, nullptr)) {
    std::filesystem::path bank;
    uint32_t sub = 0;
    const auto* pair = eng.coll_cfg_.find_pair("Asphalt", "CarAluminum");
    const std::string imp3d =
        pair && !pair->impact3d.empty() ? pair->impact3d : "Collisions/Collisions/Asphalt/CarAluminum/IMPACT_3D";
    const std::string implfe =
        pair && !pair->impact_lfe.empty() ? pair->impact_lfe : "Collisions/Collisions/LFE/IMPACT_LFE";
    if (sfx_resolve_event_sample(coll_fev, imp3d, bank, sub)) jobs.push_back({SfxSoundId::kImpact3d, bank, sub});
    if (sfx_resolve_event_sample(coll_fev, implfe, bank, sub)) jobs.push_back({SfxSoundId::kImpactLfe, bank, sub});
    static constexpr struct {
      SfxSoundId imp;
      SfxSoundId scrape;
      const char* s1;
      const char* s2;
    } kPairs[] = {
        {SfxSoundId::kImpactCarOnCar, SfxSoundId::kCount, "CarAluminum", "CarAluminum"},
        {SfxSoundId::kImpactDirt, SfxSoundId::kScrapeDirt, "Dirt", "CarAluminum"},
        {SfxSoundId::kImpactMetal, SfxSoundId::kScrapeMetal, "GuardRail", "CarAluminum"},
        {SfxSoundId::kImpactWood, SfxSoundId::kScrapeWood, "Wood", "CarAluminum"},
    };
    for (const auto& kp : kPairs) {
      const auto* cp = eng.coll_cfg_.find_pair(kp.s1, kp.s2);
      if (!cp) continue;
      if (!cp->impact3d.empty() && sfx_resolve_event_sample(coll_fev, cp->impact3d, bank, sub)) {
        jobs.push_back({kp.imp, bank, sub});
      }
      if (kp.scrape != SfxSoundId::kCount && !cp->scrape3d.empty() &&
          sfx_resolve_event_sample(coll_fev, cp->scrape3d, bank, sub)) {
        jobs.push_back({kp.scrape, bank, sub});
      }
    }
    if (pair && !pair->scrape3d.empty() && sfx_resolve_event_sample(coll_fev, pair->scrape3d, bank, sub)) {
      jobs.push_back({SfxSoundId::kScrapeLoop, bank, sub});
    }
    bool has_break = false;
    bool has_scrape = sfx_jobs_contain(jobs, SfxSoundId::kScrapeLoop);
    bool has_glass = false;
    bool has_whoosh = false;
    std::array<bool, int(SmashMaterial::kCount)> has_mat{};
    for (const auto& p : eng.coll_cfg_.pairs) {
      if (!p.is_break || p.impact3d.empty() || !sfx_resolve_event_sample(coll_fev, p.impact3d, bank, sub)) continue;
      if (!has_break) {
        jobs.push_back({SfxSoundId::kBreakProp, bank, sub});
        has_break = true;
      }
      const SmashMaterial mat = classify_smash_material(
          shift::core::lower_ascii(p.smashable_stem + " " + p.surface1 + " " + p.surface2 + " " + p.impact3d));
      if (mat != SmashMaterial::kDefault && !has_mat[size_t(mat)]) {
        has_mat[size_t(mat)] = true;
        jobs.push_back({smash_material_sound_id(mat), bank, sub});
      }
    }
    for (const auto& ev : coll_fev.events) {
      const std::string lp = shift::core::lower_ascii(ev.path);
      if (!has_scrape && lp.find("scrape") != std::string::npos &&
          sfx_resolve_event_sample(coll_fev, ev.path, bank, sub)) {
        jobs.push_back({SfxSoundId::kScrapeLoop, bank, sub});
        has_scrape = true;
      } else if (!has_glass && lp.find("glass") != std::string::npos &&
                 sfx_resolve_event_sample(coll_fev, ev.path, bank, sub)) {
        jobs.push_back({SfxSoundId::kGlassShatter, bank, sub});
        has_glass = true;
      } else if (!has_whoosh && lp.find("whoosh") != std::string::npos &&
                 sfx_resolve_event_sample(coll_fev, ev.path, bank, sub)) {
        jobs.push_back({SfxSoundId::kWhoosh3d, bank, sub});
        has_whoosh = true;
      } else if (lp.find("break") != std::string::npos || lp.find("smash") != std::string::npos ||
                 lp.find("prop") != std::string::npos) {
        const SmashMaterial mat = classify_smash_material(lp);
        if (mat != SmashMaterial::kDefault && !has_mat[size_t(mat)] &&
            sfx_resolve_event_sample(coll_fev, ev.path, bank, sub)) {
          has_mat[size_t(mat)] = true;
          jobs.push_back({smash_material_sound_id(mat), bank, sub});
        }
      }
    }
  }

  load_glass_and_whoosh_banks(audio_dir, jobs);
}

void SfxEngineOps::load_ui_and_hub_banks(SfxEngine& eng, const std::filesystem::path& audio_dir,
                                         std::vector<DecodeJob>& jobs, std::vector<DecodeJob>& ui_jobs) {
  FevProject ui_fev;
  if (load_fev(audio_dir / "UI/UIInGame/UIInGame.fev", ui_fev, nullptr)) {
    build_ui_catalog_jobs(eng, audio_dir, ui_fev, ui_jobs);

    static constexpr struct {
      SfxSoundId id;
      const char* play_name;
      const char* fallback;
    } kUiBindings[] = {
        {SfxSoundId::kUiAccept, "Accept", "UIInGame/UI/Nav/Accept"},
        {SfxSoundId::kUiCancel, "Cancel", "UIInGame/UI/Nav/Back"},
        {SfxSoundId::kUiMove, "GridScroll", "UIInGame/UI/Nav/Move"},
        {SfxSoundId::kUiError, "DenyAccess", "UIInGame/UI/NavSounds/Error"},
        {SfxSoundId::kUiMenuOpen, "MenuVisible", "UIInGame/UI/Nav/SidePanel"},
        {SfxSoundId::kUiPause, "Pause", "UIInGame/UI/NavSounds/PauseGame"},
        {SfxSoundId::kUiUnPause, "UnPause", "UIInGame/UI/NavSounds/PauseUnpauseReplay"},
        {SfxSoundId::kUiVscroll, "Vscroll", "UIInGame/UI/Nav/Move"},
        {SfxSoundId::kRewindTapeStart, "Skip", "UIInGame/UI/Mulligan/TapeStart"},
        {SfxSoundId::kRewindLoop, "Rewind", "UIInGame/UI/Mulligan/TapeLoop"},
        {SfxSoundId::kRewindTapeStop, "RewindStop", "UIInGame/UI/Mulligan/TapeStop"},
        {SfxSoundId::kSignSmash, "Hud_Collection", "UIInGame/UI/HorizonHud/COLLECTION"},
        {SfxSoundId::kUiSkillAward, "Hud_SkillAward", "UIInGame/UI/HorizonHud/SKILL_AWARD"},
        {SfxSoundId::kAchievementReward, "HUD_General_Notification_Reward",
         "UIInGame/UI/HorizonHud/HUD_General_Notification_Reward"},
        {SfxSoundId::kUiSpeedCamera, "SpeedCamera", "UIInGame/UI/HorizonHud/SPEED_CAMERA"},
        {SfxSoundId::kUiLap, "Hud_Lap", "UIInGame/UI/HorizonHud/LAP"},
        {SfxSoundId::kUiWristbandUnlock, "WristbandUnlock", "UIInGame/UI/HorizonHud/WRISTBAND_UNLOCK"},
    };
    for (const auto& b : kUiBindings) {
      std::string path;
      if (const auto* e = eng.ui_map_.resolve(b.play_name); e && !e->is_blank()) path = e->full_path();
      if (path.empty()) path = b.fallback;
      std::filesystem::path bank;
      uint32_t sub = 0;
      const bool stereo = (b.id == SfxSoundId::kCountdown321 || b.id == SfxSoundId::kUiRaceFinish ||
                           b.id == SfxSoundId::kUiWristbandUnlock || UiAudioCatalog::is_stereo_fanfare_path(path));
      if (sfx_resolve_event_sample(ui_fev, path, bank, sub)) jobs.push_back({b.id, bank, sub, -1, -1, stereo});
    }
  }

  if (!sfx_jobs_contain(jobs, SfxSoundId::kUiSpeedCamera)) {
    FevProject gen_fev;
    if (load_fev(audio_dir / "gamemodes/General.fev", gen_fev, nullptr)) {
      for (const auto& ev : gen_fev.events) {
        std::filesystem::path bank;
        uint32_t sub = 0;
        if (shift::core::icontains_ascii(ev.path, "speedcamera") &&
            sfx_resolve_event_sample(gen_fev, ev.path, bank, sub)) {
          jobs.push_back({SfxSoundId::kUiSpeedCamera, bank, sub});
          break;
        }
      }
    }
  }
  load_ui_fsb_and_countdowns(audio_dir, ui_fev, jobs);
}

void SfxEngineOps::load_burble_and_opponents(const std::filesystem::path& audio_dir, const std::string& burble_bank,
                                             std::vector<DecodeJob>& jobs) {
  const auto burble_dir = audio_dir / "cars" / "Engines" / "Soundbanks" / "Burbles";
  std::filesystem::path bpath;
  if (!burble_bank.empty()) {
    const auto p = cars::mods::resolve(burble_dir / burble_bank);
    if (io_exists(p)) bpath = p;
  }
  if (bpath.empty()) {
    for (const auto& p : io_list_dir(burble_dir)) {
      if (shift::core::lower_ascii(p.extension().string()) == ".fsb") {
        bpath = p;
        break;
      }
    }
  }
  if (!bpath.empty()) sfx_partition_burble_bank(bpath, 0, 0, jobs);

  const auto lod1 = audio_dir / "cars" / "Engines" / "Soundbanks" / "LOD1";
  std::vector<std::filesystem::path> all_fsbs;
  for (const auto& p : io_list_dir(lod1)) {
    if (shift::core::lower_ascii(p.extension().string()) == ".fsb") all_fsbs.push_back(p);
  }
  std::sort(all_fsbs.begin(), all_fsbs.end(), [](const std::filesystem::path& a, const std::filesystem::path& b) {
    return shift::core::lower_ascii(a.filename().string()) < shift::core::lower_ascii(b.filename().string());
  });
  std::array<std::filesystem::path, 5> arch{};
  std::vector<std::filesystem::path> fallback_exh;
  std::filesystem::path traffic_bank;
  for (const auto& p : all_fsbs) {
    const std::string fn = shift::core::lower_ascii(p.filename().string());
    if (fn.find("traffic") != std::string::npos) {
      if (traffic_bank.empty()) traffic_bank = p;
      continue;
    }
    if (fn.find("_exh.fsb") == std::string::npos) continue;
    fallback_exh.push_back(p);
    auto set_slot = [&](size_t s) {
      if (arch[s].empty()) arch[s] = p;
    };
    if (fn.find("10c") != std::string::npos || fn.find("12c") != std::string::npos ||
        fn.find("v10") != std::string::npos || fn.find("v12") != std::string::npos ||
        fn.find("10n") != std::string::npos || fn.find("12n") != std::string::npos) {
      set_slot(3);
    } else if (fn.find("8c") != std::string::npos || fn.find("8n") != std::string::npos ||
               fn.find("8s") != std::string::npos || fn.find("v8") != std::string::npos) {
      set_slot(2);
    } else if (fn.find("6t") != std::string::npos || fn.find("4t") != std::string::npos ||
               fn.find("turbo") != std::string::npos) {
      set_slot(4);
    } else if (fn.find("6c") != std::string::npos || fn.find("6n") != std::string::npos ||
               fn.find("6f") != std::string::npos || fn.find("v6") != std::string::npos) {
      set_slot(1);
    } else if (fn.find("4c") != std::string::npos || fn.find("4n") != std::string::npos ||
               fn.find("i4") != std::string::npos) {
      set_slot(0);
    }
  }
  size_t fb_cur = 0;
  for (size_t slot = 0; slot < arch.size() && !fallback_exh.empty(); ++slot) {
    if (!arch[slot].empty()) continue;
    for (size_t tries = 0; tries < fallback_exh.size(); ++tries) {
      const auto& cand = fallback_exh[(fb_cur + tries) % fallback_exh.size()];
      bool used = false;
      for (const auto& ab : arch) used = used || (ab == cand);
      if (!used) {
        arch[slot] = cand;
        fb_cur = (fb_cur + tries + 1) % fallback_exh.size();
        break;
      }
    }
    if (arch[slot].empty()) arch[slot] = fallback_exh[slot % fallback_exh.size()];
  }
  static constexpr SfxSoundId kOppLo[5] = {SfxSoundId::kOtherCarLoop, SfxSoundId::kOtherCarLoop1,
                                           SfxSoundId::kOtherCarLoop2, SfxSoundId::kOtherCarLoop3,
                                           SfxSoundId::kOtherCarLoop4};
  static constexpr SfxSoundId kOppHi[5] = {SfxSoundId::kOtherCarLoopHi, SfxSoundId::kOtherCarLoop1Hi,
                                           SfxSoundId::kOtherCarLoop2Hi, SfxSoundId::kOtherCarLoop3Hi,
                                           SfxSoundId::kOtherCarLoop4Hi};
  for (size_t oi = 0; oi < arch.size(); ++oi) queue_two_band_opponent_bank(arch[oi], kOppLo[oi], kOppHi[oi], jobs);
  const auto& tbank = !traffic_bank.empty() ? traffic_bank : arch[0];
  queue_two_band_opponent_bank(tbank, SfxSoundId::kTrafficCarLoop, SfxSoundId::kTrafficCarLoopHi, jobs);
}

void SfxEngineOps::load_showcase_banks(const std::filesystem::path& audio_dir, std::vector<DecodeJob>& jobs) {
  std::filesystem::path trig_dir;
  for (const auto& dir : shift::core::find_track_subdirs(audio_dir / "Tracks")) {
    if (io_exists(cars::mods::resolve(dir / "Triggerable_Events.fev")) ||
        io_exists(cars::mods::resolve(dir / "Triggerable_Events.fsb"))) {
      trig_dir = dir;
      break;
    }
  }
  if (trig_dir.empty()) return;
  bool h_p51 = false, h_bi = false, h_heli = false, h_bal = false, h_jet = false, h_fw = false;
  auto match_aircraft = [&](const std::string& s, const std::filesystem::path& bank, uint32_t sub) {
    if (!h_p51 && s.find("p51") != std::string::npos) {
      jobs.push_back({SfxSoundId::kShowcaseP51, bank, sub});
      h_p51 = true;
    } else if (!h_jet && (s.find("jet") != std::string::npos || s.find("turbine") != std::string::npos)) {
      jobs.push_back({SfxSoundId::kShowcaseJet, bank, sub});
      h_jet = true;
    } else if (!h_bi && s.find("biplane") != std::string::npos) {
      jobs.push_back({SfxSoundId::kShowcaseBiplane, bank, sub});
      h_bi = true;
    } else if (!h_heli && s.find("heli") != std::string::npos) {
      jobs.push_back({SfxSoundId::kShowcaseHeli, bank, sub});
      h_heli = true;
    } else if (!h_bal && (s.find("balloon") != std::string::npos || s.find("baloon") != std::string::npos)) {
      jobs.push_back({SfxSoundId::kShowcaseBalloon, bank, sub});
      h_bal = true;
    } else if (!h_fw && (s.find("firework") != std::string::npos || s.find("pyro") != std::string::npos ||
                         s.find("explosion") != std::string::npos)) {
      jobs.push_back({SfxSoundId::kFireworkBurst, bank, sub});
      h_fw = true;
    }
  };
  FevProject trig_fev;
  if (load_fev(cars::mods::resolve(trig_dir / "Triggerable_Events.fev"), trig_fev, nullptr)) {
    for (const auto& ev : trig_fev.events) {
      std::filesystem::path bank;
      uint32_t sub = 0;
      if (sfx_resolve_event_sample(trig_fev, ev.path, bank, sub)) {
        match_aircraft(shift::core::lower_ascii(ev.path), bank, sub);
      }
    }
  }
  const auto trig_fsb = cars::mods::resolve(trig_dir / "Triggerable_Events.fsb");
  if (io_exists(trig_fsb) && (!h_p51 || !h_bi || !h_heli || !h_bal || !h_jet || !h_fw)) {
    std::vector<FsbSample> fsb_s;
    if (read_fsb4_file_headers(trig_fsb, fsb_s, nullptr)) {
      for (uint32_t i = 0; i < fsb_s.size(); ++i) match_aircraft(shift::core::lower_ascii(fsb_s[i].name), trig_fsb, i);
    }
  }
}

}  // namespace audio
