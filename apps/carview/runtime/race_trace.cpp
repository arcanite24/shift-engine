#include "runtime/race_trace.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <locale>
#include <vector>

#include "race/race_director.h"
#include "world/collision_trace.h"

namespace carview {
namespace {

struct PreviousSample {
  uint64_t impacts = 0;
  uint32_t gate = 0;
  uint32_t lap = 0;
  bool missed = false;
  bool finished = false;
  unsigned contact_bits = 0;
};

// Fixed-step physics supplies contact events. Periodic samples give context without counting a sustained
// overlap or a missed checkpoint once per rendered frame. No incident cutoffs enter the simulation.
class RaceTrace {
 public:
  RaceTrace() {
    const char* path = std::getenv("SHIFT_RACE_INCIDENTS");
    if (!path || !*path) return;
    out_.open(path);
    if (!out_) {
      std::fprintf(stderr, "Cannot open SHIFT_RACE_INCIDENTS output: %s\n", path);
      return;
    }
    out_.imbue(std::locale::classic());
    out_ << std::fixed << std::setprecision(5)
         << "race,t,slot,kind,peer,closing_mps,impulse_ns,normal_y,x,y,z,speed_mps,yaw_rate,steer,wheels,"
            "lap,gate,missed,finished,distance_m,gates,length_m,rank,qpc_ns\n";
  }

  void observe(const race::RaceDirector& director, std::span<const drive::Vehicle* const> field,
               std::span<const drive::CarContactEvent> contacts) {
    const bool detailed = world::collision_trace::enabled();
    if (!out_.is_open() && !detailed) return;
    timestamp_ = world::collision_trace::qpc_ns();
    const double t = director.race_clock_s();
    if (t <= 0 || director.phase() == race::RacePhase::kCountdown || director.phase() == race::RacePhase::kPreRace) {
      previous_t_ = -1;
      baseline(field);
      return;
    }
    if (previous_t_ == t) return;
    if (previous_t_ < 0 || t < previous_t_ || previous_.size() != field.size()) {
      if (previous_t_ >= 0 || previous_.size() != field.size()) baseline(field);
      ++race_;
      next_sample_ = 0;
      next_flush_ = 0;
    }
    previous_t_ = t;
    const auto* player = director.racer(0);
    const bool end = player && player->finished && !previous_.empty() && !previous_[0].finished;
    const bool sample = end || t >= next_sample_;
    for (const auto& r : director.standings()) {
      const size_t i = r.car_index;
      if (i >= field.size() || !field[i]) continue;
      const auto& v = *field[i];
      const auto& impact = v.last_body_impact();
      auto& prior = previous_[i];
      for (const auto& c : contacts) {
        if (c.vehicle_a == i)
          row(director, r, v, "pair", int(c.vehicle_b), c.relative_speed_ms, c.impulse_ns, c.world_normal.y);
      }
      if (prior.finished) {
        if (sample && !director.checkpoint_gates().empty() &&
            director.rules().mode == race::RaceModeKind::kPointToPoint)
          row(director, r, v, "runout");
        continue;
      }
      if (impact.count > prior.impacts) row(director, r, v, "body", -1, impact.speed, 0, impact.normal.y);
      unsigned bits = 0;
      if (detailed) {
        for (size_t wheel = 0; wheel < v.wheels().size(); ++wheel)
          if (v.wheels()[wheel].contact) bits |= 1u << wheel;
      }
      if (sample || prior.missed != r.missed_checkpoint || prior.gate != r.next_checkpoint_index ||
          prior.lap != r.lap || r.finished || bits != prior.contact_bits) {
        row(director, r, v, "state");
        if (detailed) world::collision_trace::observe_car(race_, t, timestamp_, i, r.next_checkpoint_index, r.lap, v);
      }
      prior = {impact.count, r.next_checkpoint_index, r.lap, r.missed_checkpoint, r.finished, bits};
    }
    if (sample) next_sample_ = t + 0.1 - 1e-6;
    if (end || t >= next_flush_) {
      out_.flush();
      next_flush_ = t + 1;
    }
  }

 private:
  void baseline(std::span<const drive::Vehicle* const> field) {
    previous_.resize(field.size());
    for (size_t i = 0; i < field.size(); ++i) previous_[i] = {field[i] ? field[i]->last_body_impact().count : 0};
  }

  void row(const race::RaceDirector& director, const race::RacerProgress& r, const drive::Vehicle& v, const char* kind,
           int peer = -1, double closing = 0, double impulse = 0, double normal_y = 0) {
    if (!out_.is_open()) return;
    const auto pos = v.position();
    const auto vel = v.velocity();
    int grounded = 0;
    for (const auto& w : v.wheels())
      if (w.contact) ++grounded;
    out_ << race_ << ',' << previous_t_ << ',' << r.car_index << ',' << kind << ',' << peer << ',' << closing << ','
         << impulse << ',' << normal_y << ',' << pos.x << ',' << pos.y << ',' << pos.z << ','
         << std::hypot(vel.x, vel.z) << ',' << v.angular_velocity().y << ',' << v.shaped_input().steer << ','
         << grounded << ',' << r.lap << ',' << r.next_checkpoint_index << ',' << r.missed_checkpoint << ','
         << r.finished << ',' << r.total_distance_m << ',' << director.checkpoint_gates().size() << ','
         << director.lap_length_m() << ',' << r.position << ',' << timestamp_ << '\n';
  }

  std::ofstream out_;
  std::vector<PreviousSample> previous_;
  double previous_t_ = -1;
  double next_sample_ = 0;
  double next_flush_ = 0;
  unsigned race_ = 0;
  int64_t timestamp_ = 0;
};

}  // namespace

void trace_race_step(const race::RaceDirector& director, std::span<const drive::Vehicle* const> field,
                     std::span<const drive::CarContactEvent> contacts) {
  static thread_local RaceTrace trace;
  trace.observe(director, field, contacts);
  if (world::collision_trace::enabled()) world::collision_trace::clear_probes();
}

}  // namespace carview
