// SPDX-License-Identifier: GPL-2.0-or-later
#include "kcm_u880tools.h"

#include <KPluginFactory>
#include <QDir>
#include <QFile>
#include <QProcess>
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
    return 0;
}

QString KcmU880Tools::wireplumberConfDir()
{
    const QString cfgHome = qEnvironmentVariable(
        "XDG_CONFIG_HOME",
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
    return cfgHome + QStringLiteral("/wireplumber/wireplumber.conf.d");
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

K_PLUGIN_CLASS_WITH_JSON(KcmU880Tools, "kcm_u880tools.json")

#include "kcm_u880tools.moc"
