// Parsed XML <Composite> particle effect registry (via fh1::parse_composite_effect_xml).
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace world {

// Clears any composite definitions associated with `owner` (typically a ParticleLibrary*).
void clear_composite_effects(const void* owner);

// Parses `xml` via fh1::parse_composite_effect_xml() and registers `stem` under `owner`.
// Returns true if `xml` contained a valid <Composite> definition with at least one sub-effect.
bool register_composite_effect_xml(const void* owner, std::string_view stem, std::string_view xml);

// Expands `effect_name` into lowercase sub-effect stems using the parsed XML <Composite>
// table registered for `owner`, falling back to non-composite direct names when absent.
std::vector<std::string> resolve_composite_effect(const void* owner, std::string_view effect_name);

}  // namespace world
