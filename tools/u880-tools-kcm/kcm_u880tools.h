// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <KQuickConfigModule>
#include <QFileSystemWatcher>
#include <QVariantList>
#include <QVariantMap>

class KcmU880Tools : public KQuickConfigModule
{
    Q_OBJECT

    Q_PROPERTY(int initialTab READ initialTab NOTIFY initialTabChanged)
    Q_PROPERTY(int initialSubTab READ initialSubTab NOTIFY initialTabChanged)

    Q_PROPERTY(bool bypassOn READ bypassOn NOTIFY batteryChanged)
    Q_PROPERTY(int chargeLimit READ chargeLimit NOTIFY batteryChanged)
    Q_PROPERTY(QString batteryText READ batteryText NOTIFY batteryChanged)
    Q_PROPERTY(QString usbText READ usbText NOTIFY batteryChanged)
    Q_PROPERTY(QString bypassError READ bypassError NOTIFY bypassErrorChanged)

    // Plug-in automation & auto charge bypass
    Q_PROPERTY(QVariantMap plugConfig READ plugConfig NOTIFY plugConfigChanged)
    Q_PROPERTY(QString plugError READ plugError NOTIFY plugErrorChanged)

    // Performance & thermals
    Q_PROPERTY(QString perfMode READ perfMode NOTIFY perfChanged)
    Q_PROPERTY(QString thermalText READ thermalText NOTIFY perfChanged)
    Q_PROPERTY(QString gpuText READ gpuText NOTIFY perfChanged)
    Q_PROPERTY(QString zramText READ zramText NOTIFY perfChanged)
    Q_PROPERTY(QString zramSize READ zramSize NOTIFY perfChanged)

    // Display & Sensors
    Q_PROPERTY(int refreshRate READ refreshRate NOTIFY displayChanged)
    Q_PROPERTY(bool autoBrightnessOn READ autoBrightnessOn NOTIFY displayChanged)
    Q_PROPERTY(QString luxText READ luxText NOTIFY displayChanged)
    Q_PROPERTY(bool oskAutoHideOn READ oskAutoHideOn NOTIFY displayChanged)
    Q_PROPERTY(QString oskKeyboardText READ oskKeyboardText NOTIFY displayChanged)
    Q_PROPERTY(QString orientationText READ orientationText NOTIFY displayChanged)
    Q_PROPERTY(bool hallLidOn READ hallLidOn NOTIFY sensorsChanged)
    Q_PROPERTY(QString hallLidState READ hallLidState NOTIFY sensorsChanged)
    Q_PROPERTY(bool gyroServerOn READ gyroServerOn NOTIFY sensorsChanged)
    Q_PROPERTY(bool sensorActionBusy READ sensorActionBusy NOTIFY sensorActionBusyChanged)
    Q_PROPERTY(QString sensorStatusText READ sensorStatusText NOTIFY sensorsChanged)

    // Speakers auto-rotate
    Q_PROPERTY(bool speakerRotateOn READ speakerRotateOn NOTIFY audioChanged)
    Q_PROPERTY(QString speakerMapText READ speakerMapText NOTIFY audioChanged)

    // Hardware: Flashlight, Haptics, USB-C, System/DSPs
    Q_PROPERTY(int flashBrightness READ flashBrightness NOTIFY hardwareChanged)
    Q_PROPERTY(int flashSavedBrightness READ flashSavedBrightness NOTIFY hardwareChanged)
    Q_PROPERTY(int flashMaxBrightness READ flashMaxBrightness CONSTANT)
    Q_PROPERTY(QString hapticProfile READ hapticProfile NOTIFY hardwareChanged)
    Q_PROPERTY(QString usbcRoleText READ usbcRoleText NOTIFY hardwareChanged)
    Q_PROPERTY(QString dpStatusText READ dpStatusText NOTIFY hardwareChanged)
    Q_PROPERTY(QString remoteprocText READ remoteprocText NOTIFY hardwareChanged)
    Q_PROPERTY(QString systemInfoText READ systemInfoText NOTIFY hardwareChanged)
    Q_PROPERTY(QString hardwareStatusText READ hardwareStatusText NOTIFY hardwareChanged)

    // Services: Droidloom + managed services
    Q_PROPERTY(bool droidloomOn READ droidloomOn NOTIFY servicesChanged)
    Q_PROPERTY(bool droidloomBusy READ droidloomBusy NOTIFY servicesBusyChanged)
    Q_PROPERTY(QString droidloomStatusText READ droidloomStatusText NOTIFY servicesChanged)
    Q_PROPERTY(QString droidloomInstallText READ droidloomInstallText NOTIFY servicesChanged)
    Q_PROPERTY(QString servicesError READ servicesError NOTIFY servicesErrorChanged)
    Q_PROPERTY(QVariantList managedServices READ managedServices NOTIFY servicesChanged)

    // Gaming & Compatibility setup (Steam ARM64, Proton ARM64, FEX, DXVK, VKD3D)
    Q_PROPERTY(QVariantMap compatStatus READ compatStatus NOTIFY compatChanged)
    Q_PROPERTY(bool compatBusy READ compatBusy NOTIFY compatBusyChanged)
    Q_PROPERTY(QString compatActionLabel READ compatActionLabel NOTIFY compatBusyChanged)
    Q_PROPERTY(QString compatResultText READ compatResultText NOTIFY compatResultChanged)
    Q_PROPERTY(QString compatError READ compatError NOTIFY compatErrorChanged)

    Q_PROPERTY(bool a2dpOn READ a2dpOn NOTIFY audioChanged)
    Q_PROPERTY(bool a2dpBusy READ a2dpBusy NOTIFY a2dpBusyChanged)
    Q_PROPERTY(QVariantList a2dpTargets READ a2dpTargets NOTIFY audioChanged)
    Q_PROPERTY(QVariantList a2dpCodecs READ a2dpCodecs NOTIFY audioChanged)
    Q_PROPERTY(QString a2dpActiveCodec READ a2dpActiveCodec NOTIFY audioChanged)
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

    Q_PROPERTY(QStringList dspPresets READ dspPresets NOTIFY dspChanged)
    Q_PROPERTY(QString dspActivePreset READ dspActivePreset NOTIFY dspChanged)
    Q_PROPERTY(QVariantMap dspConfig READ dspConfig NOTIFY dspChanged)
    Q_PROPERTY(QString dspPresetsDir READ dspPresetsDir CONSTANT)
    Q_PROPERTY(bool dspBusy READ dspBusy NOTIFY dspBusyChanged)
    Q_PROPERTY(QString dspError READ dspError NOTIFY dspErrorChanged)

public:
    explicit KcmU880Tools(QObject *parent, const KPluginMetaData &metaData);
    ~KcmU880Tools() override = default;

    int initialTab() const { return m_initialTab; }
    int initialSubTab() const { return m_initialSubTab; }

    bool bypassOn() const { return m_bypassOn; }
    int chargeLimit() const { return m_chargeLimit; }
    QString batteryText() const { return m_batteryText; }
    QString usbText() const { return m_usbText; }
    QString bypassError() const { return m_bypassError; }

    QVariantMap plugConfig() const { return m_plugConfig; }
    QString plugError() const { return m_plugError; }

    QString perfMode() const { return m_perfMode; }
    QString thermalText() const { return m_thermalText; }
    QString gpuText() const { return m_gpuText; }
    QString zramText() const { return m_zramText; }
    QString zramSize() const { return m_zramSize; }

    int refreshRate() const { return m_refreshRate; }
    bool autoBrightnessOn() const { return m_autoBrightnessOn; }
    QString luxText() const { return m_luxText; }
    bool oskAutoHideOn() const { return m_oskAutoHideOn; }
    QString oskKeyboardText() const { return m_oskKeyboardText; }
    QString orientationText() const { return m_orientationText; }
    bool hallLidOn() const { return m_hallLidOn; }
    QString hallLidState() const { return m_hallLidState; }
    bool gyroServerOn() const { return m_gyroServerOn; }
    bool sensorActionBusy() const { return m_sensorActionBusy; }
    QString sensorStatusText() const { return m_sensorStatusText; }

    bool speakerRotateOn() const { return m_speakerRotateOn; }
    QString speakerMapText() const { return m_speakerMapText; }

    int flashBrightness() const { return m_flashBrightness; }
    int flashSavedBrightness() const { return m_flashSavedBrightness; }
    int flashMaxBrightness() const { return m_flashMaxBrightness; }
    QString hapticProfile() const { return m_hapticProfile; }
    QString usbcRoleText() const { return m_usbcRoleText; }
    QString dpStatusText() const { return m_dpStatusText; }
    QString remoteprocText() const { return m_remoteprocText; }
    QString systemInfoText() const { return m_systemInfoText; }
    QString hardwareStatusText() const { return m_hardwareStatusText; }

    bool droidloomOn() const { return m_droidloomOn; }
    bool droidloomBusy() const { return m_droidloomBusy; }
    QString droidloomStatusText() const { return m_droidloomStatusText; }
    QString droidloomInstallText() const { return m_droidloomInstallText; }
    QString servicesError() const { return m_servicesError; }
    QVariantList managedServices() const { return m_managedServices; }

    QVariantMap compatStatus() const { return m_compatStatus; }
    bool compatBusy() const { return m_compatBusy; }
    QString compatActionLabel() const { return m_compatActionLabel; }
    QString compatResultText() const { return m_compatResultText; }
    QString compatError() const { return m_compatError; }

    bool a2dpOn() const { return m_a2dpOn; }
    bool a2dpBusy() const { return m_a2dpBusy; }
    QVariantList a2dpTargets() const { return m_a2dpTargets; }
    QVariantList a2dpCodecs() const { return m_a2dpCodecs; }
    QString a2dpActiveCodec() const { return m_a2dpActiveCodec; }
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

    QStringList dspPresets() const { return m_dspPresets; }
    QString dspActivePreset() const { return m_dspActivePreset; }
    QVariantMap dspConfig() const { return m_dspConfig; }
    QString dspPresetsDir() const;
    bool dspBusy() const { return m_dspBusy; }
    QString dspError() const { return m_dspError; }

    Q_INVOKABLE void refreshBattery();
    Q_INVOKABLE void setBypass(bool enable);
    Q_INVOKABLE void setChargeLimit(int pct);

    Q_INVOKABLE void refreshAudio();
    Q_INVOKABLE void setA2dp(bool enable, const QString &mac, bool autoConnect);
    Q_INVOKABLE void reconnectA2dp(const QString &mac);
    Q_INVOKABLE void refreshA2dpCodecs(const QString &mac);
    Q_INVOKABLE void setA2dpCodec(const QString &mac, const QString &profile);
    Q_INVOKABLE void setAuracast(bool enable, const QString &name, const QString &preset, const QString &code);

    Q_INVOKABLE void refreshNpu();
    Q_INVOKABLE void scanModelsDir(const QString &dir);
    Q_INVOKABLE void saveLlmConfig(const QVariantMap &cfg);
    Q_INVOKABLE void setLlmServer(bool enable, const QVariantMap &cfg);
    Q_INVOKABLE void restartLlmServer(const QVariantMap &cfg);
    Q_INVOKABLE void setLlmStartOnBoot(bool enable, const QVariantMap &cfg);
    Q_INVOKABLE void runNpuCheck();
    Q_INVOKABLE void runNpuBench(const QString &modelPath);
    Q_INVOKABLE void buildLlamaCpp();
    Q_INVOKABLE void downloadGemma4(const QString &modelsDir);

    Q_INVOKABLE void refreshDsp();
    Q_INVOKABLE void setDspPreset(const QString &preset);
    Q_INVOKABLE void applyDspConfig(const QVariantMap &cfg);
    Q_INVOKABLE void saveDspPreset(const QString &name, const QVariantMap &cfg);
    Q_INVOKABLE void deleteDspPreset(const QString &name);
    Q_INVOKABLE void openDspPresetsDir();

    Q_INVOKABLE void refreshPlugConfig();
    Q_INVOKABLE void savePlugConfig(const QVariantMap &cfg);

    Q_INVOKABLE void refreshPerf();
    Q_INVOKABLE void setPerfMode(const QString &mode);
    Q_INVOKABLE void setZramSize(const QString &size);

    Q_INVOKABLE void refreshDisplaySensors();
    Q_INVOKABLE void setRefreshRate(int hz);
    Q_INVOKABLE void setAutoBrightness(bool enable);
    Q_INVOKABLE void setOskAutoHide(bool enable);
    Q_INVOKABLE void setHallLid(bool enable);
    Q_INVOKABLE void setGyroServer(bool enable);
    Q_INVOKABLE void restartSensorStack();

    Q_INVOKABLE void setSpeakerRotate(bool enable);

    Q_INVOKABLE void refreshHardware();
    Q_INVOKABLE void setFlashBrightness(int val);
    Q_INVOKABLE void toggleFlash(bool enable);
    Q_INVOKABLE void setHapticProfile(const QString &profile);
    Q_INVOKABLE void testRumble();
    Q_INVOKABLE void retrainUsbC();

    Q_INVOKABLE void refreshServices();
    Q_INVOKABLE void setDroidloom(bool enable);
    Q_INVOKABLE void restartDroidloom();
    Q_INVOKABLE void copyDroidloomInstallCmd();
    Q_INVOKABLE void toggleManagedService(const QString &unit, bool isUser, bool enable);

    Q_INVOKABLE void refreshCompat();
    Q_INVOKABLE void runCompatAction(const QString &action, const QString &label);

Q_SIGNALS:
    void initialTabChanged();
    void batteryChanged();
    void bypassErrorChanged();
    void plugConfigChanged();
    void plugErrorChanged();
    void perfChanged();
    void displayChanged();
    void sensorsChanged();
    void sensorActionBusyChanged();
    void hardwareChanged();
    void servicesChanged();
    void servicesBusyChanged();
    void servicesErrorChanged();
    void compatChanged();
    void compatBusyChanged();
    void compatResultChanged();
    void compatErrorChanged();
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
    void dspChanged();
    void dspBusyChanged();
    void dspErrorChanged();

private:
    void runAudioAction(const QStringList &args, bool isA2dp);
    void updateModelsList(const QString &dirPath, const QString &preferredModel = QString());
    bool writeLlmEnvConfig(const QVariantMap &cfg, bool requireModelIfEager, int *outPort, QString *errOut);
    void runSystemctlUserLlm(const QStringList &args, const QString &successText, const QString &failFallback);
    static void consumeInitialTab(int *mainTab, int *subTab);
    static QString wireplumberConfDir();
    static QString llmEnvFilePath();
    static QString plugConfigFilePath();

    int m_initialTab = 0;
    int m_initialSubTab = 0;

    bool m_bypassOn = false;
    int m_chargeLimit = 100;
    QString m_batteryText;
    QString m_usbText;
    QString m_bypassError;

    QVariantMap m_plugConfig;
    QString m_plugError;

    QString m_perfMode = QStringLiteral("balanced");
    QString m_thermalText;
    QString m_gpuText;
    QString m_zramText;
    QString m_zramSize = QStringLiteral("6G");

    int m_refreshRate = 60;
    bool m_autoBrightnessOn = true;
    QString m_luxText = QStringLiteral("—");
    bool m_oskAutoHideOn = false;
    QString m_oskKeyboardText = QStringLiteral("None");
    QString m_orientationText = QStringLiteral("—");
    bool m_hallLidOn = false;
    QString m_hallLidState = QStringLiteral("Unknown");
    bool m_gyroServerOn = false;
    bool m_sensorActionBusy = false;
    QString m_sensorStatusText;

    bool m_speakerRotateOn = true;
    QString m_speakerMapText = QStringLiteral("—");

    int m_flashBrightness = 0;
    int m_flashSavedBrightness = 128;
    int m_flashMaxBrightness = 255;
    QString m_hapticProfile = QStringLiteral("full");
    QString m_usbcRoleText;
    QString m_dpStatusText;
    QString m_remoteprocText;
    QString m_systemInfoText;
    QString m_hardwareStatusText;

    bool m_droidloomOn = false;
    bool m_droidloomBusy = false;
    QString m_droidloomStatusText;
    QString m_droidloomInstallText;
    QString m_servicesError;
    QVariantList m_managedServices;

    QVariantMap m_compatStatus;
    bool m_compatBusy = false;
    QString m_compatActionLabel;
    QString m_compatResultText;
    QString m_compatError;

    bool m_a2dpOn = false;
    bool m_a2dpBusy = false;
    QVariantList m_a2dpTargets;
    QVariantList m_a2dpCodecs;
    QString m_a2dpActiveCodec;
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

    QStringList m_dspPresets = {QStringLiteral("Off")};
    QString m_dspActivePreset = QStringLiteral("Off");
    QVariantMap m_dspConfig;
    bool m_dspBusy = false;
    QString m_dspError;
    QFileSystemWatcher m_dspWatcher;
};
