#pragma once
#include "android/Sdk.h"
#include "domain/Session.h"
#include "platform/Host.h"
#include <QElapsedTimer>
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
    bool canLaunch() const;
    bool canStop() const;
    bool canInstall() const;
    QString summary, engineVersion, adbVersion, acceleration, lastError, engineLog, lastInstall, lastScreenshot;
    QStringList avds, apps, attached;
    QVector<AppEntry> appEntries;
    qint64 uptimeSeconds = 0;
    quint64 engineMemoryMB = 0;
    quint32 engineProcessCount = 0;
    void configure(Sdk config);
    void start(const QString& name);
    void stop();
    void install(const QString& path);
    void launchApp(const QString& packageName);
    void uninstallApp(const QString& packageName);
    void captureScreenshot(const QString& savePath);
    void refreshApps();
    void inspect();
signals:
    void changed();
    void journal(QString line);
    void settingsValid();
    void ended();
    void screenshotSaved(QString path);
private:
    using Callback=Runner::Callback;
    using Next=std::function<void()>;
    Runner runner;
    EngineJob job;
    QTimer timer;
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
