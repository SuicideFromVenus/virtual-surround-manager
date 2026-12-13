#include "profile_loader.h"
#include "eq_import.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

namespace {

const QStringList valid_chains = {QStringLiteral("hrir"), QStringLiteral("speakers")};
const QStringList valid_channels = {QStringLiteral("5.1"), QStringLiteral("7.1")};
const QStringList valid_eq_types = {
    QStringLiteral("peaking"),
    QStringLiteral("lowshelf"),
    QStringLiteral("highshelf"),
    QStringLiteral("lowpass"),
    QStringLiteral("highpass"),
    QStringLiteral("notch"),
};

bool parse_profile(const QJsonObject &obj, const QString &id, const QDir &dir, Profile &p, QString &error, QStringList &warnings) {
    p = Profile();
    p.builtin = false;
    p.id = id.toStdString();

    p.name = obj.value(QStringLiteral("name")).toString().toStdString();
    if (p.name.empty()) {
        error = QStringLiteral("missing \"name\"");
        return false;
    }
    p.description = obj.value(QStringLiteral("description")).toString().toStdString();
    p.device_class = obj.value(QStringLiteral("device_class")).toString(QStringLiteral("speakers")).toStdString();

    const QString chain = obj.value(QStringLiteral("chain")).toString();
    if (!valid_chains.contains(chain)) {
        error = QStringLiteral("\"chain\" must be \"hrir\" or \"speakers\"");
        return false;
    }
    p.chain = chain.toStdString();

    const QString channels = obj.value(QStringLiteral("channels")).toString();
    if (!channels.isEmpty() && !valid_channels.contains(channels)) {
        error = QStringLiteral("\"channels\" must be \"5.1\" or \"7.1\"");
        return false;
    }
    p.channels = channels.toStdString();

    p.hrir = obj.value(QStringLiteral("hrir")).toString().toStdString();
    p.highpass_hz = obj.value(QStringLiteral("highpass_hz")).toDouble(0.0);
    p.widening = obj.value(QStringLiteral("widening")).toDouble(1.0);
    p.headroom_db = obj.value(QStringLiteral("headroom_db")).toDouble(0.0);
    p.center_db = obj.value(QStringLiteral("center_db")).toDouble(0.0);
    p.surround_db = obj.value(QStringLiteral("surround_db")).toDouble(0.0);
    p.lfe_db = obj.value(QStringLiteral("lfe_db")).toDouble(0.0);
    p.widening_crossover_hz = obj.value(QStringLiteral("widening_crossover_hz")).toDouble(0.0);
    p.surround_lowpass_hz = obj.value(QStringLiteral("surround_lowpass_hz")).toDouble(0.0);
    p.surround_delay_ms = obj.value(QStringLiteral("surround_delay_ms")).toDouble(0.0);
    p.crosstalk = obj.value(QStringLiteral("crosstalk")).toDouble(0.0);
    p.crosstalk_delay_us = obj.value(QStringLiteral("crosstalk_delay_us")).toDouble(p.crosstalk_delay_us);
    p.ambience = obj.value(QStringLiteral("ambience")).toDouble(0.0);
    p.ambience_decay_ms = obj.value(QStringLiteral("ambience_decay_ms")).toDouble(p.ambience_decay_ms);

    const QJsonArray eq = obj.value(QStringLiteral("eq")).toArray();
    for (const QJsonValue &value : eq) {
        const QJsonObject band = value.toObject();
        EqBand b;
        const QString type = band.value(QStringLiteral("type")).toString(QStringLiteral("peaking"));
        if (!valid_eq_types.contains(type)) {
            error = QStringLiteral("unknown EQ type \"%1\"").arg(type);
            return false;
        }
        b.type = type.toStdString();
        b.freq = band.value(QStringLiteral("freq")).toDouble(1000.0);
        b.q = band.value(QStringLiteral("q")).toDouble(1.0);
        b.gain_db = band.value(QStringLiteral("gain_db")).toDouble(0.0);
        p.eq.push_back(b);
    }

    // Optional Equalizer APO / AutoEq "ParametricEQ.txt" next to the profile, appended after the bands above
    const QString eq_file = obj.value(QStringLiteral("eq_file")).toString();
    if (!eq_file.isEmpty()) {
        if (eq_file != QFileInfo(eq_file).fileName()) {
            error = QStringLiteral("\"eq_file\" must be a file name inside the profiles folder");
            return false;
        }
        QFile file(dir.filePath(eq_file));
        if (!file.open(QIODevice::ReadOnly)) {
            error = QStringLiteral("cannot read \"eq_file\" %1").arg(eq_file);
            return false;
        }

        // A parametric EQ file is a few hundred bytes, never read more than this
        const QByteArray data = file.read(256 * 1024);
        const ParametricEq imported = parse_parametric_eq(std::string(data.constData(), static_cast<size_t>(data.size())));
        for (const std::string &message : imported.warnings)
            warnings << QStringLiteral("Profile %1 (%2): %3").arg(id, eq_file, QString::fromStdString(message));
        p.eq.insert(p.eq.end(), imported.bands.begin(), imported.bands.end());

        if (imported.preamp_db != 0.0) {
            if (p.chain == "speakers")
                p.headroom_db += imported.preamp_db;
            else
                warnings << QStringLiteral("Profile %1: the preamp in %2 is ignored, only the speakers chain applies it.").arg(id, eq_file);
        }
    }
    return true;
}

} // namespace

std::vector<Profile> load_user_profiles(const QString &dir_path, QStringList &warnings) {
    std::vector<Profile> result;

    const QDir dir(dir_path);
    if (!dir.exists())
        return result;

    const QFileInfoList files = dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    for (const QFileInfo &info : files) {
        QFile file(info.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            warnings << QStringLiteral("Could not read profile %1.").arg(info.fileName());
            continue;
        }

        QJsonParseError parse_error;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parse_error);
        if (doc.isNull() || !doc.isObject()) {
            warnings << QStringLiteral("Profile %1 is not valid JSON: %2").arg(info.fileName(), parse_error.errorString());
            continue;
        }

        Profile p;
        QString error;
        if (!parse_profile(doc.object(), info.completeBaseName(), dir, p, error, warnings)) {
            warnings << QStringLiteral("Profile %1 skipped: %2.").arg(info.fileName(), error);
            continue;
        }

        // Out-of-range values still load, they are clamped when the graph is built
        for (const std::string &message : validate_profile(p))
            warnings << QStringLiteral("Profile %1: %2").arg(info.fileName(), QString::fromStdString(message));
        result.push_back(p);
    }
    return result;
}
