#pragma once

#include <string>
#include <vector>

//
// One biquad EQ band, applied to both output channels after the main stage.
// type is one of: peaking, lowshelf, highshelf, lowpass, highpass, notch
//
struct EqBand {
    std::string type = "peaking";
    double freq = 1000.0;
    double q = 1.0;
    double gain_db = 0.0;
};

//
// An output profile describes what kind of processing chain is built for a class of playback device.
//
// chain "hrir":     Binaural virtualization with an HRIR WAV (for headphones).
// chain "speakers": Surround-to-stereo downmix, optional high-pass, stereo widening and EQ.
//                   HRIR convolution is deliberately NOT used here, because it assumes each ear only hears one channel.
//
struct Profile {
    std::string id;            // Stable key, saved in the config. Built-ins use fixed ids, user profiles use the file name.
    std::string name;          // Shown in the UI
    std::string description;   // Shown below the profile selector
    std::string device_class;  // headphones, speakers, laptop or handheld. Reserved for automatic device detection.
    std::string chain = "hrir";
    std::string channels;      // "5.1", "7.1" or empty to use the global setting
    std::string hrir;          // HRIR file name for the hrir chain, or empty to use the selection in the UI
    double highpass_hz = 0.0;  // 0 disables. Protects small drivers from low bass they cannot reproduce.
    double widening = 1.0;     // Mid/side width. 1 = unchanged, 0 = mono, above 1 = wider.
    double headroom_db = 0.0;  // Gain applied during downmix so EQ boosts do not clip

    // Downmix levels in dB relative to the standard downmix. Raise the center to keep dialogue clear on small speakers.
    double center_db = 0.0;
    double surround_db = 0.0;
    double lfe_db = 0.0;

    // 0 widens the whole spectrum. Above 0 only the side signal above this frequency is widened, which keeps bass and the center image intact.
    double widening_crossover_hz = 0.0;

    // Treatment of the surround channels before they are folded down, both 0 = off.
    // A softer, slightly later surround is a depth cue, rear sounds are naturally duller and arrive later.
    double surround_lowpass_hz = 0.0;
    double surround_delay_ms = 0.0;

    // Crosstalk cancellation for closely spaced speakers and a centered listener. 0 = off, otherwise how strongly
    // the opposite channel is cancelled. Widens the image, but thins out center content and colors the sound.
    double crosstalk = 0.0;
    double crosstalk_delay_us = 250.0; // Extra travel time to the far ear

    // Generated room ambience. 0 = off, otherwise how much reverb is mixed in. The decay is the reverb time in ms.
    double ambience = 0.0;
    double ambience_decay_ms = 180.0;
    std::vector<EqBand> eq;
    bool builtin = true;
};

//
// Value ranges applied when a profile is turned into a filter graph.
// Values outside are clamped, validate_profile() reports them so the user is not left guessing.
//
namespace profile_limits {
constexpr double highpass_min = 20.0, highpass_max = 1000.0;
constexpr double widening_min = 0.0, widening_max = 2.5;
constexpr double headroom_min = -24.0, headroom_max = 6.0;
constexpr double eq_freq_min = 10.0, eq_freq_max = 20000.0;
constexpr double eq_q_min = 0.1, eq_q_max = 20.0;
constexpr double eq_gain_min = -24.0, eq_gain_max = 24.0;
constexpr double level_db_min = -12.0, level_db_max = 12.0;
constexpr double widening_crossover_min = 50.0, widening_crossover_max = 1000.0; // 0 = full band
constexpr double surround_lowpass_min = 1000.0, surround_lowpass_max = 20000.0;  // 0 = off
constexpr double surround_delay_min = 0.0, surround_delay_max = 30.0;
constexpr double crosstalk_min = 0.0, crosstalk_max = 0.7;
constexpr double crosstalk_delay_min = 50.0, crosstalk_delay_max = 800.0;
constexpr double ambience_min = 0.0, ambience_max = 1.0;
constexpr double ambience_decay_min = 50.0, ambience_decay_max = 500.0;
} // namespace profile_limits

//
// Returns a message for every value of the profile that is outside its allowed range and will be clamped.
//
std::vector<std::string> validate_profile(const Profile &profile);

//
// The profiles that ship with the app. User profiles (JSON files) are added on top of these.
//
std::vector<Profile> builtin_profiles();
