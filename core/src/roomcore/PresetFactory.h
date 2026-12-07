#pragma once

#include "roomcore/Room.h"

#include <string>
#include <vector>

namespace rc
{
/** Factory rooms, built from the same primitives as the Room Designer. */
std::vector<std::string> factoryPresetNames();
RoomModel makeFactoryPreset (const std::string& name);   // empty model if unknown
std::vector<RoomModel> makeAllFactoryPresets();

/** Point a speaker's aim (yaw/pitch) at a target position. */
void aimSpeakerAt (Speaker& s, const Vec3& target);
/** Position at azimuth/elevation/radius relative to a head position (az/el convention of Vec3.h). */
Vec3 relativeToHead (const Vec3& head, double azDeg, double elDeg, double radiusM);
} // namespace rc
