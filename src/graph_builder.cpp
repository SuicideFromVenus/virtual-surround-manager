#include "graph_builder.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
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
// downmix (levels, surround treatment) -> widening -> crosstalk cancellation -> high-pass -> EQ -> ambience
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

bool is_surround(const string &pos) {
    return pos == "RL" || pos == "RR" || pos == "SL" || pos == "SR";
}

// Linear gain of the profile's level setting for a channel
double level_gain(const Profile &profile, const string &pos) {
    double db = 0.0;
    if (pos == "FC")
        db = profile.center_db;
    else if (pos == "LFE")
        db = profile.lfe_db;
    else if (is_surround(pos))
        db = profile.surround_db;
    return std::pow(10.0, std::clamp(db, profile_limits::level_db_min, profile_limits::level_db_max) / 20.0);
}

// Adds a biquad after the node "from" and returns the name of the new node
string add_mono_biquad(Graph &g, const string &from, const string &type, const string &name, double freq, double q) {
    g.node("bq_" + type, name, "control = { \"Freq\" = " + num(freq) + " \"Q\" = " + num(q) + " }");
    g.link(from + ":Out", name + ":In");
    return name;
}

// Adds a delay after the node "from" and returns the name of the new node
string add_delay(Graph &g, const string &from, const string &name, double seconds, double max_seconds) {
    g.node("delay", name, "config = { \"max-delay\" = " + num(max_seconds) + " } control = { \"Delay (s)\" = " + num(seconds) + " }");
    g.link(from + ":Out", name + ":In");
    return name;
}

// Writes a stereo float WAV file atomically
bool write_wav_f32_stereo(const string &path, const std::vector<float> &interleaved, uint32_t rate) {
    const uint32_t frames = static_cast<uint32_t>(interleaved.size() / 2);
    const uint32_t data_bytes = frames * 2 * sizeof(float);

    string bytes;
    auto put32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) bytes += static_cast<char>((v >> (8 * i)) & 0xFF); };
    auto put16 = [&](uint16_t v) { for (int i = 0; i < 2; ++i) bytes += static_cast<char>((v >> (8 * i)) & 0xFF); };

    bytes += "RIFF";
    put32(4 + (8 + 16) + (8 + 4) + (8 + data_bytes));
    bytes += "WAVE";
    bytes += "fmt ";
    put32(16);
    put16(3); // IEEE float
    put16(2);
    put32(rate);
    put32(rate * 2 * sizeof(float));
    put16(2 * sizeof(float));
    put16(32);
    bytes += "fact";
    put32(4);
    put32(frames);
    bytes += "data";
    put32(data_bytes);

    for (const float sample : interleaved) {
        uint32_t bits;
        std::memcpy(&bits, &sample, sizeof(bits));
        put32(bits);
    }

    const string temp = path + ".tmp";
    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        if (!file.write(bytes.data(), static_cast<std::streamsize>(bytes.size())))
            return false;
    }
    std::error_code ec;
    std::filesystem::rename(temp, path, ec);
    return !ec;
}

// Makes sure the ambience impulse response exists in dir and returns its path, or an empty string on failure.
// It is a short burst of decaying, darkened noise after a small pre-delay, different for each ear so the tails are
// decorrelated, with unit energy so the "ambience" setting directly sets the reverb level.
string ensure_ambience_ir(const string &dir, double decay_ms) {
    namespace fs = std::filesystem;
    if (dir.empty())
        return {};

    const int decay = static_cast<int>(std::lround(std::clamp(decay_ms, profile_limits::ambience_decay_min, profile_limits::ambience_decay_max)));
    const string path = (fs::path(dir) / ("ambience-" + std::to_string(decay) + "ms-v1.wav")).string();

    std::error_code ec;
    if (fs::exists(path, ec) && fs::file_size(path, ec) > 44)
        return path;
    fs::create_directories(dir, ec);

    constexpr uint32_t rate = 48000;
    constexpr double pi = 3.14159265358979323846;
    const size_t predelay = rate * 12 / 1000;
    const double decay_s = decay / 1000.0;
    const size_t length = predelay + static_cast<size_t>(rate * decay_s * 1.2);

    // Darken above 5 kHz and keep bass out of the tail, a boomy reverb muddies small speakers
    const double lp_coeff = 1.0 - std::exp(-2.0 * pi * 5000.0 / rate);
    const double hp_coeff = 1.0 - std::exp(-2.0 * pi * 200.0 / rate);

    std::vector<float> data(length * 2);
    for (int channel = 0; channel < 2; ++channel) {
        uint32_t state = channel == 0 ? 0x9E3779B9u : 0x85EBCA6Bu;
        double lp = 0.0;
        double hp = 0.0;
        double energy = 0.0;
        std::vector<double> ir(length, 0.0);

        for (size_t i = predelay; i < length; ++i) {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            const double noise = state / 2147483647.5 - 1.0;
            const double envelope = std::exp(-6.9078 * ((i - predelay) / static_cast<double>(rate)) / decay_s); // -60 dB after the decay time
            lp += lp_coeff * (noise * envelope - lp);
            hp += hp_coeff * (lp - hp);
            ir[i] = lp - hp;
            energy += ir[i] * ir[i];
        }

        const double scale = energy > 0.0 ? 1.0 / std::sqrt(energy) : 0.0;
        for (size_t i = 0; i < length; ++i)
            data[i * 2 + channel] = static_cast<float>(ir[i] * scale);
    }

    return write_wav_f32_stereo(path, data, rate) ? path : string();
}

string build_speaker_graph(const Profile &profile, const std::vector<string> &positions, bool is_7_1, const string &ambience_ir) {
    using namespace profile_limits;
    Graph g;
    std::vector<string> inputs;

    const double headroom = std::pow(10.0, std::clamp(profile.headroom_db, headroom_min, headroom_max) / 20.0);

    std::vector<double> gains_l;
    std::vector<double> gains_r;
    for (const string &pos : positions) {
        const DownmixGain gain = downmix_gain(pos, is_7_1);
        const double level = level_gain(profile, pos) * headroom;
        gains_l.push_back(gain.l * level);
        gains_r.push_back(gain.r * level);
    }

    // Surround treatment: darker and slightly later than the front channels
    const double surround_lowpass = profile.surround_lowpass_hz > 0.0 ? std::clamp(profile.surround_lowpass_hz, surround_lowpass_min, surround_lowpass_max) : 0.0;
    const double surround_delay = std::clamp(profile.surround_delay_ms, surround_delay_min, surround_delay_max) / 1000.0;

    // Downmix
    g.node("mixer", "mixL", mixer_gains(gains_l));
    g.node("mixer", "mixR", mixer_gains(gains_r));
    for (size_t i = 0; i < positions.size(); ++i) {
        const string &pos = positions[i];
        const string name = "copy" + pos;
        g.node("copy", name);
        inputs.push_back(name + ":In");

        string tail = name;
        if (is_surround(pos)) {
            if (surround_lowpass > 0.0)
                tail = add_mono_biquad(g, tail, "lowpass", "lp" + pos, surround_lowpass, 0.707);
            if (surround_delay >= 0.0005)
                tail = add_delay(g, tail, "dl" + pos, surround_delay, surround_delay_max / 1000.0);
        }
        g.link(tail + ":Out", "mixL:In " + std::to_string(i + 1));
        g.link(tail + ":Out", "mixR:In " + std::to_string(i + 1));
    }

    Stereo cur = {"mixL", "mixR"};

    // Stereo widening using mid/side: L' = M + w*S, R' = M - w*S, which is L + (w-1)*S and R - (w-1)*S
    const double width = std::clamp(profile.widening, widening_min, widening_max);
    if (std::abs(width - 1.0) > 0.01) {
        const double crossover = profile.widening_crossover_hz > 0.0 ? std::clamp(profile.widening_crossover_hz, widening_crossover_min, widening_crossover_max) : 0.0;
        if (crossover <= 0.0) {
            // Whole spectrum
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
        } else {
            // Only the side signal above the crossover is changed, so bass and the center image stay as they are.
            // The high part is the side signal minus its low-passed copy. A plain high-pass would be out of phase
            // around the crossover and cancel the side signal there.
            g.node("mixer", "side", mixer_gains({0.5, -0.5}));
            g.link(cur.l + ":Out", "side:In 1");
            g.link(cur.r + ":Out", "side:In 2");
            const string low = add_mono_biquad(g, "side", "lowpass", "sidelp", crossover, 0.707);

            const double extra = width - 1.0;
            g.node("mixer", "wideL", mixer_gains({1.0, extra, -extra}));
            g.node("mixer", "wideR", mixer_gains({1.0, -extra, extra}));
            g.link(cur.l + ":Out", "wideL:In 1");
            g.link("side:Out", "wideL:In 2");
            g.link(low + ":Out", "wideL:In 3");
            g.link(cur.r + ":Out", "wideR:In 1");
            g.link("side:Out", "wideR:In 2");
            g.link(low + ":Out", "wideR:In 3");
        }
        cur = {"wideL", "wideR"};
    }

    // Crosstalk cancellation: each speaker also plays the opposite channel, inverted and delayed by the extra
    // travel time to the far ear. It is band-limited because it only works where the head shadow is small
    // enough for the delay to line up (mid frequencies) and would only color the sound elsewhere.
    const double crosstalk = std::clamp(profile.crosstalk, crosstalk_min, crosstalk_max);
    if (crosstalk > 0.01) {
        const double delay = std::clamp(profile.crosstalk_delay_us, crosstalk_delay_min, crosstalk_delay_max) / 1.0e6;
        const auto opposite_path = [&](const string &from, const string &tag) {
            string tail = add_mono_biquad(g, from, "highpass", "xhp" + tag, 250.0, 0.707);
            tail = add_mono_biquad(g, tail, "lowpass", "xlp" + tag, 5000.0, 0.707);
            return add_delay(g, tail, "xdl" + tag, delay, 0.001);
        };
        const string into_l = opposite_path(cur.r, "L");
        const string into_r = opposite_path(cur.l, "R");

        g.node("mixer", "xtL", mixer_gains({1.0, -crosstalk}));
        g.node("mixer", "xtR", mixer_gains({1.0, -crosstalk}));
        g.link(cur.l + ":Out", "xtL:In 1");
        g.link(into_l + ":Out", "xtL:In 2");
        g.link(cur.r + ":Out", "xtR:In 1");
        g.link(into_r + ":Out", "xtR:In 2");
        cur = {"xtL", "xtR"};
    }

    // 4th order Butterworth high-pass as two cascaded biquads
    if (profile.highpass_hz > 0.0) {
        const double freq = std::clamp(profile.highpass_hz, highpass_min, highpass_max);
        add_biquad(g, cur, "highpass", "hp0", freq, 0.5412, 0.0);
        add_biquad(g, cur, "highpass", "hp1", freq, 1.3066, 0.0);
    }

    add_eq(g, cur, profile);

    // Room ambience: decorrelated reverb tails mixed in last, after all corrections
    const double ambience = std::clamp(profile.ambience, ambience_min, ambience_max);
    if (ambience > 0.001 && !ambience_ir.empty()) {
        g.node("convolver", "ambConvL", convolver(ambience_ir, 0));
        g.node("convolver", "ambConvR", convolver(ambience_ir, 1));
        g.link(cur.l + ":Out", "ambConvL:In");
        g.link(cur.r + ":Out", "ambConvR:In");

        const double wet = ambience * 0.5;
        g.node("mixer", "ambL", mixer_gains({1.0, wet}));
        g.node("mixer", "ambR", mixer_gains({1.0, wet}));
        g.link(cur.l + ":Out", "ambL:In 1");
        g.link("ambConvL:Out", "ambL:In 2");
        g.link(cur.r + ":Out", "ambR:In 1");
        g.link("ambConvR:Out", "ambR:In 2");
        cur = {"ambL", "ambR"};
    }

    return g.str(inputs, {cur.l + ":Out", cur.r + ":Out"});
}

} // namespace

Result build(const Profile &profile,
             const string &hrir_path,
             const string &channels,
             const string &capture_node_name,
             const string &playback_node_name,
             const string &generated_dir) {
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
        // A failure to write the impulse response only leaves the ambience out
        const string ambience_ir = profile.ambience > 0.001 ? ensure_ambience_ir(generated_dir, profile.ambience_decay_ms) : string();
        graph = build_speaker_graph(profile, positions, is_7_1, ambience_ir);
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
