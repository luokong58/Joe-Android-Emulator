#pragma once
#include "android/GrpcClient.h"
#include "android/LocationRoute.h"
#include "android/ProtoWire.h"
#include "android/Sdk.h"
#include "domain/Session.h"
#include "platform/Host.h"
#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QProcess>
#include <QTimer>

namespace joe {
class Manager final : public QObject {
    Q_OBJECT
public:
    explicit Manager(QObject* parent=nullptr);
    const Session& session() const {return current;}
    const Sdk& sdk() const {return paths;}
    const LaunchOptions& launchOptions() const {return options;}
    void setLaunchOptions(const LaunchOptions& opt);
    AvdProfile avdProfile(const QString& name) const {return profiles.value(name);}
    bool running() const {return active;}
    bool working() const {return busy;}
    bool grpcReady() const {return active && grpc.isConnected();}
    bool unifiedSession() const {return active && options.unifiedWindow && grpcPort > 0;}
    bool videoStreaming() const {return videoStreamId != 0;}
    bool landscape() const {return landscapeMode;}
    bool recording() const {return recorderProc != nullptr || recordStopping;}
    bool clipboardSync() const {return clipSyncEnabled;}
    bool sharedSync() const {return shareSyncEnabled;}
    QString sharedFolder() const {return shareDirPath;}
    bool routePlaying() const {return routeActive;}
    bool routePaused() const {return routePausedFlag;}
    int routeProgressPercent() const;
    GeoPoint currentLocation() const {return activeLocation;}
    GrpcClient& grpcClient() {return grpc;}
    bool canLaunch() const;
    bool canStop() const;
    bool canInstall() const;
    QString summary, engineVersion, adbVersion, acceleration, lastError, engineLog, lastInstall, lastScreenshot, lastRecording, lastTransfer, lastLocationStatus, lastNetworkStatus, deviceNetworkReadout;
    QStringList avds, apps, attached;
    QVector<AppEntry> appEntries;
    QVector<SystemImageInfo> systemImages;
    qint64 uptimeSeconds = 0;
    quint64 engineMemoryMB = 0;
    quint32 engineProcessCount = 0;
    int recordingSeconds = 0;
    void configure(Sdk config);
    QString createAvd(const CreateAvdSpec& spec);
    void start(const QString& name);
    void stop();
    void install(const QString& path);
    void launchApp(const QString& packageName);
    void uninstallApp(const QString& packageName);
    void captureScreenshot(const QString& savePath);
    void setClipboardSyncEnabled(bool enabled);
    void pushClipboardText(const QString& text, bool force = false);
    void pushFileToDevice(const QString& localFilePath);
    void setSharedFolder(const QString& dirPath);
    void setSharedSyncEnabled(bool enabled);
    void syncSharedFolderNow();
    void startRecording(const QString& targetLocalMp4 = {});
    void stopRecording();
    void setStaticLocation(double lat, double lon, double alt = 0.0);
    void startRoutePlayback(const QVector<GeoPoint>& route, double speedMps, bool loop);
    void pauseRoutePlayback();
    void resumeRoutePlayback();
    void stopRoutePlayback();
    void refreshNetworkStatus();
    void setWifiEnabled(bool enabled);
    void setMobileDataEnabled(bool enabled);
    void applyNetworkProfile(const QString& speedSpec, const QString& delaySpec);
    void applyHttpProxy(const QString& rawEndpoint);
    void clearHttpProxy();
    void sendTouch(const QVector<TouchPoint>& touches);
    void sendSystemKey(const QString& keyName);
    void sendKeyCode(int winVirtualKey, bool down);
    void sendTextInput(const QString& text);
    void sendVolumeKey(bool up);
    void toggleScreenRotation();
    void refreshApps();
    void inspect();
signals:
    void changed();
    void journal(QString line);
    void settingsValid();
    void ended();
    void screenshotSaved(QString path);
    void recordingSaved(QString path);
    void guestClipboardReceived(QString text);
    void locationUpdated(double lat, double lon);
    void videoFrameReceived(FrameImage frame);
private:
    using Callback=Runner::Callback;
    using Next=std::function<void()>;
    Runner runner;
    EngineJob job;
    GrpcClient grpc;
    QTimer timer;
    QTimer recordTimer;
    QTimer sharePollTimer;
    QTimer shareDebounceTimer;
    QTimer routeTimer;
    QFileSystemWatcher shareWatcher;
    QVector<GeoPoint> activeRoute;
    GeoPoint activeLocation{31.2304, 121.4737, 0.0};
    double routeTotalM = 0.0;
    double routeDistM = 0.0;
    double routeSpeedMps = 5.0;
    bool routeActive = false;
    bool routePausedFlag = false;
    bool routeLoopFlag = false;
    QProcess* recorderProc = nullptr;
    QString recordRemotePath, recordLocalPath;
    bool recordStopping = false;
    bool clipSyncEnabled = true;
    std::uint32_t clipStreamId = 0;
    std::uint32_t videoStreamId = 0;
    bool landscapeMode = false;
    QString lastSyncedClip;
    QString shareDirPath;
    bool shareSyncEnabled = false;
    bool shareSyncInFlight = false;
    QMap<QString, qint64> syncedLocalMtime;
    QMap<QString, qint64> syncedRemoteMtime;
    QElapsedTimer elapsed;
    QElapsedTimer sessionClock;
    Sdk paths;
    LaunchOptions options;
    QMap<QString, AvdProfile> profiles;
    QMap<QString, QString> packageApkPaths;
    Session current;
    bool active=false, busy=false, accelerated=false, stopPending=false;
    bool polling=false;
    bool metaDexPushed=false;
    bool metaFetching=false;
    Next pendingAction;
    bool afterPoll(Next action);
    void finishPoll();
    int port=0;
    int grpcPort=0;
    void ensureGrpcConnected();
    void startClipboardStream();
    void stopClipboardStream();
    void startVideoStream();
    void stopVideoStream();
    void injectGps(const GeoPoint& pt, double speedMps, double bearingDeg, bool announce);
    void stepRoutePlayback();
    void finalizeRecording();
    void runSharedSyncStep(unsigned long long gen);
    void pushSharedQueue(QStringList files, unsigned long long gen, std::function<void()> done);
    void pullSharedQueue(QVector<RemoteShareFile> files, unsigned long long gen);
    std::vector<Device> before;
    void finish(QString message={},bool failed=false);
    void setBusy(Phase phase,const QString& message);
    void adb(QStringList args,Callback done,int timeout=7000);
    void adbBinary(QStringList args,Runner::BinaryCallback done,int timeout=15000);
    void target(QStringList args,Callback done,int timeout=7000);
    void updateMetrics();
    void snapshot(std::function<void(std::vector<Device>)> done);
    void checkOther(int index);
    void launch();
    void monitor();
    void identify(Next next,bool write);
    void unavailable(QString reason);
    void checkBoot();
    void readApps();
    void rebuildEntriesFromCache();
    void fetchMissingMetadata(QStringList missing, unsigned long long gen);
    void runDexMetadataQuery(QStringList missing, unsigned long long gen);
    void fetchAaptFallback(QStringList remaining, unsigned long long gen);
    QString appCacheDir() const;
    void checkExited();
    bool owns() const;
    QString serial() const;
};
}
