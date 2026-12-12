#include "world/collision_trace.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <locale>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "drive/wheel_probe.h"
#include "shift/core/string_utils.h"

namespace world::collision_trace {
namespace {

struct Selection {
  uint64_t id = 0;
  int route = -1;
  double x = 0, z = 0, radius = 0;
};

struct MeshInfo {
  std::weak_ptr<drive::MeshGround> mesh;
  Selection selection;
  std::vector<TileRange> ranges;
};

struct RaySource {
  const drive::MeshGround* mesh = nullptr;
  int64_t triangle = -1;
  bool route_layer = false;
};

struct Probe {
  RaySource source;
  drive::Vec3 origin, direction;
  double reach = 0, distance = 0;
  int surface = -1;
  bool observed = false, attempted = false, contact = false;
};

// Selection and preparation happen on one worker. Committing the prepared mesh
// may happen later on the simulation thread, or never for discarded snapshots.
thread_local Selection requested;
thread_local RaySource last_ray;
thread_local int active_route = -1;
thread_local unsigned current_race = 0;
thread_local std::unordered_map<const drive::Vehicle*, std::array<Probe, 4>> probes;

void observe_probe(const drive::Vehicle* vehicle, int wheel, const drive::Vec3& origin, const drive::Vec3& direction,
                   double reach, const drive::Hit& hit, bool attempted, bool contact) {
  // A skipped face can be the last ray hit without supporting the wheel.
  const auto source = attempted && hit.triangle >= 0 && last_ray.triangle == hit.triangle ? last_ray : RaySource{};
  probes[vehicle][wheel] = {source, origin, direction, reach, hit.distance, hit.surface, true, attempted, contact};
  last_ray = {};
}

struct Trace {
  std::mutex mutex;
  std::ofstream out;
  std::unordered_map<const drive::MeshGround*, MeshInfo> meshes;
  uint64_t seq = 0;
  bool available = false;

  Trace() {
    const char* path = std::getenv("SHIFT_COLLISION_TRACE");
    if (!path || !*path) return;
    out.open(path);
    available = out.is_open();
    if (!available) std::fprintf(stderr, "Cannot open SHIFT_COLLISION_TRACE: %s\n", path);
    out.imbue(std::locale::classic());
    out << std::setprecision(12);
  }

  void start(const char* event) {
    out << "{\"seq\":" << ++seq << ",\"qpc_ns\":" << qpc_ns() << ",\"event\":\"" << event << '"';
  }

  void end() {
    out << "}\n";
    if (!(seq % 128)) out.flush();
  }

  const MeshInfo* find(const drive::MeshGround* mesh) const {
    auto it = meshes.find(mesh);
    return it == meshes.end() || it->second.mesh.expired() ? nullptr : &it->second;
  }
};

Trace& trace() {
  static Trace instance;
  return instance;
}

void vec(std::ostream& out, const drive::Vec3& v) {
  out << '[' << v.x << ',' << v.y << ',' << v.z << ']';
}

void focus(std::ostream& out, const Selection& s) {
  out << ",\"route\":" << s.route << ",\"focus\":";
  if (s.radius > 0)
    out << '[' << s.x << ',' << s.z << "],\"radius\":" << s.radius;
  else
    out << "null";
}

void write_probe(Trace& t, const Probe& p) {
  auto& out = t.out;
  if (!p.observed) {
    out << "null";
    return;
  }
  out << "{\"contact\":" << p.contact << ",\"attempted\":" << p.attempted << ",\"origin\":";
  vec(out, p.origin);
  out << ",\"direction\":";
  vec(out, p.direction);
  out << ",\"reach\":" << p.reach << ",\"hit\":" << (p.source.mesh != nullptr || p.contact);
  if (p.source.mesh || p.contact) {
    out << ",\"distance\":" << p.distance << ",\"surface\":" << p.surface << ",\"point\":";
    vec(out, p.origin + p.direction * p.distance);
  }
  const auto* source = t.find(p.source.mesh);
  if (source) {
    out << ",\"mesh\":" << source->selection.id << ",\"layer\":\"" << (p.source.route_layer ? "route" : "local")
        << "\",\"triangle\":" << p.source.triangle;
    auto tile = std::find_if(source->ranges.begin(), source->ranges.end(), [&p](const auto& r) {
      return r.begin <= size_t(p.source.triangle) && size_t(p.source.triangle) < r.end;
    });
    if (tile != source->ranges.end()) out << ",\"tile\":" << tile->tile << ",\"cell\":" << tile->cell;
  }
  out << '}';
}

}  // namespace

bool enabled() {
  return trace().available;
}

uint64_t select_tiles(std::span<const ft360::ColRecord> records, int route, size_t limit, double x, double z,
                      double radius) {
  if (!enabled()) return 0;
  auto& t = trace();
  std::lock_guard guard(t.mutex);
  t.start("selection");
  requested = {t.seq, route, x, z, radius};
  focus(t.out, requested);
  t.out << ",\"mesh\":" << t.seq << ",\"limit\":" << limit << ",\"candidates\":[";
  for (size_t i = 0; i < records.size(); ++i) {
    if (i) t.out << ',';
    t.out << records[i].tile;
  }
  t.out << ']';
  t.end();
  return requested.id;
}

void prepared(const std::shared_ptr<drive::MeshGround>& mesh, uint64_t id, std::vector<TileRange> ranges) {
  if (!id || id != requested.id || !mesh) return;
  auto& t = trace();
  std::lock_guard guard(t.mutex);
  std::erase_if(t.meshes, [](const auto& pair) { return pair.second.mesh.expired(); });
  t.start("prepared");
  t.out << ",\"mesh\":" << id << ",\"triangles\":" << mesh->triangle_count() << ",\"ranges\":[";
  for (size_t i = 0; i < ranges.size(); ++i) {
    const auto& r = ranges[i];
    if (i) t.out << ',';
    t.out << '[' << r.tile << ',' << r.cell << ',' << r.begin << ',' << r.end << ']';
  }
  t.out << ']';
  t.meshes[mesh.get()] = {mesh, requested, std::move(ranges)};
  t.end();
}

void commit(const std::shared_ptr<drive::MeshGround>& previous, const std::shared_ptr<drive::MeshGround>& current,
            bool route_layer) {
  if (!enabled()) return;
  auto& t = trace();
  std::lock_guard guard(t.mutex);
  const auto* before = t.find(previous.get());
  const auto* after = t.find(current.get());
  t.start("commit");
  t.out << ",\"layer\":\"" << (route_layer ? "route" : "local") << "\",\"mesh\":" << (after ? after->selection.id : 0)
        << ",\"previous\":" << (before ? before->selection.id : 0) << ",\"mapped\":" << bool(after)
        << ",\"cleared\":" << !current;
  if (after) focus(t.out, after->selection);
  std::unordered_set<int64_t> resident;
  t.out << ",\"resident\":[";
  if (after) {
    for (const auto& range : after->ranges) {
      if (range.begin == range.end) continue;
      if (!resident.empty()) t.out << ',';
      t.out << range.tile;
      resident.insert(range.tile);
    }
  }
  t.out << "],\"evicted\":[";
  if (before) {
    bool first = true;
    for (const auto& range : before->ranges) {
      if (range.begin == range.end || resident.contains(range.tile)) continue;
      if (!first) t.out << ',';
      t.out << range.tile;
      first = false;
    }
  }
  t.out << ']';
  t.end();
  t.out.flush();
}

void cache_evict(uint32_t tile) {
  if (!enabled()) return;
  auto& t = trace();
  std::lock_guard guard(t.mutex);
  t.start("cache_evict");
  t.out << ",\"tile\":" << tile;
  t.end();
}

void ray_hit(const drive::MeshGround* mesh, int64_t triangle, bool route_layer) {
  last_ray = {mesh, triangle, route_layer};
}

void begin_route(int route) {
  if (!enabled()) return;
  active_route = route;
  drive::wheel_probe_observer = observe_probe;
  clear_probes();
}

void clear_probes() {
  last_ray = {};
  probes.clear();
}

void observe_car(unsigned race, double seconds, int64_t timestamp, size_t slot, uint32_t gate, uint32_t lap,
                 const drive::Vehicle& vehicle) {
  if (!enabled()) return;
  auto& t = trace();
  std::lock_guard guard(t.mutex);
  current_race = race;
  t.start("vehicle");
  t.out << ",\"race\":" << race << ",\"t\":" << seconds << ",\"sample_qpc_ns\":" << timestamp
        << ",\"route\":" << active_route << ",\"slot\":" << slot << ",\"lap\":" << lap << ",\"gate\":" << gate
        << ",\"position\":";
  vec(t.out, vehicle.position());
  const auto it = probes.find(&vehicle);
  t.out << ",\"mode\":" << (it != probes.end() ? "\"vehicle_step\"" : "null") << ",\"wheels\":[";
  for (size_t i = 0; i < vehicle.wheels().size(); ++i) {
    if (i) t.out << ',';
    if (it == probes.end())
      t.out << "null";
    else
      write_probe(t, it->second[i]);
  }
  t.out << ']';
  t.end();
}

void recovery(size_t slot, double seconds, const char* reason, const drive::Vec3& from, const drive::Vec3& to) {
  if (!enabled()) return;
  auto& t = trace();
  std::lock_guard guard(t.mutex);
  t.start("recovery");
  t.out << ",\"race\":" << current_race << ",\"route\":" << active_route << ",\"slot\":" << slot << ",\"t\":" << seconds
        << ",\"reason\":\"" << shift::core::json_escape(reason) << "\",\"from\":";
  vec(t.out, from);
  t.out << ",\"to\":";
  vec(t.out, to);
  t.end();
}

}  // namespace world::collision_trace
