// SPDX-License-Identifier: GPL-2.0-or-later
#include "kcm_u880tools.h"

#include <KPluginFactory>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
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
    , m_initialTab(consumeInitialTab())
    , m_llmModelsDir(QDir::homePath() + QStringLiteral("/models"))
{
    setButtons(KQuickConfigModule::NoAdditionalButton);
    refreshBattery();
    refreshSysmon();
    refreshAudio();
    refreshNpu();
}

int KcmU880Tools::consumeInitialTab()
{
    const QString runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR", QStringLiteral("/tmp"));
    const QString hintPath = runtimeDir + QStringLiteral("/u880-tools-tab");
    QFile file(hintPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 0;
    }
    const QString val = QString::fromUtf8(file.readAll()).trimmed().toLower();
    file.close();
    file.remove();

    if (val == QLatin1String("a2dp")) {
        return 1;
    }
    if (val == QLatin1String("auracast")) {
        return 2;
    }
    if (val == QLatin1String("npu") || val == QLatin1String("llm") || val == QLatin1String("ai")) {
        return 3;
    }
    return 0;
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

QString KcmU880Tools::sysmonEnvFilePath()
{
    const QString cfgHome = qEnvironmentVariable(
        "XDG_CONFIG_HOME",
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
    return cfgHome + QStringLiteral("/u880/sysmon-notify.env");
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

void KcmU880Tools::refreshSysmon()
{
    int interval = 2;
    QFile envFile(sysmonEnvFilePath());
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
            if (line.left(eq).trimmed() == QLatin1String("U880_SYSMON_INTERVAL")) {
                bool ok = false;
                const int parsed = line.mid(eq + 1).trimmed().toInt(&ok);
                if (ok && parsed >= 1 && parsed <= 30) {
                    interval = parsed;
                }
            }
        }
    }
    m_sysmonInterval = interval;
    Q_EMIT sysmonChanged();

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString state = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        m_sysmonNotifyOn = (exitCode == 0 && state == QLatin1String("active"));
        Q_EMIT sysmonChanged();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {QStringLiteral("--user"), QStringLiteral("is-active"), QStringLiteral("u880-sysmon-notify.service")});
}

bool KcmU880Tools::writeSysmonEnv(int intervalSec, int *outInterval, QString *errOut)
{
    const int cleanInterval = (intervalSec >= 1 && intervalSec <= 30) ? intervalSec : 2;
    const QString envPath = sysmonEnvFilePath();
    QDir().mkpath(QFileInfo(envPath).absolutePath());
    QFile envFile(envPath);
    if (!envFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errOut) {
            *errOut = QStringLiteral("Failed to write %1").arg(envPath);
        }
        return false;
    }
    envFile.write(QStringLiteral("U880_SYSMON_INTERVAL=%1\n").arg(cleanInterval).toUtf8());
    envFile.close();
    m_sysmonInterval = cleanInterval;
    if (outInterval) {
        *outInterval = cleanInterval;
    }
    return true;
}

void KcmU880Tools::setSysmonNotify(bool enable, int intervalSec)
{
    if (m_sysmonNotifyBusy) {
        return;
    }
    if (enable) {
        QString err;
        if (!writeSysmonEnv(intervalSec, nullptr, &err)) {
            m_sysmonError = err;
            Q_EMIT sysmonErrorChanged();
            return;
        }
    }

    m_sysmonNotifyBusy = true;
    m_sysmonError.clear();
    Q_EMIT sysmonBusyChanged();
    Q_EMIT sysmonErrorChanged();

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc, enable](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardError() + proc->readAllStandardOutput()).trimmed();
        m_sysmonNotifyBusy = false;
        if (exitCode != 0) {
            m_sysmonError = out.isEmpty()
                ? QStringLiteral("Failed to %1 u880-sysmon-notify.service.").arg(enable ? QStringLiteral("enable") : QStringLiteral("disable"))
                : out;
        } else {
            m_sysmonError.clear();
        }
        Q_EMIT sysmonBusyChanged();
        Q_EMIT sysmonErrorChanged();
        refreshSysmon();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {QStringLiteral("--user"), enable ? QStringLiteral("enable") : QStringLiteral("disable"),
                 QStringLiteral("--now"), QStringLiteral("u880-sysmon-notify.service")});
}

void KcmU880Tools::setSysmonInterval(int intervalSec)
{
    if (m_sysmonNotifyBusy) {
        return;
    }
    QString err;
    if (!writeSysmonEnv(intervalSec, nullptr, &err)) {
        m_sysmonError = err;
        Q_EMIT sysmonErrorChanged();
        return;
    }
    m_sysmonError.clear();
    Q_EMIT sysmonErrorChanged();
    Q_EMIT sysmonChanged();

    if (!m_sysmonNotifyOn) {
        return;
    }

    m_sysmonNotifyBusy = true;
    Q_EMIT sysmonBusyChanged();

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardError() + proc->readAllStandardOutput()).trimmed();
        m_sysmonNotifyBusy = false;
        if (exitCode != 0) {
            m_sysmonError = out.isEmpty() ? QStringLiteral("Failed to restart u880-sysmon-notify.service.") : out;
        } else {
            m_sysmonError.clear();
        }
        Q_EMIT sysmonBusyChanged();
        Q_EMIT sysmonErrorChanged();
        refreshSysmon();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {QStringLiteral("--user"), QStringLiteral("restart"), QStringLiteral("u880-sysmon-notify.service")});
}

void KcmU880Tools::openSystemMonitor()
{
    QProcess::startDetached(QStringLiteral("plasma-systemmonitor"), {});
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

K_PLUGIN_CLASS_WITH_JSON(KcmU880Tools, "kcm_u880tools.json")

#include "kcm_u880tools.moc"
