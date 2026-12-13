#include "Sdk.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <memory>
#include <algorithm>

namespace joe {
QString cleanPath(const QString& text){
    auto path=text.trimmed();
    if(path.size()>=2 && path.startsWith('"') && path.endsWith('"'))path=path.mid(1,path.size()-2);
    if(path.isEmpty())return {};
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
}
QString Sdk::adb() const {return root+"/platform-tools/adb.exe";}
QString Sdk::emulator() const {return root+"/emulator/emulator.exe";}
QString Sdk::check() const {
    if(root.isEmpty())return QStringLiteral("请先选择 Android SDK 根目录。");
    if(!QDir::isAbsolutePath(root) || !QFileInfo(root).isDir())return QStringLiteral("SDK 路径不存在，请选择完整的本地目录。");
    if(!QFileInfo(adb()).isFile())return QStringLiteral("未找到 platform-tools\\adb.exe，请检查 SDK Platform-Tools。");
    if(!QFileInfo(emulator()).isFile())return QStringLiteral("未找到 emulator\\emulator.exe，请检查 Android Emulator。");
    if(!avdHome.isEmpty()&&(!QDir::isAbsolutePath(avdHome)||!QFileInfo(avdHome).isDir()))
        return QStringLiteral("AVD 目录不存在。可留空，使用 Android 默认目录。");
    return {};
}
QString Sdk::detect(){
    QStringList roots;
    for(auto k:{"ANDROID_HOME","ANDROID_SDK_ROOT","LOCALAPPDATA"}){
        auto path=cleanPath(qEnvironmentVariable(k));
        if(path.isEmpty())continue;
        if(QByteArray(k)=="LOCALAPPDATA")path+="/Android/Sdk";
        if(Sdk{path,{}}.check().isEmpty()&&!roots.contains(path,Qt::CaseInsensitive))roots<<path;
    }
    return roots.size()==1?roots.first():QString{};
}
QProcessEnvironment Sdk::environment() const {
    auto env=QProcessEnvironment::systemEnvironment();
    for(const auto* name:{"ANDROID_SERIAL","ADB_SERVER_SOCKET","ANDROID_ADB_SERVER_PORT",
                         "ANDROID_ADB_SERVER_ADDRESS","ADB_SERVER_PORT","ADB_LOCAL_TRANSPORT_MAX_PORT",
                         "ANDROID_EMULATOR_USE_SYSTEM_LIBS"})env.remove(name);
    env.insert("ANDROID_HOME",QDir::toNativeSeparators(root));
    env.insert("ANDROID_SDK_ROOT",QDir::toNativeSeparators(root));
    env.insert("PATH",QDir::toNativeSeparators(root+"/platform-tools;"+root+"/emulator")+";"+env.value("PATH"));
    if(!avdHome.isEmpty())env.insert("ANDROID_AVD_HOME",QDir::toNativeSeparators(avdHome));
    return env;
}
std::vector<wchar_t> Sdk::winEnvironment() const {
    auto vars=environment().toStringList();
    vars.sort(Qt::CaseInsensitive);
    std::vector<wchar_t> result;
    for(const auto& var:vars){
        auto str=var.toStdWString();
        result.insert(result.end(),str.begin(),str.end());
        result.push_back(0);
    }
    result.push_back(0);
    return result;
}
QString Result::detail() const {
    auto msg=(err+"\n"+out).trimmed();
    return msg.isEmpty()?QStringLiteral("工具没有返回说明，退出码 %1").arg(code):msg.right(1800);
}
QString BinaryResult::detail() const {
    auto msg=err.trimmed();
    return msg.isEmpty()?QStringLiteral("工具没有返回说明，退出码 %1").arg(code):msg.right(1800);
}
namespace {
struct Pending {
    Runner::Callback cb;
    QByteArray out,err;
    bool expired=false,overflow=false;
    void read(QProcess* p){
        auto add=[this](QByteArray& dst,const QByteArray& chunk){
            constexpr qsizetype cap=1024*1024;
            if(dst.size()+chunk.size()>cap)overflow=true;
            dst+=chunk.left(cap-dst.size());
        };
        add(out,p->readAllStandardOutput());
        add(err,p->readAllStandardError());
    }
};
}
void Runner::run(const QString& file,const QStringList& args,const QProcessEnvironment& env,
                 int timeout,Callback callback){
    auto p=new QProcess(this);
    auto task=std::make_shared<Pending>();
    task->cb=std::move(callback);
    p->setProcessEnvironment(env);
    p->setWorkingDirectory(QFileInfo(file).absolutePath());
    p->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* argsWin){
        argsWin->flags|=0x08000000; // CREATE_NO_WINDOW for short-lived CLI tools.
    });
    auto complete=[p,task](int code){
        if(!task->cb)return;
        task->read(p);
        Result r{code,QString::fromUtf8(task->out).trimmed(),QString::fromUtf8(task->err).trimmed()};
        if(task->expired)r={-2,{},QStringLiteral("工具执行超时。操作结果未确认，请刷新后核对。")};
        else if(task->overflow)r={-3,{},QStringLiteral("输出过长，已停止解析。")};
        else if(code<0 && r.err.isEmpty())r.err=p->errorString();
        auto callbackOnce=std::move(task->cb);
        task->cb=nullptr;
        p->deleteLater();
        callbackOnce(std::move(r));
    };
    connect(p,&QProcess::readyReadStandardOutput,p,[p,task]{task->read(p);});
    connect(p,&QProcess::readyReadStandardError,p,[p,task]{task->read(p);});
    connect(p,&QProcess::finished,p,[complete](int c,QProcess::ExitStatus status){
        complete(status==QProcess::NormalExit?c:-1);
    });
    connect(p,&QProcess::errorOccurred,p,[complete](QProcess::ProcessError e){
        if(e==QProcess::FailedToStart)complete(-1);
    });
    QTimer::singleShot(timeout,p,[p,task]{
        if(p->state()!=QProcess::NotRunning){
            task->expired=true;
            p->kill(); // Only this short CLI process. Never the engine or a server.
        }
    });
    p->start(file,args,QIODevice::ReadOnly);
}
void Runner::runBinary(const QString& file,const QStringList& args,const QProcessEnvironment& env,
                       int timeout,BinaryCallback callback,qsizetype maxBytes){
    struct BinaryPending {
        BinaryCallback cb;
        QByteArray out,err;
        qsizetype cap=16*1024*1024;
        bool expired=false,overflow=false;
        void read(QProcess* proc){
            auto add=[this](QByteArray& dst,const QByteArray& chunk,qsizetype limit){
                if(dst.size()+chunk.size()>limit)overflow=true;
                dst+=chunk.left(limit-dst.size());
            };
            add(out,proc->readAllStandardOutput(),cap);
            add(err,proc->readAllStandardError(),256*1024);
        }
    };
    auto p=new QProcess(this);
    auto task=std::make_shared<BinaryPending>();
    task->cb=std::move(callback);
    task->cap=maxBytes;
    p->setProcessEnvironment(env);
    p->setWorkingDirectory(QFileInfo(file).absolutePath());
    p->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* argsWin){
        argsWin->flags|=0x08000000;
    });
    auto complete=[p,task](int code){
        if(!task->cb)return;
        task->read(p);
        BinaryResult r{code,std::move(task->out),QString::fromUtf8(task->err).trimmed()};
        if(task->expired)r={-2,{},QStringLiteral("工具执行超时。操作结果未确认，请稍后重试。")};
        else if(task->overflow)r={-3,{},QStringLiteral("图像数据超过上限，已中止读取。")};
        else if(code<0 && r.err.isEmpty())r.err=p->errorString();
        auto callbackOnce=std::move(task->cb);
        task->cb=nullptr;
        p->deleteLater();
        callbackOnce(std::move(r));
    };
    connect(p,&QProcess::readyReadStandardOutput,p,[p,task]{task->read(p);});
    connect(p,&QProcess::readyReadStandardError,p,[p,task]{task->read(p);});
    connect(p,&QProcess::finished,p,[complete](int c,QProcess::ExitStatus status){
        complete(status==QProcess::NormalExit?c:-1);
    });
    connect(p,&QProcess::errorOccurred,p,[complete](QProcess::ProcessError e){
        if(e==QProcess::FailedToStart)complete(-1);
    });
    QTimer::singleShot(timeout,p,[p,task]{
        if(p->state()!=QProcess::NotRunning){
            task->expired=true;
            p->kill();
        }
    });
    p->start(file,args,QIODevice::ReadOnly);
}
QStringList parseAvds(const QString& text){
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9._-]*$"));
    QStringList names;
    for(auto name:text.split('\n')){
        name=name.trimmed();
        if(valid.match(name).hasMatch()&&!names.contains(name))names.append(name);
    }
    names.sort(Qt::CaseInsensitive);
    return names;
}
QStringList packages(const QString& text) {
    static const QRegularExpression pkg(QStringLiteral("^package:([a-zA-Z0-9_.]+)$"));
    QStringList result;
    for(auto line:text.split('\n')){
        auto m=pkg.match(line.trimmed());
        if(m.hasMatch())result.append(m.captured(1));
    }
    result.removeDuplicates();
    result.sort(Qt::CaseInsensitive);
    return result;
}
QMap<QString, QString> parsePackagesWithPaths(const QString& text) {
    QMap<QString, QString> result;
    for(auto line:text.split('\n')){
        line=line.trimmed();
        if(!line.startsWith(QStringLiteral("package:")))continue;
        auto body=line.mid(8);
        auto eq=body.lastIndexOf(QLatin1Char('='));
        if(eq<=0)continue;
        auto path=body.left(eq).trimmed();
        auto pkg=body.mid(eq+1).trimmed();
        if(isValidPackageName(pkg)&&path.startsWith(QLatin1Char('/'))){
            result.insert(pkg,path);
        }
    }
    return result;
}
QMap<QString, AppMetaRecord> parseAppMetaOutput(const QString& text) {
    QMap<QString, AppMetaRecord> result;
    for(auto line:text.split('\n')){
        while(line.endsWith(QLatin1Char('\r')))line.chop(1);
        if(!line.startsWith(QStringLiteral("META\t")))continue;
        auto cols=line.split(QLatin1Char('\t'));
        if(cols.size()<5)continue;
        const QString pkg=cols[1].trimmed();
        if(!isValidPackageName(pkg))continue;
        AppMetaRecord rec;
        rec.packageName=pkg;
        rec.versionCode=cols[2].toLongLong();
        rec.versionName=QString::fromUtf8(QByteArray::fromBase64(cols[3].toLatin1())).trimmed();
        rec.label=QString::fromUtf8(QByteArray::fromBase64(cols[4].toLatin1())).trimmed();
        if(cols.size()>=6){
            auto png=QByteArray::fromBase64(cols[5].toLatin1());
            if(isPngImage(png))rec.iconPng=std::move(png);
        }
        result.insert(pkg,std::move(rec));
    }
    return result;
}
QString AvdProfile::summaryText() const {
    if(!valid)return QStringLiteral("未读取到 AVD 硬件配置");
    QStringList parts;
    parts<<(playStore?QStringLiteral("[Google Play]"):QStringLiteral("[AOSP]"));
    if(!target.isEmpty()){
        auto api=target;
        if(api.startsWith(QStringLiteral("android-")))api=QStringLiteral("API ")+api.mid(8);
        parts<<api;
    }
    if(!abi.isEmpty())parts<<abi;
    if(width>0&&height>0){
        auto screen=QStringLiteral("%1×%2").arg(width).arg(height);
        if(density>0)screen+=QStringLiteral(" @ %1dpi").arg(density);
        parts<<screen;
    }
    if(!ramSize.isEmpty())parts<<QStringLiteral("默认 %1").arg(ramSize);
    if(cpuCores>0)parts<<QStringLiteral("%1 核").arg(cpuCores);
    return parts.join(QStringLiteral("  ·  "));
}
AvdProfile parseAvdConfigText(const QString& avdName, const QString& configText) {
    AvdProfile p;
    p.name=avdName;
    QMap<QString,QString> kv;
    for(auto line:configText.split('\n')){
        line=line.trimmed();
        if(line.isEmpty()||line.startsWith('#'))continue;
        auto eq=line.indexOf(QLatin1Char('='));
        if(eq<=0)continue;
        kv.insert(line.left(eq).trimmed(),line.mid(eq+1).trimmed());
    }
    if(kv.isEmpty())return p;
    p.valid=true;
    p.target=kv.value(QStringLiteral("target"));
    p.abi=kv.value(QStringLiteral("abi.type"),kv.value(QStringLiteral("hw.cpu.arch")));
    p.width=kv.value(QStringLiteral("hw.lcd.width")).toInt();
    p.height=kv.value(QStringLiteral("hw.lcd.height")).toInt();
    p.density=kv.value(QStringLiteral("hw.lcd.density")).toInt();
    p.ramSize=kv.value(QStringLiteral("hw.ramSize"));
    p.cpuCores=kv.value(QStringLiteral("hw.cpu.ncore")).toInt();
    p.gpuMode=kv.value(QStringLiteral("hw.gpu.mode"),QStringLiteral("auto"));
    auto ps=kv.value(QStringLiteral("PlayStore.enabled")).toLower();
    auto tag=kv.value(QStringLiteral("tag.id")).toLower();
    p.playStore=(ps==QStringLiteral("yes")||ps==QStringLiteral("true")||tag.contains(QStringLiteral("playstore")));
    return p;
}
AvdProfile readAvdProfile(const Sdk& sdk, const QString& avdName) {
    AvdProfile empty;
    empty.name=avdName;
    if(avdName.isEmpty()||avdName.contains('/')||avdName.contains('\\')||avdName.contains(QStringLiteral("..")))
        return empty;
    QString baseDir=sdk.avdHome;
    if(baseDir.isEmpty())baseDir=cleanPath(qEnvironmentVariable("ANDROID_AVD_HOME"));
    if(baseDir.isEmpty())baseDir=cleanPath(QDir::homePath()+QStringLiteral("/.android/avd"));
    if(baseDir.isEmpty())return empty;

    QString avdFolder=baseDir+QStringLiteral("/")+avdName+QStringLiteral(".avd");
    QFile iniFile(baseDir+QStringLiteral("/")+avdName+QStringLiteral(".ini"));
    if(iniFile.open(QIODevice::ReadOnly|QIODevice::Text)){
        const auto iniText=QString::fromUtf8(iniFile.readAll());
        for(auto line:iniText.split('\n')){
            line=line.trimmed();
            if(line.startsWith(QStringLiteral("path="))){
                auto p=cleanPath(line.mid(5));
                if(!p.isEmpty()&&QFileInfo(p).isDir()){avdFolder=p;break;}
            }
        }
    }
    QFile cfgFile(avdFolder+QStringLiteral("/config.ini"));
    if(!cfgFile.open(QIODevice::ReadOnly|QIODevice::Text))return empty;
    return parseAvdConfigText(avdName,QString::fromUtf8(cfgFile.readAll()));
}
QString SystemImageInfo::displayName() const {
    auto api=target;
    if(api.startsWith(QStringLiteral("android-")))api=QStringLiteral("API ")+api.mid(8);
    return QStringLiteral("%1 · %2 · %3 (%4)")
        .arg(playStore?QStringLiteral("[Google Play]"):QStringLiteral("[AOSP]"),
             api,abi,tagDisplay.isEmpty()?tagId:tagDisplay);
}
bool isValidAvdName(const QString& name) {
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9._-]{0,47}$"));
    return valid.match(name).hasMatch() && !name.contains(QStringLiteral(".."));
}
QVector<SystemImageInfo> listInstalledSystemImages(const QString& sdkRoot) {
    QVector<SystemImageInfo> result;
    if(sdkRoot.isEmpty())return result;
    QDir rootDir(sdkRoot+QStringLiteral("/system-images"));
    if(!rootDir.exists())return result;
    for(const auto& target:rootDir.entryList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name|QDir::Reversed)){
        QDir targetDir(rootDir.filePath(target));
        for(const auto& tag:targetDir.entryList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name)){
            QDir tagDir(targetDir.filePath(tag));
            for(const auto& abi:tagDir.entryList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name)){
                QDir abiDir(tagDir.filePath(abi));
                if(!QFileInfo(abiDir.filePath(QStringLiteral("system.img"))).isFile())continue;
                SystemImageInfo img;
                img.target=target;
                img.tagId=tag;
                img.abi=abi;
                img.fullDir=cleanPath(abiDir.absolutePath());
                img.relativeSysDir=QStringLiteral("system-images\\%1\\%2\\%3\\").arg(target,tag,abi);
                img.tagDisplay=(tag==QStringLiteral("google_apis_playstore"))?QStringLiteral("Google Play")
                              :(tag==QStringLiteral("default")?QStringLiteral("Default Android System Image"):tag);
                QFile sp(abiDir.filePath(QStringLiteral("source.properties")));
                if(sp.open(QIODevice::ReadOnly|QIODevice::Text)){
                    for(auto line:QString::fromUtf8(sp.readAll()).split('\n')){
                        line=line.trimmed();
                        if(line.startsWith(QStringLiteral("SystemImage.TagDisplay=")))
                            img.tagDisplay=line.mid(23).trimmed();
                        else if(line.startsWith(QStringLiteral("SystemImage.TagId=")))
                            img.tagId=line.mid(18).trimmed();
                    }
                }
                img.playStore=img.tagId.contains(QStringLiteral("playstore"),Qt::CaseInsensitive);
                result.append(std::move(img));
            }
        }
    }
    // Put Google Play images first for discoverability
    std::stable_sort(result.begin(),result.end(),[](const SystemImageInfo& a,const SystemImageInfo& b){
        if(a.playStore!=b.playStore)return a.playStore;
        return a.target>b.target;
    });
    return result;
}
QString createManagedAvd(const Sdk& sdk, const CreateAvdSpec& spec) {
    if(!isValidAvdName(spec.name))
        return QStringLiteral("AVD 名称仅允许字母、数字、下划线、点或连字符，长度 1~48。");
    if(spec.image.relativeSysDir.isEmpty()||spec.image.target.isEmpty()||spec.image.abi.isEmpty()||
       !QFileInfo(spec.image.fullDir+QStringLiteral("/system.img")).isFile()){
        return QStringLiteral("所选系统镜像不完整（缺少 system.img）。");
    }
    QString baseDir=sdk.avdHome;
    if(baseDir.isEmpty())baseDir=cleanPath(qEnvironmentVariable("ANDROID_AVD_HOME"));
    if(baseDir.isEmpty())baseDir=cleanPath(QDir::homePath()+QStringLiteral("/.android/avd"));
    if(baseDir.isEmpty()||!QDir().mkpath(baseDir))
        return QStringLiteral("无法定位或创建 AVD 目录。");

    const QString iniPath=baseDir+QStringLiteral("/")+spec.name+QStringLiteral(".ini");
    const QString avdDir=baseDir+QStringLiteral("/")+spec.name+QStringLiteral(".avd");
    if(QFileInfo::exists(iniPath)||QFileInfo::exists(avdDir)){
        return QStringLiteral("已存在名为 %1 的虚拟设备，为保护已有数据已拒绝覆盖。").arg(spec.name);
    }
    if(!QDir().mkpath(avdDir))
        return QStringLiteral("无法创建 AVD 数据目录。");

    const int ramMb=std::clamp(spec.ramMb,1536,8192);
    const int cores=std::clamp(spec.cores,1,8);
    const int width=std::clamp(spec.width,480,2560);
    const int height=std::clamp(spec.height,800,3200);
    const int density=std::clamp(spec.density,160,640);
    const int dataGb=std::clamp(spec.dataSizeGb,4,32);

    const QString nativeAvdDir=QDir::toNativeSeparators(avdDir);
    const QString iniText=QStringLiteral(
        "avd.ini.encoding=UTF-8\n"
        "path=%1\n"
        "path.rel=avd\\%2.avd\n"
        "target=%3\n").arg(nativeAvdDir,spec.name,spec.image.target);
    QFile iniFile(iniPath);
    if(!iniFile.open(QIODevice::WriteOnly|QIODevice::Truncate|QIODevice::Text)){
        QDir(avdDir).removeRecursively();
        return QStringLiteral("无法写入 AVD 索引文件 .ini。");
    }
    iniFile.write(iniText.toUtf8());
    iniFile.close();

    const QString cfgText=QStringLiteral(
        "PlayStore.enabled=%1\n"
        "abi.type=%2\n"
        "avd.id=%3\n"
        "avd.ini.encoding=UTF-8\n"
        "avd.name=%3\n"
        "disk.cachePartition=yes\n"
        "disk.cachePartition.size=66MB\n"
        "disk.dataPartition.size=%4G\n"
        "fastboot.forceColdBoot=no\n"
        "fastboot.forceFastBoot=yes\n"
        "hw.accelerometer=yes\n"
        "hw.audioInput=yes\n"
        "hw.audioOutput=yes\n"
        "hw.battery=yes\n"
        "hw.camera.back=emulated\n"
        "hw.camera.front=emulated\n"
        "hw.cpu.arch=%2\n"
        "hw.cpu.ncore=%5\n"
        "hw.dPad=no\n"
        "hw.device.manufacturer=Google\n"
        "hw.device.name=pixel_4\n"
        "hw.gps=yes\n"
        "hw.gpu.enabled=yes\n"
        "hw.gpu.mode=auto\n"
        "hw.gsmModem=yes\n"
        "hw.gyroscope=yes\n"
        "hw.initialOrientation=portrait\n"
        "hw.keyboard=yes\n"
        "hw.lcd.density=%6\n"
        "hw.lcd.height=%7\n"
        "hw.lcd.width=%8\n"
        "hw.mainKeys=no\n"
        "hw.ramSize=%9M\n"
        "hw.screen=multi-touch\n"
        "hw.sdCard=yes\n"
        "hw.sensors.orientation=yes\n"
        "hw.sensors.proximity=yes\n"
        "hw.trackBall=no\n"
        "hw.useext4=yes\n"
        "image.sysdir.1=%10\n"
        "runtime.network.latency=none\n"
        "runtime.network.speed=full\n"
        "sdcard.size=512 MB\n"
        "showDeviceFrame=no\n"
        "tag.display=%11\n"
        "tag.id=%12\n"
        "target=%13\n"
        "vm.heapSize=256M\n")
        .arg(spec.image.playStore?QStringLiteral("yes"):QStringLiteral("no"),
             spec.image.abi,
             spec.name)
        .arg(dataGb)
        .arg(cores)
        .arg(density)
        .arg(height)
        .arg(width)
        .arg(ramMb)
        .arg(spec.image.relativeSysDir,
             spec.image.tagDisplay.isEmpty()?spec.image.tagId:spec.image.tagDisplay,
             spec.image.tagId,
             spec.image.target);
    QFile cfgFile(avdDir+QStringLiteral("/config.ini"));
    if(!cfgFile.open(QIODevice::WriteOnly|QIODevice::Truncate|QIODevice::Text)){
        QFile::remove(iniPath);
        QDir(avdDir).removeRecursively();
        return QStringLiteral("无法写入 AVD config.ini。");
    }
    cfgFile.write(cfgText.toUtf8());
    cfgFile.close();

    // Copy seed userdata.img from system image if available (matches official avdmanager behavior)
    const QString seedUserdata=spec.image.fullDir+QStringLiteral("/userdata.img");
    if(QFileInfo(seedUserdata).isFile()){
        QFile::copy(seedUserdata,avdDir+QStringLiteral("/userdata.img"));
    }
    return {};
}
LaunchOptions normalizeLaunchOptions(const LaunchOptions& opt) {
    LaunchOptions out;
    if(opt.gpuMode==QStringLiteral("host")||opt.gpuMode==QStringLiteral("swiftshader_indirect")||
       opt.gpuMode==QStringLiteral("auto")){
        out.gpuMode=opt.gpuMode;
    }else{
        out.gpuMode=QStringLiteral("auto");
    }
    out.memoryMb=(opt.memoryMb>=1024&&opt.memoryMb<=8192)?opt.memoryMb:0;
    out.cores=(opt.cores>=1&&opt.cores<=8)?opt.cores:0;
    out.coldBoot=opt.coldBoot;
    out.noAudio=opt.noAudio;
    out.unifiedWindow=opt.unifiedWindow;
    out.httpProxy=sanitizeProxyEndpoint(opt.httpProxy);
    return out;
}
std::vector<std::wstring> buildLaunchArguments(const std::wstring& avdName, int port,
                                               const LaunchOptions& rawOpt, int grpcPort) {
    auto opt=normalizeLaunchOptions(rawOpt);
    std::vector<std::wstring> args{
        L"-avd",avdName,
        L"-port",std::to_wstring(port),
        L"-accel",L"on",
        L"-gpu",opt.gpuMode.toStdWString()
    };
    if(grpcPort>0&&grpcPort<=65535){
        args.push_back(L"-grpc");
        args.push_back(std::to_wstring(grpcPort));
        args.push_back(L"-grpc-use-token");
        if(opt.unifiedWindow)args.push_back(L"-qt-hide-window");
    }
    if(opt.memoryMb>0){
        args.push_back(L"-memory");
        args.push_back(std::to_wstring(opt.memoryMb));
    }
    if(opt.cores>0){
        args.push_back(L"-cores");
        args.push_back(std::to_wstring(opt.cores));
    }
    if(opt.coldBoot)args.push_back(L"-no-snapshot-load");
    if(opt.noAudio)args.push_back(L"-no-audio");
    if(!opt.httpProxy.isEmpty()){
        args.push_back(L"-http-proxy");
        args.push_back((QStringLiteral("http://")+opt.httpProxy).toStdWString());
    }
    return args;
}
int pickGrpcPort(const std::vector<int>& occupied) {
    for(int p=8554;p<=8584;++p){
        if(std::none_of(occupied.begin(),occupied.end(),[p](int q){return q==p;}))return p;
    }
    return 0;
}
QString readConsoleAuthToken() {
    QFile f(QDir::homePath()+QStringLiteral("/.emulator_console_auth_token"));
    if(!f.open(QIODevice::ReadOnly|QIODevice::Text))return {};
    return QString::fromUtf8(f.readAll()).trimmed();
}
QString parseGrpcTokenFromDiscoveryIni(const QString& iniText, int expectedGrpcPort) {
    int foundPort=0;
    QString token;
    for(auto line:iniText.split('\n')){
        line=line.trimmed();
        if(line.isEmpty()||line.startsWith('#'))continue;
        auto eq=line.indexOf(QLatin1Char('='));
        if(eq<=0)continue;
        auto k=line.left(eq).trimmed();
        auto v=line.mid(eq+1).trimmed();
        if(k==QStringLiteral("grpc.port"))foundPort=v.toInt();
        else if(k==QStringLiteral("grpc.token"))token=v;
    }
    if(expectedGrpcPort>0&&foundPort!=expectedGrpcPort)return {};
    return token;
}
QString findGrpcSessionToken(int expectedGrpcPort, unsigned long expectedPid) {
    if(expectedGrpcPort<=0)return {};
    const QString runDirPath=QDir::tempPath()+QStringLiteral("/avd/running");
    QDir runDir(runDirPath);
    if(!runDir.exists())return {};
    if(expectedPid>0){
        for(const auto& pattern:{QStringLiteral("pid_%1.ini").arg(expectedPid),
                                 QStringLiteral("pid_%1_info.ini").arg(expectedPid)}){
            QFile f(runDir.filePath(pattern));
            if(f.open(QIODevice::ReadOnly|QIODevice::Text)){
                auto tok=parseGrpcTokenFromDiscoveryIni(QString::fromUtf8(f.readAll()),expectedGrpcPort);
                if(!tok.isEmpty())return tok;
            }
        }
    }
    const auto entries=runDir.entryInfoList({"pid_*.ini"},QDir::Files,QDir::Time);
    for(const auto& fi:entries){
        QFile f(fi.absoluteFilePath());
        if(!f.open(QIODevice::ReadOnly|QIODevice::Text))continue;
        auto tok=parseGrpcTokenFromDiscoveryIni(QString::fromUtf8(f.readAll()),expectedGrpcPort);
        if(!tok.isEmpty())return tok;
    }
    return {};
}
QString sanitizeShareFileName(const QString& name) {
    auto n=name.trimmed();
    if(n.isEmpty()||n==QStringLiteral(".")||n==QStringLiteral(".."))return {};
    if(n.contains('/')||n.contains('\\')||n.contains(':')||n.contains(QStringLiteral("..")))return {};
    for(QChar ch:n){
        if(ch.unicode()<32||ch==QLatin1Char('<')||ch==QLatin1Char('>')||ch==QLatin1Char('"')||
           ch==QLatin1Char('|')||ch==QLatin1Char('?')||ch==QLatin1Char('*'))return {};
    }
    return n;
}
QVector<RemoteShareFile> parseDeviceShareListing(const QString& text) {
    QVector<RemoteShareFile> out;
    for(auto line:text.split('\n')){
        line=line.trimmed();
        if(line.isEmpty())continue;
        auto parts=line.split(QLatin1Char('|'));
        if(parts.size()<3)continue;
        bool okM=false,okS=false;
        qint64 mtime=parts[0].toLongLong(&okM);
        qint64 size=parts[1].toLongLong(&okS);
        QString rawPath=parts.mid(2).join(QLatin1Char('|')).trimmed();
        QString base=rawPath.section(QLatin1Char('/'),-1);
        auto clean=sanitizeShareFileName(base);
        if(!okM||!okS||clean.isEmpty()||clean.startsWith(QLatin1Char('.')))continue;
        out.append({clean,mtime,size});
    }
    return out;
}
QStringList screenrecordArguments(const QString& serial, const QString& remotePath, int maxSeconds) {
    int limit=std::clamp(maxSeconds,5,180);
    return {"-s",serial,"shell","screenrecord","--bit-rate","6000000",
            "--time-limit",QString::number(limit),remotePath};
}
bool isValidMp4File(const QString& filePath) {
    QFile f(filePath);
    if(!f.open(QIODevice::ReadOnly)||f.size()<1024)return false;
    QByteArray head=f.read(64);
    return head.contains("ftyp");
}
QString findAapt2(const QString& sdkRoot) {
    if(sdkRoot.isEmpty())return {};
    QDir btDir(sdkRoot+QStringLiteral("/build-tools"));
    if(!btDir.exists())return {};
    auto entries=btDir.entryList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name|QDir::Reversed);
    for(const auto& ver:entries){
        auto candidate=btDir.filePath(ver+QStringLiteral("/aapt2.exe"));
        if(QFileInfo(candidate).isFile())return cleanPath(candidate);
    }
    return {};
}
AaptBadgingInfo parseAapt2Badging(const QString& text) {
    AaptBadgingInfo info;
    static const QRegularExpression pkgRe(QStringLiteral("package:\\s+name='([^']+)'\\s+versionCode='(\\d*)'\\s+versionName='([^']*)'"));
    static const QRegularExpression zhLabelRe(QStringLiteral("^application-label-zh[-_]CN:'([^']*)'$"));
    static const QRegularExpression zhAnyLabelRe(QStringLiteral("^application-label-zh[^:]*:'([^']*)'$"));
    static const QRegularExpression defLabelRe(QStringLiteral("^application-label:'([^']*)'$"));
    static const QRegularExpression appLineLabelRe(QStringLiteral("^application:\\s+label='([^']*)'"));
    static const QRegularExpression iconRe(QStringLiteral("^application-icon-(\\d+):'([^']+)'$"));
    QString zhLabel, zhAnyLabel, defLabel, appLineLabel;
    int bestDensity=-1;
    for(auto line:text.split('\n')){
        line=line.trimmed();
        if(info.packageName.isEmpty()){
            auto m=pkgRe.match(line);
            if(m.hasMatch()){
                info.packageName=m.captured(1);
                info.versionCode=m.captured(2).toLongLong();
                info.versionName=m.captured(3);
            }
        }
        if(auto m=zhLabelRe.match(line);m.hasMatch())zhLabel=m.captured(1);
        else if(auto m2=zhAnyLabelRe.match(line);m2.hasMatch()&&zhAnyLabel.isEmpty())zhAnyLabel=m2.captured(1);
        else if(auto m3=defLabelRe.match(line);m3.hasMatch())defLabel=m3.captured(1);
        else if(auto m3b=appLineLabelRe.match(line);m3b.hasMatch()&&appLineLabel.isEmpty())appLineLabel=m3b.captured(1);
        else if(auto m4=iconRe.match(line);m4.hasMatch()){
            int d=m4.captured(1).toInt();
            auto p=m4.captured(2);
            if(p.endsWith(QStringLiteral(".png"),Qt::CaseInsensitive)&&d>bestDensity){
                bestDensity=d;
                info.iconEntryPath=p;
            }
        }
    }
    info.label=!zhLabel.isEmpty()?zhLabel:(!zhAnyLabel.isEmpty()?zhAnyLabel:(!defLabel.isEmpty()?defLabel:appLineLabel));
    return info;
}
QString normalizeNetSpeedSpec(const QString& spec) {
    auto s=spec.trimmed().toLower();
    static const QStringList presets={"full","5g","lte","umts","edge","gprs","gsm","hsdpa","hscsd","evdo"};
    if(presets.contains(s))return s;
    static const QRegularExpression singleNum(QStringLiteral("^(\\d{1,7})$"));
    static const QRegularExpression pairNum(QStringLiteral("^(\\d{1,7}):(\\d{1,7})$"));
    if(auto m=singleNum.match(s);m.hasMatch()){
        int v=std::clamp(m.captured(1).toInt(),1,1000000);
        return QString::number(v);
    }
    if(auto m=pairNum.match(s);m.hasMatch()){
        int up=std::clamp(m.captured(1).toInt(),1,1000000);
        int dn=std::clamp(m.captured(2).toInt(),1,1000000);
        return QStringLiteral("%1:%2").arg(up).arg(dn);
    }
    return {};
}
QString normalizeNetDelaySpec(const QString& spec) {
    auto s=spec.trimmed().toLower();
    static const QStringList presets={"none","gprs","edge","umts","gsm"};
    if(presets.contains(s))return s;
    static const QRegularExpression singleNum(QStringLiteral("^(\\d{1,5})$"));
    static const QRegularExpression pairNum(QStringLiteral("^(\\d{1,5}):(\\d{1,5})$"));
    if(auto m=singleNum.match(s);m.hasMatch()){
        int v=std::clamp(m.captured(1).toInt(),0,10000);
        return QString::number(v);
    }
    if(auto m=pairNum.match(s);m.hasMatch()){
        int lo=std::clamp(m.captured(1).toInt(),0,10000);
        int hi=std::clamp(m.captured(2).toInt(),lo,10000);
        return QStringLiteral("%1:%2").arg(lo).arg(hi);
    }
    return {};
}
QString sanitizeProxyEndpoint(const QString& raw) {
    auto s=raw.trimmed();
    if(s.startsWith(QStringLiteral("http://"),Qt::CaseInsensitive))s=s.mid(7);
    else if(s.startsWith(QStringLiteral("https://"),Qt::CaseInsensitive))s=s.mid(8);
    if(s.endsWith(QLatin1Char('/')))s.chop(1);
    static const QRegularExpression re(QStringLiteral("^([A-Za-z0-9._-]+):(\\d{1,5})$"));
    auto m=re.match(s);
    if(!m.hasMatch())return {};
    int port=m.captured(2).toInt();
    if(port<1||port>65535)return {};
    return m.captured(1)+QStringLiteral(":")+QString::number(port);
}
QString mapHostProxyForEmulator(const QString& hostProxyRaw) {
    auto raw=hostProxyRaw.trimmed();
    if(raw.isEmpty())return {};
    QString picked;
    if(raw.contains(QLatin1Char('='))){
        for(const auto& part:raw.split(QLatin1Char(';'),Qt::SkipEmptyParts)){
            auto kv=part.split(QLatin1Char('='));
            if(kv.size()==2&&kv[0].trimmed().compare(QStringLiteral("http"),Qt::CaseInsensitive)==0){
                picked=kv[1].trimmed();break;
            }
        }
        if(picked.isEmpty()){
            auto first=raw.split(QLatin1Char(';'),Qt::SkipEmptyParts).value(0);
            picked=first.section(QLatin1Char('='),1).trimmed();
        }
    }else{
        picked=raw;
    }
    auto clean=sanitizeProxyEndpoint(picked);
    if(clean.isEmpty())return {};
    auto host=clean.section(QLatin1Char(':'),0,0);
    auto port=clean.section(QLatin1Char(':'),1,1);
    if(host==QStringLiteral("127.0.0.1")||host.compare(QStringLiteral("localhost"),Qt::CaseInsensitive)==0){
        return QStringLiteral("10.0.2.2:")+port;
    }
    return clean;
}
bool isValidPackageName(const QString& pkg){
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z][A-Za-z0-9_]*(\\.[A-Za-z0-9_]+)+$"));
    return valid.match(pkg).hasMatch();
}
QStringList installArguments(const QString& serial,const QString& apk){
    // PackageManagerShellCommand defaults replaceExisting to true. Upper-case -R disables replacement.
    return {"-s",serial,"install","-R",QDir::toNativeSeparators(apk)};
}
QStringList launchAppArguments(const QString& serial,const QString& pkg){
    return {"-s",serial,"shell","monkey","-p",pkg,"-c","android.intent.category.LAUNCHER","1"};
}
QStringList uninstallArguments(const QString& serial,const QString& pkg){
    return {"-s",serial,"uninstall",pkg};
}
QStringList screenshotArguments(const QString& serial){
    return {"-s",serial,"exec-out","screencap","-p"};
}
bool isPngImage(const QByteArray& bytes){
    static const QByteArray sig("\x89PNG\r\n\x1a\n",8);
    return bytes.size()>32 && bytes.startsWith(sig);
}
bool accelerationOk(const Result& r){
    auto text=r.out+"\n"+r.err;
    return r.ok() && text.contains(QRegularExpression("(?im)^\\s*0\\s*$"))
           && text.contains("installed and usable",Qt::CaseInsensitive);
}
QString userError(const Result& r) {
    auto s=r.detail();
    if(s.contains("ALREADY_EXISTS")||s.contains("DUPLICATE_PACKAGE"))
        return QStringLiteral("设备已安装该应用，已拒绝覆盖。");
    if(s.contains("NO_MATCHING_ABIS"))return QStringLiteral("APK 与虚拟设备的处理器架构不兼容。");
    if(s.contains("OLDER_SDK"))return QStringLiteral("APK 要求更高的 Android 版本。");
    if(s.contains("INSUFFICIENT_STORAGE"))return QStringLiteral("虚拟设备存储空间不足。");
    if(s.contains("unauthorized"))return QStringLiteral("ADB 尚未授权，请在目标设备确认调试授权。");
    if(s.contains("offline"))return QStringLiteral("ADB 连接离线，请等待设备恢复。");
    if(s.contains("INVALID_APK")||s.contains("PARSE_FAILED"))return QStringLiteral("无法解析 APK，请检查文件和签名。");
    return s.left(250);
}
}
