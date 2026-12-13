#pragma once

#include "profile.h"
#include <string>
#include <vector>

//
// Result of parsing a parametric EQ text file in the Equalizer APO / AutoEq "ParametricEQ.txt" format:
//
//   Preamp: -6.2 dB
//   Filter 1: ON PK Fc 105 Hz Gain -2.3 dB Q 0.70
//   Filter 2: ON HSC Fc 10000 Hz Gain 3.0 dB Q 0.70
//
// Supported filter types: PK, LS/LSC, HS/HSC, LP/LPQ, HP/HPQ and NO. Disabled filters are skipped.
// Unsupported or malformed lines are skipped and a human-readable reason is added to warnings.
//
struct ParametricEq {
    double preamp_db = 0.0;
    std::vector<EqBand> bands;
    std::vector<std::string> warnings;
};

// More bands than this are ignored, every band costs two filter nodes
constexpr size_t max_imported_eq_bands = 16;

ParametricEq parse_parametric_eq(const std::string &text);
