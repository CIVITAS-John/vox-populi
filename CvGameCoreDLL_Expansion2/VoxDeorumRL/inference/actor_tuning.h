// Installed from simulator/include/replica/actor_tuning.h. Edit that source, then reinstall.

#pragma once

// The grade's ground base weighs each military unit at one and adds the watched land weight.
const double groundUnitWeight = 1.0;
// The native personality flavor maximum, which maps onto the 0 to 100 grading scale.
const int gradePersonalityFlavorMaximum = 10;
// A removed Great Person is worth this many typical reference military units, or this many Workers
// when the reference has no typical military unit value.
const double gradeGreatPersonValueMultiple = 2.0;
// A reference city's value is at least its population times this weight times the one-based era
// raised to gradeCityEraExponent, so a city keeps its share of city value as eras advance.
const double gradeCityPopulationWeight = 1000.0;
const double gradeCityEraExponent = 1.1;
// Minimum tactical price of an average city, in typical military units.
const double tacticalCityFloorUnits = 5.0;
