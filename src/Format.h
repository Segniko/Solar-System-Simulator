// Format.h -- turning physical quantities into strings a human can read.
//
// The whole point of the simulator is the numbers, so they get their own file.
// Distances especially: quoting 4 495 060 000 km for Neptune is technically
// correct and completely useless, while "30.07 AU" lands immediately.
#pragma once

#include <string>

namespace sim {

// Group the integer part with thin spaces: 149597870 -> "149 597 870".
std::string groupDigits(double v, int decimals = 0);

// Picks the unit that makes the number legible: km below ~0.01 AU, then AU,
// then light-hours, then light-years.
std::string formatDistanceKm(double km);

// Same value in every relevant unit, for the detail panels.
std::string formatDistanceLong(double km);

// Light travel time over a distance.
std::string formatLightTime(double km);

// Days -> "6.4 h" / "27.32 days" / "11.86 years".
std::string formatDuration(double days);

// Kilograms with an Earth-mass comparison where it helps.
std::string formatMass(double kg);

std::string formatSpeed(double kmPerSec);

// Simulation rate: days-per-second turned into something intuitive.
std::string formatTimeRate(double daysPerSecond);

std::string formatTempC(double c);

} // namespace sim
