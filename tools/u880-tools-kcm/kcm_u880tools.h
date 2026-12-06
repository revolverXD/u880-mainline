// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <KQuickConfigModule>
#include <QVariantList>

class KcmU880Tools : public KQuickConfigModule
{
    Q_OBJECT

    Q_PROPERTY(int initialTab READ initialTab NOTIFY initialTabChanged)

    Q_PROPERTY(bool bypassOn READ bypassOn NOTIFY batteryChanged)
    Q_PROPERTY(int chargeLimit READ chargeLimit NOTIFY batteryChanged)
    Q_PROPERTY(QString batteryText READ batteryText NOTIFY batteryChanged)
    Q_PROPERTY(QString usbText READ usbText NOTIFY batteryChanged)
    Q_PROPERTY(QString bypassError READ bypassError NOTIFY bypassErrorChanged)

    Q_PROPERTY(bool a2dpOn READ a2dpOn NOTIFY audioChanged)
    Q_PROPERTY(bool a2dpBusy READ a2dpBusy NOTIFY a2dpBusyChanged)
    Q_PROPERTY(QVariantList a2dpTargets READ a2dpTargets NOTIFY audioChanged)
    Q_PROPERTY(QString activeSink READ activeSink NOTIFY audioChanged)
    Q_PROPERTY(QString a2dpError READ a2dpError NOTIFY a2dpErrorChanged)

    Q_PROPERTY(bool auracastOn READ auracastOn NOTIFY audioChanged)
    Q_PROPERTY(bool auracastBusy READ auracastBusy NOTIFY auracastBusyChanged)
    Q_PROPERTY(QString auracastError READ auracastError NOTIFY auracastErrorChanged)

public:
    explicit KcmU880Tools(QObject *parent, const KPluginMetaData &metaData);
    ~KcmU880Tools() override = default;

    int initialTab() const { return m_initialTab; }

    bool bypassOn() const { return m_bypassOn; }
    int chargeLimit() const { return m_chargeLimit; }
    QString batteryText() const { return m_batteryText; }
    QString usbText() const { return m_usbText; }
    QString bypassError() const { return m_bypassError; }

    bool a2dpOn() const { return m_a2dpOn; }
    bool a2dpBusy() const { return m_a2dpBusy; }
    QVariantList a2dpTargets() const { return m_a2dpTargets; }
    QString activeSink() const { return m_activeSink; }
    QString a2dpError() const { return m_a2dpError; }

    bool auracastOn() const { return m_auracastOn; }
    bool auracastBusy() const { return m_auracastBusy; }
    QString auracastError() const { return m_auracastError; }

    Q_INVOKABLE void refreshBattery();
    Q_INVOKABLE void setBypass(bool enable);
    Q_INVOKABLE void setChargeLimit(int pct);

    Q_INVOKABLE void refreshAudio();
    Q_INVOKABLE void setA2dp(bool enable, const QString &mac, bool autoConnect);
    Q_INVOKABLE void reconnectA2dp(const QString &mac);
    Q_INVOKABLE void setAuracast(bool enable, const QString &name, const QString &preset, const QString &code);

Q_SIGNALS:
    void initialTabChanged();
    void batteryChanged();
    void bypassErrorChanged();
    void audioChanged();
    void a2dpBusyChanged();
    void a2dpErrorChanged();
    void auracastBusyChanged();
    void auracastErrorChanged();

private:
    void runAudioAction(const QStringList &args, bool isA2dp);
    static int consumeInitialTab();
    static QString wireplumberConfDir();

    int m_initialTab = 0;

    bool m_bypassOn = false;
    int m_chargeLimit = 100;
    QString m_batteryText;
    QString m_usbText;
    QString m_bypassError;

    bool m_a2dpOn = false;
    bool m_a2dpBusy = false;
    QVariantList m_a2dpTargets;
    QString m_activeSink = QStringLiteral("(checking...)");
    QString m_a2dpError;

    bool m_auracastOn = false;
    bool m_auracastBusy = false;
    QString m_auracastError;
};
