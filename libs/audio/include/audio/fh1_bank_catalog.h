#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string_view>

namespace audio {

// Canonical priority-ordered FH1 Colorado & ColoradoDirt regional ambience .fev banks (13 banks).
std::span<const char* const> fh1_ambience_fev_names();

// Priority-ordered multi-title (FH1 + FH2 homespace + FM3 track) ambience .fev banks.
std::span<const char* const> multititle_ambience_fev_names();

// Deterministic load priority index for an AMB_*.fev filename (lower = higher priority).
int fh1_ambience_fev_priority(std::string_view filename);

// Resolves media/audio/vo/VO_<LANG>.fev (falling back to VO_EN.fev) and its companion
// FSB4 stream wavebank declared in the FEV project when present on disk.
std::filesystem::path resolve_fh1_vo_fev(const std::filesystem::path& vo_dir, std::string_view lang);
bool resolve_fh1_vo_wavebank(const std::filesystem::path& vo_dir, std::string_view lang,
                             std::filesystem::path& fsb_out);

// Resolves one of the six FH1 car horn variants (A..F, short or long) from
// media/audio/cars/Horns/Horns.fev and its companion Horns.fsb wavebank.
bool resolve_fh1_horn_sample(const std::filesystem::path& game_root, int variant, bool long_horn,
                             std::filesystem::path& bank_out, uint32_t& sub_out);

}  // namespace audio
