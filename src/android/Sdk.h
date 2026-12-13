#pragma once
#include <QMap>
#include <QProcessEnvironment>
#include <QObject>
#include <QStringList>
#include <QVector>
#include <functional>
#include <string>
#include <vector>

namespace joe {
struct Sdk {
    QString root, avdHome;
    QString adb() const;
    QString emulator() const;
    QString check() const;
    QProcessEnvironment environment() const;
    std::vector<wchar_t> winEnvironment() const;
    static QString detect();
};
struct AvdProfile {
    bool valid = false;
    QString name;
    QString target;       // e.g. "android-35"
    QString abi;          // e.g. "x86_64"
    int width = 0;
    int height = 0;
    int density = 0;
    QString ramSize;      // e.g. "2G"
    int cpuCores = 0;
    QString gpuMode;      // e.g. "auto"
    bool playStore = false;
    QString summaryText() const;
};
struct SystemImageInfo {
    QString relativeSysDir;  // e.g. "system-images\\android-35\\google_apis_playstore\\x86_64\\"
    QString fullDir;
    QString target;          // e.g. "android-35"
    QString tagId;           // e.g. "google_apis_playstore" or "default"
    QString tagDisplay;      // e.g. "Google Play"
    QString abi;             // e.g. "x86_64"
    bool playStore = false;
    QString displayName() const;
};
struct CreateAvdSpec {
    QString name;
    SystemImageInfo image;
    int ramMb = 3072;
    int cores = 4;
    int width = 1080;
    int height = 2280;
    int density = 440;
    int dataSizeGb = 10;
};
struct LaunchOptions {
    QString gpuMode = QStringLiteral("auto");  // "auto", "host", "swiftshader_indirect"
    int memoryMb = 0;    // 0 = AVD default, else [1024, 8192]
    int cores = 0;       // 0 = AVD default, else [1, 8]
    bool coldBoot = false;
    bool noAudio = false;
    bool unifiedWindow = true;  // V2.0 default: embed screen via -qt-hide-window + gRPC streamScreenshot
    QString httpProxy;   // optional validated "host:port"
};
struct AppEntry {
    QString packageName;
    QString label;
    QString versionName;
    qint64 versionCode = 0;
    QString apkPath;
    QString iconPath;
    QString displayName() const { return label.isEmpty() ? packageName : label; }
};
struct AppMetaRecord {
    QString packageName;
    QString label;
    QString versionName;
    qint64 versionCode = 0;
    QByteArray iconPng;
};
struct AaptBadgingInfo {
    QString packageName;
    QString label;
    QString versionName;
    qint64 versionCode = 0;
    QString iconEntryPath;
};
struct Result {
    int code=-1;
    QString out, err;
    bool ok() const {return code==0;}
    QString detail() const;
};
struct BinaryResult {
    int code=-1;
    QByteArray out;
    QString err;
    bool ok() const {return code==0;}
    QString detail() const;
};
class Runner : public QObject {
public:
    using Callback = std::function<void(Result)>;
    using BinaryCallback = std::function<void(BinaryResult)>;
    explicit Runner(QObject* parent=nullptr):QObject(parent){}
    void run(const QString& program,const QStringList& args,const QProcessEnvironment& env,
             int timeout,Callback callback);
    void runBinary(const QString& program,const QStringList& args,const QProcessEnvironment& env,
                   int timeout,BinaryCallback callback,qsizetype maxBytes=16*1024*1024);
};
QStringList parseAvds(const QString& text);
QStringList packages(const QString& text);
QMap<QString, QString> parsePackagesWithPaths(const QString& text);
QMap<QString, AppMetaRecord> parseAppMetaOutput(const QString& text);
AvdProfile readAvdProfile(const Sdk& sdk, const QString& avdName);
AvdProfile parseAvdConfigText(const QString& avdName, const QString& configText);
QVector<SystemImageInfo> listInstalledSystemImages(const QString& sdkRoot);
bool isValidAvdName(const QString& name);
QString createManagedAvd(const Sdk& sdk, const CreateAvdSpec& spec);
struct RemoteShareFile {
    QString name;
    qint64 mtimeSec = 0;
    qint64 sizeBytes = 0;
};
LaunchOptions normalizeLaunchOptions(const LaunchOptions& opt);
std::vector<std::wstring> buildLaunchArguments(const std::wstring& avdName, int port,
                                               const LaunchOptions& opt, int grpcPort = 0);
int pickGrpcPort(const std::vector<int>& occupied);
QString readConsoleAuthToken();
QString parseGrpcTokenFromDiscoveryIni(const QString& iniText, int expectedGrpcPort);
QString findGrpcSessionToken(int expectedGrpcPort, unsigned long expectedPid = 0);
QString sanitizeShareFileName(const QString& name);
QVector<RemoteShareFile> parseDeviceShareListing(const QString& text);
QStringList screenrecordArguments(const QString& serial, const QString& remotePath,
                                  int maxSeconds = 180);
bool isValidMp4File(const QString& filePath);
QString findAapt2(const QString& sdkRoot);
AaptBadgingInfo parseAapt2Badging(const QString& text);
QString normalizeNetSpeedSpec(const QString& spec);
QString normalizeNetDelaySpec(const QString& spec);
QString sanitizeProxyEndpoint(const QString& raw);
QString mapHostProxyForEmulator(const QString& hostProxyRaw);
QString cleanPath(const QString& text);
bool isValidPackageName(const QString& pkg);
QStringList installArguments(const QString& serial,const QString& apk);
QStringList launchAppArguments(const QString& serial,const QString& pkg);
QStringList uninstallArguments(const QString& serial,const QString& pkg);
QStringList screenshotArguments(const QString& serial);
bool isPngImage(const QByteArray& bytes);
bool accelerationOk(const Result& result);
QString userError(const Result& result);
}
