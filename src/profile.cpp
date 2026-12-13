#include "profile.h"
#include <iomanip>
#include <locale>
#include <sstream>

namespace {

std::string number(double value) {
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << std::setprecision(6) << value;
    return os.str();
}

void check(std::vector<std::string> &out, const std::string &what, double value, double min, double max) {
    if (value < min || value > max)
        out.push_back(what + " " + number(value) + " is outside " + number(min) + " to " + number(max) + " and will be clamped.");
}

} // namespace

std::vector<std::string> validate_profile(const Profile &profile) {
    using namespace profile_limits;
    std::vector<std::string> messages;

    // 0 disables the high-pass
    if (profile.highpass_hz != 0.0)
        check(messages, "highpass_hz", profile.highpass_hz, highpass_min, highpass_max);
    check(messages, "widening", profile.widening, widening_min, widening_max);
    check(messages, "headroom_db", profile.headroom_db, headroom_min, headroom_max);
    check(messages, "center_db", profile.center_db, level_db_min, level_db_max);
    check(messages, "surround_db", profile.surround_db, level_db_min, level_db_max);
    check(messages, "lfe_db", profile.lfe_db, level_db_min, level_db_max);
    if (profile.widening_crossover_hz != 0.0)
        check(messages, "widening_crossover_hz", profile.widening_crossover_hz, widening_crossover_min, widening_crossover_max);
    if (profile.surround_lowpass_hz != 0.0)
        check(messages, "surround_lowpass_hz", profile.surround_lowpass_hz, surround_lowpass_min, surround_lowpass_max);
    check(messages, "surround_delay_ms", profile.surround_delay_ms, surround_delay_min, surround_delay_max);
    check(messages, "crosstalk", profile.crosstalk, crosstalk_min, crosstalk_max);
    check(messages, "crosstalk_delay_us", profile.crosstalk_delay_us, crosstalk_delay_min, crosstalk_delay_max);
    check(messages, "ambience", profile.ambience, ambience_min, ambience_max);
    check(messages, "ambience_decay_ms", profile.ambience_decay_ms, ambience_decay_min, ambience_decay_max);

    int index = 1;
    for (const EqBand &band : profile.eq) {
        const std::string prefix = "EQ band " + std::to_string(index++) + " ";
        check(messages, prefix + "freq", band.freq, eq_freq_min, eq_freq_max);
        check(messages, prefix + "q", band.q, eq_q_min, eq_q_max);
        check(messages, prefix + "gain_db", band.gain_db, eq_gain_min, eq_gain_max);
    }
    return messages;
}

std::vector<Profile> builtin_profiles() {
    std::vector<Profile> list;

    {
        Profile p;
        p.id = "headphones";
        p.name = "Headphones";
        p.description = "Virtual surround for headphones using the selected HRIR file.";
        p.device_class = "headphones";
        p.chain = "hrir";
        list.push_back(p);
    }
    {
        Profile p;
        p.id = "speakers";
        p.name = "External speakers";
        p.description = "Surround is folded down to wide stereo. No HRIR, because it does not work properly over speakers.";
        p.device_class = "speakers";
        p.chain = "speakers";
        p.widening = 1.3;
        p.widening_crossover_hz = 250.0;
        p.surround_lowpass_hz = 9000.0;
        p.surround_delay_ms = 10.0;
        p.headroom_db = -3.0;
        list.push_back(p);
    }
    {
        Profile p = list.back();
        p.id = "speakers_room";
        p.name = "Speakers with room ambience";
        p.description = "External speakers with a little generated room reverb for a sense of space. Experimental.";
        p.ambience = 0.25;
        p.ambience_decay_ms = 200.0;
        p.headroom_db = -4.0;
        list.push_back(p);
    }
    {
        Profile p;
        p.id = "laptop";
        p.name = "Laptop speakers";
        p.description = "Cuts bass the tiny drivers cannot reproduce, adds clarity and a little width.";
        p.device_class = "laptop";
        p.chain = "speakers";
        p.highpass_hz = 120.0;
        p.widening = 1.25;
        p.widening_crossover_hz = 250.0;
        p.center_db = 2.0;
        p.surround_lowpass_hz = 9000.0;
        p.surround_delay_ms = 8.0;
        p.headroom_db = -4.0;
        p.eq = {
            {"peaking", 300.0, 1.0, -2.0},
            {"peaking", 3000.0, 1.0, 2.0},
            {"highshelf", 9000.0, 0.7, 2.0},
        };
        list.push_back(p);
    }
    {
        Profile p = list.back();
        p.id = "laptop_wide";
        p.name = "Laptop speakers (wide)";
        p.description = "Laptop profile plus crosstalk cancellation for a wider image. Needs a centered listener and thins out the center. Experimental.";
        p.widening = 1.1;
        p.crosstalk = 0.35;
        p.crosstalk_delay_us = 250.0;
        p.headroom_db = -5.0;
        list.push_back(p);
    }
    {
        Profile p;
        p.id = "handheld";
        p.name = "Handheld speakers";
        p.description = "For handheld PCs. Small, close-together speakers, so stronger widening and presence.";
        p.device_class = "handheld";
        p.chain = "speakers";
        p.highpass_hz = 200.0;
        p.widening = 1.4;
        p.widening_crossover_hz = 300.0;
        p.center_db = 2.0;
        p.surround_lowpass_hz = 8000.0;
        p.surround_delay_ms = 8.0;
        p.headroom_db = -4.0;
        p.eq = {
            {"peaking", 400.0, 1.0, -2.0},
            {"peaking", 2500.0, 1.0, 2.5},
            {"highshelf", 8000.0, 0.7, 3.0},
        };
        list.push_back(p);
    }

    return list;
}
