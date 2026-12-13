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
} // namespace profile_limits

//
// Returns a message for every value of the profile that is outside its allowed range and will be clamped.
//
std::vector<std::string> validate_profile(const Profile &profile);

//
// The profiles that ship with the app. User profiles (JSON files) are added on top of these.
//
std::vector<Profile> builtin_profiles();
