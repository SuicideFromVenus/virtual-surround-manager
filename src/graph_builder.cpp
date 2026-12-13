#include "graph_builder.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <vector>

namespace graph_builder {
namespace {

using std::string;

// Locale-independent number formatting, PipeWire's JSON parser needs a dot as decimal separator
string num(double value) {
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << std::fixed << std::setprecision(5) << value;
    return os.str();
}

string escape(const string &text) {
    string out;
    for (const char c : text) {
        if (c == '\\' || c == '"')
            out += '\\';
        out += c;
    }
    return out;
}

// Names of the channels PipeWire gives the virtual sink, in port order
std::vector<string> channel_positions(const string &channels) {
    if (channels == "7.1")
        return {"FL", "FR", "FC", "LFE", "RL", "RR", "SL", "SR"};
    return {"FL", "FR", "FC", "LFE", "SL", "SR"};
}

// Collects filter-chain nodes and links
class Graph {
  public:
    void node(const string &label, const string &name, const string &extra = {}) {
        m_nodes << "        { type = builtin label = " << label << " name = " << name;
        if (!extra.empty())
            m_nodes << ' ' << extra;
        m_nodes << " }\n";
    }

    void link(const string &output, const string &input) {
        m_links << "        { output = \"" << output << "\" input = \"" << input << "\" }\n";
    }

    string str(const std::vector<string> &inputs, const std::vector<string> &outputs) const {
        std::ostringstream os;
        os << "{\n    nodes = [\n" << m_nodes.str() << "    ]\n    links = [\n" << m_links.str() << "    ]\n    inputs = [";
        for (const auto &in : inputs)
            os << " \"" << in << "\"";
        os << " ]\n    outputs = [";
        for (const auto &out : outputs)
            os << " \"" << out << "\"";
        os << " ]\n}";
        return os.str();
    }

  private:
    std::ostringstream m_nodes;
    std::ostringstream m_links;
};

// The current end of the stereo signal path while stages are appended
struct Stereo {
    string l;
    string r;
};

string mixer_gains(const std::vector<double> &gains) {
    string out = "control = {";
    for (size_t i = 0; i < gains.size(); ++i)
        out += " \"Gain " + std::to_string(i + 1) + "\" = " + num(gains[i]);
    return out + " }";
}

// Adds one biquad to both channels
void add_biquad(Graph &g, Stereo &cur, const string &type, const string &tag, double freq, double q, double gain_db) {
    const string label = "bq_" + type;
    string control = "control = { \"Freq\" = " + num(freq) + " \"Q\" = " + num(q);
    if (type == "peaking" || type == "lowshelf" || type == "highshelf")
        control += " \"Gain\" = " + num(gain_db);
    control += " }";

    const string l = "L" + tag;
    const string r = "R" + tag;
    g.node(label, l, control);
    g.node(label, r, control);
    g.link(cur.l + ":Out", l + ":In");
    g.link(cur.r + ":Out", r + ":In");
    cur = {l, r};
}

bool is_valid_eq_type(const string &type) {
    static const std::vector<string> types = {"peaking", "lowshelf", "highshelf", "lowpass", "highpass", "notch"};
    return std::ranges::find(types, type) != types.end();
}

void add_eq(Graph &g, Stereo &cur, const Profile &profile) {
    int index = 0;
    for (const EqBand &band : profile.eq) {
        if (!is_valid_eq_type(band.type))
            continue;
        add_biquad(g, cur, band.type, "eq" + std::to_string(index++), std::clamp(band.freq, profile_limits::eq_freq_min, profile_limits::eq_freq_max), std::clamp(band.q, profile_limits::eq_q_min, profile_limits::eq_q_max), std::clamp(band.gain_db, profile_limits::eq_gain_min, profile_limits::eq_gain_max));
    }
}

//
// HRIR chain (headphones)
//

// HRIR file channels (left ear, right ear) used for one virtual speaker
struct HrirSpeaker {
    const char *name;
    int ear_l;
    int ear_r;
};

// HeSuVi 14-channel layout: separate responses for every speaker and ear.
// The same table serves 5.1 and 7.1, only the speakers present in the sink are built.
const std::vector<HrirSpeaker> hesuvi_14_channels = {
    {"FL", 0, 1},
    {"FR", 8, 7},
    {"FC", 6, 13},
    {"LFE", 6, 13}, // Treat LFE as FC
    {"RL", 4, 5},
    {"RR", 12, 11},
    {"SL", 2, 3},
    {"SR", 10, 9},
};

// HeSuVi 7-channel layout: left side only, mirrored for the right side
const std::vector<HrirSpeaker> hesuvi_7_channels = {
    {"FL", 0, 1},
    {"FR", 1, 0},
    {"FC", 6, 6},
    {"LFE", 6, 6},
    {"RL", 4, 5},
    {"RR", 5, 4},
    {"SL", 2, 3},
    {"SR", 3, 2},
};

// Returns the channel count from a WAV file's header, or 0 if it cannot be read
unsigned read_wav_channels(const string &path) {
    std::ifstream file(path, std::ios::binary);
    unsigned char header[12];
    if (!file.read(reinterpret_cast<char *>(header), 12) || std::memcmp(header, "RIFF", 4) != 0 || std::memcmp(header + 8, "WAVE", 4) != 0)
        return 0;

    // Skip chunks until the format chunk is found
    unsigned char chunk[8];
    while (file.read(reinterpret_cast<char *>(chunk), 8)) {
        const uint32_t size = chunk[4] | (chunk[5] << 8) | (chunk[6] << 16) | (static_cast<uint32_t>(chunk[7]) << 24);
        if (std::memcmp(chunk, "fmt ", 4) == 0) {
            unsigned char format[4];
            if (size < 16 || !file.read(reinterpret_cast<char *>(format), 4))
                return 0;
            return format[2] | (format[3] << 8);
        }
        // Chunks are padded to an even size
        file.seekg(size + (size & 1), std::ios::cur);
    }
    return 0;
}

string convolver(const string &path, int channel) {
    return "config = { filename = \"" + escape(path) + "\" channel = " + std::to_string(channel) + " }";
}

string build_hrir_graph(const Profile &profile, const string &hrir_path, const std::vector<string> &positions, const std::vector<HrirSpeaker> &layout) {
    Graph g;
    std::vector<string> inputs;

    g.node("mixer", "mixL");
    g.node("mixer", "mixR");

    // One convolver per ear for every channel of the sink, in the sink's port order
    int mixer_input = 1;
    for (const string &pos : positions) {
        const auto it = std::ranges::find_if(layout, [&](const HrirSpeaker &s) { return pos == s.name; });
        if (it == layout.end())
            continue;

        const HrirSpeaker &spk = *it;
        const string in_l = "mixL:In " + std::to_string(mixer_input);
        const string in_r = "mixR:In " + std::to_string(mixer_input);
        ++mixer_input;

        g.node("copy", "copy" + pos);
        g.node("convolver", "conv" + pos + "_L", convolver(hrir_path, spk.ear_l));
        g.node("convolver", "conv" + pos + "_R", convolver(hrir_path, spk.ear_r));
        g.link("copy" + pos + ":Out", "conv" + pos + "_L:In");
        g.link("copy" + pos + ":Out", "conv" + pos + "_R:In");
        g.link("conv" + pos + "_L:Out", in_l);
        g.link("conv" + pos + "_R:Out", in_r);
        inputs.push_back("copy" + pos + ":In");
    }

    Stereo cur = {"mixL", "mixR"};
    add_eq(g, cur, profile);
    return g.str(inputs, {cur.l + ":Out", cur.r + ":Out"});
}

//
// Speaker chain (external speakers, laptops, handhelds)
//

struct DownmixGain {
    double l;
    double r;
};

DownmixGain downmix_gain(const string &pos, bool is_7_1) {
    constexpr double center = 0.707;
    if (pos == "FL") return {1.0, 0.0};
    if (pos == "FR") return {0.0, 1.0};
    if (pos == "FC") return {center, center};
    if (pos == "LFE") return {0.5, 0.5};
    const double surround = is_7_1 ? 0.5 : 0.7;
    if (pos == "RL") return {0.5, 0.0};
    if (pos == "RR") return {0.0, 0.5};
    if (pos == "SL") return {surround, 0.0};
    if (pos == "SR") return {0.0, surround};
    return {0.0, 0.0};
}

string build_speaker_graph(const Profile &profile, const std::vector<string> &positions, bool is_7_1) {
    Graph g;
    std::vector<string> inputs;

    const double headroom = std::pow(10.0, std::clamp(profile.headroom_db, profile_limits::headroom_min, profile_limits::headroom_max) / 20.0);

    std::vector<double> gains_l;
    std::vector<double> gains_r;
    for (const string &pos : positions) {
        const DownmixGain gain = downmix_gain(pos, is_7_1);
        gains_l.push_back(gain.l * headroom);
        gains_r.push_back(gain.r * headroom);
    }

    // Downmix
    g.node("mixer", "mixL", mixer_gains(gains_l));
    g.node("mixer", "mixR", mixer_gains(gains_r));
    for (size_t i = 0; i < positions.size(); ++i) {
        const string name = "copy" + positions[i];
        g.node("copy", name);
        g.link(name + ":Out", "mixL:In " + std::to_string(i + 1));
        g.link(name + ":Out", "mixR:In " + std::to_string(i + 1));
        inputs.push_back(name + ":In");
    }

    Stereo cur = {"mixL", "mixR"};

    // Stereo widening using mid/side: L' = M + w*S, R' = M - w*S
    const double width = std::clamp(profile.widening, profile_limits::widening_min, profile_limits::widening_max);
    if (std::abs(width - 1.0) > 0.01) {
        g.node("mixer", "mid", mixer_gains({0.5, 0.5}));
        g.node("mixer", "side", mixer_gains({0.5, -0.5}));
        g.node("mixer", "wideL", mixer_gains({1.0, width}));
        g.node("mixer", "wideR", mixer_gains({1.0, -width}));
        g.link(cur.l + ":Out", "mid:In 1");
        g.link(cur.r + ":Out", "mid:In 2");
        g.link(cur.l + ":Out", "side:In 1");
        g.link(cur.r + ":Out", "side:In 2");
        g.link("mid:Out", "wideL:In 1");
        g.link("side:Out", "wideL:In 2");
        g.link("mid:Out", "wideR:In 1");
        g.link("side:Out", "wideR:In 2");
        cur = {"wideL", "wideR"};
    }

    // 4th order Butterworth high-pass as two cascaded biquads
    if (profile.highpass_hz > 0.0) {
        const double freq = std::clamp(profile.highpass_hz, profile_limits::highpass_min, profile_limits::highpass_max);
        add_biquad(g, cur, "highpass", "hp0", freq, 0.5412, 0.0);
        add_biquad(g, cur, "highpass", "hp1", freq, 1.3066, 0.0);
    }

    add_eq(g, cur, profile);
    return g.str(inputs, {cur.l + ":Out", cur.r + ":Out"});
}

} // namespace

Result build(const Profile &profile,
             const string &hrir_path,
             const string &channels,
             const string &capture_node_name,
             const string &playback_node_name) {
    Result result;

    if (channels != "5.1" && channels != "7.1") {
        result.error = "Invalid channel layout '" + channels + "'.";
        return result;
    }
    const bool is_7_1 = channels == "7.1";
    const std::vector<string> positions = channel_positions(channels);

    string graph;
    if (profile.chain == "hrir") {
        if (hrir_path.empty()) {
            result.error = "No HRIR file selected.";
            return result;
        }
        const unsigned wav_channels = read_wav_channels(hrir_path);
        const std::vector<HrirSpeaker> *layout = nullptr;
        if (wav_channels == 14)
            layout = &hesuvi_14_channels;
        else if (wav_channels == 7)
            layout = &hesuvi_7_channels;
        else {
            result.error = "Unsupported HRIR file with " + std::to_string(wav_channels) + " channels. Only HeSuVi WAV files with 14 or 7 channels are supported.";
            return result;
        }
        graph = build_hrir_graph(profile, hrir_path, positions, *layout);
    } else if (profile.chain == "speakers") {
        graph = build_speaker_graph(profile, positions, is_7_1);
    } else {
        result.error = "Unknown chain type '" + profile.chain + "' in profile '" + profile.name + "'.";
        return result;
    }

    string position_list;
    for (const string &pos : positions)
        position_list += pos + " ";

    std::ostringstream args;
    args << "{\n"
         << "    node.description = \"Virtual Surround Manager\",\n"
         << "    media.name = \"Virtual Surround Manager\",\n"
         << "    filter.graph = " << graph << ",\n"
         << "    capture.props = {\n"
         << "        node.name = \"" << capture_node_name << "\"\n"
         << "        media.class = \"Audio/Sink\"\n"
         << "        audio.channels = " << positions.size() << "\n"
         << "        audio.position = [ " << position_list << "]\n"
         << "    },\n"
         << "    playback.props = {\n"
         << "        node.name = \"" << playback_node_name << "\"\n"
         << "        node.passive = true\n"
         << "        audio.channels = 2\n"
         << "        audio.position = [ FL FR ]\n"
         << "    }\n"
         << "}\n";

    result.ok = true;
    result.module_args = args.str();
    return result;
}

} // namespace graph_builder
