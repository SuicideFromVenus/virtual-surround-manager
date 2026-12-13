#include "eq_import.h"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <sstream>

namespace {

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Locale-independent, a comma would be a decimal separator in some locales but never in these files
bool parse_number(const std::string &token, double &value) {
    const char *begin = token.data();
    const char *end = begin + token.size();
    if (begin != end && *begin == '+')
        ++begin;
    const auto result = std::from_chars(begin, end, value);
    return result.ec == std::errc() && result.ptr == end;
}

bool map_type(const std::string &token, std::string &type, double &default_q) {
    if (token == "pk" || token == "peq") {
        type = "peaking";
        default_q = 1.0;
    } else if (token == "ls" || token == "lsc") {
        type = "lowshelf";
        default_q = 0.707;
    } else if (token == "hs" || token == "hsc") {
        type = "highshelf";
        default_q = 0.707;
    } else if (token == "lp" || token == "lpq") {
        type = "lowpass";
        default_q = 0.707;
    } else if (token == "hp" || token == "hpq") {
        type = "highpass";
        default_q = 0.707;
    } else if (token == "no") {
        type = "notch";
        default_q = 1.0;
    } else {
        return false;
    }
    return true;
}

std::vector<std::string> split(const std::string &line) {
    std::istringstream stream(line);
    std::vector<std::string> tokens;
    std::string token;
    while (stream >> token)
        tokens.push_back(token);
    return tokens;
}

} // namespace

ParametricEq parse_parametric_eq(const std::string &text) {
    ParametricEq eq;

    std::istringstream stream(text);
    std::string line;
    int line_number = 0;
    bool band_limit_reported = false;

    while (std::getline(stream, line)) {
        ++line_number;
        const std::string lowered = lower(line);
        const std::string where = "line " + std::to_string(line_number);

        // Preamp: -6.2 dB
        if (lowered.rfind("preamp", 0) == 0) {
            const size_t colon = line.find(':');
            const std::vector<std::string> tokens = colon == std::string::npos ? std::vector<std::string>{} : split(line.substr(colon + 1));
            double value = 0.0;
            if (tokens.empty() || !parse_number(tokens[0], value))
                eq.warnings.push_back("Ignored preamp on " + where + ": cannot read the value.");
            else
                eq.preamp_db = value;
            continue;
        }

        // Filter 1: ON PK Fc 105 Hz Gain -2.3 dB Q 0.70
        if (lowered.rfind("filter", 0) != 0)
            continue;

        const size_t colon = line.find(':');
        if (colon == std::string::npos)
            continue;
        const std::vector<std::string> tokens = split(line.substr(colon + 1));
        if (tokens.size() < 2)
            continue;

        if (lower(tokens[0]) == "off")
            continue;
        if (lower(tokens[0]) != "on") {
            eq.warnings.push_back("Skipped filter on " + where + ": expected ON or OFF.");
            continue;
        }

        EqBand band;
        double default_q = 1.0;
        if (!map_type(lower(tokens[1]), band.type, default_q)) {
            eq.warnings.push_back("Skipped filter on " + where + ": unsupported type \"" + tokens[1] + "\".");
            continue;
        }
        band.q = default_q;
        band.gain_db = 0.0;

        bool has_freq = false;
        bool valid = true;
        for (size_t i = 2; i < tokens.size(); ++i) {
            const std::string key = lower(tokens[i]);
            if (key != "fc" && key != "gain" && key != "q" && key != "bw")
                continue; // Units like Hz, dB and Oct
            if (i + 1 >= tokens.size()) {
                valid = false;
                break;
            }
            // Bandwidth is written as "BW Oct 0.5"
            size_t value_index = i + 1;
            if (key == "bw" && lower(tokens[value_index]) == "oct")
                ++value_index;
            double value = 0.0;
            if (value_index >= tokens.size() || !parse_number(tokens[value_index], value)) {
                valid = false;
                break;
            }
            i = value_index - 1;
            if (key == "fc") {
                band.freq = value;
                has_freq = true;
            } else if (key == "gain") {
                band.gain_db = value;
            } else if (key == "q") {
                band.q = value;
            } else {
                eq.warnings.push_back("Filter on " + where + " uses a bandwidth (BW). It is ignored, the default Q is used instead.");
            }
            ++i;
        }

        if (!valid || !has_freq) {
            eq.warnings.push_back("Skipped filter on " + where + ": cannot read the frequency, gain or Q.");
            continue;
        }

        if (eq.bands.size() >= max_imported_eq_bands) {
            if (!band_limit_reported)
                eq.warnings.push_back("Only the first " + std::to_string(max_imported_eq_bands) + " filters are used.");
            band_limit_reported = true;
            continue;
        }
        eq.bands.push_back(band);
    }

    return eq;
}
