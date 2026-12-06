// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <KQuickConfigModule>
#include <QVariantList>
#include <QVariantMap>

class KcmU880Tools : public KQuickConfigModule
{
    Q_OBJECT

    Q_PROPERTY(int initialTab READ initialTab NOTIFY initialTabChanged)

    Q_PROPERTY(bool bypassOn READ bypassOn NOTIFY batteryChanged)
    Q_PROPERTY(int chargeLimit READ chargeLimit NOTIFY batteryChanged)
    Q_PROPERTY(QString batteryText READ batteryText NOTIFY batteryChanged)
    Q_PROPERTY(QString usbText READ usbText NOTIFY batteryChanged)
    Q_PROPERTY(QString bypassError READ bypassError NOTIFY bypassErrorChanged)

    Q_PROPERTY(bool sysmonNotifyOn READ sysmonNotifyOn NOTIFY sysmonChanged)
    Q_PROPERTY(bool sysmonNotifyBusy READ sysmonNotifyBusy NOTIFY sysmonBusyChanged)
    Q_PROPERTY(int sysmonInterval READ sysmonInterval NOTIFY sysmonChanged)
    Q_PROPERTY(QString sysmonError READ sysmonError NOTIFY sysmonErrorChanged)

    Q_PROPERTY(bool a2dpOn READ a2dpOn NOTIFY audioChanged)
    Q_PROPERTY(bool a2dpBusy READ a2dpBusy NOTIFY a2dpBusyChanged)
    Q_PROPERTY(QVariantList a2dpTargets READ a2dpTargets NOTIFY audioChanged)
    Q_PROPERTY(QString activeSink READ activeSink NOTIFY audioChanged)
    Q_PROPERTY(QString a2dpError READ a2dpError NOTIFY a2dpErrorChanged)

    Q_PROPERTY(bool auracastOn READ auracastOn NOTIFY audioChanged)
    Q_PROPERTY(bool auracastBusy READ auracastBusy NOTIFY auracastBusyChanged)
    Q_PROPERTY(QString auracastError READ auracastError NOTIFY auracastErrorChanged)

    Q_PROPERTY(bool npuReady READ npuReady NOTIFY npuChanged)
    Q_PROPERTY(QString npuStatusText READ npuStatusText NOTIFY npuChanged)
    Q_PROPERTY(QVariantList npuModels READ npuModels NOTIFY npuChanged)
    Q_PROPERTY(bool llmServerOn READ llmServerOn NOTIFY npuChanged)
    Q_PROPERTY(bool llmServerBusy READ llmServerBusy NOTIFY llmServerBusyChanged)
    Q_PROPERTY(bool llmStartOnBoot READ llmStartOnBoot NOTIFY npuChanged)
    Q_PROPERTY(QString llmModelsDir READ llmModelsDir NOTIFY npuChanged)
    Q_PROPERTY(QString llmServerModel READ llmServerModel NOTIFY npuChanged)
    Q_PROPERTY(bool llmLazyLoad READ llmLazyLoad NOTIFY npuChanged)
    Q_PROPERTY(int llmIdleSeconds READ llmIdleSeconds NOTIFY npuChanged)
    Q_PROPERTY(QString llmReasoning READ llmReasoning NOTIFY npuChanged)
    Q_PROPERTY(QString llmFlashAttn READ llmFlashAttn NOTIFY npuChanged)
    Q_PROPERTY(QString llmKvCache READ llmKvCache NOTIFY npuChanged)
    Q_PROPERTY(int llmParallel READ llmParallel NOTIFY npuChanged)
    Q_PROPERTY(int llmServerCtx READ llmServerCtx NOTIFY npuChanged)
    Q_PROPERTY(int llmServerPort READ llmServerPort NOTIFY npuChanged)
    Q_PROPERTY(bool llmLanAccess READ llmLanAccess NOTIFY npuChanged)
    Q_PROPERTY(bool llmWebUi READ llmWebUi NOTIFY npuChanged)
    Q_PROPERTY(bool llmJinja READ llmJinja NOTIFY npuChanged)
    Q_PROPERTY(QString llmHfToken READ llmHfToken NOTIFY npuChanged)
    Q_PROPERTY(QString llmExtraArgs READ llmExtraArgs NOTIFY npuChanged)
    Q_PROPERTY(bool npuActionBusy READ npuActionBusy NOTIFY npuActionBusyChanged)
    Q_PROPERTY(QString npuActionLabel READ npuActionLabel NOTIFY npuActionBusyChanged)
    Q_PROPERTY(QString npuResultText READ npuResultText NOTIFY npuResultChanged)
    Q_PROPERTY(QString npuError READ npuError NOTIFY npuErrorChanged)

public:
    explicit KcmU880Tools(QObject *parent, const KPluginMetaData &metaData);
    ~KcmU880Tools() override = default;

    int initialTab() const { return m_initialTab; }

    bool bypassOn() const { return m_bypassOn; }
    int chargeLimit() const { return m_chargeLimit; }
    QString batteryText() const { return m_batteryText; }
    QString usbText() const { return m_usbText; }
    QString bypassError() const { return m_bypassError; }

    bool sysmonNotifyOn() const { return m_sysmonNotifyOn; }
    bool sysmonNotifyBusy() const { return m_sysmonNotifyBusy; }
    int sysmonInterval() const { return m_sysmonInterval; }
    QString sysmonError() const { return m_sysmonError; }

    bool a2dpOn() const { return m_a2dpOn; }
    bool a2dpBusy() const { return m_a2dpBusy; }
    QVariantList a2dpTargets() const { return m_a2dpTargets; }
    QString activeSink() const { return m_activeSink; }
    QString a2dpError() const { return m_a2dpError; }

    bool auracastOn() const { return m_auracastOn; }
    bool auracastBusy() const { return m_auracastBusy; }
    QString auracastError() const { return m_auracastError; }

    bool npuReady() const { return m_npuReady; }
    QString npuStatusText() const { return m_npuStatusText; }
    QVariantList npuModels() const { return m_npuModels; }
    bool llmServerOn() const { return m_llmServerOn; }
    bool llmServerBusy() const { return m_llmServerBusy; }
    bool llmStartOnBoot() const { return m_llmStartOnBoot; }
    QString llmModelsDir() const { return m_llmModelsDir; }
    QString llmServerModel() const { return m_llmServerModel; }
    bool llmLazyLoad() const { return m_llmLazyLoad; }
    int llmIdleSeconds() const { return m_llmIdleSeconds; }
    QString llmReasoning() const { return m_llmReasoning; }
    QString llmFlashAttn() const { return m_llmFlashAttn; }
    QString llmKvCache() const { return m_llmKvCache; }
    int llmParallel() const { return m_llmParallel; }
    int llmServerCtx() const { return m_llmServerCtx; }
    int llmServerPort() const { return m_llmServerPort; }
    bool llmLanAccess() const { return m_llmLanAccess; }
    bool llmWebUi() const { return m_llmWebUi; }
    bool llmJinja() const { return m_llmJinja; }
    QString llmHfToken() const { return m_llmHfToken; }
    QString llmExtraArgs() const { return m_llmExtraArgs; }
    bool npuActionBusy() const { return m_npuActionBusy; }
    QString npuActionLabel() const { return m_npuActionLabel; }
    QString npuResultText() const { return m_npuResultText; }
    QString npuError() const { return m_npuError; }

    Q_INVOKABLE void refreshBattery();
    Q_INVOKABLE void setBypass(bool enable);
    Q_INVOKABLE void setChargeLimit(int pct);

    Q_INVOKABLE void refreshSysmon();
    Q_INVOKABLE void setSysmonNotify(bool enable, int intervalSec);
    Q_INVOKABLE void setSysmonInterval(int intervalSec);
    Q_INVOKABLE void openSystemMonitor();

    Q_INVOKABLE void refreshAudio();
    Q_INVOKABLE void setA2dp(bool enable, const QString &mac, bool autoConnect);
    Q_INVOKABLE void reconnectA2dp(const QString &mac);
    Q_INVOKABLE void setAuracast(bool enable, const QString &name, const QString &preset, const QString &code);

    Q_INVOKABLE void refreshNpu();
    Q_INVOKABLE void scanModelsDir(const QString &dir);
    Q_INVOKABLE void saveLlmConfig(const QVariantMap &cfg);
    Q_INVOKABLE void setLlmServer(bool enable, const QVariantMap &cfg);
    Q_INVOKABLE void restartLlmServer(const QVariantMap &cfg);
    Q_INVOKABLE void setLlmStartOnBoot(bool enable, const QVariantMap &cfg);
    Q_INVOKABLE void runNpuCheck();
    Q_INVOKABLE void runNpuBench(const QString &modelPath);

Q_SIGNALS:
    void initialTabChanged();
    void batteryChanged();
    void bypassErrorChanged();
    void sysmonChanged();
    void sysmonBusyChanged();
    void sysmonErrorChanged();
    void audioChanged();
    void a2dpBusyChanged();
    void a2dpErrorChanged();
    void auracastBusyChanged();
    void auracastErrorChanged();
    void npuChanged();
    void llmServerBusyChanged();
    void npuActionBusyChanged();
    void npuResultChanged();
    void npuErrorChanged();

private:
    void runAudioAction(const QStringList &args, bool isA2dp);
    void updateModelsList(const QString &dirPath, const QString &preferredModel = QString());
    bool writeLlmEnvConfig(const QVariantMap &cfg, bool requireModelIfEager, int *outPort, QString *errOut);
    void runSystemctlUserLlm(const QStringList &args, const QString &successText, const QString &failFallback);
    static int consumeInitialTab();
    static QString wireplumberConfDir();
    static QString llmEnvFilePath();
    static QString sysmonEnvFilePath();
    bool writeSysmonEnv(int intervalSec, int *outInterval, QString *errOut);

    int m_initialTab = 0;

    bool m_bypassOn = false;
    int m_chargeLimit = 100;
    QString m_batteryText;
    QString m_usbText;
    QString m_bypassError;

    bool m_sysmonNotifyOn = false;
    bool m_sysmonNotifyBusy = false;
    int m_sysmonInterval = 2;
    QString m_sysmonError;

    bool m_a2dpOn = false;
    bool m_a2dpBusy = false;
    QVariantList m_a2dpTargets;
    QString m_activeSink = QStringLiteral("(checking...)");
    QString m_a2dpError;

    bool m_auracastOn = false;
    bool m_auracastBusy = false;
    QString m_auracastError;

    bool m_npuReady = false;
    QString m_npuStatusText = QStringLiteral("Checking CDSP & cdsprpcd…");
    QVariantList m_npuModels;
    bool m_llmServerOn = false;
    bool m_llmServerBusy = false;
    bool m_llmStartOnBoot = false;
    QString m_llmModelsDir;
    QString m_llmServerModel;
    bool m_llmLazyLoad = false;
    int m_llmIdleSeconds = 0;
    QString m_llmReasoning = QStringLiteral("auto");
    QString m_llmFlashAttn = QStringLiteral("on");
    QString m_llmKvCache = QStringLiteral("f16");
    int m_llmParallel = 1;
    int m_llmServerCtx = 4096;
    int m_llmServerPort = 8080;
    bool m_llmLanAccess = false;
    bool m_llmWebUi = true;
    bool m_llmJinja = true;
    QString m_llmHfToken;
    QString m_llmExtraArgs;
    bool m_npuActionBusy = false;
    QString m_npuActionLabel;
    QString m_npuResultText;
    QString m_npuError;
};
