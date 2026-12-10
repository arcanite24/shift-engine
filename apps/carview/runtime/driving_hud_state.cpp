#include "runtime/driving_hud_state.h"

#include <cmath>
#include <vector>

#include "audio/xml.h"
#include "shift/vfs/vfs.h"

namespace carview {

RadioHudDelays read_radio_hud_delays(std::string_view system_xml) {
  RadioHudDelays delays;
  audio::XmlNode radio;
  if (audio::parse_xml(system_xml, radio, nullptr)) {
    if (const auto* system = radio.child("System")) {
      const double freeroam = system->number("HUDNewTrackDisplayDelayFreeRoam", delays.freeroam_s);
      const double race = system->number("HUDNewTrackDisplayDelayRace", delays.race_s);
      if (std::isfinite(freeroam) && freeroam >= 0.0) delays.freeroam_s = freeroam;
      if (std::isfinite(race) && race >= 0.0) delays.race_s = race;
    }
  }
  return delays;
}

void DrivingRadioHudState::load_delays(const shift::vfs::VirtualFileSystem& vfs) {
  if (delays_loaded_) return;
  std::vector<uint8_t> xml;
  if (vfs.read_file("media/audio/radio/RadioSystem.xml", xml) || vfs.read_file("audio/radio/RadioSystem.xml", xml)) {
    if (!xml.empty()) delays = read_radio_hud_delays({reinterpret_cast<const char*>(xml.data()), xml.size()});
  }
  delays_loaded_ = true;
}

}  // namespace carview
