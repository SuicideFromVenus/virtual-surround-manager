#include "profile.h"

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
        p.headroom_db = -3.0;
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
        p.headroom_db = -4.0;
        p.eq = {
            {"peaking", 300.0, 1.0, -2.0},
            {"peaking", 3000.0, 1.0, 2.0},
            {"highshelf", 9000.0, 0.7, 2.0},
        };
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
