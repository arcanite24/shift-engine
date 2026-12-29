#pragma once

#include <array>
#include <filesystem>
#include <string_view>
#include <vector>

namespace audio {

struct FevEvent;
struct PcmSample;
struct ReverbTemplate;

// Parses FM3/FM4 circuit track `<ReverbEntries><ReverbEntry Index="..."/></ReverbEntries>`.
// Returns the first clamped template index (>= 0) when `<ReverbEntries>` is present, or -1
// for open-world reverb XMLs (FH1/FH2) that do not use ribbon `<ReverbEntries>`.
int parse_reverb_start_index(std::string_view xml, size_t template_count);

// Applies `<ReverbEntries>` start index & circuit I3DL2 wet flag to parsed templates when present.
void apply_reverb_start_index(std::string_view xml, std::vector<ReverbTemplate>& templates, int& out_default_idx);

// Resolves active track/ribbon reverb, ambience, and 3D ribbon emitter XML paths.
// When `world_name` is non-empty, resolves strictly for that track & ribbon (FH1/FH2
// media/tracks/<world>/*_{reverb,ambience}.xml and FM3 media/audio/tracks/<world>/<ribbon>/
// <world><ribbon>{,reverb}.xml) without falling back alphabetically to AmalfiGP.
void resolve_track_acoustics_files(const std::filesystem::path& game_root, std::string_view world_name,
                                   std::string_view ribbon_name, std::filesystem::path& out_rev_path,
                                   std::filesystem::path& out_amb_path, std::filesystem::path& out_rib_path);

// Linearly resamples `dst` in-place to match `ref`'s sample rate and frame count so
// two-layer stereo ambience beds encoded at differing XMA2 rates (e.g. 22050 Hz L +
// 16000 Hz R in FM3 W2D_AMBGen) stay true stereo instead of dropping to mono.
void resample_pcm_to_match(PcmSample& dst, const PcmSample& ref);

// Closest distance and delta vector from point (px, py, pz) to segment [a, b].
float dist_point_to_segment(float px, float py, float pz, const std::array<float, 3>& a, const std::array<float, 3>& b,
                            std::array<float, 3>* closest_delta = nullptr);

// Computes stereo azimuth pan [-1..1] for an emitter's closest point and line-segment
// endpoints (pos1 -> pos2). For point emitters (|pos2 - pos1| <= 1 m), pan1 == pan2.
void compute_emitter_segment_pans(float lx, float lz, float rx, float rz, const std::array<float, 3>& pos1,
                                  const std::array<float, 3>& pos2, const std::array<float, 3>& closest_delta,
                                  float closest_dist, float& out_pan1, float& out_pan2);

// Mixes a mono 3D ambient event layer into stereo. When `spread_segment` is true and the
// retail XML line segment spans a wide azimuth (|pan2 - pan1| > 0.15, e.g. 95 m grandstands),
// renders energy-preserving (1/sqrt(2)) decorrelated endpoints at `pan1` and `pan2` using a
// half-loop phase offset of the same retail PCM loop so extended segments keep natural width.
void mix_emitter_layer_stereo(const PcmSample& pcm, int out_rate, double& ph, float g0, float g1, float pan1,
                              float pan2, float pk, bool spread_segment, float* out_stereo, int frames);

// Bilinear 1st-order I3DL2 RoomHF high-shelf coefficients: DC = 0 dB, f = hf_ref_hz -> sqrt(G)
// (-7.5 dB for RoomHFLevelmB=-1500 @ 6260 Hz), Nyquist -> G (-15 dB). Inactive (exact bypass)
// when disabled or room_hf_mb >= -1 mB so FH1/FH2 open-world reverb stays bit-identical.
struct I3dl2RoomHfShelf {
  float b0 = 1.0f;
  float b1 = 0.0f;
  float a1 = 0.0f;
  bool active = false;
};

I3dl2RoomHfShelf compute_i3dl2_room_hf_shelf(float room_hf_mb, float hf_ref_hz, int rate, bool enabled);

// Applies the I3DL2 RoomHF 1st-order high-shelf in-place to an interleaved stereo buffer (DF-II transposed).
void apply_i3dl2_room_hf_shelf_stereo(float* stereo, int frames, const I3dl2RoomHfShelf& shelf, float state[2]);

// Computes circuit reverb comb-loop HF damping from I3DL2 DecayHFRatio without double-counting
// RoomHFLevelmB (already applied by the high-shelf). Returns 0 when DecayHFRatio >= 1.0 (e.g. 2.0).
float compute_circuit_comb_hf_damp(float decay_hf_ratio, float hf_ref_pole);

// Scales FM3 2D track-wind bed gain by retail FEV front speaker_level (e.g. 0.40 on
// W2D_WIND) and automatic Timer1 velocity modulation when present.
float scale_track_wind_bed_gain(const FevEvent& ev, float base_gain, double bed_phase, int bed_rate);

}  // namespace audio
