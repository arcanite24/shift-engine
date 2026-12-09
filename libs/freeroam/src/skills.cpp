#include "freeroam/skills.h"

#include <algorithm>
#include <cmath>
#include <tuple>

#include "audio/xml.h"
#include "fh1data/archive.h"

namespace freeroam {
namespace {

constexpr double kMsToMph = 2.2369362920544;
constexpr double kRadToDeg = 57.29577951308232;

bool fail(std::string* error, const std::string& what) {
  if (error) *error = what;
  return false;
}

double first_grade_measure(const audio::XmlNode& ch, const char* primary) {
  if (primary && ch.has(primary)) return ch.number(primary, 0.0);
  for (const char* k : {"Time", "Distance", "SpeedMPH", "Speed", "SpeedDiffMPH", "SpeedDiff", "NumChainedSmashables",
                        "Objects", "Seconds", "SpeedReductionMPH", "Skills", "Threshold"}) {
    if (ch.has(k)) return ch.number(k, 0.0);
  }
  return 0.0;
}

void read_grades(const audio::XmlNode* node, const char* measure_attr, SkillConfig& out) {
  if (!node) return;
  out.id = node->name;
  out.retrigger_delay = node->number("RetriggerDelay", 0.0);
  out.object_type = node->attr("objectType");
  out.grades.clear();
  for (const auto& ch : node->children) {
    if (!audio::iequals(ch.name, "Grade")) continue;
    SkillGrade g;
    g.loc_string = ch.attr("LocString");
    g.threshold = first_grade_measure(ch, measure_attr);
    g.points = int(std::llround(ch.number("Fame", 100.0)));
    out.grades.push_back(std::move(g));
  }
}

const char* grade_prefix(int grade) {
  switch (grade) {
    case 4: return "ULTIMATE ";
    case 3: return "AWESOME ";
    case 2: return "GREAT ";
    default: return "";
  }
}

// Evaluates best grade (4..1) where measure >= threshold; returns {grade, points}.
std::pair<int, int> best_grade(const SkillConfig& cfg, double measure) {
  for (size_t i = 0; i < cfg.grades.size(); ++i) {
    if (measure >= cfg.grades[i].threshold) {
      const int grade = int(cfg.grades.size() - i);
      return {grade, cfg.grades[i].points};
    }
  }
  return {0, 0};
}

// Evaluates best grade (4..1) for time-lower-is-better skills (Turn180, JTurn).
std::pair<int, int> best_grade_lte(const SkillConfig& cfg, double elapsed) {
  for (size_t i = 0; i < cfg.grades.size(); ++i) {
    if (elapsed <= cfg.grades[i].threshold) {
      const int grade = int(cfg.grades.size() - i);
      return {grade, cfg.grades[i].points};
    }
  }
  return {0, 0};
}

std::pair<const char*, const char*> special_info_for(SmashObjectType t) {
  static constexpr std::pair<const char*, const char*> kMap[] = {
      {nullptr, nullptr},
      {"Landscaping", "LANDSCAPING"},
      {"GoingPostal", "GOING POSTAL"},
      {"RoadOpen", "ROAD OPEN"},
      {"Trashman", "TRASHMAN"},
      {"Lumberjack", "LUMBERJACK"},
      {"FruitSalad", "FRUIT SALAD"},
      {"Waterworks", "WATERWORKS"},
  };
  const int idx = int(t);
  return (idx > 0 && idx < int(std::size(kMap))) ? kMap[idx] : kMap[0];
}

// The HorizonFeats ids below the Multiplier (27): the single skills whose
// awards raise the chain's skill count. The combinations and specials (28 to
// 53) and the Multiplier itself do not (decoded from the original's
// Multiplier detector).
bool counts_toward_multiplier(std::string_view id) {
  static constexpr std::string_view kSingle[] = {
      "Burnout",         "Donut",          "Turn180",           "JTurn",        "Air",
      "Drift",           "EDrift",         "Draft",             "TwoWheels",    "CleanSpeed",
      "NearMiss",        "SketchyOvertake", "TradingPaint",     "Pass",         "Destruction",
      "Infection",       "King",           "KingHolder",        "LastManStanding", "NearMissInfection",
      "NearMissKing",    "NearMissMouse",  "Beatdown",          "BeatdownRecovery", "DoubleInfection",
      "DoubleKing",      "MultipleBeatdown"};
  for (const auto& s : kSingle)
    if (audio::iequals(s, id)) return true;
  return false;
}

}  // namespace

float chain_multiplier_for(int single_skills) {
  if (single_skills <= 0) return 1.0f;
  const int grade = std::min(single_skills, kMultiplierGrades);
  return float(grade + 9) * 0.1f;
}

int64_t banked_chain_points(int chain_points, float multiplier) {
  if (chain_points <= 0) return 0;
  return int64_t(float(chain_points) * multiplier);
}

const SkillConfig* SkillsData::find_skill(std::string_view id) const {
  for (const auto& s : all_skills)
    if (audio::iequals(s.id, id)) return &s;
  return nullptr;
}

const FameLevel* SkillsData::find_fame_level(int rank) const {
  for (const auto& lv : fame_levels)
    if (lv.rank == rank) return &lv;
  return nullptr;
}

int SkillsData::rank_for_points(double points) const {
  int rank = 250;
  for (const auto& lv : fame_levels)
    if (points >= lv.target) rank = std::min(rank, lv.rank);
  return rank;
}

double SkillsData::progress_in_rank(double points) const {
  if (fame_levels.empty()) return 0.0;
  double lo = 0.0;
  for (const auto& lv : fame_levels) {
    if (points < lv.target) {
      const double span = std::max(1.0, lv.target - lo);
      return std::clamp((points - lo) / span, 0.0, 1.0);
    }
    lo = lv.target;
  }
  return 1.0;
}

double SkillsData::next_rank_points(double points) const {
  for (const auto& lv : fame_levels)
    if (points < lv.target) return lv.target;
  return 0.0;
}

SkillsData SkillsData::make_default(double bank_timeout_s) {
  SkillsData d;
  d.bank_timeout = bank_timeout_s;
  d.tag_award_interval = 0.0;
  auto mk = [](const char* id, double cd, double a, double b, double c, double dp,
               std::initializer_list<std::pair<double, int>> gs) {
    SkillConfig sc;
    sc.id = id;
    sc.retrigger_delay = cd;
    sc.param_a = a;
    sc.param_b = b;
    sc.param_c = c;
    sc.param_d = dp;
    for (const auto& [thr, pts] : gs) sc.grades.push_back({"", thr, pts});
    return sc;
  };
  d.burnout = mk("Burnout", 1.5, 10.0, 5.0, 0.0, 0.0, {{4.0, 500}, {2.5, 350}, {1.5, 250}, {0.5, 100}});
  d.donut = mk("Donut", 1.5, 0.0, 0.0, 0.0, 0.0, {{60.0, 500}, {40.0, 350}, {20.0, 200}, {5.0, 100}});
  d.turn180 = mk("Turn180", 2.0, 30.0, 22.0, 140.0, 8.0, {{2.0, 500}, {3.5, 350}, {5.0, 200}, {6.5, 100}});
  d.jturn = mk("JTurn", 2.0, 20.0, 20.0, 120.0, 0.0, {{1.8, 500}, {3.0, 350}, {4.2, 200}, {5.2, 100}});
  d.air = mk("Air", 0.2, 0.0, 0.0, 0.0, 0.0, {{1.5, 500}, {1.0, 300}, {0.6, 200}, {0.35, 100}});
  d.drift = mk("Drift", 0.5, 25.0, 15.0, 110.0, 0.0, {{120.0, 500}, {70.0, 300}, {35.0, 200}, {12.0, 100}});
  d.edrift = mk("EDrift", 0.5, 25.0, 15.0, 110.0, 0.5, {{120.0, 550}, {70.0, 350}, {35.0, 250}, {12.0, 150}});
  d.draft = mk("Draft", 1.0, 50.0, 0.1, 0.0, 0.0, {{3.0, 500}, {2.0, 300}, {1.0, 200}, {0.5, 100}});
  d.two_wheels = mk("TwoWheels", 1.0, 45.0, 0.0, 0.0, 0.0, {{3.0, 500}, {2.0, 300}, {1.0, 200}, {0.4, 100}});
  d.clean_speed =
      mk("CleanSpeed", 0.5, 100.0, 450.0, 0.0, 0.0, {{180.0, 500}, {150.0, 300}, {125.0, 200}, {100.0, 100}});
  d.near_miss = mk("NearMiss", 0.8, 50.0, 4.0, 0.0, 0.0, {{140.0, 500}, {100.0, 300}, {75.0, 200}, {50.0, 100}});
  d.sketchy_overtake = mk("SketchyOvertake", 1.0, 4.0, 0.0, 0.0, 0.0, {{25.0, 250}, {10.0, 150}, {0.0, 50}});
  d.trading_paint = mk("TradingPaint", 2.0, 50.0, 3.2, 0.0, 0.0, {{50.0, 100}});
  d.pass = mk("Pass", 0.8, 4.0, 0.0, 0.0, 0.0, {{40.0, 500}, {25.0, 300}, {12.0, 200}, {0.0, 100}});
  d.destruction = mk("Destruction", 1.5, 4.0, 0.0, 0.0, 0.0, {{7.0, 500}, {5.0, 300}, {3.0, 200}, {1.0, 100}});
  d.all_skills = {d.burnout,       d.donut, d.turn180,    d.jturn,       d.air,       d.drift,
                  d.edrift,        d.draft, d.two_wheels, d.clean_speed, d.near_miss, d.sketchy_overtake,
                  d.trading_paint, d.pass,  d.destruction};
  for (const char* cid : {"Kangaroo", "Daredevil", "TriplePass", "WreckingBall", "Weaver", "Stuntman", "Superman",
                          "CrashLanding", "QuickOffTheMark", "SlingShot", "SideSwipe", "ESideSwipe", "ShowOff",
                          "EShowOff", "EbisuStyle", "EEbisuStyle", "LuckyEscape", "ELuckyEscape", "Over9000"}) {
    d.all_skills.push_back(mk(cid, 3.0, 0.0, 0.0, 0.0, 5.0, {{1.0, 1000}}));
  }
  for (const char* sid :
       {"Landscaping", "GoingPostal", "RoadOpen", "Trashman", "Lumberjack", "FruitSalad", "Waterworks"}) {
    d.all_skills.push_back(mk(sid, 1.0, 0.0, 0.0, 0.0, 0.0, {{1.0, 1000}}));
  }
  return d;
}

bool parse_skills_data(std::string_view fame_xml, std::string_view feats_xml, std::string_view sponsors_xml,
                       SkillsData& out, std::string* error) {
  out = SkillsData{};
  audio::XmlNode fame, feats, sponsors;
  std::string why;
  if (!audio::parse_xml(fame_xml, fame, &why)) return fail(error, "Fame.xml: " + why);
  if (!audio::parse_xml(feats_xml, feats, &why)) return fail(error, "HorizonFeats.xml: " + why);
  if (!audio::parse_xml(sponsors_xml, sponsors, &why)) return fail(error, "SponsorshipChallenges.xml: " + why);

  for (const auto& lv : fame.children) {
    if (!audio::iequals(lv.name, "Level")) continue;
    FameLevel fl;
    fl.rank = int(lv.number("rank", 250));
    fl.target = lv.number("target", 0);
    fl.dialogue_event = lv.attr("dialogueEvent");
    fl.radio_festival_update = lv.attr("radioFestivalUpdate");
    out.fame_levels.push_back(std::move(fl));
  }
  std::sort(out.fame_levels.begin(), out.fame_levels.end(),
            [](const FameLevel& a, const FameLevel& b) { return a.target < b.target; });

  out.world_collision_threshold = feats.number("WorldCollisionThreshold", 12.0);
  out.car_collision_threshold = feats.number("CarCollisionThreshold", 12.0);
  out.min_speed_to_cancel = feats.number("MinSpeedToCancelFeats", 10.0);
  out.delay_after_cancel = feats.number("DelayAfterCancelling", 3.0);
  out.tag_award_interval = feats.number("TagAwardInterval", 0.0);

  // Parse all 54 HorizonFeats children into the complete registry.
  for (const auto& ch : feats.children) {
    SkillConfig sc;
    read_grades(&ch, nullptr, sc);
    sc.param_d = ch.number("ComboWindowDuration", 0.0);
    out.all_skills.push_back(std::move(sc));
  }

  auto load_cfg = [&](const char* name, const char* measure, SkillConfig& dst, auto&& fn) {
    if (const auto* n = feats.child(name)) {
      read_grades(n, measure, dst);
      fn(*n, dst);
    }
  };
  auto num2 = [](const audio::XmlNode& n, const char* a, const char* b, double def) {
    return n.has(a) ? n.number(a, def) : n.number(b, def);
  };
  load_cfg("Burnout", "Time", out.burnout, [](const auto& n, auto& c) {
    c.param_a = n.number("WheelSpinThreshold", 10.0), c.param_b = n.number("MaxSpeed", 5.0);
  });
  if (const auto* n = feats.child("Donut")) read_grades(n, "Distance", out.donut);
  load_cfg("Turn180", "Time", out.turn180, [](const auto& n, auto& c) {
    c.param_a = n.number("MinSpeedToStart", 30.0), c.param_b = n.number("MinSpeedToEnd", 22.0);
    c.param_c = n.number("MinAngularChange", 140.0), c.param_d = n.number("MinSpeedDuring180", 8.0);
  });
  load_cfg("JTurn", "Time", out.jturn, [](const auto& n, auto& c) {
    c.param_a = n.number("MinSpeedToStart", 20.0), c.param_b = n.number("MinSpeedToEnd", 20.0);
    c.param_c = n.number("MinAngularChange", 120.0);
  });
  if (const auto* n = feats.child("Air")) read_grades(n, "Time", out.air);
  load_cfg("Drift", "Distance", out.drift, [](const auto& n, auto& c) {
    c.param_a = n.number("MinSpeed", 25.0), c.param_b = n.number("MinAngle", 15.0),
    c.param_c = n.number("MaxAngle", 110.0);
  });
  load_cfg("EDrift", "Distance", out.edrift, [](const auto& n, auto& c) {
    c.param_a = n.number("MinSpeed", 25.0), c.param_b = n.number("MinAngle", 15.0);
    c.param_c = n.number("MaxAngle", 110.0), c.param_d = n.number("MinHandbrakeTime", 1.0);
  });
  load_cfg("Draft", "Time", out.draft, [&](const auto& n, auto& c) {
    c.param_a = num2(n, "MinSpeedThreshold", "MinSpeed", 50.0);
    c.param_b = num2(n, "MinDraftThreshold", "MinDraftFactor", 0.1);
  });
  load_cfg("TwoWheels", "Time", out.two_wheels, [](const auto& n, auto& c) { c.param_a = n.number("MinSpeed", 45.0); });
  load_cfg("CleanSpeed", "SpeedMPH", out.clean_speed, [&](const auto& n, auto& c) {
    c.param_a = n.number("SpeedThreshold", 100.0), c.param_b = num2(n, "MetersPerAward", "DistancePerAward", 450.0);
  });
  load_cfg("NearMiss", "SpeedMPH", out.near_miss, [&](const auto& n, auto& c) {
    c.param_a = num2(n, "MinPlayerSpeedMPH", "MinSpeed", 50.0), c.param_b = n.number("MaxDistance", 4.0);
  });
  load_cfg("SketchyOvertake", "SpeedDiffMPH", out.sketchy_overtake,
           [](const auto& n, auto& c) { c.param_a = n.number("PenaltyAgeThreshold", 4.0); });
  load_cfg("TradingPaint", "SpeedMPH", out.trading_paint, [](const auto& n, auto& c) {
    c.param_a = n.number("MinPlayerSpeedMPH", 50.0), c.param_b = n.number("MaxDistance", 3.2);
  });
  load_cfg("Pass", "SpeedDiffMPH", out.pass,
           [](const auto& n, auto& c) { c.param_a = n.number("PassResetTime", 4.0); });
  load_cfg("Destruction", "NumChainedSmashables", out.destruction,
           [&](const auto& n, auto& c) { c.param_a = num2(n, "MaxTimeBetweenCollisions", "ChainWindow", 4.0); });

  // Parse all SponsorshipChallenges.xml categories (Fame + all 13 SkillChallenge categories).
  for (const auto& ch : sponsors.children) {
    if (!audio::iequals(ch.name, "Challenge")) continue;
    SponsorChallenge sc;
    sc.id = ch.attr("id");
    sc.type = ch.attr("type");
    sc.sponsor_name = ch.attr("sponsorName");
    sc.challenge_name = ch.attr("challengeName");
    sc.description = ch.attr("description");
    sc.logo = ch.attr("sponsorLogo");
    if (audio::iequals(sc.type, "FameRankChallenge")) {
      for (const auto& rk : ch.children) {
        if (!audio::iequals(rk.name, "Rank")) continue;
        FameSponsorTier t;
        t.rank_required = int(rk.number("levelRequired", 225));
        t.credits = int64_t(std::llround(rk.number("credits", 0)));
        if (t.credits > 0) out.fame_tiers.push_back(t);
        SkillSponsorTier st;
        st.skill = "Fame";
        st.number = t.rank_required;
        st.credits = t.credits;
        sc.tiers.push_back(st);
      }
    } else if (audio::iequals(sc.type, "SkillChallenge")) {
      for (const auto& rk : ch.children) {
        if (!audio::iequals(rk.name, "Rank")) continue;
        SkillSponsorTier st;
        st.skill = rk.attr("skill");
        st.grade = int(rk.number("grade", 4));
        st.number = int(rk.number("number", 25));
        st.credits = int64_t(std::llround(rk.number("credits", 0)));
        if (st.credits > 0) sc.tiers.push_back(st);
      }
      std::sort(sc.tiers.begin(), sc.tiers.end(),
                [](const SkillSponsorTier& a, const SkillSponsorTier& b) { return a.number < b.number; });
    }
    if (!sc.id.empty()) out.sponsor_challenges.push_back(std::move(sc));
  }
  std::sort(out.fame_tiers.begin(), out.fame_tiers.end(),
            [](const FameSponsorTier& a, const FameSponsorTier& b) { return a.rank_required > b.rank_required; });

  return !out.fame_levels.empty();
}

bool load_skills_data(const std::filesystem::path& game_root, SkillsData& out, std::string* error) {
  std::string why;
  auto zip = fh1::Archive::open(game_root / "media" / "gametunablesettings.zip", &why);
  if (!zip) return fail(error, why);
  auto fame = zip->read("Fame.xml");
  if (!fame.ok()) return fail(error, "Fame.xml: " + fame.error);
  auto feats = zip->read("HorizonFeats.xml");
  if (!feats.ok()) return fail(error, "HorizonFeats.xml: " + feats.error);
  auto sponsors = zip->read("SponsorshipChallenges.xml");
  if (!sponsors.ok()) return fail(error, "SponsorshipChallenges.xml: " + sponsors.error);
  auto sv = [](const std::vector<uint8_t>& d) { return std::string_view(reinterpret_cast<const char*>(d.data()), d.size()); };
  return parse_skills_data(sv(fame.data), sv(feats.data), sv(sponsors.data), out, error);
}

SkillTracker::SkillTracker(const SkillsData& data, double initial_popularity, int initial_fame_claimed,
                           int64_t best_score, int64_t best_car)
    : data_(data),
      popularity_(initial_popularity),
      fame_claimed_(initial_fame_claimed),
      max_score_(best_score),
      max_car_(best_car) {}

void SkillTracker::set_sponsor_progress(const std::string& id, int count, int claimed) {
  sponsors_[id] = {std::max(0, count), std::max(0, claimed)};
}

void SkillTracker::clear_active_chain() {
  chain_points_ = 0;
  skill_count_ = 0;
  multiplier_skills_ = 0;
  over9000_paid_ = false;
  extra_life_used_ = false;
  pending_tags_.clear();
  pending_sponsor_feats_.clear();
  burnout_t_ = donut_yaw_ = donut_dist_ = air_t_ = two_wheels_t_ = 0.0;
  turn180_active_ = jturn_active_ = false;
  turn180_t_ = turn180_yaw_ = jturn_t_ = jturn_yaw_ = 0.0;
  drift_dist_ = drift_hb_t_ = draft_t_ = speed_dist_ = speed_peak_mph_ = 0.0;
  drift_is_e_ = false;
  destruct_count_ = 0;
  recent_.clear();
}

void SkillTracker::reset_session_clock() {
  clear_active_chain();
  pending_pop_events_.clear();
  last_step_time_ = -1e9;
  last_award_at_ = last_tag_at_ = lockout_until_ = -1e9;
  banked_at_ = lost_at_ = rank_up_at_ = -1e9;
  burnout_cd_ = donut_cd_ = turn180_cd_ = jturn_cd_ = air_cd_ = two_wheels_cd_ = -1e9;
  drift_cd_ = draft_cd_ = near_miss_cd_ = paint_cd_ = pass_cd_ = destruct_last_t_ = last_collision_t_ = -1e9;
  in_near_miss_ = false;
  combo_cd_.clear();
  special_cd_.clear();
  last_skill_.clear();
  last_points_ = 0;
  last_skill_is_combo_ = false;
  banked_total_ = 0;
  air_armed_ = false;
}

void SkillTracker::set_max_multiplier_bonus(float bonus) {
  max_mult_bonus_ = std::max(0.0f, bonus);
}

float SkillTracker::chain_multiplier() const {
  if (max_mult_bonus_ <= 0.0f) return chain_multiplier_for(multiplier_skills_);
  if (multiplier_skills_ <= 0) return 1.0f;
  const int max_grades = kMultiplierGrades + int(std::lround(max_mult_bonus_ * 10.0f));
  const int grade = std::min(multiplier_skills_, std::max(kMultiplierGrades, max_grades));
  return float(grade + 9) * 0.1f;
}

void SkillTracker::evaluate_popularity_transitions(int rank_before, double time, std::vector<SkillEvent>& out) {
  const int rank_after = popularity_rank();
  if (rank_after < rank_before) {
    if (time > -1e8) {
      rank_up_at_ = time;
    } else if (last_step_time_ > -1e8) {
      rank_up_at_ = last_step_time_;
    }
    SkillEvent rank_ev{SkillEvent::kRankUp, "POPULARITY RANK UP", "Fame", 0, 1, rank_after, 0, 1};
    for (const auto& lv : data_.fame_levels) {
      if (lv.rank < rank_before && lv.rank >= rank_after) {
        if (!lv.dialogue_event.empty()) rank_ev.dialogue_event = lv.dialogue_event;
        if (!lv.radio_festival_update.empty()) rank_ev.radio_festival_update = lv.radio_festival_update;
      }
    }
    out.push_back(std::move(rank_ev));
    for (size_t i = size_t(std::max(0, fame_claimed_)); i < data_.fame_tiers.size(); ++i) {
      if (rank_after <= data_.fame_tiers[i].rank_required) {
        fame_claimed_ = int(i + 1);
        out.push_back({SkillEvent::kFameSponsor, "FAME SPONSOR BONUS", "Fame", 0, 1,
                       data_.fame_tiers[i].rank_required, data_.fame_tiers[i].credits});
      }
    }
  }
}

std::vector<SkillEvent> SkillTracker::add_popularity(double pts, double time) {
  std::vector<SkillEvent> out;
  if (pts <= 0.0) return out;
  const int rank_before = popularity_rank();
  popularity_ += pts * popularity_multiplier_;
  evaluate_popularity_transitions(rank_before, time, out);
  // Queue events when invoked via the 1-arg overload (default time = -1e9) so
  // callers that poll step() (Outposts, PR Stunts, Speed Traps, H2H) receive
  // rank-up notifications, Fame Sponsor CR payouts, and Showcase unlocks.
  if (time < -1e8 && !out.empty()) {
    pending_pop_events_.insert(pending_pop_events_.end(), out.begin(), out.end());
  }
  return out;
}

void SkillTracker::record_sponsor_skill(const std::string& canonical_id, int grade, bool is_combo,
                                        std::vector<SkillEvent>& out) {
  // SponsorshipChallenges.xml grade convention: 0 = Ultimate (grade 4), 1 = Awesome (3),
  // 2 = Great (2), 3/4 = Any (grade >= 1).
  const int xml_grade = is_combo ? 0 : std::clamp(4 - grade, 0, 3);
  for (const auto& sc : data_.sponsor_challenges) {
    if (!audio::iequals(sc.type, "SkillChallenge") || sc.tiers.empty()) continue;
    auto& prog = sponsors_[sc.id];
    const size_t active_idx = std::min(size_t(prog.claimed_tiers), sc.tiers.size() - 1);
    const auto& active_tier = sc.tiers[active_idx];
    const std::string& req_skill = active_tier.skill;
    bool matches = false;
    if (audio::iequals(req_skill, "Any")) matches = true;
    else if (audio::iequals(req_skill, "AnySkill")) matches = !is_combo;
    else if (audio::iequals(req_skill, "AnyCombo")) matches = is_combo;
    else if (audio::iequals(req_skill, canonical_id)) matches = true;
    else if (audio::iequals(req_skill, "SideSwipe") && audio::iequals(canonical_id, "ESideSwipe")) matches = true;
    if (!matches) continue;
    if (xml_grade > active_tier.grade) continue;
    ++prog.count;
    while (size_t(prog.claimed_tiers) < sc.tiers.size() &&
           prog.count >= sc.tiers[size_t(prog.claimed_tiers)].number) {
      const auto& tier = sc.tiers[size_t(prog.claimed_tiers)];
      ++prog.claimed_tiers;
      out.push_back({SkillEvent::kSponsorChallenge,
                     "SPONSOR TIER " + std::to_string(prog.claimed_tiers) + ": " + sc.id, sc.id, 0, 1,
                     prog.claimed_tiers, tier.credits});
    }
  }
}

void SkillTracker::emit_tag(const PendingTag& tag, double time, std::vector<SkillEvent>& out) {
  if (tag.points <= 0 || time < lockout_until_) return;
  chain_points_ += tag.points;
  ++skill_count_;
  if (tag.id != kCombo && counts_toward_multiplier(tag.canonical_id)) ++multiplier_skills_;
  last_award_at_ = time;
  last_tag_at_ = time;
  last_skill_ = tag.label;
  last_points_ = tag.points;
  last_skill_is_combo_ = tag.is_combo;
  const float mult_f = effective_multiplier();
  const int mult_i = int(std::floor(mult_f));
  SkillEvent ev{SkillEvent::kSkillAwarded, tag.label, tag.canonical_id, tag.points, mult_i, popularity_rank(), 0,
                tag.grade};
  ev.multiplier_f = mult_f;
  out.push_back(std::move(ev));
  // Defer sponsor challenge increments until the Skill Chain is actually banked
  // (wiped cleanly if the chain is cancelled by a hard collision).
  pending_sponsor_feats_.push_back({tag.canonical_id, tag.grade, tag.is_combo});
  if (tag.id != kCombo) {
    recent_.push_back({tag.id, tag.canonical_id, tag.grade, time});
    recent_.erase(std::remove_if(recent_.begin(), recent_.end(), [&](const RecentSkill& r) { return time - r.time > 36.0; }),
                  recent_.end());
    check_combos(time, out);
  }
  if (!over9000_paid_ && chain_points_ >= 9000) {
    over9000_paid_ = true;
    queue_award(kCombo, "Over9000", "OVER 9000!", 1000, 4, true, time, out);
  }
}

void SkillTracker::queue_award(SkillId id, std::string canonical_id, std::string label, int points, int grade,
                               bool is_combo, double time, std::vector<SkillEvent>& out) {
  if (points <= 0 || time < lockout_until_) return;
  PendingTag tag{id, std::move(canonical_id), std::move(label), points, grade, is_combo};
  // Enforce TagAwardInterval (0.3 s): emit immediately if clear, else queue cleanly.
  if (pending_tags_.empty() && time - last_tag_at_ >= data_.tag_award_interval) {
    emit_tag(tag, time, out);
  } else {
    pending_tags_.push_back(std::move(tag));
  }
}

void SkillTracker::flush_tags(double time, std::vector<SkillEvent>& out) {
  while (!pending_tags_.empty() && time >= lockout_until_ && time - last_tag_at_ >= data_.tag_award_interval) {
    PendingTag next = std::move(pending_tags_.front());
    pending_tags_.pop_front();
    emit_tag(next, time, out);
  }
}

std::vector<SkillEvent> SkillTracker::award_named(std::string_view skill_id, int grade, double time) {
  std::vector<SkillEvent> out;
  const SkillConfig* sc = data_.find_skill(skill_id);
  int pts = 500;
  bool is_combo = false;
  if (sc) {
    is_combo = sc->param_d > 0.0;
    if (!sc->grades.empty()) {
      const size_t idx = size_t(std::clamp(int(sc->grades.size()) - std::max(1, grade), 0, int(sc->grades.size()) - 1));
      pts = sc->grades[idx].points;
    }
  }
  std::string upper(skill_id);
  for (char& c : upper)
    if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
  emit_tag({kSpecial, std::string(skill_id), upper, pts, std::max(1, grade), is_combo}, time, out);
  return out;
}

void SkillTracker::award_custom(std::string_view canonical_id, std::string_view label, int points, int grade,
                                double time_s) {
  if (points <= 0 || time_s < lockout_until_) return;
  chain_points_ += points;
  ++skill_count_;
  ++multiplier_skills_;
  last_award_at_ = time_s;
  last_tag_at_ = time_s;
  last_skill_ = std::string(label);
  last_points_ = points;
  last_skill_is_combo_ = false;
  const int g = std::max(1, grade);
  const float mult_f = effective_multiplier();
  SkillEvent ev{SkillEvent::kSkillAwarded,
                last_skill_,
                std::string(canonical_id),
                points,
                int(std::floor(mult_f)),
                popularity_rank(),
                0,
                g};
  ev.multiplier_f = mult_f;
  pending_pop_events_.push_back(std::move(ev));
  pending_sponsor_feats_.push_back({std::string(canonical_id), g, false});
}

std::vector<SkillEvent> SkillTracker::bank_now(double time_s) {
  std::vector<SkillEvent> out;
  bank_chain(time_s, out);
  return out;
}

void SkillTracker::check_combos(double time, std::vector<SkillEvent>& out) {
  auto ready = [&](const char* name, double cd) {
    for (auto& [k, t] : combo_cd_)
      if (k == name) {
        if (time - t < cd) return false;
        t = time;
        return true;
      }
    combo_cd_.emplace_back(name, time);
    return true;
  };
  struct CountRule {
    SkillId id;
    double win;
    int need;
    const char* key;
    double cd;
    const char* cid;
    const char* lbl;
  };
  static constexpr CountRule kCountRules[] = {
      {kNearMiss, 10.0, 3, "DareDevil", 10.0, "Daredevil", "DAREDEVIL"},
      {kAir, 5.0, 3, "Kangaroo", 5.0, "Kangaroo", "KANGAROO"},
      {kPass, 2.0, 3, "TriplePass", 2.0, "TriplePass", "TRIPLE PASS"},
      {kDestruction, 15.0, 8, "WreckingBall", 15.0, "WreckingBall", "WRECKING BALL"},
      {kNearMiss, 0.8, 2, "Weaver", 1.5, "Weaver", "WEAVER"},
  };
  for (const auto& r : kCountRules) {
    int n = 0;
    for (const auto& rc : recent_)
      if (rc.id == r.id && time - rc.time <= r.win) ++n;
    if (n >= r.need && ready(r.key, r.cd)) queue_award(kCombo, r.cid, r.lbl, 1000, 4, true, time, out);
  }
  struct PairRule {
    SkillId a;
    SkillId b;
    double win;
    bool ordered;
    int min_a;
    double cd;
    const char* cid;
    const char* lbl;
  };
  static constexpr PairRule kPairRules[] = {
      {kAir, kNearMiss, 2.5, false, 1, 3.0, "Stuntman", "STUNTMAN"},
      {kAir, kPass, 2.5, false, 1, 3.0, "Superman", "SUPERMAN"},
      {kAir, kDestruction, 1.5, false, 1, 2.0, "CrashLanding", "CRASH LANDING"},
      {kBurnout, kCleanSpeed, 35.0, true, 1, 35.0, "QuickOffTheMark", "QUICK OFF THE MARK"},
      {kDraft, kPass, 5.0, true, 1, 5.0, "SlingShot", "SLINGSHOT"},
      {kDrift, kDestruction, 3.0, true, 1, 3.0, "SideSwipe", "SIDESWIPE"},
      {kEDrift, kDestruction, 3.0, true, 1, 3.0, "ESideSwipe", "E-SIDESWIPE"},
      {kDrift, kPass, 2.5, true, 1, 3.0, "ShowOff", "SHOW OFF"},
      {kEDrift, kPass, 2.5, true, 1, 3.0, "EShowOff", "E-SHOW OFF"},
      {kDrift, kAir, 0.5, false, 2, 3.0, "EbisuStyle", "EBISU STYLE"},
      {kEDrift, kAir, 0.5, false, 2, 3.0, "EEbisuStyle", "E-EBISU STYLE"},
      {kDrift, kNearMiss, 2.5, true, 1, 3.0, "LuckyEscape", "LUCKY ESCAPE"},
      {kEDrift, kNearMiss, 2.5, true, 1, 3.0, "ELuckyEscape", "E-LUCKY ESCAPE"},
  };
  for (const auto& r : kPairRules) {
    double ta = -1e9, tb = -1e9;
    for (const auto& rc : recent_) {
      if (rc.id == r.a && rc.grade >= r.min_a && time - rc.time <= r.win) ta = std::max(ta, rc.time);
      if (rc.id == r.b && time - rc.time <= r.win) tb = std::max(tb, rc.time);
    }
    const bool ok =
        (ta >= 0.0 && tb >= 0.0) && (r.ordered ? (ta <= tb && tb - ta <= r.win) : (std::fabs(tb - ta) <= r.win));
    if (ok && ready(r.cid, r.cd)) queue_award(kCombo, r.cid, r.lbl, 1000, 4, true, time, out);
  }
}

void SkillTracker::bank_chain(double time, std::vector<SkillEvent>& out) {
  // Drain any queued tags into the chain before banking.
  while (!pending_tags_.empty()) {
    PendingTag next = std::move(pending_tags_.front());
    pending_tags_.pop_front();
    emit_tag(next, time, out);
  }
  if (chain_points_ <= 0) return;
  const float mult_f = effective_multiplier();
  const int mult_i = int(std::floor(mult_f));
  const int64_t base_total = banked_chain_points(chain_points_, mult_f);
  const int total = std::max(1, int(std::llround(double(base_total) * popularity_multiplier_)));
  const int rank_before = popularity_rank();
  popularity_ += double(total);
  race_banked_ += total;
  const int rank_after = popularity_rank();
  if (total > max_score_) {
    max_score_ = total;
    if (current_car_ > 0) max_car_ = current_car_;
  }
  banked_total_ = total;
  banked_at_ = time;
  SkillEvent bank_ev{SkillEvent::kChainBanked, "SKILL CHAIN BANKED", "Bank", total, mult_i, rank_after, 0};
  bank_ev.multiplier_f = mult_f;
  out.push_back(std::move(bank_ev));
  // Commit deferred Skill Sponsor increments only now that the chain has banked!
  auto pending = std::move(pending_sponsor_feats_);
  pending_sponsor_feats_.clear();
  for (const auto& f : pending) {
    record_sponsor_skill(f.canonical_id, f.grade, f.is_combo, out);
  }
  evaluate_popularity_transitions(rank_before, time, out);
  clear_active_chain();
}

void SkillTracker::cancel_chain(double time, std::vector<SkillEvent>& out) {
  if (chain_points_ > 0) {
    lost_at_ = time;
    out.push_back({SkillEvent::kChainLost, "SKILL CHAIN LOST", "Cancel", chain_points_, 1, popularity_rank(), 0});
  }
  clear_active_chain();
  lockout_until_ = time + data_.delay_after_cancel;
}

std::vector<SkillEvent> SkillTracker::step(const SkillInput& in) {
  std::vector<SkillEvent> out;
  if (in.dt <= 0) return out;
  last_step_time_ = in.time;
  if (!pending_pop_events_.empty()) {
    for (auto& pev : pending_pop_events_) {
      if (pev.kind == SkillEvent::kRankUp) rank_up_at_ = in.time;
      out.push_back(std::move(pev));
    }
    pending_pop_events_.clear();
  }
  if (in.car_id > 0) current_car_ = in.car_id;
  const double mph = std::fabs(in.speed_ms) * kMsToMph;
  const double fwd_mph = in.forward_speed_ms * kMsToMph;

  // Drain any pending tags respecting TagAwardInterval (0.3 s).
  flush_tags(in.time, out);

  // Cancel on hard collision (World/CarCollisionThreshold 12 m/s), respecting opt-in Extra Life perk.
  if (in.world_impact_ms >= data_.world_collision_threshold || in.car_impact_ms >= data_.car_collision_threshold) {
    last_collision_t_ = in.time;
    if (chain_points_ > 0 && (in.has_extra_life || extra_life_perk_) && !extra_life_used_) {
      extra_life_used_ = true;
      last_award_at_ = in.time;
      last_skill_ = "EXTRA LIFE SAVED CHAIN!";
      last_points_ = 0;
      const float mf = effective_multiplier();
      SkillEvent ev{
          SkillEvent::kExtraLifeSaved, last_skill_, "ExtraLife", 0, int(std::floor(mf)), popularity_rank(), 0};
      ev.multiplier_f = mf;
      out.push_back(std::move(ev));
      return out;
    }
    if (chain_points_ > 0 || burnout_t_ > 0 || drift_dist_ > 0 || air_t_ > 0) cancel_chain(in.time, out);
    return out;
  }
  if (in.car_impact_ms > 0.3 || in.world_impact_ms > 0.5) last_collision_t_ = in.time;

  // MinSpeedToCancelFeats (10 mph): slowing/braking to a stop cancels in-progress
  // moving feats (drift, speed, draft, two-wheels, 180/J-turn) without destroying
  // the accumulated Skill Chain — the chain lets bank_timeout expire and banks cleanly.
  const bool stationary_feat = burnout_t_ > 0.1 || donut_yaw_ > 0.5;
  if (mph < data_.min_speed_to_cancel && !stationary_feat && in.time - last_award_at_ > 1.0) {
    drift_dist_ = drift_hb_t_ = draft_t_ = speed_dist_ = speed_peak_mph_ = two_wheels_t_ = 0.0;
    drift_is_e_ = turn180_active_ = jturn_active_ = false;
  }
  if (chain_points_ > 0) {
    if (in.time - last_award_at_ >= data_.bank_timeout && pending_tags_.empty() && drift_dist_ <= 1.0 &&
        air_t_ <= 0.05 && burnout_t_ <= 0.1 && draft_t_ <= 0.1 && two_wheels_t_ <= 0.05) {
      bank_chain(in.time, out);
    }
  }

  if (in.time < lockout_until_) return out;

  // 1. Burnout & 2. Donut
  {
    const double spin_thr = data_.burnout.param_a > 0 ? data_.burnout.param_a : 10.0;
    // HorizonFeats.xml Burnout MaxSpeed is already in mph (SPEC-SKILLS-POPULARITY).
    const double max_burn_mph = std::max(5.0, data_.burnout.param_b);
    const bool spinning = in.wheels_on_ground >= 2 && in.wheel_spin >= spin_thr && mph <= max_burn_mph;
    const bool turning_spin = in.wheels_on_ground >= 2 && in.wheel_spin >= spin_thr * 0.7 && mph <= 25.0 &&
                              std::fabs(in.yaw_rate) >= 1.2;
    if (turning_spin) {
      donut_yaw_ += std::fabs(in.yaw_rate) * in.dt;
      donut_dist_ += std::fabs(in.speed_ms) * in.dt;
    } else if (donut_yaw_ > 0.0) {
      if (donut_yaw_ >= 5.2 && in.time >= donut_cd_) {  // ~300+ deg spin
        int g = 0, pts = 0;
        if (!data_.donut.grades.empty()) {
          std::tie(g, pts) = best_grade(data_.donut, donut_dist_);
        } else {
          g = donut_yaw_ >= 18.0 ? 4 : donut_yaw_ >= 12.0 ? 3 : donut_yaw_ >= 8.0 ? 2 : 1;
          pts = g == 4 ? 500 : g == 3 ? 250 : g == 2 ? 150 : 100;
        }
        if (g > 0 && pts > 0) {
          queue_award(kDonut, "Donut", std::string(grade_prefix(g)) + "DONUT", pts, g, false, in.time, out);
          donut_cd_ = in.time + std::max(1.0, data_.donut.retrigger_delay);
        }
      }
      donut_yaw_ = donut_dist_ = 0.0;
    }
    if (spinning && !turning_spin) {
      burnout_t_ += in.dt;
    } else if (burnout_t_ > 0) {
      if (in.time >= burnout_cd_) {
        const auto [g, pts] = best_grade(data_.burnout, burnout_t_);
        if (g > 0) {
          queue_award(kBurnout, "Burnout", std::string(grade_prefix(g)) + "BURNOUT", pts, g, false, in.time, out);
          burnout_cd_ = in.time + data_.burnout.retrigger_delay;
        }
      }
      burnout_t_ = 0.0;
    }
  }

  // 3. Turn180 (forward > 30 mph -> 140+ deg rotation -> exit > 22 mph) & 4. JTurn (reverse > 20 mph -> 120+ deg -> forward > 20 mph)
  {
    const double t180_start = data_.turn180.param_a > 0 ? data_.turn180.param_a : 30.0;
    const double t180_end = data_.turn180.param_b > 0 ? data_.turn180.param_b : 22.0;
    const double t180_ang = (data_.turn180.param_c > 0 ? data_.turn180.param_c : 140.0) / kRadToDeg;
    const double t180_min = data_.turn180.param_d > 0 ? data_.turn180.param_d : 8.0;
    if (!turn180_active_) {
      if (fwd_mph >= t180_start && std::fabs(in.yaw_rate) >= 1.5 && in.time >= turn180_cd_) {
        turn180_active_ = true;
        turn180_t_ = 0.0;
        turn180_yaw_ = 0.0;
      }
    } else {
      turn180_t_ += in.dt;
      turn180_yaw_ += std::fabs(in.yaw_rate) * in.dt;
      if (turn180_t_ > 6.6 || mph < t180_min) {
        turn180_active_ = false;
      } else if (turn180_yaw_ >= t180_ang && std::fabs(fwd_mph) >= t180_end) {
        const auto [g, pts] = best_grade_lte(data_.turn180, turn180_t_);
        if (g > 0) {
          queue_award(kTurn180, "Turn180", std::string(grade_prefix(g)) + "180", pts, g, false, in.time, out);
          turn180_cd_ = in.time + std::max(2.0, data_.turn180.retrigger_delay);
        }
        turn180_active_ = false;
      }
    }

    const double jt_start = data_.jturn.param_a > 0 ? data_.jturn.param_a : 20.0;
    const double jt_end = data_.jturn.param_b > 0 ? data_.jturn.param_b : 20.0;
    const double jt_ang = (data_.jturn.param_c > 0 ? data_.jturn.param_c : 120.0) / kRadToDeg;
    if (!jturn_active_) {
      if (fwd_mph <= -jt_start && std::fabs(in.yaw_rate) >= 1.2 && in.time >= jturn_cd_) {
        jturn_active_ = true;
        jturn_t_ = 0.0;
        jturn_yaw_ = 0.0;
      }
    } else {
      jturn_t_ += in.dt;
      jturn_yaw_ += std::fabs(in.yaw_rate) * in.dt;
      if (jturn_t_ > 5.2) {
        jturn_active_ = false;
      } else if (jturn_yaw_ >= jt_ang && fwd_mph >= jt_end) {
        const auto [g, pts] = best_grade_lte(data_.jturn, jturn_t_);
        if (g > 0) {
          queue_award(kJTurn, "JTurn", std::string(grade_prefix(g)) + "J-TURN", pts, g, false, in.time, out);
          jturn_cd_ = in.time + std::max(2.0, data_.jturn.retrigger_delay);
        }
        jturn_active_ = false;
      }
    }
  }

  // 5. Air: all wheels off ground.
  {
    if (!air_armed_) {
      if (in.wheels_on_ground >= 4) air_armed_ = true;
      air_t_ = 0.0;
    } else if (in.wheels_on_ground == 0) {
      air_t_ += in.dt;
    } else if (air_t_ > 0) {
      if (in.time >= air_cd_) {
        const auto [g, pts] = best_grade(data_.air, air_t_);
        if (g > 0) {
          queue_award(kAir, "Air", std::string(grade_prefix(g)) + "AIR", pts, g, false, in.time, out);
          air_cd_ = in.time + data_.air.retrigger_delay;
        }
      }
      air_t_ = 0.0;
    }
  }

  // 6. TwoWheels: exactly 2 wheels on ground at >= 45 mph.
  {
    const double min_spd = data_.two_wheels.param_a > 0 ? data_.two_wheels.param_a : 45.0;
    if (in.wheels_on_ground == 2 && mph >= min_spd) {
      two_wheels_t_ += in.dt;
    } else if (two_wheels_t_ > 0) {
      if (in.time >= two_wheels_cd_) {
        const auto [g, pts] = best_grade(data_.two_wheels, two_wheels_t_);
        if (g > 0) {
          queue_award(kTwoWheels, "TwoWheels", std::string(grade_prefix(g)) + "TWO WHEELS", pts, g, false, in.time, out);
          two_wheels_cd_ = in.time + std::max(1.0, data_.two_wheels.retrigger_delay);
        }
      }
      two_wheels_t_ = 0.0;
    }
  }

  // 7. Drift / 8. E-Drift: slip angle 15..110 deg above MinSpeed 25 mph.
  {
    const double slip_deg =
        in.speed_ms > 2.0 ? std::atan2(std::fabs(in.lateral_speed_ms), std::max(0.5, std::fabs(in.forward_speed_ms))) * kRadToDeg
                          : 0.0;
    const double min_spd = data_.drift.param_a > 0 ? data_.drift.param_a : 25.0;
    const double min_ang = data_.drift.param_b > 0 ? data_.drift.param_b : 15.0;
    const double max_ang = data_.drift.param_c > 0 ? data_.drift.param_c : 110.0;
    const double min_hb = data_.edrift.param_d > 0 ? data_.edrift.param_d : 1.0;
    const bool sliding = in.wheels_on_ground >= 2 && mph >= min_spd && slip_deg >= min_ang && slip_deg <= max_ang;
    if (sliding) {
      drift_dist_ += std::fabs(in.speed_ms) * in.dt;
      if (in.handbrake) drift_hb_t_ += in.dt;
      if (drift_hb_t_ >= min_hb) drift_is_e_ = true;
    } else if (drift_dist_ > 0) {
      if (in.time >= drift_cd_) {
        const auto& cfg = drift_is_e_ && !data_.edrift.grades.empty() ? data_.edrift : data_.drift;
        const auto [g, pts] = best_grade(cfg, drift_dist_);
        if (g > 0) {
          queue_award(drift_is_e_ ? kEDrift : kDrift, drift_is_e_ ? "EDrift" : "Drift",
                      std::string(grade_prefix(g)) + (drift_is_e_ ? "E-DRIFT" : "DRIFT"), pts, g, false, in.time, out);
          drift_cd_ = in.time + std::max(0.5, cfg.retrigger_delay);
        }
      }
      drift_dist_ = 0.0;
      drift_hb_t_ = 0.0;
      drift_is_e_ = false;
    }
  }

  // 9. Draft: draft factor > 0.1 at > 50 mph.
  {
    const double min_spd = data_.draft.param_a > 0 ? data_.draft.param_a : 50.0;
    const double min_df = data_.draft.param_b > 0 ? data_.draft.param_b : 0.1;
    if (in.draft_factor >= min_df && mph >= min_spd) {
      draft_t_ += in.dt;
    } else if (draft_t_ > 0) {
      if (in.time >= draft_cd_) {
        const auto [g, pts] = best_grade(data_.draft, draft_t_);
        if (g > 0) {
          queue_award(kDraft, "Draft", std::string(grade_prefix(g)) + "DRAFT", pts, g, false, in.time, out);
          draft_cd_ = in.time + std::max(1.0, data_.draft.retrigger_delay);
        }
      }
      draft_t_ = 0.0;
    }
  }

  // 10. Clean Speed: > 100 mph, one award per 450 m.
  {
    const double min_spd = data_.clean_speed.param_a > 0 ? data_.clean_speed.param_a : 100.0;
    const double step_dist = data_.clean_speed.param_b > 0 ? data_.clean_speed.param_b : 450.0;
    if (mph >= min_spd && in.wheels_on_ground >= 2) {
      speed_dist_ += std::fabs(in.speed_ms) * in.dt;
      speed_peak_mph_ = std::max(speed_peak_mph_, mph);
      if (speed_dist_ >= step_dist) {
        const auto [g, pts] = best_grade(data_.clean_speed, speed_peak_mph_);
        if (g > 0) queue_award(kCleanSpeed, "CleanSpeed", std::string(grade_prefix(g)) + "SPEED", pts, g, false, in.time, out);
        speed_dist_ = 0.0;
        speed_peak_mph_ = mph;
      }
    } else {
      speed_dist_ = 0.0;
      speed_peak_mph_ = 0.0;
    }
  }

  // 11. Near Miss & 12. Trading Paint
  {
    const double paint_spd = data_.trading_paint.param_a > 0 ? data_.trading_paint.param_a : 50.0;
    const double paint_d = data_.trading_paint.param_b > 0 ? data_.trading_paint.param_b : 3.2;
    if (in.car_impact_ms >= 0.4 && in.car_impact_ms < data_.car_collision_threshold && mph >= paint_spd &&
        in.nearest_car_dist <= paint_d + 1.5 && in.time >= paint_cd_) {
      queue_award(kTradingPaint, "TradingPaint", "TRADING PAINT", 50, 1, false, in.time, out);
      paint_cd_ = in.time + 2.0;
    }
    const double min_spd = data_.near_miss.param_a > 0 ? data_.near_miss.param_a : 50.0;
    const double max_d = data_.near_miss.param_b > 0 ? data_.near_miss.param_b : 4.0;
    const bool close = in.nearest_car_dist <= max_d && mph >= min_spd && in.car_impact_ms < 0.4;
    if (close && !in_near_miss_ && in.time >= near_miss_cd_) {
      const auto [g, pts] = best_grade(data_.near_miss, mph);
      if (g > 0) {
        queue_award(kNearMiss, "NearMiss", std::string(grade_prefix(g)) + "NEAR MISS", pts, g, false, in.time, out);
        near_miss_cd_ = in.time + std::max(0.8, data_.near_miss.retrigger_delay);
      }
    }
    in_near_miss_ = close;
  }

  // 13. Pass & 14. Sketchy Overtake (pass within PenaltyAgeThreshold of a collision)
  if (in.passed_opponent && in.time >= pass_cd_) {
    const double pen_age = data_.sketchy_overtake.param_a > 0 ? data_.sketchy_overtake.param_a : 4.0;
    if (in.time - last_collision_t_ <= pen_age) {
      queue_award(kSketchyOvertake, "SketchyOvertake", "SKETCHY OVERTAKE", 50, 1, false, in.time, out);
    } else {
      const auto [g, pts] = best_grade(data_.pass, std::max(0.0, in.pass_speed_diff_mph));
      const int use_g = g > 0 ? g : 1;
      const int use_pts = g > 0 ? pts : 100;
      queue_award(kPass, "Pass", std::string(grade_prefix(use_g)) + "PASS", use_pts, use_g, false, in.time, out);
    }
    pass_cd_ = in.time + std::max(0.8, data_.pass.retrigger_delay);
  }

  step_destruction(in, out);
  return out;
}

void SkillTracker::step_destruction(const SkillInput& in, std::vector<SkillEvent>& out) {
  const int sm_count = (in.smashed_count > 0) ? in.smashed_count : (in.smashed_object ? 1 : 0);
  if (sm_count <= 0) return;
  const double win = data_.destruction.param_a > 0 ? data_.destruction.param_a : 4.0;
  if (in.time - destruct_last_t_ > win) {
    destruct_count_ = 0;
    destruct_awarded_grade_ = 0;
  }
  destruct_count_ += sm_count;
  destruct_last_t_ = in.time;
  const auto [g, pts] = best_grade(data_.destruction, double(destruct_count_));
  const int use_g = g > 0 ? g : 1;
  const int use_pts = g > 0 ? pts : 100;
  const int max_grade = data_.destruction.grades.empty() ? 1 : int(data_.destruction.grades.size());
  if (use_g > destruct_awarded_grade_ || (use_g >= max_grade && in.time >= destruct_retrigger_at_)) {
    destruct_awarded_grade_ = std::max(destruct_awarded_grade_, use_g);
    destruct_retrigger_at_ =
        in.time + (data_.destruction.retrigger_delay > 0.0 ? data_.destruction.retrigger_delay : 1.5);
    queue_award(kDestruction, "Destruction", std::string(grade_prefix(use_g)) + "WRECKAGE", use_pts, use_g, false,
                in.time, out);
  }
  const int n_types = (in.smashed_count > 0) ? std::min(in.smashed_count, int(in.smashed_types.size())) : 1;
  for (int ti = 0; ti < n_types; ++ti) {
    const SmashObjectType st = (in.smashed_count > 0) ? in.smashed_types[size_t(ti)] : in.smashed_type;
    if (const auto [sid, slbl] = special_info_for(st); sid != nullptr) {
      const auto* cfg = data_.find_skill(sid);
      const double cd = (cfg && cfg->retrigger_delay > 0) ? cfg->retrigger_delay : 1.0;
      if (in.time >= special_cd_[sid]) {
        special_cd_[sid] = in.time + cd;
        queue_award(kSpecial, sid, slbl, 1000, 4, false, in.time, out);
      }
    }
  }
}

SkillHudState SkillTracker::hud() const {
  const float mf = effective_multiplier();
  SkillHudState h;
  std::tie(h.active, h.chain_points, h.multiplier, h.multiplier_f, h.skill_count, h.last_skill, h.last_points,
           h.last_skill_is_combo, h.last_skill_at, h.banked_total, h.banked_at, h.lost_at, h.popularity_rank,
           h.popularity_progress, h.popularity_points, h.rank_up_at) =
      std::make_tuple(chain_points_ > 0, chain_points_, int(std::floor(mf)), mf, skill_count_, last_skill_,
                      last_points_, last_skill_is_combo_, last_award_at_, banked_total_, banked_at_, lost_at_,
                      data_.rank_for_points(popularity_), data_.progress_in_rank(popularity_), popularity_,
                      rank_up_at_);
  return h;
}

double SkillTracker::chain_remaining_s(double now_s) const {
  if (chain_points_ <= 0 || last_award_at_ < -1e8) return 0.0;
  return std::max(0.0, (last_award_at_ + data_.bank_timeout) - now_s);
}

SkillTracker::RewindSnapshot SkillTracker::capture_rewind() const {
  RewindSnapshot s;
  std::tie(s.chain_points, s.skill_count, s.multiplier_skills, s.last_award_at, s.last_tag_at, s.lockout_until,
           s.over9000_paid, s.last_skill, s.last_points, s.last_skill_is_combo, s.lost_at, s.burnout_t, s.burnout_cd,
           s.donut_yaw, s.donut_dist, s.donut_cd, s.turn180_active, s.turn180_t, s.turn180_yaw, s.turn180_cd,
           s.jturn_active, s.jturn_t, s.jturn_yaw, s.jturn_cd, s.air_t, s.air_cd, s.two_wheels_t, s.two_wheels_cd,
           s.drift_dist, s.drift_hb_t, s.drift_is_e, s.drift_cd, s.draft_t, s.draft_cd, s.speed_dist, s.speed_peak_mph,
           s.in_near_miss, s.near_miss_cd, s.paint_cd, s.pass_cd, s.last_collision_t, s.destruct_count,
           s.destruct_awarded_grade, s.destruct_last_t, s.destruct_retrigger_at, s.extra_life_used, s.max_mult_bonus,
           s.skill_song_active) =
      std::tie(chain_points_, skill_count_, multiplier_skills_, last_award_at_, last_tag_at_, lockout_until_,
               over9000_paid_, last_skill_, last_points_, last_skill_is_combo_, lost_at_, burnout_t_, burnout_cd_,
               donut_yaw_, donut_dist_, donut_cd_, turn180_active_, turn180_t_, turn180_yaw_, turn180_cd_,
               jturn_active_, jturn_t_, jturn_yaw_, jturn_cd_, air_t_, air_cd_, two_wheels_t_, two_wheels_cd_,
               drift_dist_, drift_hb_t_, drift_is_e_, drift_cd_, draft_t_, draft_cd_, speed_dist_, speed_peak_mph_,
               in_near_miss_, near_miss_cd_, paint_cd_, pass_cd_, last_collision_t_, destruct_count_,
               destruct_awarded_grade_, destruct_last_t_, destruct_retrigger_at_, extra_life_used_, max_mult_bonus_,
               skill_song_active_);
  return s;
}

void SkillTracker::restore_rewind(const RewindSnapshot& s) {
  std::tie(chain_points_, skill_count_, multiplier_skills_, last_award_at_, last_tag_at_, lockout_until_,
           over9000_paid_, last_skill_, last_points_, last_skill_is_combo_, lost_at_, burnout_t_, burnout_cd_,
           donut_yaw_, donut_dist_, donut_cd_, turn180_active_, turn180_t_, turn180_yaw_, turn180_cd_, jturn_active_,
           jturn_t_, jturn_yaw_, jturn_cd_, air_t_, air_cd_, two_wheels_t_, two_wheels_cd_, drift_dist_, drift_hb_t_,
           drift_is_e_, drift_cd_, draft_t_, draft_cd_, speed_dist_, speed_peak_mph_, in_near_miss_, near_miss_cd_,
           paint_cd_, pass_cd_, last_collision_t_, destruct_count_, destruct_awarded_grade_, destruct_last_t_,
           destruct_retrigger_at_, extra_life_used_, max_mult_bonus_, skill_song_active_) =
      std::tie(s.chain_points, s.skill_count, s.multiplier_skills, s.last_award_at, s.last_tag_at, s.lockout_until,
               s.over9000_paid, s.last_skill, s.last_points, s.last_skill_is_combo, s.lost_at, s.burnout_t,
               s.burnout_cd, s.donut_yaw, s.donut_dist, s.donut_cd, s.turn180_active, s.turn180_t, s.turn180_yaw,
               s.turn180_cd, s.jturn_active, s.jturn_t, s.jturn_yaw, s.jturn_cd, s.air_t, s.air_cd, s.two_wheels_t,
               s.two_wheels_cd, s.drift_dist, s.drift_hb_t, s.drift_is_e, s.drift_cd, s.draft_t, s.draft_cd,
               s.speed_dist, s.speed_peak_mph, s.in_near_miss, s.near_miss_cd, s.paint_cd, s.pass_cd,
               s.last_collision_t, s.destruct_count, s.destruct_awarded_grade, s.destruct_last_t,
               s.destruct_retrigger_at, s.extra_life_used, s.max_mult_bonus, s.skill_song_active);
  pending_tags_.clear();
  recent_.clear();
}

}  // namespace freeroam
