// SPDX-License-Identifier: GPL-2.0-or-later
#include "kcm_u880tools.h"

#include <KPluginFactory>
#include <QDir>
#include <QFile>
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

} // namespace

KcmU880Tools::KcmU880Tools(QObject *parent, const KPluginMetaData &metaData)
    : KQuickConfigModule(parent, metaData)
    , m_initialTab(consumeInitialTab())
{
    setButtons(KQuickConfigModule::NoAdditionalButton);
    refreshBattery();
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

void KcmU880Tools::refreshNpu()
{
    const QString cdspState = readSysfsText(
        QStringLiteral("/sys/class/remoteproc/remoteproc2/state"), QStringLiteral("unknown"));
    const bool cdspRunning = (cdspState == QLatin1String("running"));
    const bool devExists = QFileInfo::exists(QStringLiteral("/dev/fastrpc-cdsp"));

    QVariantList models;
    const QDir modelsDir(QDir::homePath() + QStringLiteral("/models"));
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

    QString envModel;
    int envCtx = 4096;
    int envPort = 8080;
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
            const QString val = line.mid(eq + 1).trimmed();
            if (key == QLatin1String("U880_LLM_MODEL")) {
                envModel = val;
            } else if (key == QLatin1String("U880_LLM_CTX")) {
                bool ok = false;
                const int parsed = val.toInt(&ok);
                if (ok && (parsed == 2048 || parsed == 4096 || parsed == 8192)) {
                    envCtx = parsed;
                }
            } else if (key == QLatin1String("U880_LLM_PORT")) {
                bool ok = false;
                const int parsed = val.toInt(&ok);
                if (ok && parsed >= 1024 && parsed <= 65535) {
                    envPort = parsed;
                }
            }
        }
    }

    if (envModel.isEmpty() && !models.isEmpty()) {
        envModel = models.first().toMap().value(QStringLiteral("path")).toString();
    }
    m_llmServerModel = envModel;
    m_llmServerCtx = envCtx;
    m_llmServerPort = envPort;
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
}

void KcmU880Tools::setLlmServer(bool enable, const QString &modelPath, int ctx, int port)
{
    if (m_llmServerBusy) {
        return;
    }

    const int cleanPort = (port >= 1024 && port <= 65535) ? port : 8080;
    const int cleanCtx = (ctx >= 512 && ctx <= 131072) ? ctx : 4096;
    QString cleanModel = modelPath.trimmed();
    cleanModel.remove(QLatin1Char('\n'));
    cleanModel.remove(QLatin1Char('\r'));

    if (enable) {
        if (cleanModel.isEmpty() || !QFileInfo::exists(cleanModel)) {
            m_npuError = QStringLiteral("No GGUF model selected or file is missing.");
            Q_EMIT npuErrorChanged();
            return;
        }
        const QString envPath = llmEnvFilePath();
        QDir().mkpath(QFileInfo(envPath).absolutePath());
        QFile envFile(envPath);
        if (!envFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            m_npuError = QStringLiteral("Failed to write %1").arg(envPath);
            Q_EMIT npuErrorChanged();
            return;
        }
        const QString payload = QStringLiteral("U880_LLM_MODEL=%1\nU880_LLM_CTX=%2\nU880_LLM_PORT=%3\n")
                                    .arg(cleanModel)
                                    .arg(cleanCtx)
                                    .arg(cleanPort);
        envFile.write(payload.toUtf8());
        envFile.close();
    }

    m_llmServerBusy = true;
    m_npuError.clear();
    Q_EMIT llmServerBusyChanged();
    Q_EMIT npuErrorChanged();

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc, enable, cleanPort](int exitCode, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardError() + proc->readAllStandardOutput()).trimmed();
        m_llmServerBusy = false;
        if (exitCode != 0) {
            m_npuError = out.isEmpty()
                ? QStringLiteral("Failed to %1 u880-llm-server.service.").arg(enable ? QStringLiteral("start") : QStringLiteral("stop"))
                : out;
        } else {
            m_npuError.clear();
            m_npuResultText = enable
                ? QStringLiteral("Local AI Server started on http://127.0.0.1:%1").arg(cleanPort)
                : QStringLiteral("Local AI Server stopped.");
            Q_EMIT npuResultChanged();
        }
        Q_EMIT llmServerBusyChanged();
        Q_EMIT npuErrorChanged();
        refreshNpu();
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"),
                {QStringLiteral("--user"), enable ? QStringLiteral("start") : QStringLiteral("stop"), QStringLiteral("u880-llm-server.service")});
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
        env.insert(QStringLiteral("U880_LLM_MODEL"), modelPath.trimmed());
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
