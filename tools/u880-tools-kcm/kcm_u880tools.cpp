// SPDX-License-Identifier: GPL-2.0-or-later
#include "kcm_u880tools.h"

#include <KPluginFactory>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <QVariantMap>

namespace {

QString readSysfsText(const QString &path, const QString &fallback = QString())
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return fallback;
    }
    return QString::fromUtf8(file.readAll()).trimmed();
}

int readSysfsInt(const QString &path, int fallback = 0)
{
    bool ok = false;
    const int val = readSysfsText(path).toInt(&ok);
    return ok ? val : fallback;
}

QString expandTildePath(const QString &raw)
{
    QString p = raw.trimmed();
    p.remove(QLatin1Char('\n'));
    p.remove(QLatin1Char('\r'));
    if (p == QLatin1String("~")) {
        return QDir::homePath();
    }
    if (p.startsWith(QLatin1String("~/"))) {
        return QDir::homePath() + QLatin1Char('/') + p.mid(2);
    }
    return p;
}

QString escapeSystemdEnvValue(const QString &raw)
{
    QString clean = raw;
    clean.remove(QLatin1Char('\n'));
    clean.remove(QLatin1Char('\r'));
    if (clean.isEmpty()) {
        return QStringLiteral("\"\"");
    }
    bool needsQuote = false;
    for (const QChar ch : clean) {
        if (ch.isSpace() || ch == QLatin1Char('"') || ch == QLatin1Char('\\') ||
            ch == QLatin1Char('\'') || ch == QLatin1Char('#') || ch == QLatin1Char(';')) {
            needsQuote = true;
            break;
        }
    }
    if (!needsQuote) {
        return clean;
    }
    clean.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    clean.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QLatin1Char('"') + clean + QLatin1Char('"');
}

QString unescapeSystemdEnvValue(const QString &raw)
{
    QString v = raw.trimmed();
    if (v.size() >= 2 && v.startsWith(QLatin1Char('"')) && v.endsWith(QLatin1Char('"'))) {
        v = v.mid(1, v.size() - 2);
        QString out;
        out.reserve(v.size());
        for (int i = 0; i < v.size(); ++i) {
            if (v.at(i) == QLatin1Char('\\') && i + 1 < v.size()) {
                ++i;
            }
            out.append(v.at(i));
        }
        return out;
    }
    if (v.size() >= 2 && v.startsWith(QLatin1Char('\'')) && v.endsWith(QLatin1Char('\''))) {
        return v.mid(1, v.size() - 2);
    }
    return v;
}

bool hasModelOverrideFlag(const QString &extraArgs)
{
    static const QRegularExpression re(
        QStringLiteral("(?:^|\\s)(?:-m|--model|-hf|-hfr|--hf-repo|--models-dir)(?:=|\\s|$)"));
    return re.match(extraArgs).hasMatch();
}

QString pickChoice(const QString &val, const QStringList &allowed, const QString &fallback)
{
    const QString cleaned = val.trimmed().toLower();
    return allowed.contains(cleaned) ? cleaned : fallback;
}

} // namespace

KcmU880Tools::KcmU880Tools(QObject *parent, const KPluginMetaData &metaData)
    : KQuickConfigModule(parent, metaData)
    , m_llmModelsDir(QDir::homePath() + QStringLiteral("/models"))
{
    consumeInitialTab(&m_initialTab, &m_initialSubTab);
    m_flashMaxBrightness = qMax(1, readSysfsInt(QStringLiteral("/sys/class/leds/white:flash/max_brightness"), 255));
    setButtons(KQuickConfigModule::NoAdditionalButton);
    refreshBattery();
    refreshPlugConfig();
    refreshPerf();
    refreshDisplaySensors();
    refreshAudio();
    refreshHardware();
    refreshNpu();
    refreshServices();
    refreshCompat();
    refreshDsp();

    const QString stateDir = qEnvironmentVariable(
        "XDG_STATE_HOME", QDir::homePath() + QStringLiteral("/.local/state"));
    const QString stateFile = stateDir + QStringLiteral("/u880-sound-mode");
    const QString presetsDir = dspPresetsDir();
    QDir().mkpath(stateDir);
    QDir().mkpath(presetsDir);
    if (!QFile::exists(stateFile)) {
        QFile f(stateFile);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            f.write("Off\n");
        }
    }
    m_dspWatcher.addPath(stateFile);
    m_dspWatcher.addPath(presetsDir);
    auto onDspFsChanged = [this, stateFile]() {
        if (QFile::exists(stateFile) && !m_dspWatcher.files().contains(stateFile)) {
            m_dspWatcher.addPath(stateFile);
        }
        if (!m_dspBusy) {
            refreshDsp();
        }
    };
    connect(&m_dspWatcher, &QFileSystemWatcher::fileChanged, this, onDspFsChanged);
    connect(&m_dspWatcher, &QFileSystemWatcher::directoryChanged, this, onDspFsChanged);
}

void KcmU880Tools::consumeInitialTab(int *mainTab, int *subTab)
{
    *mainTab = 0;
    *subTab = 0;
    const QString runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR", QStringLiteral("/tmp"));
    const QString hintPath = runtimeDir + QStringLiteral("/u880-tools-tab");
    QFile file(hintPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }
    const QString val = QString::fromUtf8(file.readAll()).trimmed().toLower();
    file.close();
    file.remove();

    if (val == QLatin1String("bypass") || val == QLatin1String("charge") || val == QLatin1String("power")) {
        *mainTab = 0; *subTab = 0;
    } else if (val == QLatin1String("perf") || val == QLatin1String("thermal")) {
        *mainTab = 0; *subTab = 1;
    } else if (val == QLatin1String("display") || val == QLatin1String("refresh")) {
        *mainTab = 1; *subTab = 0;
    } else if (val == QLatin1String("sensors") || val == QLatin1String("gyro") || val == QLatin1String("lid")) {
        *mainTab = 1; *subTab = 1;
    } else if (val == QLatin1String("a2dp") || val == QLatin1String("audio")) {
        *mainTab = 2; *subTab = 0;
    } else if (val == QLatin1String("auracast")) {
        *mainTab = 2; *subTab = 1;
    } else if (val == QLatin1String("speakers")) {
        *mainTab = 2; *subTab = 2;
    } else if (val == QLatin1String("sound") || val == QLatin1String("dsp") || val == QLatin1String("eq")) {
        *mainTab = 3; *subTab = 0;
    } else if (val == QLatin1String("hardware") || val == QLatin1String("torch") || val == QLatin1String("haptics")) {
        *mainTab = 4; *subTab = 0;
    } else if (val == QLatin1String("usbc") || val == QLatin1String("system")) {
        *mainTab = 4; *subTab = 1;
    } else if (val == QLatin1String("npu") || val == QLatin1String("llm") || val == QLatin1String("ai")) {
        *mainTab = 5; *subTab = 0;
    } else if (val == QLatin1String("droidloom") || val == QLatin1String("waydroid") || val == QLatin1String("android")) {
        *mainTab = 5; *subTab = 1;
    } else if (val == QLatin1String("services")) {
        *mainTab = 5; *subTab = 2;
    }
}

QString KcmU880Tools::plugConfigFilePath()
{
    const QString cfgHome = qEnvironmentVariable(
        "XDG_CONFIG_HOME",
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
    return cfgHome + QStringLiteral("/u880/plug-automation.json");
}

QString KcmU880Tools::wireplumberConfDir()
{
    const QString cfgHome = qEnvironmentVariable(
        "XDG_CONFIG_HOME",
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
    return cfgHome + QStringLiteral("/wireplumber/wireplumber.conf.d");
}

QString KcmU880Tools::llmEnvFilePath()
{
    const QString cfgHome = qEnvironmentVariable(
        "XDG_CONFIG_HOME",
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
    return cfgHome + QStringLiteral("/u880/llm-server.env");
}

void KcmU880Tools::refreshBattery()
{
    const QString batDir = QStringLiteral("/sys/class/power_supply/qcom-battmgr-bat/");
    const QString usbDir = QStringLiteral("/sys/class/power_supply/qcom-battmgr-usb/");

    const QString behaviour = readSysfsText(batDir + QStringLiteral("charge_behaviour"));
    m_bypassOn = behaviour.contains(QLatin1String("[inhibit-charge]"));

    const QString cap = readSysfsText(batDir + QStringLiteral("capacity"), QStringLiteral("?"));
    const QString status = readSysfsText(batDir + QStringLiteral("status"), QStringLiteral("Unknown"));
    const double batCurrMa = readSysfsInt(batDir + QStringLiteral("current_now"), 0) / 1000.0;
    m_chargeLimit = readSysfsInt(batDir + QStringLiteral("charge_control_end_threshold"), 100);

    m_batteryText = QStringLiteral("%1% (%2) · %3 mA")
                        .arg(cap, status, QString::number(batCurrMa, 'f', 0));
    if (batCurrMa > 0) {
        m_batteryText = QStringLiteral("%1% (%2) · +%3 mA")
                            .arg(cap, status, QString::number(batCurrMa, 'f', 0));
    }

    const int usbOnline = readSysfsInt(usbDir + QStringLiteral("online"), 0);
    if (usbOnline) {
        const double usbVolt = readSysfsInt(usbDir + QStringLiteral("voltage_now"), 0) / 1000000.0;
        const double usbCurrMa = readSysfsInt(usbDir + QStringLiteral("current_now"), 0) / 1000.0;
        const QString usbTypeRaw = readSysfsText(usbDir + QStringLiteral("usb_type"), QStringLiteral("Unknown"));
        QString usbType = QStringLiteral("Unknown");
        const QRegularExpression re(QStringLiteral("\\[([^\\]]+)\\]"));
        const QRegularExpressionMatch match = re.match(usbTypeRaw);
        if (match.hasMatch()) {
            usbType = match.captured(1);
        }
        m_usbText = QStringLiteral("Online (%1) · %2 V · %3 mA")
                        .arg(usbType, QString::number(usbVolt, 'f', 2), QString::number(usbCurrMa, 'f', 0));
    } else {
        m_usbText = QStringLiteral("Unplugged");
    }

    Q_EMIT batteryChanged();
}

void KcmU880Tools::setBypass(bool enable)
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/local/bin/u880-charge-bypass"),
               {enable ? QStringLiteral("on") : QStringLiteral("off")});
    if (!proc.waitForFinished(5000) || proc.exitCode() != 0) {
        const QString err = QString::fromUtf8(proc.readAllStandardError() + proc.readAllStandardOutput()).trimmed();
        m_bypassError = err.isEmpty() ? QStringLiteral("Failed to toggle charge bypass.") : err;
    } else {
        m_bypassError.clear();
    }
    Q_EMIT bypassErrorChanged();
    refreshBattery();
}

void KcmU880Tools::setChargeLimit(int pct)
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/local/bin/u880-charge-bypass"),
               {QStringLiteral("limit"), QString::number(pct)});
    if (!proc.waitForFinished(5000) || proc.exitCode() != 0) {
        const QString err = QString::fromUtf8(proc.readAllStandardError() + proc.readAllStandardOutput()).trimmed();
        m_bypassError = err.isEmpty() ? QStringLiteral("Failed to set charge limit.") : err;
    } else {
        m_bypassError.clear();
    }
    Q_EMIT bypassErrorChanged();
    refreshBattery();
}

void KcmU880Tools::refreshAudio()
{
    const QString confDir = wireplumberConfDir();
    m_a2dpOn = QFile::exists(confDir + QStringLiteral("/98-u880-bt-audio-send.conf"));
    m_auracastOn = QFile::exists(confDir + QStringLiteral("/99-u880-auracast.conf"));
    Q_EMIT audioChanged();

    auto *wpProc = new QProcess(this);
    connect(wpProc, &QProcess::finished, this, [this, wpProc](int exitCode, QProcess::ExitStatus) {
        if (exitCode == 0) {
            const QString out = QString::fromUtf8(wpProc->readAllStandardOutput());
            bool inSinks = false;
            QString sinkFound;
            for (const QString &line : out.split(QLatin1Char('\n'))) {
                if (line.contains(QLatin1String("Sinks:"))) {
                    inSinks = true;
                    continue;
                }
                if (inSinks) {
                    if (line.contains(QLatin1String("Sources:")) || line.trimmed().isEmpty()) {
                        break;
                    }
                    const int star = line.indexOf(QLatin1Char('*'));
                    if (star >= 0) {
                        sinkFound = line.mid(star + 1).trimmed();
                        break;
                    }
                }
            }
            m_activeSink = sinkFound.isEmpty() ? QStringLiteral("(none)") : sinkFound;
        } else {
            m_activeSink = QStringLiteral("(unavailable)");
        }
        Q_EMIT audioChanged();
        wpProc->deleteLater();
    });
    wpProc->start(QStringLiteral("wpctl"), {QStringLiteral("status")});

    auto *btProc = new QProcess(this);
    connect(btProc, &QProcess::finished, this, [this, btProc](int exitCode, QProcess::ExitStatus) {
        QVariantList targets;
        if (exitCode == 0) {
            const QString out = QString::fromUtf8(btProc->readAllStandardOutput());
            for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QStringList parts = line.split(QLatin1Char('\t'));
                if (parts.size() >= 4) {
                    const QString mac = parts.at(0);
                    const QString name = parts.at(1);
                    const QString conn = (parts.at(3) == QLatin1String("yes"))
                        ? QStringLiteral(" [Connected]")
                        : QString();
                    QVariantMap entry;
                    entry.insert(QStringLiteral("mac"), mac);
                    entry.insert(QStringLiteral("label"), QStringLiteral("%1 (%2)%3").arg(name, mac, conn));
                    targets.append(entry);
                }
            }
        }
        if (targets.isEmpty()) {
            QVariantMap entry;
            entry.insert(QStringLiteral("mac"), QString());
            entry.insert(QStringLiteral("label"), QStringLiteral("(None — toggle mode only)"));
            targets.append(entry);
        }
        m_a2dpTargets = targets;
        Q_EMIT audioChanged();
        QString defaultMac;
        for (const QVariant &v : targets) {
            const QVariantMap m = v.toMap();
            const QString mac = m.value(QStringLiteral("mac")).toString();
            const QString lbl = m.value(QStringLiteral("label")).toString();
            if (!mac.isEmpty() && lbl.contains(QLatin1String("[Connected]"))) {
                defaultMac = mac;
                break;
            }
            if (defaultMac.isEmpty() && !mac.isEmpty()) {
                defaultMac = mac;
            }
        }
        refreshA2dpCodecs(defaultMac);
        btProc->deleteLater();
    });
    btProc->start(QStringLiteral("/usr/local/bin/u880-bt-audio-send"), {QStringLiteral("list-targets")});
}

void KcmU880Tools::runAudioAction(const QStringList &args, bool isA2dp)
{
    if ((isA2dp && m_a2dpBusy) || (!isA2dp && m_auracastBusy)) {
        return;
    }
    if (isA2dp) {
        m_a2dpBusy = true;
        m_a2dpError.clear();
        Q_EMIT a2dpBusyChanged();
        Q_EMIT a2dpErrorChanged();
    } else {
        m_auracastBusy = true;
        m_auracastError.clear();
        Q_EMIT auracastBusyChanged();
        Q_EMIT auracastErrorChanged();
    }

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc, isA2dp](int exitCode, QProcess::ExitStatus) {
        const QString err = QString::fromUtf8(proc->readAllStandardError() + proc->readAllStandardOutput()).trimmed();
        if (isA2dp) {
            m_a2dpBusy = false;
            m_a2dpError = (exitCode == 0) ? QString() : (err.isEmpty() ? QStringLiteral("Command failed.") : err);
            Q_EMIT a2dpBusyChanged();
            Q_EMIT a2dpErrorChanged();
        } else {
            m_auracastBusy = false;
            m_auracastError = (exitCode == 0) ? QString() : (err.isEmpty() ? QStringLiteral("Command failed.") : err);
            Q_EMIT auracastBusyChanged();
            Q_EMIT auracastErrorChanged();
        }
        refreshAudio();
        proc->deleteLater();
    });

    const QString exe = isA2dp
        ? QStringLiteral("/usr/local/bin/u880-bt-audio-send")
        : QStringLiteral("/usr/local/bin/u880-auracast");
    proc->start(exe, args);
}

void KcmU880Tools::setA2dp(bool enable, const QString &mac, bool autoConnect)
{
    QStringList args{enable ? QStringLiteral("start") : QStringLiteral("stop")};
    if (autoConnect && !mac.isEmpty()) {
        args << QStringLiteral("--device") << mac;
    }
    runAudioAction(args, true);
}

void KcmU880Tools::reconnectA2dp(const QString &mac)
{
    if (!mac.isEmpty()) {
        runAudioAction({QStringLiteral("reconnect"), mac}, true);
    }
}

void KcmU880Tools::refreshA2dpCodecs(const QString &mac)
{
    const QString cleanMac = mac.trimmed();
    if (cleanMac.isEmpty()) {
        m_a2dpCodecs.clear();
        m_a2dpActiveCodec.clear();
        Q_EMIT audioChanged();
        return;
    }

    QString cardName = QStringLiteral("bluez_card.") + cleanMac;
    cardName.replace(QLatin1Char(':'), QLatin1Char('_'));

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc, cardName](int exitCode, QProcess::ExitStatus) {
        QVariantList codecs;
        QString activeProfile;
        if (exitCode == 0) {
            const QString out = QString::fromUtf8(proc->readAllStandardOutput());
            bool inCard = false;
            bool inProfiles = false;
            static const QRegularExpression profRe(
                QStringLiteral("^\\s+(a2dp-sink[^:]*):\\s+(.+?)\\s+\\(sinks:.*available:\\s+yes\\)"));
            static const QRegularExpression codecRe(QStringLiteral("codec\\s+([^\\)]+)\\)"));

            for (const QString &line : out.split(QLatin1Char('\n'))) {
                const QString trimmed = line.trimmed();
                if (trimmed.startsWith(QLatin1String("Name: "))) {
                    inCard = (trimmed.mid(6).trimmed() == cardName);
                    inProfiles = false;
                    continue;
                }
                if (!inCard) {
                    continue;
                }
                if (trimmed == QLatin1String("Profiles:")) {
                    inProfiles = true;
                    continue;
                }
                if (trimmed.startsWith(QLatin1String("Active Profile:"))) {
                    inProfiles = false;
                    activeProfile = trimmed.mid(15).trimmed();
                    break;
                }
                if (inProfiles) {
                    const QRegularExpressionMatch m = profRe.match(line);
                    if (m.hasMatch()) {
                        const QString prof = m.captured(1).trimmed();
                        const QString desc = m.captured(2).trimmed();
                        QString label = desc;
                        const QRegularExpressionMatch cm = codecRe.match(desc);
                        if (cm.hasMatch()) {
                            label = cm.captured(1).trimmed();
                        }
                        QVariantMap entry;
                        entry.insert(QStringLiteral("profile"), prof);
                        entry.insert(QStringLiteral("label"), label);
                        codecs.append(entry);
                    }
                }
            }
        }
        m_a2dpCodecs = codecs;
        m_a2dpActiveCodec = activeProfile;
        Q_EMIT audioChanged();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("pactl"), {QStringLiteral("list"), QStringLiteral("cards")});
}

void KcmU880Tools::setA2dpCodec(const QString &mac, const QString &profile)
{
    const QString cleanMac = mac.trimmed();
    const QString cleanProf = profile.trimmed();
    if (cleanMac.isEmpty() || cleanProf.isEmpty() || m_a2dpBusy) {
        return;
    }

    QString cardName = QStringLiteral("bluez_card.") + cleanMac;
    cardName.replace(QLatin1Char(':'), QLatin1Char('_'));

    m_a2dpBusy = true;
    m_a2dpError.clear();
    Q_EMIT a2dpBusyChanged();
    Q_EMIT a2dpErrorChanged();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc, cleanMac](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        m_a2dpBusy = false;
        if (exitCode != 0) {
            m_a2dpError = out.isEmpty() ? QStringLiteral("Failed to switch Bluetooth codec.") : out;
            Q_EMIT a2dpErrorChanged();
        }
        Q_EMIT a2dpBusyChanged();
        refreshA2dpCodecs(cleanMac);
        proc->deleteLater();
    });
    proc->start(QStringLiteral("pactl"), {QStringLiteral("set-card-profile"), cardName, cleanProf});
}

void KcmU880Tools::setAuracast(bool enable, const QString &name, const QString &preset, const QString &code)
{
    if (!enable) {
        runAudioAction({QStringLiteral("stop")}, false);
        return;
    }
    const QString streamName = name.trimmed().isEmpty() ? QStringLiteral("U880 Auracast") : name.trimmed();
    QStringList args{
        QStringLiteral("start"),
        QStringLiteral("--name"), streamName,
        QStringLiteral("--preset"), preset.isEmpty() ? QStringLiteral("48_2_1") : preset,
    };
    if (!code.trimmed().isEmpty()) {
        args << QStringLiteral("--code") << code.trimmed();
    }
    runAudioAction(args, false);
}

void KcmU880Tools::updateModelsList(const QString &dirPath, const QString &preferredModel)
{
    const QString cleanDir = expandTildePath(dirPath);
    m_llmModelsDir = cleanDir.isEmpty() ? (QDir::homePath() + QStringLiteral("/models")) : cleanDir;

    QVariantList models;
    const QDir modelsDir(m_llmModelsDir);
    if (modelsDir.exists()) {
        const QFileInfoList entries = modelsDir.entryInfoList(
            {QStringLiteral("*.gguf")}, QDir::Files, QDir::Name);
        for (const QFileInfo &info : entries) {
            const double sizeGiB = static_cast<double>(info.size()) / (1024.0 * 1024.0 * 1024.0);
            QVariantMap entry;
            entry.insert(QStringLiteral("path"), info.absoluteFilePath());
            entry.insert(QStringLiteral("label"),
                         QStringLiteral("%1 (%2 GiB)").arg(info.fileName(), QString::number(sizeGiB, 'f', 1)));
            models.append(entry);
        }
    }
    m_npuModels = models;

    QString selected = expandTildePath(preferredModel);
    if (!selected.isEmpty() && !QFileInfo::exists(selected)) {
        selected.clear();
    }
    if (selected.isEmpty() && !models.isEmpty()) {
        selected = models.first().toMap().value(QStringLiteral("path")).toString();
    }
    m_llmServerModel = selected;
}

void KcmU880Tools::scanModelsDir(const QString &dir)
{
    updateModelsList(dir, m_llmServerModel);
    Q_EMIT npuChanged();
}

void KcmU880Tools::refreshNpu()
{
    const QString cdspState = readSysfsText(
        QStringLiteral("/sys/class/remoteproc/remoteproc2/state"), QStringLiteral("unknown"));
    const bool cdspRunning = (cdspState == QLatin1String("running"));
    const bool devExists = QFileInfo::exists(QStringLiteral("/dev/fastrpc-cdsp"));

    QString envModelsDir = QDir::homePath() + QStringLiteral("/models");
    QString envModel;
    int envCtx = 4096;
    int envPort = 8080;
    bool envLazyLoad = false;
    int envIdleSec = 0;
    QString envReasoning = QStringLiteral("auto");
    QString envFlashAttn = QStringLiteral("on");
    QString envKvCache = QStringLiteral("f16");
    int envParallel = 1;
    bool envLan = false;
    bool envWebUi = true;
    bool envJinja = true;
    QString envHfToken;
    QString envExtraArgs;

    QFile envFile(llmEnvFilePath());
    if (envFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString content = QString::fromUtf8(envFile.readAll());
        for (const QString &rawLine : content.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QString line = rawLine.trimmed();
            if (line.startsWith(QLatin1Char('#'))) {
                continue;
            }
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0) {
                continue;
            }
            const QString key = line.left(eq).trimmed();
            const QString val = unescapeSystemdEnvValue(line.mid(eq + 1));

            if (key == QLatin1String("U880_LLM_MODELS_DIR")) {
                const QString expanded = expandTildePath(val);
                if (!expanded.isEmpty()) {
                    envModelsDir = expanded;
                }
            } else if (key == QLatin1String("U880_LLM_MODEL")) {
                envModel = expandTildePath(val);
            } else if (key == QLatin1String("U880_LLM_CTX")) {
                bool ok = false;
                const int parsed = val.toInt(&ok);
                if (ok && parsed >= 512 && parsed <= 131072) {
                    envCtx = parsed;
                }
            } else if (key == QLatin1String("U880_LLM_PORT")) {
                bool ok = false;
                const int parsed = val.toInt(&ok);
                if (ok && parsed >= 1024 && parsed <= 65535) {
                    envPort = parsed;
                }
            } else if (key == QLatin1String("U880_LLM_LAZY_LOAD")) {
                envLazyLoad = (val == QLatin1String("1") || val.toLower() == QLatin1String("true"));
            } else if (key == QLatin1String("U880_LLM_IDLE_SEC")) {
                bool ok = false;
                const int parsed = val.toInt(&ok);
                if (ok && parsed >= 0 && parsed <= 86400) {
                    envIdleSec = parsed;
                }
            } else if (key == QLatin1String("U880_LLM_REASONING")) {
                envReasoning = pickChoice(val, {QStringLiteral("auto"), QStringLiteral("on"), QStringLiteral("off")}, QStringLiteral("auto"));
            } else if (key == QLatin1String("U880_LLM_FLASH_ATTN")) {
                envFlashAttn = pickChoice(val, {QStringLiteral("on"), QStringLiteral("auto"), QStringLiteral("off")}, QStringLiteral("on"));
            } else if (key == QLatin1String("U880_LLM_KV_CACHE")) {
                envKvCache = pickChoice(val, {QStringLiteral("f16"), QStringLiteral("q8_0"), QStringLiteral("q4_0")}, QStringLiteral("f16"));
            } else if (key == QLatin1String("U880_LLM_PARALLEL")) {
                bool ok = false;
                const int parsed = val.toInt(&ok);
                if (ok && parsed >= 1 && parsed <= 16) {
                    envParallel = parsed;
                }
            } else if (key == QLatin1String("U880_LLM_LAN")) {
                envLan = (val == QLatin1String("1") || val.toLower() == QLatin1String("true"));
            } else if (key == QLatin1String("U880_LLM_WEBUI")) {
                envWebUi = (val != QLatin1String("0") && val.toLower() != QLatin1String("false"));
            } else if (key == QLatin1String("U880_LLM_JINJA")) {
                envJinja = (val != QLatin1String("0") && val.toLower() != QLatin1String("false"));
            } else if (key == QLatin1String("HF_TOKEN")) {
                envHfToken = val;
            } else if (key == QLatin1String("U880_LLM_EXTRA_ARGS")) {
                envExtraArgs = val;
            }
        }
    }

    updateModelsList(envModelsDir, envModel);
    m_llmServerCtx = envCtx;
    m_llmServerPort = envPort;
    m_llmLazyLoad = envLazyLoad;
    m_llmIdleSeconds = envIdleSec;
    m_llmReasoning = envReasoning;
    m_llmFlashAttn = envFlashAttn;
    m_llmKvCache = envKvCache;
    m_llmParallel = envParallel;
    m_llmLanAccess = envLan;
    m_llmWebUi = envWebUi;
    m_llmJinja = envJinja;
    m_llmHfToken = envHfToken;
    m_llmExtraArgs = envExtraArgs;
    Q_EMIT npuChanged();

    auto *cdspProc = new QProcess(this);
    connect(cdspProc, &QProcess::finished, this, [this, cdspProc, cdspRunning, cdspState, devExists](int exitCode, QProcess::ExitStatus) {
        const QString daemonState = QString::fromUtf8(cdspProc->readAllStandardOutput()).trimmed();
        const bool cdsprpcdActive = (exitCode == 0 && daemonState == QLatin1String("active"));
        m_npuReady = cdspRunning && devExists && cdsprpcdActive;
        if (m_npuReady) {
            m_npuStatusText = QStringLiteral("Hexagon V73 (HTP0) · CDSP running · cdsprpcd active");
        } else {
            const QString devText = devExists ? QStringLiteral("dev present") : QStringLiteral("/dev/fastrpc-cdsp missing");
            const QString daemonText = cdsprpcdActive
                ? QStringLiteral("cdsprpcd active")
                : QStringLiteral("cdsprpcd %1").arg(daemonState.isEmpty() ? QStringLiteral("inactive") : daemonState);
            m_npuStatusText = QStringLiteral("Unavailable · CDSP %1 · %2 · %3")
                                  .arg(cdspState, devText, daemonText);
        }
        Q_EMIT npuChanged();
        cdspProc->deleteLater();
    });
    cdspProc->start(QStringLiteral("systemctl"), {QStringLiteral("is-active"), QStringLiteral("cdsprpcd.service")});

    auto *srvProc = new QProcess(this);
    connect(srvProc, &QProcess::finished, this, [this, srvProc](int exitCode, QProcess::ExitStatus) {
        const QString state = QString::fromUtf8(srvProc->readAllStandardOutput()).trimmed();
        m_llmServerOn = (exitCode == 0 && state == QLatin1String("active"));
        Q_EMIT npuChanged();
        srvProc->deleteLater();
    });
    srvProc->start(QStringLiteral("systemctl"),
                   {QStringLiteral("--user"), QStringLiteral("is-active"), QStringLiteral("u880-llm-server.service")});

    auto *bootProc = new QProcess(this);
    connect(bootProc, &QProcess::finished, this, [this, bootProc](int exitCode, QProcess::ExitStatus) {
        const QString state = QString::fromUtf8(bootProc->readAllStandardOutput()).trimmed();
        m_llmStartOnBoot = (exitCode == 0 && state == QLatin1String("enabled"));
        Q_EMIT npuChanged();
        bootProc->deleteLater();
    });
    bootProc->start(QStringLiteral("systemctl"),
                    {QStringLiteral("--user"), QStringLiteral("is-enabled"), QStringLiteral("u880-llm-server.service")});
}

bool KcmU880Tools::writeLlmEnvConfig(const QVariantMap &cfg, bool requireModelIfEager, int *outPort, QString *errOut)
{
    QString modelsDir = expandTildePath(cfg.value(QStringLiteral("modelsDir"), m_llmModelsDir).toString());
    if (modelsDir.isEmpty()) {
        modelsDir = QDir::homePath() + QStringLiteral("/models");
    }

    QString modelPath = expandTildePath(cfg.value(QStringLiteral("modelPath"), m_llmServerModel).toString());
    const bool lazyLoad = cfg.value(QStringLiteral("lazyLoad"), m_llmLazyLoad).toBool();

    const int rawIdle = cfg.value(QStringLiteral("idleSeconds"), m_llmIdleSeconds).toInt();
    const int idleSec = (rawIdle > 0 && rawIdle <= 86400) ? rawIdle : 0;

    const int rawCtx = cfg.value(QStringLiteral("ctx"), m_llmServerCtx).toInt();
    const int cleanCtx = (rawCtx >= 512 && rawCtx <= 131072) ? rawCtx : 4096;

    const int rawPort = cfg.value(QStringLiteral("port"), m_llmServerPort).toInt();
    const int cleanPort = (rawPort >= 1024 && rawPort <= 65535) ? rawPort : 8080;

    const QString reasoning = pickChoice(
        cfg.value(QStringLiteral("reasoning"), m_llmReasoning).toString(),
        {QStringLiteral("auto"), QStringLiteral("on"), QStringLiteral("off")},
        QStringLiteral("auto"));

    const QString flashAttn = pickChoice(
        cfg.value(QStringLiteral("flashAttn"), m_llmFlashAttn).toString(),
        {QStringLiteral("on"), QStringLiteral("auto"), QStringLiteral("off")},
        QStringLiteral("on"));

    const QString kvCache = pickChoice(
        cfg.value(QStringLiteral("kvCache"), m_llmKvCache).toString(),
        {QStringLiteral("f16"), QStringLiteral("q8_0"), QStringLiteral("q4_0")},
        QStringLiteral("f16"));

    const int rawParallel = cfg.value(QStringLiteral("parallel"), m_llmParallel).toInt();
    const int cleanParallel = (rawParallel >= 1 && rawParallel <= 16) ? rawParallel : 1;

    const bool lanAccess = cfg.value(QStringLiteral("lanAccess"), m_llmLanAccess).toBool();
    const bool webUi = cfg.value(QStringLiteral("webUi"), m_llmWebUi).toBool();
    const bool jinja = cfg.value(QStringLiteral("jinja"), m_llmJinja).toBool();

    QString hfToken = cfg.value(QStringLiteral("hfToken"), m_llmHfToken).toString().trimmed();
    hfToken.remove(QLatin1Char('\n'));
    hfToken.remove(QLatin1Char('\r'));

    QString extraArgs = cfg.value(QStringLiteral("extraArgs"), m_llmExtraArgs).toString().trimmed();
    extraArgs.remove(QLatin1Char('\n'));
    extraArgs.remove(QLatin1Char('\r'));

    if (requireModelIfEager && !lazyLoad && !hasModelOverrideFlag(extraArgs)) {
        if (modelPath.isEmpty() || !QFileInfo::exists(modelPath)) {
            if (errOut) {
                *errOut = QStringLiteral("No GGUF model selected or file is missing (enable On-Demand mode or pass -hf in Extra CLI Flags).");
            }
            return false;
        }
    }

    const QString envPath = llmEnvFilePath();
    QDir().mkpath(QFileInfo(envPath).absolutePath());
    QFile envFile(envPath);
    if (!envFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errOut) {
            *errOut = QStringLiteral("Failed to write %1").arg(envPath);
        }
        return false;
    }
    envFile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    QString payload;
    payload += QStringLiteral("U880_LLM_MODELS_DIR=%1\n").arg(escapeSystemdEnvValue(modelsDir));
    if (!modelPath.isEmpty()) {
        payload += QStringLiteral("U880_LLM_MODEL=%1\n").arg(escapeSystemdEnvValue(modelPath));
    }
    payload += QStringLiteral("U880_LLM_LAZY_LOAD=%1\n").arg(lazyLoad ? 1 : 0);
    payload += QStringLiteral("U880_LLM_IDLE_SEC=%1\n").arg(idleSec);
    payload += QStringLiteral("U880_LLM_CTX=%1\n").arg(cleanCtx);
    payload += QStringLiteral("U880_LLM_PORT=%1\n").arg(cleanPort);
    payload += QStringLiteral("U880_LLM_REASONING=%1\n").arg(reasoning);
    payload += QStringLiteral("U880_LLM_FLASH_ATTN=%1\n").arg(flashAttn);
    payload += QStringLiteral("U880_LLM_KV_CACHE=%1\n").arg(kvCache);
    payload += QStringLiteral("U880_LLM_PARALLEL=%1\n").arg(cleanParallel);
    payload += QStringLiteral("U880_LLM_LAN=%1\n").arg(lanAccess ? 1 : 0);
    payload += QStringLiteral("U880_LLM_WEBUI=%1\n").arg(webUi ? 1 : 0);
    payload += QStringLiteral("U880_LLM_JINJA=%1\n").arg(jinja ? 1 : 0);
    if (!hfToken.isEmpty()) {
        payload += QStringLiteral("HF_TOKEN=%1\n").arg(escapeSystemdEnvValue(hfToken));
    }
    if (!extraArgs.isEmpty()) {
        payload += QStringLiteral("U880_LLM_EXTRA_ARGS=%1\n").arg(escapeSystemdEnvValue(extraArgs));
    }

    envFile.write(payload.toUtf8());
    envFile.close();
    QFile::setPermissions(envPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    updateModelsList(modelsDir, modelPath);
    m_llmLazyLoad = lazyLoad;
    m_llmIdleSeconds = idleSec;
    m_llmServerCtx = cleanCtx;
    m_llmServerPort = cleanPort;
    m_llmReasoning = reasoning;
    m_llmFlashAttn = flashAttn;
    m_llmKvCache = kvCache;
    m_llmParallel = cleanParallel;
    m_llmLanAccess = lanAccess;
    m_llmWebUi = webUi;
    m_llmJinja = jinja;
    m_llmHfToken = hfToken;
    m_llmExtraArgs = extraArgs;

    if (outPort) {
        *outPort = cleanPort;
    }
    return true;
}

void KcmU880Tools::runSystemctlUserLlm(const QStringList &args, const QString &successText, const QString &failFallback)
{
    m_llmServerBusy = true;
    m_npuError.clear();
    Q_EMIT llmServerBusyChanged();
    Q_EMIT npuErrorChanged();

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc, successText, failFallback](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardError() + proc->readAllStandardOutput()).trimmed();
        m_llmServerBusy = false;
        if (exitCode != 0) {
            m_npuError = out.isEmpty() ? failFallback : out;
        } else {
            m_npuError.clear();
            m_npuResultText = successText;
            Q_EMIT npuResultChanged();
        }
        Q_EMIT llmServerBusyChanged();
        Q_EMIT npuErrorChanged();
        refreshNpu();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"), args);
}

void KcmU880Tools::saveLlmConfig(const QVariantMap &cfg)
{
    if (m_llmServerBusy) {
        return;
    }
    QString err;
    if (!writeLlmEnvConfig(cfg, false, nullptr, &err)) {
        m_npuError = err;
        Q_EMIT npuErrorChanged();
        return;
    }
    m_npuError.clear();
    m_npuResultText = QStringLiteral("Local AI Server settings saved.");
    Q_EMIT npuChanged();
    Q_EMIT npuErrorChanged();
    Q_EMIT npuResultChanged();
}

void KcmU880Tools::setLlmServer(bool enable, const QVariantMap &cfg)
{
    if (m_llmServerBusy) {
        return;
    }

    int port = m_llmServerPort;
    if (enable) {
        QString err;
        if (!writeLlmEnvConfig(cfg, true, &port, &err)) {
            m_npuError = err;
            Q_EMIT npuErrorChanged();
            return;
        }
    }

    const QString bindHost = cfg.value(QStringLiteral("lanAccess"), m_llmLanAccess).toBool()
        ? QStringLiteral("0.0.0.0")
        : QStringLiteral("127.0.0.1");

    runSystemctlUserLlm(
        {QStringLiteral("--user"), enable ? QStringLiteral("start") : QStringLiteral("stop"), QStringLiteral("u880-llm-server.service")},
        enable ? QStringLiteral("Local AI Server started on http://%1:%2").arg(bindHost).arg(port)
               : QStringLiteral("Local AI Server stopped."),
        QStringLiteral("Failed to %1 u880-llm-server.service.").arg(enable ? QStringLiteral("start") : QStringLiteral("stop")));
}

void KcmU880Tools::restartLlmServer(const QVariantMap &cfg)
{
    if (m_llmServerBusy) {
        return;
    }

    int port = m_llmServerPort;
    QString err;
    if (!writeLlmEnvConfig(cfg, true, &port, &err)) {
        m_npuError = err;
        Q_EMIT npuErrorChanged();
        return;
    }

    const QString bindHost = m_llmLanAccess ? QStringLiteral("0.0.0.0") : QStringLiteral("127.0.0.1");
    runSystemctlUserLlm(
        {QStringLiteral("--user"), QStringLiteral("restart"), QStringLiteral("u880-llm-server.service")},
        QStringLiteral("Local AI Server restarted on http://%1:%2").arg(bindHost).arg(port),
        QStringLiteral("Failed to restart u880-llm-server.service."));
}

void KcmU880Tools::setLlmStartOnBoot(bool enable, const QVariantMap &cfg)
{
    if (m_llmServerBusy) {
        return;
    }

    if (enable) {
        QString err;
        if (!writeLlmEnvConfig(cfg, false, nullptr, &err)) {
            m_npuError = err;
            Q_EMIT npuErrorChanged();
            return;
        }
    }

    runSystemctlUserLlm(
        {QStringLiteral("--user"), enable ? QStringLiteral("enable") : QStringLiteral("disable"), QStringLiteral("u880-llm-server.service")},
        enable ? QStringLiteral("Local AI Server enabled on boot.")
               : QStringLiteral("Local AI Server disabled on boot."),
        QStringLiteral("Failed to %1 u880-llm-server.service on boot.").arg(enable ? QStringLiteral("enable") : QStringLiteral("disable")));
}

void KcmU880Tools::runNpuCheck()
{
    if (m_npuActionBusy) {
        return;
    }

    m_npuActionBusy = true;
    m_npuActionLabel = QStringLiteral("Validating NPU (QNN HTP)…");
    m_npuError.clear();
    m_npuResultText.clear();
    Q_EMIT npuActionBusyChanged();
    Q_EMIT npuErrorChanged();
    Q_EMIT npuResultChanged();

    auto *proc = new QProcess(this);
    proc->setWorkingDirectory(QDir::homePath());
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput() + proc->readAllStandardError());
        m_npuActionBusy = false;
        m_npuActionLabel.clear();

        if (exitCode != 0) {
            const QString trimmed = out.trimmed();
            m_npuError = trimmed.isEmpty() ? QStringLiteral("u880-npu-check failed.") : trimmed;
        } else {
            QString coreVer;
            QString unitTest;
            for (const QString &line : out.split(QLatin1Char('\n'))) {
                if (line.contains(QLatin1String("Core Version of the backend DSP:"))) {
                    coreVer = line.section(QLatin1Char(':'), 1).trimmed();
                } else if (line.contains(QLatin1String("Unit Test on the backend DSP:"))) {
                    unitTest = line.section(QLatin1Char(':'), 1).trimmed();
                    if (unitTest.endsWith(QLatin1Char('.'))) {
                        unitTest.chop(1);
                    }
                }
            }
            if (!coreVer.isEmpty() || !unitTest.isEmpty()) {
                m_npuResultText = QStringLiteral("%1 · QNN HTP Unit Test: %2")
                                      .arg(coreVer.isEmpty() ? QStringLiteral("Hexagon DSP") : coreVer,
                                           unitTest.isEmpty() ? QStringLiteral("Passed") : unitTest);
            } else {
                m_npuResultText = QStringLiteral("u880-npu-check passed.");
            }
            m_npuError.clear();
        }

        Q_EMIT npuActionBusyChanged();
        Q_EMIT npuResultChanged();
        Q_EMIT npuErrorChanged();
        refreshNpu();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-npu-check"), {});
}

void KcmU880Tools::runNpuBench(const QString &modelPath)
{
    if (m_npuActionBusy || m_llmServerOn) {
        return;
    }

    m_npuActionBusy = true;
    m_npuActionLabel = QStringLiteral("Running HTP0 benchmark (pp128 / tg64)…");
    m_npuError.clear();
    m_npuResultText.clear();
    Q_EMIT npuActionBusyChanged();
    Q_EMIT npuErrorChanged();
    Q_EMIT npuResultChanged();

    auto *proc = new QProcess(this);
    proc->setWorkingDirectory(QDir::homePath());
    if (!modelPath.trimmed().isEmpty()) {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("U880_LLM_MODEL"), expandTildePath(modelPath));
        proc->setProcessEnvironment(env);
    }
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput() + proc->readAllStandardError());
        m_npuActionBusy = false;
        m_npuActionLabel.clear();

        if (exitCode != 0) {
            const QString trimmed = out.trimmed();
            m_npuError = trimmed.isEmpty() ? QStringLiteral("u880-llm bench failed.") : trimmed;
        } else {
            QString ppRate;
            QString tgRate;
            for (const QString &line : out.split(QLatin1Char('\n'))) {
                if (!line.startsWith(QLatin1Char('|'))) {
                    continue;
                }
                const QStringList cols = line.split(QLatin1Char('|'), Qt::SkipEmptyParts);
                if (cols.size() < 2) {
                    continue;
                }
                const QString testCol = cols.at(cols.size() - 2).trimmed();
                const QString tpsCol = cols.last().trimmed();
                if (testCol == QLatin1String("pp128")) {
                    ppRate = tpsCol;
                } else if (testCol == QLatin1String("tg64")) {
                    tgRate = tpsCol;
                }
            }
            if (!ppRate.isEmpty() || !tgRate.isEmpty()) {
                m_npuResultText = QStringLiteral("HTP0 Benchmark · pp128: %1 t/s · tg64: %2 t/s")
                                      .arg(ppRate.isEmpty() ? QStringLiteral("?") : ppRate,
                                           tgRate.isEmpty() ? QStringLiteral("?") : tgRate);
            } else {
                m_npuResultText = QStringLiteral("HTP0 Benchmark completed.");
            }
            m_npuError.clear();
        }

        Q_EMIT npuActionBusyChanged();
        Q_EMIT npuResultChanged();
        Q_EMIT npuErrorChanged();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-llm"), {QStringLiteral("bench")});
}

void KcmU880Tools::buildLlamaCpp()
{
    if (m_npuActionBusy || m_llmServerBusy) {
        return;
    }
    m_npuActionBusy = true;
    m_npuActionLabel = QStringLiteral("Cloning & compiling llama.cpp (may take several minutes)…");
    m_npuError.clear();
    m_npuResultText.clear();
    Q_EMIT npuActionBusyChanged();
    Q_EMIT npuErrorChanged();
    Q_EMIT npuResultChanged();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        m_npuActionBusy = false;
        m_npuActionLabel.clear();
        if (exitCode != 0) {
            const QStringList lines = out.split(QLatin1Char('\n'));
            m_npuError = lines.isEmpty() ? QStringLiteral("llama.cpp build failed.")
                                         : lines.mid(qMax(0, lines.size() - 6)).join(QLatin1Char('\n'));
        } else {
            m_npuResultText = QStringLiteral("llama.cpp compiled & installed to /opt/llama-hexagon.");
            m_npuError.clear();
        }
        Q_EMIT npuActionBusyChanged();
        Q_EMIT npuErrorChanged();
        Q_EMIT npuResultChanged();
        refreshNpu();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-llm-setup"), {QStringLiteral("build-llama")});
}

void KcmU880Tools::downloadGemma4(const QString &modelsDir)
{
    if (m_npuActionBusy) {
        return;
    }
    const QString targetDir = expandTildePath(modelsDir.isEmpty() ? m_llmModelsDir : modelsDir);
    m_npuActionBusy = true;
    m_npuActionLabel = QStringLiteral("Downloading Gemma 4 E2B Q4_0 (~3.1 GiB)…");
    m_npuError.clear();
    m_npuResultText.clear();
    Q_EMIT npuActionBusyChanged();
    Q_EMIT npuErrorChanged();
    Q_EMIT npuResultChanged();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!m_llmHfToken.isEmpty()) {
        env.insert(QStringLiteral("HF_TOKEN"), m_llmHfToken);
    }
    proc->setProcessEnvironment(env);
    connect(proc, &QProcess::finished, this, [this, proc, targetDir](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        m_npuActionBusy = false;
        m_npuActionLabel.clear();
        if (exitCode != 0) {
            const QStringList lines = out.split(QLatin1Char('\n'));
            m_npuError = lines.isEmpty() ? QStringLiteral("Model download failed.")
                                         : lines.mid(qMax(0, lines.size() - 4)).join(QLatin1Char('\n'));
        } else {
            m_npuResultText = QStringLiteral("Downloaded gemma-4-E2B_q4_0-it.gguf to %1").arg(targetDir);
            m_npuError.clear();
        }
        Q_EMIT npuActionBusyChanged();
        Q_EMIT npuErrorChanged();
        Q_EMIT npuResultChanged();
        scanModelsDir(targetDir);
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-llm-setup"),
                {QStringLiteral("download-gemma4"), targetDir});
}

QString KcmU880Tools::dspPresetsDir() const
{
    const QString dataHome = qEnvironmentVariable(
        "XDG_DATA_HOME",
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    return dataHome + QStringLiteral("/u880-dsp/presets");
}

void KcmU880Tools::openDspPresetsDir()
{
    const QString dir = dspPresetsDir();
    QDir().mkpath(dir);
    QProcess::startDetached(QStringLiteral("xdg-open"), {dir});
}

void KcmU880Tools::refreshDsp()
{
    QProcess statusProc;
    statusProc.start(QStringLiteral("/usr/local/bin/u880-sound-mode"), {QStringLiteral("status")});
    if (statusProc.waitForFinished(3000) && statusProc.exitCode() == 0) {
        const QString out = QString::fromUtf8(statusProc.readAllStandardOutput());
        QStringList presets;
        QString active = QStringLiteral("Off");
        for (const QString &line : out.split(QLatin1Char('\n'))) {
            if (line.startsWith(QLatin1String("active="))) {
                active = line.mid(7).trimmed();
                if (active.isEmpty()) {
                    active = QStringLiteral("Off");
                }
            } else if (line.startsWith(QLatin1String("preset="))) {
                const QString p = line.mid(7).trimmed();
                if (!p.isEmpty()) {
                    presets.append(p);
                }
            }
        }
        if (!presets.isEmpty()) {
            m_dspPresets = presets;
        }
        m_dspActivePreset = active;
    }

    QProcess dumpProc;
    dumpProc.start(QStringLiteral("/usr/local/bin/u880-sound-mode"), {QStringLiteral("dump")});
    if (dumpProc.waitForFinished(3000) && dumpProc.exitCode() == 0) {
        const QJsonDocument doc = QJsonDocument::fromJson(dumpProc.readAllStandardOutput());
        if (doc.isObject()) {
            m_dspConfig = doc.object().toVariantMap();
        }
    }

    Q_EMIT dspChanged();
}

void KcmU880Tools::setDspPreset(const QString &preset)
{
    if (m_dspBusy) {
        return;
    }
    m_dspBusy = true;
    m_dspError.clear();
    Q_EMIT dspBusyChanged();
    Q_EMIT dspErrorChanged();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        m_dspBusy = false;
        if (exitCode != 0) {
            m_dspError = out.isEmpty() ? QStringLiteral("Failed to apply sound preset.") : out;
            Q_EMIT dspErrorChanged();
        }
        Q_EMIT dspBusyChanged();
        refreshDsp();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-sound-mode"), {QStringLiteral("set"), preset});
}

void KcmU880Tools::applyDspConfig(const QVariantMap &cfg)
{
    const QByteArray payload = QJsonDocument(QJsonObject::fromVariantMap(cfg)).toJson(QJsonDocument::Compact);
    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc, cfg](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        if (exitCode != 0) {
            m_dspError = out.isEmpty() ? QStringLiteral("Failed to apply DSP settings.") : out;
            Q_EMIT dspErrorChanged();
        } else {
            m_dspError.clear();
            m_dspConfig = cfg;
            m_dspActivePreset = QStringLiteral("Custom");
            Q_EMIT dspErrorChanged();
            Q_EMIT dspChanged();
        }
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-sound-mode"),
                {QStringLiteral("apply-json"), QString::fromUtf8(payload)});
}

void KcmU880Tools::saveDspPreset(const QString &name, const QVariantMap &cfg)
{
    const QString clean = name.trimmed();
    if (clean.isEmpty()) {
        m_dspError = QStringLiteral("Enter a preset name first.");
        Q_EMIT dspErrorChanged();
        return;
    }
    const QByteArray payload = QJsonDocument(QJsonObject::fromVariantMap(cfg)).toJson(QJsonDocument::Compact);
    m_dspBusy = true;
    m_dspError.clear();
    Q_EMIT dspBusyChanged();
    Q_EMIT dspErrorChanged();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        m_dspBusy = false;
        if (exitCode != 0) {
            m_dspError = out.isEmpty() ? QStringLiteral("Failed to save preset.") : out;
            Q_EMIT dspErrorChanged();
        }
        Q_EMIT dspBusyChanged();
        refreshDsp();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-sound-mode"),
                {QStringLiteral("save"), clean, QString::fromUtf8(payload)});
}

void KcmU880Tools::deleteDspPreset(const QString &name)
{
    const QString clean = name.trimmed();
    if (clean.isEmpty() || clean == QLatin1String("Off") || clean == QLatin1String("Custom")) {
        return;
    }
    m_dspBusy = true;
    m_dspError.clear();
    Q_EMIT dspBusyChanged();
    Q_EMIT dspErrorChanged();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        m_dspBusy = false;
        if (exitCode != 0) {
            m_dspError = out.isEmpty() ? QStringLiteral("Failed to delete preset.") : out;
            Q_EMIT dspErrorChanged();
        }
        Q_EMIT dspBusyChanged();
        refreshDsp();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-sound-mode"), {QStringLiteral("delete"), clean});
}

// --- Plug-In Automation & Auto Charge Bypass ---

void KcmU880Tools::refreshPlugConfig()
{
    QVariantMap cfg;
    cfg.insert(QStringLiteral("enabled"), false);
    cfg.insert(QStringLiteral("auto_bypass"), false);
    cfg.insert(QStringLiteral("caffeine"), false);
    cfg.insert(QStringLiteral("refresh_rate"), QString());
    cfg.insert(QStringLiteral("perf_mode"), QString());
    cfg.insert(QStringLiteral("sound_mode"), QString());
    cfg.insert(QStringLiteral("on_plug_cmd"), QString());
    cfg.insert(QStringLiteral("on_unplug_cmd"), QString());

    QFile file(plugConfigFilePath());
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        if (doc.isObject()) {
            const QVariantMap parsed = doc.object().toVariantMap();
            for (auto it = parsed.constBegin(); it != parsed.constEnd(); ++it) {
                cfg.insert(it.key(), it.value());
            }
        }
    }
    m_plugConfig = cfg;
    Q_EMIT plugConfigChanged();
}

void KcmU880Tools::savePlugConfig(const QVariantMap &cfg)
{
    const QString path = plugConfigFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        m_plugError = QStringLiteral("Cannot write %1").arg(path);
        Q_EMIT plugErrorChanged();
        return;
    }
    file.write(QJsonDocument(QJsonObject::fromVariantMap(cfg)).toJson(QJsonDocument::Indented));
    file.close();

    m_plugConfig = cfg;
    m_plugError.clear();
    Q_EMIT plugConfigChanged();
    Q_EMIT plugErrorChanged();

    const bool enabled = cfg.value(QStringLiteral("enabled")).toBool();
    QProcess::startDetached(QStringLiteral("systemctl"),
                            {QStringLiteral("--user"),
                             enabled ? QStringLiteral("enable") : QStringLiteral("disable"),
                             QStringLiteral("--now"),
                             QStringLiteral("u880-plug-watch.service")});
}

// --- Performance & Thermals ---

void KcmU880Tools::refreshPerf()
{
    QProcess perfProc;
    perfProc.start(QStringLiteral("/usr/local/bin/u880-perf-mode"), {QStringLiteral("get")});
    if (perfProc.waitForFinished(2000) && perfProc.exitCode() == 0) {
        const QString p = QString::fromUtf8(perfProc.readAllStandardOutput()).trimmed();
        if (!p.isEmpty()) {
            m_perfMode = p;
        }
    }

    // Hottest SoC thermal zone + battery temp
    double maxSocC = 0.0;
    QDir tzDir(QStringLiteral("/sys/class/thermal"));
    for (const QString &name : tzDir.entryList({QStringLiteral("thermal_zone*")}, QDir::Dirs)) {
        const QString base = tzDir.absoluteFilePath(name);
        const QString type = readSysfsText(base + QStringLiteral("/type"));
        if (type.startsWith(QLatin1String("cpu-")) || type.startsWith(QLatin1String("gpuss-")) ||
            type.startsWith(QLatin1String("nspss-"))) {
            const double c = readSysfsInt(base + QStringLiteral("/temp"), 0) / 1000.0;
            if (c > maxSocC && c < 150.0) {
                maxSocC = c;
            }
        }
    }
    const double battC = readSysfsInt(QStringLiteral("/sys/class/power_supply/qcom-battmgr-bat/temp"), 0) / 10.0;
    m_thermalText = QStringLiteral("SoC max %1 °C · Battery %2 °C")
                        .arg(QString::number(maxSocC, 'f', 1), QString::number(battC, 'f', 1));

    const QString gpuLine = readSysfsText(QStringLiteral("/run/u880-gpu.txt"));
    m_gpuText = gpuLine.isEmpty() ? QStringLiteral("Unavailable") : gpuLine;

    const QString zramStat = readSysfsText(QStringLiteral("/sys/block/zram0/mm_stat"));
    const QStringList cols = zramStat.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    const qint64 diskBytes = readSysfsText(QStringLiteral("/sys/block/zram0/disksize")).toLongLong();
    if (diskBytes > 0) {
        const int gb = qMax(1, static_cast<int>(qRound(diskBytes / (1024.0 * 1024.0 * 1024.0))));
        m_zramSize = QStringLiteral("%1G").arg(gb);
    } else {
        const QString conf = readSysfsText(QStringLiteral("/etc/u880-zram.conf"));
        for (const QString &line : conf.split(QLatin1Char('\n'))) {
            if (line.trimmed().startsWith(QLatin1String("ZRAM_SIZE="))) {
                m_zramSize = line.trimmed().mid(10).trimmed();
            }
        }
    }
    if (cols.size() >= 2) {
        const double origMiB = cols.at(0).toDouble() / (1024.0 * 1024.0);
        const double compMiB = cols.at(1).toDouble() / (1024.0 * 1024.0);
        const double ratio = (compMiB > 0.1) ? (origMiB / compMiB) : 0.0;
        m_zramText = QStringLiteral("%1 total · %2 MiB in %3 MiB RAM (%4× zstd)")
                         .arg(m_zramSize,
                              QString::number(origMiB, 'f', 0),
                              QString::number(compMiB, 'f', 0),
                              QString::number(ratio, 'f', 1));
    } else {
        m_zramText = QStringLiteral("Inactive");
    }

    Q_EMIT perfChanged();
}

void KcmU880Tools::setZramSize(const QString &size)
{
    const QString clean = size.trimmed();
    static const QStringList allowed = {
        QStringLiteral("2G"), QStringLiteral("4G"), QStringLiteral("6G"),
        QStringLiteral("8G"), QStringLiteral("10G"), QStringLiteral("12G")
    };
    if (!allowed.contains(clean)) {
        return;
    }
    QFile f(QStringLiteral("/etc/u880-zram.conf"));
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        f.write("# U880 ZRAM swap size configuration (managed by U880 Tools)\nZRAM_SIZE=");
        f.write(clean.toUtf8());
        f.write("\n");
        f.close();
    }
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        refreshPerf();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"), {QStringLiteral("restart"), QStringLiteral("u880-zram.service")});
}

void KcmU880Tools::setPerfMode(const QString &mode)
{
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        refreshPerf();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-perf-mode"), {QStringLiteral("set"), mode});
}

// --- Display & Sensors ---

void KcmU880Tools::refreshDisplaySensors()
{
    QProcess hzProc;
    hzProc.start(QStringLiteral("/usr/local/bin/u880-refresh-rate"), {QStringLiteral("get")});
    if (hzProc.waitForFinished(2000) && hzProc.exitCode() == 0) {
        bool ok = false;
        const int hz = QString::fromUtf8(hzProc.readAllStandardOutput()).trimmed().toInt(&ok);
        if (ok && hz > 0) {
            m_refreshRate = hz;
        }
    }

    auto isUnitActive = [](const QString &unit, bool user) -> bool {
        QProcess p;
        QStringList args;
        if (user) {
            args << QStringLiteral("--user");
        }
        args << QStringLiteral("is-active") << QStringLiteral("--quiet") << unit;
        p.start(QStringLiteral("systemctl"), args);
        return p.waitForFinished(1500) && p.exitCode() == 0;
    };

    m_autoBrightnessOn = isUnitActive(QStringLiteral("u880-autobrightness.service"), true);
    m_oskAutoHideOn = isUnitActive(QStringLiteral("u880-osk-auto.service"), true);
    m_hallLidOn = isUnitActive(QStringLiteral("u880-hall-lid.service"), false);
    m_gyroServerOn = isUnitActive(QStringLiteral("u880-gyro.service"), false);
    m_speakerRotateOn = isUnitActive(QStringLiteral("u880-speaker-rotate.service"), true);

    QProcess oskProc;
    oskProc.start(QStringLiteral("/usr/local/bin/u880-osk-auto"), {QStringLiteral("status")});
    if (oskProc.waitForFinished(1500) && oskProc.exitCode() == 0) {
        const QString out = QString::fromUtf8(oskProc.readAllStandardOutput());
        for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            if (line.startsWith(QLatin1String("keyboards="))) {
                m_oskKeyboardText = line.mid(10).trimmed();
            }
        }
    }

    QProcess luxProc;
    luxProc.start(QStringLiteral("busctl"),
                  {QStringLiteral("get-property"),
                   QStringLiteral("net.hadess.SensorProxy"),
                   QStringLiteral("/net/hadess/SensorProxy"),
                   QStringLiteral("net.hadess.SensorProxy"),
                   QStringLiteral("LightLevel")});
    if (luxProc.waitForFinished(1500) && luxProc.exitCode() == 0) {
        const QString out = QString::fromUtf8(luxProc.readAllStandardOutput()).trimmed();
        const QStringList parts = out.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.size() >= 2) {
            m_luxText = QStringLiteral("%1 lux").arg(QString::number(parts.at(1).toDouble(), 'f', 1));
        }
    }

    QProcess oriProc;
    oriProc.start(QStringLiteral("busctl"),
                  {QStringLiteral("get-property"),
                   QStringLiteral("net.hadess.SensorProxy"),
                   QStringLiteral("/net/hadess/SensorProxy"),
                   QStringLiteral("net.hadess.SensorProxy"),
                   QStringLiteral("AccelerometerOrientation")});
    if (oriProc.waitForFinished(1500) && oriProc.exitCode() == 0) {
        QString out = QString::fromUtf8(oriProc.readAllStandardOutput()).trimmed();
        if (out.startsWith(QLatin1String("s \"")) && out.endsWith(QLatin1Char('"'))) {
            out = out.mid(3, out.size() - 4);
        }
        m_orientationText = out;
    }

    m_hallLidState = m_hallLidOn ? QStringLiteral("Active (monitoring ROHM bu52053nvx)")
                                 : QStringLiteral("Disabled");

    // Speaker L/R channel map from PipeWire
    QProcess spkProc;
    spkProc.start(QStringLiteral("pw-dump"), {QStringLiteral("Node")});
    if (spkProc.waitForFinished(2000) && spkProc.exitCode() == 0) {
        const QJsonDocument doc = QJsonDocument::fromJson(spkProc.readAllStandardOutput());
        if (doc.isArray()) {
            const QVariantList arr = doc.toVariant().toList();
            for (const QVariant &v : arr) {
                const QVariantMap info = v.toMap().value(QStringLiteral("info")).toMap();
                const QVariantMap props = info.value(QStringLiteral("props")).toMap();
                if (props.value(QStringLiteral("node.name")).toString() ==
                    QLatin1String("alsa_output.platform-sound.HiFi__Speaker__sink")) {
                    const QVariantList propsList = info.value(QStringLiteral("params")).toMap()
                                                       .value(QStringLiteral("Props")).toList();
                    for (const QVariant &p : propsList) {
                        const QVariantList cmap = p.toMap().value(QStringLiteral("channelMap")).toList();
                        if (cmap.size() >= 2) {
                            m_speakerMapText = QStringLiteral("[%1, %2]")
                                                   .arg(cmap.at(0).toString(), cmap.at(1).toString());
                        }
                    }
                    break;
                }
            }
        }
    }

    Q_EMIT displayChanged();
    Q_EMIT sensorsChanged();
    Q_EMIT audioChanged();
}

void KcmU880Tools::setRefreshRate(int hz)
{
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        refreshDisplaySensors();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-refresh-rate"), {QStringLiteral("set"), QString::number(hz)});
}

void KcmU880Tools::setAutoBrightness(bool enable)
{
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        refreshDisplaySensors();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {QStringLiteral("--user"),
                 enable ? QStringLiteral("enable") : QStringLiteral("disable"),
                 QStringLiteral("--now"),
                 QStringLiteral("u880-autobrightness.service")});
}

void KcmU880Tools::setOskAutoHide(bool enable)
{
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        refreshDisplaySensors();
        refreshServices();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {QStringLiteral("--user"),
                 enable ? QStringLiteral("enable") : QStringLiteral("disable"),
                 QStringLiteral("--now"),
                 QStringLiteral("u880-osk-auto.service")});
}

void KcmU880Tools::setHallLid(bool enable)
{
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        refreshDisplaySensors();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {enable ? QStringLiteral("start") : QStringLiteral("stop"),
                 QStringLiteral("u880-hall-lid.service")});
}

void KcmU880Tools::setGyroServer(bool enable)
{
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        refreshDisplaySensors();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {enable ? QStringLiteral("start") : QStringLiteral("stop"),
                 QStringLiteral("u880-gyro.service")});
}

void KcmU880Tools::restartSensorStack()
{
    if (m_sensorActionBusy) {
        return;
    }
    m_sensorActionBusy = true;
    m_sensorStatusText = QStringLiteral("Restarting ADSP sensors & iio-sensor-proxy…");
    Q_EMIT sensorActionBusyChanged();
    Q_EMIT sensorsChanged();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        m_sensorActionBusy = false;
        m_sensorStatusText = (exitCode == 0)
            ? QStringLiteral("Sensor stack restarted cleanly.")
            : QStringLiteral("Restart failed: %1").arg(QString::fromUtf8(proc->readAllStandardOutput()).trimmed());
        Q_EMIT sensorActionBusyChanged();
        refreshDisplaySensors();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {QStringLiteral("restart"),
                 QStringLiteral("hexagonrpcd-adsp-sensorspd.service"),
                 QStringLiteral("iio-sensor-proxy.service")});
}

void KcmU880Tools::setSpeakerRotate(bool enable)
{
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        refreshDisplaySensors();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {QStringLiteral("--user"),
                 enable ? QStringLiteral("enable") : QStringLiteral("disable"),
                 QStringLiteral("--now"),
                 QStringLiteral("u880-speaker-rotate.service")});
}

// --- Hardware: Flashlight, Haptics, USB-C, Remoteprocs, System ---

void KcmU880Tools::refreshHardware()
{
    m_flashBrightness = readSysfsInt(QStringLiteral("/sys/class/leds/white:flash/brightness"), 0);
    const QString stateDir = qEnvironmentVariable(
        "XDG_STATE_HOME", QDir::homePath() + QStringLiteral("/.local/state"));
    const int saved = readSysfsInt(stateDir + QStringLiteral("/u880-flash-brightness"), 128);
    m_flashSavedBrightness = qBound(1, saved, m_flashMaxBrightness);

    QProcess fbProc;
    fbProc.start(QStringLiteral("gsettings"),
                 {QStringLiteral("get"), QStringLiteral("org.sigxcpu.feedbackd"), QStringLiteral("profile")});
    if (fbProc.waitForFinished(1500) && fbProc.exitCode() == 0) {
        QString prof = QString::fromUtf8(fbProc.readAllStandardOutput()).trimmed();
        prof.remove(QLatin1Char('\''));
        if (!prof.isEmpty()) {
            m_hapticProfile = prof;
        }
    }

    const QString dataRole = readSysfsText(QStringLiteral("/sys/class/typec/port0/data_role"), QStringLiteral("unknown"));
    const QString pwrRole = readSysfsText(QStringLiteral("/sys/class/typec/port0/power_role"), QStringLiteral("unknown"));
    m_usbcRoleText = QStringLiteral("Data: %1 · Power: %2").arg(dataRole, pwrRole);

    const QString dpStat = readSysfsText(QStringLiteral("/sys/class/drm/card1-DP-1/status"), QStringLiteral("unknown"));
    m_dpStatusText = dpStat;

    QStringList rprocs;
    for (int i = 0; i < 4; ++i) {
        const QString base = QStringLiteral("/sys/class/remoteproc/remoteproc%1").arg(i);
        const QString name = readSysfsText(base + QStringLiteral("/name"));
        const QString st = readSysfsText(base + QStringLiteral("/state"));
        if (!name.isEmpty()) {
            rprocs.append(QStringLiteral("%1: %2").arg(name.toUpper(), st));
        }
    }
    m_remoteprocText = rprocs.isEmpty() ? QStringLiteral("Unavailable") : rprocs.join(QStringLiteral(" · "));

    QProcess bootProc;
    bootProc.start(QStringLiteral("systemctl"), {QStringLiteral("is-active"), QStringLiteral("u880-boot-success.service")});
    const bool bootOk = bootProc.waitForFinished(1000);
    Q_UNUSED(bootOk);
    const QString bootState = QString::fromUtf8(bootProc.readAllStandardOutput()).trimmed();
    m_systemInfoText = QStringLiteral("Linux %1 · Slot B (%2)")
                           .arg(QSysInfo::kernelVersion(),
                                bootState.isEmpty() ? QStringLiteral("active") : bootState);

    Q_EMIT hardwareChanged();
}

void KcmU880Tools::setFlashBrightness(int val)
{
    const int clamped = qBound(0, val, m_flashMaxBrightness);
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc, clamped](int exitCode, QProcess::ExitStatus) {
        if (exitCode == 0) {
            m_flashBrightness = clamped;
            if (clamped > 0) {
                m_flashSavedBrightness = clamped;
            }
            m_hardwareStatusText.clear();
        } else {
            m_hardwareStatusText = QStringLiteral("Failed to set flashlight brightness.");
        }
        Q_EMIT hardwareChanged();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-flashlight"),
                {QStringLiteral("set"), QString::number(clamped)});
}

void KcmU880Tools::toggleFlash(bool enable)
{
    setFlashBrightness(enable ? m_flashSavedBrightness : 0);
}

void KcmU880Tools::setHapticProfile(const QString &profile)
{
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
        refreshHardware();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("gsettings"),
                {QStringLiteral("set"), QStringLiteral("org.sigxcpu.feedbackd"), QStringLiteral("profile"), profile});
}

void KcmU880Tools::testRumble()
{
    if (m_hapticProfile == QLatin1String("silent")) {
        m_hardwareStatusText = QStringLiteral("Haptic profile is Silent — vibration skipped.");
        Q_EMIT hardwareChanged();
        return;
    }
    m_hardwareStatusText.clear();
    Q_EMIT hardwareChanged();
    if (m_hapticProfile == QLatin1String("quiet")) {
        QProcess::startDetached(QStringLiteral("/usr/local/bin/u880-rumble"),
                                {QStringLiteral("22000"), QStringLiteral("180")});
    } else {
        QProcess::startDetached(QStringLiteral("/usr/local/bin/u880-rumble"),
                                {QStringLiteral("65535"), QStringLiteral("450")});
    }
}

void KcmU880Tools::retrainUsbC()
{
    m_hardwareStatusText = QStringLiteral("Retraining USB-C SuperSpeed link…");
    Q_EMIT hardwareChanged();
    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        m_hardwareStatusText = (exitCode == 0)
            ? QStringLiteral("USB-C retrain completed.")
            : QStringLiteral("USB-C retrain failed: %1").arg(QString::fromUtf8(proc->readAllStandardOutput()).trimmed());
        refreshHardware();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"), {QStringLiteral("start"), QStringLiteral("u880-usb-ss-retrain.service")});
}

// --- Services: Droidloom + Managed Services ---

void KcmU880Tools::refreshServices()
{
    auto checkUnit = [](const QString &unit, bool isUser) -> QString {
        QProcess p;
        QStringList args;
        if (isUser) {
            args << QStringLiteral("--user");
        }
        args << QStringLiteral("is-active") << unit;
        p.start(QStringLiteral("systemctl"), args);
        if (p.waitForFinished(1500)) {
            return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
        }
        return QStringLiteral("unknown");
    };

    const QString dlState = checkUnit(QStringLiteral("droidloom.service"), true);
    const QString dldState = checkUnit(QStringLiteral("droidloomd.service"), false);
    m_droidloomOn = (dlState == QLatin1String("active"));
    const bool proxyReady = QFile::exists(QStringLiteral("/usr/local/bin/waydroid")) &&
                            QFile::exists(QStringLiteral("/var/lib/waydroid/waydroid.cfg"));
    m_droidloomStatusText = QStringLiteral("Session: %1 · Daemon: %2 · Waydroid Tile Proxy: %3")
                                .arg(dlState, dldState, proxyReady ? QStringLiteral("Active") : QStringLiteral("Missing"));

    const bool repoEnabled = QFile::exists(QStringLiteral("/etc/pacman.d/droidloom.conf"));
    const bool dlInstalled = QFile::exists(QStringLiteral("/usr/bin/droidloomctl"));
    m_droidloomInstallText = QStringLiteral("Repo (/etc/pacman.d/droidloom.conf): %1 · Packages: %2\n\n"
                                            "1. Create /etc/pacman.d/droidloom.conf:\n"
                                            "   [droidloom]\n"
                                            "   SigLevel = Never\n"
                                            "   Server = https://denialwm.github.io/droidloom/aarch64\n"
                                            "   CacheServer = https://github.com/denialwm/droidloom/releases/download/packages\n"
                                            "2. Add 'Include = /etc/pacman.d/droidloom.conf' to /etc/pacman.conf\n"
                                            "3. Run: sudo pacman -Sy droidloom-runtime droidloom-base droidloom-image droidloom-gapps\n"
                                            "4. Enable: systemctl --user enable --now droidloom.service")
                                 .arg(repoEnabled ? QStringLiteral("Enabled") : QStringLiteral("Not configured"),
                                      dlInstalled ? QStringLiteral("Installed") : QStringLiteral("Not installed"));

    struct SvcDef {
        const char *title;
        const char *desc;
        const char *unit;
        bool isUser;
    };
    const SvcDef defs[] = {
        {"Hexagon NPU (llama-server)", "Local Gemma 4 AI server on HTP0", "u880-llm-server.service", true},
        {"Droidloom Android Runtime", "Android apps & Waydroid Quick Tile backend", "droidloom.service", true},
        {"Plug-In Automation Watcher", "Auto Charge Bypass & plug-in rules", "u880-plug-watch.service", true},
        {"ALS Auto-Brightness", "Ambient light screen dimming", "u880-autobrightness.service", true},
        {"Auto-Hide On-Screen Keyboard", "Disable OSK when USB/BT keyboard is connected", "u880-osk-auto.service", true},
        {"Speaker Auto-Rotation", "Swap L/R channels on screen rotate", "u880-speaker-rotate.service", true},
        {"6-Axis DSU Gyro Server", "Motion server on 127.0.0.1:26760", "u880-gyro.service", false},
        {"Smart Cover Hall Lid", "Magnetic cover sleep switch", "u880-hall-lid.service", false},
    };

    QVariantList list;
    for (const auto &d : defs) {
        const QString st = checkUnit(QString::fromLatin1(d.unit), d.isUser);
        QVariantMap m;
        m.insert(QStringLiteral("title"), QString::fromLatin1(d.title));
        m.insert(QStringLiteral("desc"), QString::fromLatin1(d.desc));
        m.insert(QStringLiteral("unit"), QString::fromLatin1(d.unit));
        m.insert(QStringLiteral("isUser"), d.isUser);
        m.insert(QStringLiteral("active"), st == QLatin1String("active"));
        m.insert(QStringLiteral("state"), st);
        list.append(m);
    }
    m_managedServices = list;
    Q_EMIT servicesChanged();
}

void KcmU880Tools::setDroidloom(bool enable)
{
    if (m_droidloomBusy) {
        return;
    }
    m_droidloomBusy = true;
    m_servicesError.clear();
    Q_EMIT servicesBusyChanged();
    Q_EMIT servicesErrorChanged();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        m_droidloomBusy = false;
        if (exitCode != 0) {
            m_servicesError = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
            Q_EMIT servicesErrorChanged();
        }
        Q_EMIT servicesBusyChanged();
        refreshServices();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {QStringLiteral("--user"),
                 enable ? QStringLiteral("start") : QStringLiteral("stop"),
                 QStringLiteral("droidloom.service")});
}

void KcmU880Tools::restartDroidloom()
{
    if (m_droidloomBusy) {
        return;
    }
    m_droidloomBusy = true;
    m_servicesError.clear();
    Q_EMIT servicesBusyChanged();
    Q_EMIT servicesErrorChanged();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        m_droidloomBusy = false;
        if (exitCode != 0) {
            m_servicesError = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
            Q_EMIT servicesErrorChanged();
        }
        Q_EMIT servicesBusyChanged();
        refreshServices();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {QStringLiteral("--user"), QStringLiteral("restart"), QStringLiteral("droidloom.service")});
}

void KcmU880Tools::toggleManagedService(const QString &unit, bool isUser, bool enable)
{
    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        if (exitCode != 0) {
            m_servicesError = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
            Q_EMIT servicesErrorChanged();
        }
        refreshServices();
        refreshDisplaySensors();
        refreshNpu();
        proc->deleteLater();
    });
    QStringList args;
    if (isUser) {
        args << QStringLiteral("--user");
    }
    args << (enable ? QStringLiteral("start") : QStringLiteral("stop")) << unit;
    proc->start(QStringLiteral("systemctl"), args);
}

void KcmU880Tools::copyDroidloomInstallCmd()
{
    const QString cmd = QStringLiteral(
        "sudo tee /etc/pacman.d/droidloom.conf <<'EOF'\n"
        "[droidloom]\n"
        "SigLevel = Never\n"
        "Server = https://denialwm.github.io/droidloom/aarch64\n"
        "CacheServer = https://github.com/denialwm/droidloom/releases/download/packages\n"
        "EOF\n"
        "grep -q 'droidloom.conf' /etc/pacman.conf || echo 'Include = /etc/pacman.d/droidloom.conf' | sudo tee -a /etc/pacman.conf\n"
        "sudo pacman -Sy droidloom-runtime droidloom-base droidloom-image droidloom-gapps\n"
        "systemctl --user enable --now droidloom.service\n");
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, proc, &QProcess::deleteLater);
    proc->start(QStringLiteral("wl-copy"), {});
    proc->write(cmd.toUtf8());
    proc->closeWriteChannel();
}

void KcmU880Tools::refreshCompat()
{
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        if (exitCode == 0) {
            QVariantMap map;
            const QString out = QString::fromUtf8(proc->readAllStandardOutput());
            for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const int eq = line.indexOf(QLatin1Char('='));
                if (eq > 0) {
                    map.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
                }
            }
            m_compatStatus = map;
            Q_EMIT compatChanged();
        }
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-compat-setup"), {QStringLiteral("status")});
}

void KcmU880Tools::runCompatAction(const QString &action, const QString &label)
{
    if (m_compatBusy) {
        return;
    }
    m_compatBusy = true;
    m_compatActionLabel = label;
    m_compatError.clear();
    m_compatResultText.clear();
    Q_EMIT compatBusyChanged();
    Q_EMIT compatErrorChanged();
    Q_EMIT compatResultChanged();

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        const QStringList lines = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        const QString tail = lines.isEmpty() ? QString() : lines.mid(qMax(0, lines.size() - 3)).join(QLatin1Char('\n'));
        m_compatBusy = false;
        m_compatActionLabel.clear();
        if (exitCode != 0) {
            m_compatError = tail.isEmpty() ? QStringLiteral("Action failed.") : tail;
        } else {
            m_compatResultText = tail.isEmpty() ? QStringLiteral("Completed.") : tail;
        }
        Q_EMIT compatBusyChanged();
        Q_EMIT compatErrorChanged();
        Q_EMIT compatResultChanged();
        refreshCompat();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("/usr/local/bin/u880-compat-setup"), {action});
}

K_PLUGIN_CLASS_WITH_JSON(KcmU880Tools, "kcm_u880tools.json")

#include "kcm_u880tools.moc"
