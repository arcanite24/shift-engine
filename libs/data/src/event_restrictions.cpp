// Parameterized ForzaTech 360 EventRestrictions decoder & evaluator (ARCH-11).
// Spec: SPEC-EVENT-RESTRICTIONS (FH1) + FM3/FH2 empirical bit-width tables.
#include "data/event_restrictions.h"

#include <cctype>
#include <cstddef>
#include <vector>

namespace shift::data {
namespace {

bool eq_ci(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

using Fields = std::array<std::optional<uint32_t>, RestrictionRuleTable::kMaxBits>;

Fields to_fields(const RestrictionSet& s) {
  namespace b = restriction_bit;
  Fields f{};
  f[b::kYearMin] = s.year_min;
  f[b::kYearMax] = s.year_max;
  if (s.body_family) f[b::kBodyFamily] = *s.body_family;
  if (s.region) f[b::kRegion] = *s.region;
  if (s.country) f[b::kCountry] = *s.country;
  if (s.make) f[b::kMake] = *s.make;
  if (s.model_family) f[b::kModelFamily] = *s.model_family;
  if (s.drive_type) f[b::kDriveType] = *s.drive_type;
  if (s.flag34) f[b::kFlag34] = 0;
  f[b::kValueMin] = s.value_min;
  f[b::kValueMax] = s.value_max;
  if (s.rally_upgraded) f[b::kRallyUpgraded] = 0;
  for (const auto& [bit, val] : s.extra_fields) {
    if (bit >= 0 && bit < RestrictionRuleTable::kMaxBits) f[size_t(bit)] = val;
  }
  return f;
}

bool is_named_bit(int bit) {
  namespace b = restriction_bit;
  switch (bit) {
    case b::kYearMin:
    case b::kYearMax:
    case b::kBodyFamily:
    case b::kRegion:
    case b::kCountry:
    case b::kMake:
    case b::kModelFamily:
    case b::kDriveType:
    case b::kFlag34:
    case b::kValueMin:
    case b::kValueMax:
    case b::kRallyUpgraded:
      return true;
    default:
      return false;
  }
}

RestrictionSet from_fields(const Fields& f, int mask_bits) {
  namespace b = restriction_bit;
  RestrictionSet s;
  s.year_min = f[b::kYearMin];
  s.year_max = f[b::kYearMax];
  if (f[b::kBodyFamily]) s.body_family = uint8_t(*f[b::kBodyFamily]);
  if (f[b::kRegion]) s.region = uint8_t(*f[b::kRegion]);
  if (f[b::kCountry]) s.country = uint8_t(*f[b::kCountry]);
  if (f[b::kMake]) s.make = uint16_t(*f[b::kMake]);
  if (f[b::kModelFamily]) s.model_family = uint16_t(*f[b::kModelFamily]);
  if (f[b::kDriveType]) s.drive_type = uint8_t(*f[b::kDriveType]);
  s.flag34 = f[b::kFlag34].has_value();
  s.value_min = f[b::kValueMin];
  s.value_max = f[b::kValueMax];
  s.rally_upgraded = f[b::kRallyUpgraded].has_value();
  for (int bit = 0; bit < mask_bits; ++bit) {
    if (!is_named_bit(bit) && f[size_t(bit)].has_value()) {
      s.extra_fields.emplace_back(bit, *f[size_t(bit)]);
    }
  }
  return s;
}

RestrictionDecode fail(RestrictionError error, int bit = -1) {
  RestrictionDecode d;
  d.error = error;
  d.bit = bit;
  return d;
}

}  // namespace

RestrictionRuleTable restriction_rules_fh1() {
  RestrictionRuleTable t;
  t.title_id = "fh1";
  t.mask_bytes = 5;
  t.widths.fill(-1);
  namespace b = restriction_bit;
  t.widths[b::kYearMin] = 4;
  t.widths[b::kYearMax] = 4;
  t.widths[b::kBodyFamily] = 1;
  t.widths[b::kRegion] = 1;
  t.widths[b::kCountry] = 1;
  t.widths[b::kMake] = 2;
  t.widths[b::kModelFamily] = 2;
  t.widths[b::kDriveType] = 1;
  t.widths[b::kFlag34] = 0;
  t.widths[b::kValueMin] = 4;
  t.widths[b::kValueMax] = 4;
  t.widths[b::kRallyUpgraded] = 0;
  return t;
}

RestrictionRuleTable restriction_rules_fm3() {
  RestrictionRuleTable t = restriction_rules_fh1();
  t.title_id = "fm3";
  namespace b = restriction_bit;
  t.widths[b::kClass] = 1;
  t.widths[b::kFlag1] = 0;
  t.widths[b::kNumericLimit5] = 4;
  t.widths[b::kFamilySpecial] = 1;
  t.widths[b::kCarModel] = 2;
  t.widths[b::kEngineConfig] = 1;
  t.widths[b::kEnginePlacement] = 1;
  t.widths[b::kCylinders] = 1;
  t.widths[b::kAspirationMin] = 1;
  t.widths[b::kAspiration] = 1;
  t.widths[b::kCarType] = 1;
  return t;
}

RestrictionRuleTable restriction_rules_fh2() {
  RestrictionRuleTable t = restriction_rules_fm3();
  t.title_id = "fh2";
  // SponsorshipDeals.Value sets bit 3 (2-byte field before kMake) alongside bit 19 (kMake) and bit 34.
  t.widths[3] = 2;
  return t;
}

RestrictionRuleTable restriction_rules_fm4() {
  RestrictionRuleTable t = restriction_rules_fm3();
  t.title_id = "fm4";
  return t;
}

RestrictionRuleTable restriction_rules_for_id(std::string_view game_id) {
  if (eq_ci(game_id, "fh2")) return restriction_rules_fh2();
  if (eq_ci(game_id, "fm3")) return restriction_rules_fm3();
  if (eq_ci(game_id, "fm4")) return restriction_rules_fm4();
  return restriction_rules_fh1();
}

bool RestrictionSet::empty() const { return *this == RestrictionSet{}; }

const char* to_string(RestrictionError error) {
  switch (error) {
    case RestrictionError::kNone: return "ok";
    case RestrictionError::kOddLength: return "odd number of digits";
    case RestrictionError::kTooShort: return "fewer than 10 digits";
    case RestrictionError::kNotHex: return "non-hexadecimal character";
    case RestrictionError::kUnknownBit: return "bit without a known width";
    case RestrictionError::kTruncated: return "field runs past the end";
    case RestrictionError::kTrailingBytes: return "bytes left after the last field";
  }
  return "unknown error";
}

RestrictionDecode decode_restriction_value(std::string_view value) {
  static const RestrictionRuleTable kFh1Rules = restriction_rules_fh1();
  return decode_restriction_value(value, kFh1Rules);
}

RestrictionDecode decode_restriction_value(std::string_view value, const RestrictionRuleTable& rules) {
  const size_t mask_bytes = rules.mask_bytes;
  const int mask_bits = static_cast<int>(mask_bytes * 8);
  if (mask_bytes == 0 || mask_bits > RestrictionRuleTable::kMaxBits) {
    return fail(RestrictionError::kTooShort);
  }

  if (value.size() % 2) return fail(RestrictionError::kOddLength);
  if (value.size() < mask_bytes * 2) return fail(RestrictionError::kTooShort);

  std::vector<uint8_t> bytes(value.size() / 2);
  for (size_t i = 0; i < bytes.size(); ++i) {
    const int hi = hex_digit(value[2 * i]);
    const int lo = hex_digit(value[2 * i + 1]);
    if (hi < 0 || lo < 0) return fail(RestrictionError::kNotHex);
    bytes[i] = uint8_t(hi << 4 | lo);
  }

  uint64_t mask = 0;
  for (size_t i = 0; i < mask_bytes; ++i) mask |= uint64_t(bytes[i]) << (8 * i);

  for (int bit = 0; bit < mask_bits; ++bit) {
    if ((mask >> bit & 1u) && rules.widths[size_t(bit)] < 0) {
      return fail(RestrictionError::kUnknownBit, bit);
    }
  }

  Fields fields{};
  size_t pos = mask_bytes;
  for (int bit = 0; bit < mask_bits; ++bit) {
    if (!(mask >> bit & 1u)) continue;
    const size_t width = static_cast<size_t>(rules.widths[size_t(bit)]);
    if (bytes.size() - pos < width) return fail(RestrictionError::kTruncated, bit);
    uint32_t v = 0;
    for (size_t i = 0; i < width; ++i) v = (v << 8) | bytes[pos + i];
    pos += width;
    fields[size_t(bit)] = v;
  }
  if (pos != bytes.size()) return fail(RestrictionError::kTrailingBytes);

  RestrictionDecode d;
  d.set = from_fields(fields, mask_bits);
  return d;
}

std::string encode_restriction_value(const RestrictionSet& set) {
  static const RestrictionRuleTable kFh1Rules = restriction_rules_fh1();
  return encode_restriction_value(set, kFh1Rules);
}

std::string encode_restriction_value(const RestrictionSet& set, const RestrictionRuleTable& rules) {
  static constexpr char kDigits[] = "0123456789ABCDEF";
  const size_t mask_bytes = rules.mask_bytes;
  const int mask_bits = static_cast<int>(mask_bytes * 8);
  const Fields fields = to_fields(set);
  uint64_t mask = 0;
  for (int bit = 0; bit < mask_bits; ++bit) {
    if (fields[size_t(bit)] && rules.widths[size_t(bit)] >= 0) mask |= uint64_t(1) << bit;
  }

  std::string out;
  auto put = [&](uint8_t byte) {
    out += kDigits[byte >> 4];
    out += kDigits[byte & 15];
  };
  for (size_t i = 0; i < mask_bytes; ++i) put(uint8_t(mask >> (8 * i)));
  for (int bit = 0; bit < mask_bits; ++bit) {
    if (!fields[size_t(bit)] || rules.widths[size_t(bit)] < 0) continue;
    const int width = rules.widths[size_t(bit)];
    for (int i = width - 1; i >= 0; --i) put(uint8_t(*fields[size_t(bit)] >> (8 * i)));
  }
  return out;
}

bool car_passes(const RestrictionSet& s, const CarProperties& car) {
  if (s.year_min && car.year < *s.year_min) return false;
  if (s.year_max && car.year > *s.year_max) return false;
  if (s.value_min && car.value < *s.value_min) return false;
  if (s.value_max && car.value > *s.value_max) return false;
  if (s.body_family && car.body_family != *s.body_family) return false;
  if (s.region && car.region != *s.region) return false;
  if (s.country && car.country != *s.country) return false;
  if (s.make && car.make != *s.make) return false;
  if (s.model_family && car.model_family != *s.model_family) return false;
  if (s.drive_type && car.drive_type != *s.drive_type) return false;
  if (s.rally_upgraded && !car.rally_upgraded) return false;
  return true;
}

BucketError set_restriction_bucket(EventRestrictions& event, int64_t bucket_id, std::string_view value,
                                   RestrictionDecode* decode) {
  RestrictionDecode d = decode_restriction_value(value);
  if (decode) *decode = d;
  if (bucket_id < 0 || bucket_id >= kRestrictionBuckets) return BucketError::kOutOfRange;
  event.buckets[size_t(bucket_id)] = d.set;
  return d.ok() ? BucketError::kNone : BucketError::kBadValue;
}

}  // namespace shift::data
