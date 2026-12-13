#include "Manager.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
#include <cmath>

namespace joe {
namespace {
QString firstLine(const QString& text){
    return text.split('\n').value(0).trimmed().left(140);
}
QString errorSummary(const QString& title,const Result& result){
    return title+" · "+userError(result);
}
}
Manager::Manager(QObject* parent):QObject(parent), grpc(this), shareWatcher(this) {
    timer.setInterval(2000);
    connect(&timer,&QTimer::timeout,this,&Manager::monitor);

    recordTimer.setInterval(1000);
    connect(&recordTimer,&QTimer::timeout,this,[this]{
        if(recorderProc){
            ++recordingSeconds;
            emit changed();
        }
    });

    sharePollTimer.setInterval(5000);
    connect(&sharePollTimer,&QTimer::timeout,this,[this]{
        if(shareSyncEnabled&&active&&current.canInstall()&&!shareSyncInFlight){
            runSharedSyncStep(current.generation);
        }
    });
    shareDebounceTimer.setSingleShot(true);
    shareDebounceTimer.setInterval(800);
    connect(&shareDebounceTimer,&QTimer::timeout,this,[this]{
        if(shareSyncEnabled&&active&&current.canInstall()&&!shareSyncInFlight){
            runSharedSyncStep(current.generation);
        }
    });
    connect(&shareWatcher,&QFileSystemWatcher::directoryChanged,this,[this]{
        if(shareSyncEnabled&&active&&current.canInstall())shareDebounceTimer.start();
    });

    routeTimer.setInterval(1000);
    connect(&routeTimer,&QTimer::timeout,this,&Manager::stepRoutePlayback);

    connect(&grpc,&GrpcClient::connected,this,[this]{
        emit journal(QStringLiteral("gRPC 控制面已连接 · 127.0.0.1:%1").arg(grpcPort));
        if(clipSyncEnabled)startClipboardStream();
        if(options.unifiedWindow)startVideoStream();
        emit changed();
    });
    connect(&grpc,&GrpcClient::disconnected,this,[this](const QString&){
        clipStreamId=0;
        videoStreamId=0;
        emit changed();
    });
}
QString Manager::serial() const{return QString::fromStdString(current.serial);}
void Manager::setLaunchOptions(const LaunchOptions& opt){
    if(active||busy)return;
    options=normalizeLaunchOptions(opt);
    emit changed();
}
QString Manager::appCacheDir() const {
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+QStringLiteral("/appcache");
}
bool Manager::canLaunch() const {
    return !busy && !active && accelerated && current.phase==Phase::Idle && !avds.empty();
}
bool Manager::canStop() const {
    return active && (!busy||polling) && !stopPending && current.bound;
}
bool Manager::canInstall() const {
    return active && (!busy||polling) && !stopPending && current.canInstall();
}
bool Manager::afterPoll(Next action){
    if(!polling)return false;
    if(!pendingAction)pendingAction=std::move(action);
    return true;
}
void Manager::finishPoll(){
    polling=false;
    if(pendingAction){
        auto next=std::move(pendingAction);
        pendingAction={};
        // Synchronous dispatch in the same session. Every action rechecks
        // permissions, connection identity and both listener owners.
        next();
    }
}
void Manager::setBusy(Phase phase,const QString& message){
    busy=true;current.phase=phase;summary=message;lastError.clear();
    emit journal(message);emit changed();
}
void Manager::finish(QString message,bool failed){
    busy=false;
    if(!message.isEmpty()){
        if(message!=summary) emit journal(message);
        summary=message;
    }
    if(failed)lastError=summary;
    else lastError.clear();
    finishPoll();
    emit changed();
}
void Manager::configure(Sdk config){
    if(active||busy)return;
    paths={cleanPath(config.root),cleanPath(config.avdHome)};
    avds.clear();profiles.clear();apps.clear();appEntries.clear();packageApkPaths.clear();attached.clear();lastInstall.clear();
    engineVersion.clear();adbVersion.clear();acceleration.clear();accelerated=false;
    current=Session{};
    auto issue=paths.check();
    if(!issue.isEmpty()){finish(issue,true);return;}
    setBusy(Phase::Missing,"正在检查 Android SDK…");
    runner.run(paths.adb(),{"version"},paths.environment(),10000,[this](Result version){
        if(!version.ok()||!version.out.contains("Android Debug Bridge")){
            finish(errorSummary("ADB 版本检测失败",version),true);return;
        }
        adbVersion=version.out.split('\n').value(1,firstLine(version.out)).trimmed();
        emit journal("ADB · "+adbVersion);
        runner.run(paths.emulator(),{"-version"},paths.environment(),15000,[this](Result engine){
            auto versions=(engine.out+"\n"+engine.err).split('\n').filter("Android emulator version",Qt::CaseInsensitive);
            if(!engine.ok()||versions.empty()){finish(errorSummary("无法识别 Android Emulator",engine),true);return;}
            engineVersion=versions.front().trimmed().left(125);
            emit journal(engineVersion);
            auto check=paths.root+"/emulator/emulator-check.exe";
            bool direct=QFileInfo(check).isFile();
            runner.run(direct?check:paths.emulator(),{direct?"accel":"-accel-check"},paths.environment(),15000,[this](Result accel){
                accelerated=accelerationOk(accel);
                acceleration=accelerated?accel.out.split('\n').filter("installed and usable",Qt::CaseInsensitive).value(0).trimmed():accel.detail().simplified().left(360);
                if(acceleration.isEmpty())acceleration=accel.detail().simplified().left(360);
                emit journal("硬件加速 · "+acceleration);
                runner.run(paths.emulator(),{"-list-avds"},paths.environment(),15000,[this](Result list){
                    if(!list.ok()){finish(errorSummary("读取设备失败",list),true);return;}
                    avds=parseAvds(list.out);
                    profiles.clear();
                    for(const auto& name:avds)profiles.insert(name,readAvdProfile(paths,name));
                    systemImages=listInstalledSystemImages(paths.root);
                    current.phase=Phase::Idle;
                    emit settingsValid();
                    if(avds.empty())finish("未找到 AVD。请选择包含设备 .ini 文件的目录，或先在外部创建设备。",true);
                    else if(!accelerated)finish("硬件加速自检未通过，请查看诊断。不会修改系统设置。",true);
                    else finish(QStringLiteral("已识别 %1 台虚拟设备，可以启动。").arg(avds.size()));
                });
            });
        });
    });
}
void Manager::adb(QStringList args,Callback done,int timeout) {
    auto check=listeners();
    if(!check.safeServer(QDir::toNativeSeparators(paths.adb()).toStdWString())){
        done({-4,{},check.valid?"端口 5037 由其他或无法确认的服务占用，已暂停 ADB 操作。":"无法读取本机监听端口，已暂停操作。"});
        return;
    }
    runner.run(paths.adb(),args,paths.environment(),timeout,std::move(done));
}
void Manager::adbBinary(QStringList args,Runner::BinaryCallback done,int timeout) {
    auto check=listeners();
    if(!check.safeServer(QDir::toNativeSeparators(paths.adb()).toStdWString())){
        done({-4,{},check.valid?"端口 5037 由其他或无法确认的服务占用，已暂停 ADB 操作。":"无法读取本机监听端口，已暂停操作。"});
        return;
    }
    runner.runBinary(paths.adb(),args,paths.environment(),timeout,std::move(done));
}
void Manager::updateMetrics(){
    if(!active){
        uptimeSeconds=0;engineMemoryMB=0;engineProcessCount=0;
        return;
    }
    uptimeSeconds=sessionClock.isValid()?sessionClock.elapsed()/1000:0;
    auto st=job.stats();
    engineMemoryMB=st.memoryBytes/(1024ULL*1024ULL);
    engineProcessCount=st.processCount;
}
void Manager::target(QStringList args,Callback done,int timeout){
    args.prepend(serial());args.prepend("-s");
    adb(std::move(args),std::move(done),timeout);
}
void Manager::snapshot(std::function<void(std::vector<Device>)> done){
    adb({"devices","-l"},[this,done=std::move(done)](Result r){
        if(!r.ok()||!r.out.contains("List of devices attached")){
            auto reason=errorSummary("无法读取 ADB 设备列表",r);
            if(active)unavailable(reason);
            else {current.phase=Phase::Idle;finish(reason,true);}
            return;
        }
        auto list=devices(r.out.toStdString());
        attached.clear();
        for(const auto& d:list){
            auto title=d.serial==current.serial&&active?serial():QStringLiteral("外部设备 %1").arg(attached.size()+1);
            attached<<title+" · "+QString::fromStdString(d.status);
        }
        done(std::move(list));
    },12000);
}
void Manager::start(const QString& name){
    if(!canLaunch()||!avds.contains(name))return;
    lastInstall.clear();apps.clear();engineLog.clear();
    setBusy(Phase::Starting,"正在检查端口和已连接设备…");
    snapshot([this,name](std::vector<Device> list){
        before=std::move(list);
        auto ports=listeners();
        port=ports.valid?pickPort(before,ports.ports()):0;
        if(!port){current.phase=Phase::Idle;finish("没有可确认的空闲端口对。",true);return;}
        grpcPort=ports.valid?pickGrpcPort(ports.ports()):0;
        current.start(name.toStdString(),port);
        checkOther(0);
    });
}
void Manager::checkOther(int index){
    for(int i=index;i<static_cast<int>(before.size());++i){
        const auto& other=before.at(i);
        if(other.serial.rfind("emulator-",0)!=0)continue;
        auto id=QString::fromStdString(other.serial);
        if(other.status!="device"||!QRegularExpression("^emulator-[0-9]+$").match(id).hasMatch()){
            current.phase=Phase::Idle;finish("另有未就绪的模拟器，暂时无法排除同名冲突。",true);return;
        }
        adb({"-s",id,"emu","avd","name"},[this,i](Result r){
            if(!r.ok()||r.out.isEmpty()||r.out.startsWith("KO")||sameAvd(r.out.toStdString(),current.avd)){
                current.phase=Phase::Idle;finish("已有同名设备或外部实例身份未知，未启动第二个实例。",true);return;
            }
            checkOther(i+1);
        });
        return;
    }
    launch();
}
void Manager::launch(){
    auto l=listeners();
    auto path=QDir::toNativeSeparators(paths.adb()).toStdWString();
    if(!l.safeServer(path)||l.byPort.count(port)||l.byPort.count(port+1)){
        current.phase=Phase::Idle;finish("端口状态已变化，请重新启动。",true);return;
    }
    auto logs=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/engine";
    if(!QDir().mkpath(logs)){current.phase=Phase::Idle;finish("无法创建引擎日志目录。",true);return;}
    engineLog=logs+"/"+QUuid::createUuid().toString(QUuid::Id128)+".log";
    auto env=paths.winEnvironment();
    auto launchArgs=buildLaunchArguments(QString::fromStdString(current.avd).toStdWString(),port,options,grpcPort);
    auto rc=job.launch(QDir::toNativeSeparators(paths.emulator()).toStdWString(),
        launchArgs,
        QDir::toNativeSeparators(QFileInfo(paths.emulator()).absolutePath()).toStdWString(),
        env,QDir::toNativeSeparators(engineLog).toStdWString());
    if(rc){current.phase=Phase::Idle;finish(QStringLiteral("引擎启动失败，Windows 错误 %1。").arg(rc),true);return;}
    active=true;stopPending=false;metaDexPushed=false;metaFetching=false;landscapeMode=false;
    syncedLocalMtime.clear();syncedRemoteMtime.clear();lastSyncedClip.clear();
    elapsed.start();sessionClock.start();timer.start();
    updateMetrics();
    current.phase=Phase::Waiting;
    QStringList optTags;
    optTags<<QStringLiteral("gpu=%1").arg(options.gpuMode);
    optTags<<(options.unifiedWindow&&grpcPort>0?QStringLiteral("统一窗口"):QStringLiteral("独立窗口"));
    if(grpcPort>0)optTags<<QStringLiteral("grpc=%1").arg(grpcPort);
    if(options.memoryMb>0)optTags<<QStringLiteral("ram=%1MB").arg(options.memoryMb);
    if(options.cores>0)optTags<<QStringLiteral("cores=%1").arg(options.cores);
    if(options.coldBoot)optTags<<QStringLiteral("冷启动");
    if(options.noAudio)optTags<<QStringLiteral("静音");
    emit journal(QStringLiteral("已启动引擎 PID %1 · %2（%3）").arg(job.pid()).arg(serial(),optTags.join(QStringLiteral(", "))));
    finish("正在等待 ADB 连接…");
}
bool Manager::owns() const {return active && job.owns(listeners(),port);}
void Manager::unavailable(QString reason){
    if(stopPending){
        current.bound=false;
        current.phase=elapsed.elapsed()>30000?Phase::Unconfirmed:Phase::Stopping;
        finish(current.phase==Phase::Unconfirmed?"停止未确认，请检查引擎窗口。"+reason:"正在等待引擎退出…",current.phase==Phase::Unconfirmed);
        return;
    }
    if(!current.transport.empty())current.lost();
    else current.phase=Phase::Waiting;
    if(current.phase==Phase::Waiting&&elapsed.elapsed()>180000){
        current.phase=Phase::TimedOut;reason="启动超时。"+reason;
    }
    finish(reason,current.phase!=Phase::Waiting);
}
void Manager::identify(Next next,bool write){
    snapshot([this,next=std::move(next),write](std::vector<Device> list){
        auto matches=[this](const auto& d){return d.serial==current.serial;};
        auto it=std::find_if(list.begin(),list.end(),matches);
        if(it==list.end()){unavailable("等待目标设备连接…");return;}
        if(std::count_if(list.begin(),list.end(),matches)!=1||it->status!="device"){
            unavailable("目标状态 · "+QString::fromStdString(it->status));return;
        }
        if(!owns()){unavailable("无法确认端口对应的进程归属，写操作已锁定。");return;}
        target({"emu","avd","name"},[this,next,d=*it,write](Result r){
            bool owned=r.ok()&&owns();
            bool verified=write?current.mayWrite(d,r.out.toStdString(),owned):current.bind(d,r.out.toStdString(),owned);
            if(!verified){unavailable("实例身份校验未通过，已切换为只读。");return;}
            next();
        });
    });
}
void Manager::checkExited(){
    snapshot([this](const std::vector<Device>& list){
        bool present=std::any_of(list.begin(),list.end(),[this](const Device& d){return d.serial==current.serial;});
        if(present||!job.finished()){unavailable("设备记录尚未消失，无法确认退出。");return;}
        timer.stop();
        recordTimer.stop();
        sharePollTimer.stop();
        shareDebounceTimer.stop();
        routeTimer.stop();
        routeActive=false;routePausedFlag=false;routeDistM=0.0;
        stopVideoStream();
        stopClipboardStream();
        grpc.disconnectFromEmulator();
        if(recorderProc){
            recorderProc->kill();
            recorderProc->deleteLater();
            recorderProc=nullptr;
        }
        recordStopping=false;recordingSeconds=0;shareSyncInFlight=false;grpcPort=0;
        bool requested=stopPending;
        bool booted=!current.transport.empty();
        active=false;stopPending=false;metaDexPushed=false;metaFetching=false;
        updateMetrics();
        current=Session{};current.phase=Phase::Idle;
        apps.clear();appEntries.clear();packageApkPaths.clear();lastInstall.clear();deviceNetworkReadout.clear();
        finish(requested?"目标设备已停止。":booted?"设备窗口已关闭。":"引擎在连接前退出，请查看引擎日志。",!requested&&!booted);
        emit ended();
    });
}
void Manager::monitor(){
    if(busy||!active)return;
    updateMetrics();
    if(!stopPending)ensureGrpcConnected();
    busy=true;polling=true;
    if(job.finished()){checkExited();return;}
    if(stopPending){unavailable("请检查独立窗口。");return;}
    identify([this]{checkBoot();},false);
}
void Manager::inspect(){
    if(busy)return;
    if(active)monitor();
    else configure(paths);
}
QString Manager::createAvd(const CreateAvdSpec& spec){
    if(active||busy)return QStringLiteral("请先停止当前设备或等待当前任务完成。");
    auto err=createManagedAvd(paths,spec);
    if(!err.isEmpty()){
        emit journal(QStringLiteral("新建虚拟设备失败：%1").arg(err));
        return err;
    }
    emit journal(QStringLiteral("已新建虚拟设备 %1（%2 · %3 MB · %4 核）")
                     .arg(spec.name,spec.image.displayName()).arg(spec.ramMb).arg(spec.cores));
    configure(paths);
    return {};
}
void Manager::checkBoot(){
    target({"shell","getprop","sys.boot_completed"},[this](Result r){
        if(!r.ok()){unavailable(userError(r));return;}
        if(r.out!="1"){
            bool expired=elapsed.elapsed()>180000;
            current.phase=expired?Phase::TimedOut:Phase::Booting;
            finish(expired?"Android 启动超时，可继续观察或停止。":"Android 正在开机…",expired);
            return;
        }
        target({"shell","pm","path","android"},[this](Result pm){
            if(!pm.ok()||!bootReady("1",pm.out.toStdString())){
                bool expired=elapsed.elapsed()>180000;
                current.phase=expired?Phase::TimedOut:Phase::Booting;
                finish(expired?"等待 Android 包管理器超时。":"等待 Android 包管理器…",expired);return;
            }
            if(!owns()){unavailable("进程归属已变化。");return;}
            bool first=current.phase!=Phase::Ready;
            current.phase=Phase::Ready;
            ensureGrpcConnected();
            if(options.unifiedWindow&&grpcReady()&&videoStreamId==0)startVideoStream();
            if(shareSyncEnabled&&!sharePollTimer.isActive())sharePollTimer.start();
            if(first) {emit journal("Android 启动完成，包管理器可用。");readApps();}
            else {busy=false;finishPoll();emit changed();}
        });
    });
}
void Manager::rebuildEntriesFromCache(){
    const QString dir=appCacheDir();
    appEntries.clear();
    appEntries.reserve(apps.size());
    for(const auto& pkg:apps){
        AppEntry entry;
        entry.packageName=pkg;
        entry.apkPath=packageApkPaths.value(pkg);
        QFile metaFile(dir+QStringLiteral("/")+pkg+QStringLiteral(".json"));
        if(metaFile.open(QIODevice::ReadOnly)){
            auto doc=QJsonDocument::fromJson(metaFile.readAll());
            auto obj=doc.object();
            if(obj.value(QStringLiteral("apkPath")).toString()==entry.apkPath){
                entry.label=obj.value(QStringLiteral("label")).toString();
                entry.versionName=obj.value(QStringLiteral("versionName")).toString();
                entry.versionCode=obj.value(QStringLiteral("versionCode")).toVariant().toLongLong();
                if(obj.value(QStringLiteral("hasIcon")).toBool()){
                    auto pngPath=dir+QStringLiteral("/")+pkg+QStringLiteral(".png");
                    if(QFileInfo(pngPath).isFile())entry.iconPath=pngPath;
                }
            }
        }
        appEntries.append(std::move(entry));
    }
    std::sort(appEntries.begin(),appEntries.end(),[](const AppEntry& a,const AppEntry& b){
        return a.displayName().compare(b.displayName(),Qt::CaseInsensitive)<0;
    });
}
void Manager::readApps(){
    target({"shell","pm","list","packages","-3","-f"},[this](Result r){
        if(!r.ok()||r.out.contains("Exception")||r.out.contains("Error:")){
            finish(errorSummary("应用列表查询失败",r),true);return;
        }
        if(!owns()){unavailable("查询结束时无法确认目标归属。");return;}
        packageApkPaths=parsePackagesWithPaths(r.out);
        apps=packageApkPaths.keys();
        apps.sort(Qt::CaseInsensitive);
        rebuildEntriesFromCache();

        QStringList missing;
        const QString dir=appCacheDir();
        for(const auto& pkg:apps){
            bool cached=false;
            QFile metaFile(dir+QStringLiteral("/")+pkg+QStringLiteral(".json"));
            if(metaFile.open(QIODevice::ReadOnly)){
                auto obj=QJsonDocument::fromJson(metaFile.readAll()).object();
                if(obj.value(QStringLiteral("apkPath")).toString()==packageApkPaths.value(pkg)){
                    cached=true;
                }
            }
            if(!cached)missing.append(pkg);
        }

        const auto gen=current.generation;
        finish(QStringLiteral("设备已就绪 · %1 个第三方应用").arg(apps.size()));
        if(!missing.isEmpty()&&!metaFetching){
            fetchMissingMetadata(std::move(missing),gen);
        }
    },15000);
}
void Manager::fetchMissingMetadata(QStringList missing, unsigned long long gen){
    if(missing.isEmpty()||!active||gen!=current.generation||!owns())return;
    metaFetching=true;
    const QString dir=appCacheDir();
    QDir().mkpath(dir);

    if(metaDexPushed){
        runDexMetadataQuery(std::move(missing),gen);
        return;
    }

    QFile resDex(QStringLiteral(":/joe/joe-appmeta.dex"));
    const QString localDex=dir+QStringLiteral("/joe-appmeta.dex");
    if(!resDex.open(QIODevice::ReadOnly)){
        fetchAaptFallback(std::move(missing),gen);
        return;
    }
    const QByteArray dexBytes=resDex.readAll();
    QSaveFile outDex(localDex);
    if(!outDex.open(QIODevice::WriteOnly)||outDex.write(dexBytes)!=dexBytes.size()||!outDex.commit()){
        fetchAaptFallback(std::move(missing),gen);
        return;
    }

    target({"push",QDir::toNativeSeparators(localDex),"/data/local/tmp/joe-appmeta.dex"},
           [this,missing=std::move(missing),gen](Result r) mutable {
               if(!active||gen!=current.generation||!owns()){metaFetching=false;return;}
               if(!r.ok()){
                   fetchAaptFallback(std::move(missing),gen);
                   return;
               }
               metaDexPushed=true;
               runDexMetadataQuery(std::move(missing),gen);
           },15000);
}
void Manager::runDexMetadataQuery(QStringList missing, unsigned long long gen){
    if(missing.isEmpty()||!active||gen!=current.generation||!owns()){metaFetching=false;return;}
    QStringList args{"shell","CLASSPATH=/data/local/tmp/joe-appmeta.dex","app_process",
                     "/system/bin","dev.joe.meta.JoeAppMeta"};
    for(const auto& pkg:missing){
        if(isValidPackageName(pkg))args.append(pkg);
    }
    target(std::move(args),[this,missing,gen](Result r){
        if(!active||gen!=current.generation||!owns()){metaFetching=false;return;}
        auto parsed=parseAppMetaOutput(r.out);
        if(!r.ok()||parsed.isEmpty()){
            fetchAaptFallback(missing,gen);
            return;
        }
        const QString dir=appCacheDir();
        QDir().mkpath(dir);
        QStringList stillMissing;
        for(const auto& pkg:missing){
            if(!parsed.contains(pkg)){
                stillMissing.append(pkg);
                continue;
            }
            const auto& rec=parsed[pkg];
            bool hasIcon=false;
            if(isPngImage(rec.iconPng)){
                QSaveFile pngFile(dir+QStringLiteral("/")+pkg+QStringLiteral(".png"));
                if(pngFile.open(QIODevice::WriteOnly)&&pngFile.write(rec.iconPng)==rec.iconPng.size()&&pngFile.commit()){
                    hasIcon=true;
                }
            }
            QJsonObject obj;
            obj.insert(QStringLiteral("apkPath"),packageApkPaths.value(pkg));
            obj.insert(QStringLiteral("label"),rec.label);
            obj.insert(QStringLiteral("versionName"),rec.versionName);
            obj.insert(QStringLiteral("versionCode"),static_cast<double>(rec.versionCode));
            obj.insert(QStringLiteral("hasIcon"),hasIcon);
            QSaveFile metaFile(dir+QStringLiteral("/")+pkg+QStringLiteral(".json"));
            if(metaFile.open(QIODevice::WriteOnly)){
                metaFile.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
                metaFile.commit();
            }
        }
        rebuildEntriesFromCache();
        emit changed();
        if(!stillMissing.isEmpty()){
            fetchAaptFallback(stillMissing,gen);
        }else{
            metaFetching=false;
        }
    },25000);
}
void Manager::fetchAaptFallback(QStringList remaining, unsigned long long gen){
    if(remaining.isEmpty()||!active||gen!=current.generation||!owns()){metaFetching=false;return;}
    const QString aapt2=findAapt2(paths.root);
    if(aapt2.isEmpty()){metaFetching=false;return;}

    const QString pkg=remaining.takeFirst();
    const QString remotePath=packageApkPaths.value(pkg);
    if(remotePath.isEmpty()){
        fetchAaptFallback(std::move(remaining),gen);
        return;
    }
    const QString dir=appCacheDir();
    QDir().mkpath(dir);
    const QString tmpApk=dir+QStringLiteral("/tmp-")+pkg+QStringLiteral(".apk");
    QFile::remove(tmpApk);

    target({"pull",remotePath,QDir::toNativeSeparators(tmpApk)},
           [this,pkg,remotePath,tmpApk,aapt2,remaining=std::move(remaining),gen](Result pullRes) mutable {
               if(!active||gen!=current.generation||!owns()){
                   QFile::remove(tmpApk);metaFetching=false;return;
               }
               if(!pullRes.ok()||!QFileInfo(tmpApk).isFile()){
                   QFile::remove(tmpApk);
                   fetchAaptFallback(std::move(remaining),gen);
                   return;
               }
               runner.run(aapt2,{"dump","badging",QDir::toNativeSeparators(tmpApk)},
                          paths.environment(),10000,
                          [this,pkg,remotePath,tmpApk,remaining=std::move(remaining),gen](Result dumpRes) mutable {
                              QFile::remove(tmpApk);
                              if(!active||gen!=current.generation||!owns()){metaFetching=false;return;}
                              if(dumpRes.ok()){
                                  auto info=parseAapt2Badging(dumpRes.out);
                                  QJsonObject obj;
                                  obj.insert(QStringLiteral("apkPath"),remotePath);
                                  obj.insert(QStringLiteral("label"),info.label);
                                  obj.insert(QStringLiteral("versionName"),info.versionName);
                                  obj.insert(QStringLiteral("versionCode"),static_cast<double>(info.versionCode));
                                  obj.insert(QStringLiteral("hasIcon"),false);
                                  QSaveFile metaFile(appCacheDir()+QStringLiteral("/")+pkg+QStringLiteral(".json"));
                                  if(metaFile.open(QIODevice::WriteOnly)){
                                      metaFile.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
                                      metaFile.commit();
                                  }
                                  rebuildEntriesFromCache();
                                  emit changed();
                              }
                              fetchAaptFallback(std::move(remaining),gen);
                          });
           },20000);
}
void Manager::refreshApps(){
    if(!canInstall())return;
    if(afterPoll([this]{refreshApps();}))return;
    setBusy(Phase::Ready,"正在查询第三方应用…");
    identify([this]{readApps();},true);
}
void Manager::install(const QString& path){
    if(!canInstall())return;
    if(afterPoll([this,path]{install(path);}))return;
    QFileInfo apk(path);
    if(!apk.isAbsolute()||!apk.isFile()||!apk.isReadable()||apk.size()<1||
        apk.suffix().compare("apk",Qt::CaseInsensitive)!=0){
        lastInstall="请选择可读取的单个 APK 文件。";finish(lastInstall,true);return;
    }
    lastInstall.clear();
    setBusy(Phase::Installing,"正在核验目标并安装 APK…");
    identify([this,path]{
        adb(installArguments(serial(),path),[this](Result r){
            if(!owns()){lastInstall="安装结果待核对，请勿重复提交。";unavailable(lastInstall);return;}
            current.phase=Phase::Ready;
            bool success=installed(r.code,r.out.toStdString(),r.err.toStdString());
            lastInstall=success?"安装成功，未替换已有应用。":"安装未完成 · "+userError(r);
            if(success||r.code==-2){emit journal(lastInstall);readApps();}
            else finish(lastInstall,true);
        },120000);
    },true);
}
void Manager::launchApp(const QString& packageName){
    if(!canInstall())return;
    if(afterPoll([this,packageName]{launchApp(packageName);}))return;
    if(!isValidPackageName(packageName)||!apps.contains(packageName)){
        lastInstall="仅支持启动当前列表中的第三方应用。";finish(lastInstall,true);return;
    }
    setBusy(Phase::Ready,"正在启动应用 "+packageName+"…");
    identify([this,packageName]{
        adb(launchAppArguments(serial(),packageName),[this,packageName](Result r){
            if(!owns()){unavailable("启动应用后无法确认目标归属。");return;}
            auto combined=r.out+"\n"+r.err;
            bool ok=r.ok() && !combined.contains("No activities found",Qt::CaseInsensitive)
                && !combined.contains("monkey aborted",Qt::CaseInsensitive);
            lastInstall=ok?QStringLiteral("已请求在独立窗口启动 %1。").arg(packageName)
                          :QStringLiteral("无法启动 %1（可能无桌面启动入口）。").arg(packageName);
            finish(lastInstall,!ok);
        },15000);
    },true);
}
void Manager::uninstallApp(const QString& packageName){
    if(!canInstall())return;
    if(afterPoll([this,packageName]{uninstallApp(packageName);}))return;
    if(!isValidPackageName(packageName)||!apps.contains(packageName)){
        lastInstall="仅允许卸载当前列表中的第三方应用。";finish(lastInstall,true);return;
    }
    setBusy(Phase::Ready,"正在核验目标并卸载 "+packageName+"…");
    identify([this,packageName]{
        adb(uninstallArguments(serial(),packageName),[this,packageName](Result r){
            if(!owns()){lastInstall="卸载结果待核对，请刷新应用列表。";unavailable(lastInstall);return;}
            bool ok=installed(r.code,r.out.toStdString(),r.err.toStdString());
            lastInstall=ok?QStringLiteral("已卸载第三方应用 %1。").arg(packageName)
                          :QStringLiteral("卸载失败 · %1").arg(userError(r));
            if(ok||r.code==-2){emit journal(lastInstall);readApps();}
            else finish(lastInstall,true);
        },60000);
    },true);
}
void Manager::captureScreenshot(const QString& savePath){
    if(!canInstall())return;
    if(afterPoll([this,savePath]{captureScreenshot(savePath);}))return;
    QFileInfo targetFile(savePath);
    if(!targetFile.isAbsolute()||targetFile.suffix().compare("png",Qt::CaseInsensitive)!=0){
        finish("截图保存路径必须是绝对 .png 文件路径。",true);return;
    }
    if(!QDir().mkpath(targetFile.absolutePath())){
        finish("无法创建截图保存目录。",true);return;
    }
    setBusy(Phase::Ready,"正在截取 Android 画面…");
    identify([this,savePath]{
        adbBinary(screenshotArguments(serial()),[this,savePath](BinaryResult r){
            if(!owns()){unavailable("截图完成时无法确认目标归属。");return;}
            if(!r.ok()||!isPngImage(r.out)){
                finish("截图失败 · "+(r.ok()?QStringLiteral("未获取到有效 PNG 画面数据。"):r.detail()),true);
                return;
            }
            QSaveFile outFile(savePath);
            if(!outFile.open(QIODevice::WriteOnly)||outFile.write(r.out)!=r.out.size()||!outFile.commit()){
                finish("保存截图文件失败，请检查目标目录写入权限。",true);return;
            }
            lastScreenshot=QDir::toNativeSeparators(savePath);
            emit screenshotSaved(lastScreenshot);
            finish(QStringLiteral("截图已保存：%1（%2 KB）")
                       .arg(QFileInfo(savePath).fileName())
                       .arg(std::max<qint64>(1,r.out.size()/1024)));
        },20000);
    },true);
}
void Manager::stop(){
    if(!canStop())return;
    if(afterPoll([this]{stop();}))return;
    if(recorderProc){
        recorderProc->kill();
        recorderProc->deleteLater();
        recorderProc=nullptr;
    }
    recordTimer.stop();recordStopping=false;recordingSeconds=0;
    sharePollTimer.stop();shareDebounceTimer.stop();shareSyncInFlight=false;
    routeTimer.stop();routeActive=false;routePausedFlag=false;routeDistM=0.0;
    stopVideoStream();
    stopClipboardStream();
    grpc.disconnectFromEmulator();
    setBusy(Phase::Stopping,"正在核验受管实例…");
    identify([this]{
        stopPending=true;elapsed.restart();
        target({"emu","kill"},[this](Result r){
            if(!r.ok()||r.out.startsWith("KO"))emit journal(errorSummary("控制台未确认停止请求",r));
            if(job.finished())checkExited();
            else unavailable("控制台请求已发送。");
        },10000);
    },true);
}
void Manager::ensureGrpcConnected(){
    if(!active||grpcPort<=0||grpc.isConnected()||grpc.isConnecting())return;
    if(!job.ownsPort(listeners(),grpcPort))return;
    auto token=findGrpcSessionToken(grpcPort,job.pid());
    if(token.isEmpty())return;  // Wait until Emulator writes pid_<pid>.ini with grpc.token
    grpc.connectToEmulator(grpcPort,token);
}
void Manager::setClipboardSyncEnabled(bool enabled){
    clipSyncEnabled=enabled;
    if(enabled){
        if(grpcReady())startClipboardStream();
    }else{
        stopClipboardStream();
    }
    emit changed();
}
void Manager::startClipboardStream(){
    if(!grpcReady()||clipStreamId!=0)return;
    clipStreamId=grpc.call(QStringLiteral("streamClipboard"),{},
        [this](const QByteArray& msg){
            if(!clipSyncEnabled)return;
            auto text=decodeClipData(msg);
            if(text.isEmpty()||text==lastSyncedClip)return;
            lastSyncedClip=text;
            emit guestClipboardReceived(text);
        },
        [this](bool,const QString&){
            clipStreamId=0;
        });
}
void Manager::stopClipboardStream(){
    if(clipStreamId!=0){
        grpc.cancelStream(clipStreamId);
        clipStreamId=0;
    }
}
void Manager::startVideoStream(){
    if(!grpcReady()||videoStreamId!=0||!options.unifiedWindow)return;
    // Pull an immediate initial frame via getScreenshot in case the screen is static after QuickBoot
    grpc.call(QStringLiteral("getScreenshot"),
        encodeImageFormat(1 /*RGBA8888*/, 1080, 1080, 0),
        [this](const QByteArray& msg){
            auto frame=decodeFrameImage(msg);
            if(frame.width>0&&frame.height>0&&!frame.pixels.isEmpty()){
                emit videoFrameReceived(std::move(frame));
            }
        });
    // 1080x1080 bounding box keeps portrait (~511x1080) & landscape (~1080x511) sharp without stream restart
    videoStreamId=grpc.call(QStringLiteral("streamScreenshot"),
        encodeImageFormat(1 /*RGBA8888*/, 1080, 1080, 0),
        [this](const QByteArray& msg){
            auto frame=decodeFrameImage(msg);
            if(frame.width>0&&frame.height>0&&!frame.pixels.isEmpty()){
                emit videoFrameReceived(std::move(frame));
            }
        },
        [this](bool,const QString&){
            videoStreamId=0;
            emit changed();
        });
    if(videoStreamId!=0){
        emit journal(QStringLiteral("统一窗口画面流已启动（RGBA8888 · gRPC）"));
        emit changed();
    }
}
void Manager::stopVideoStream(){
    if(videoStreamId!=0){
        grpc.cancelStream(videoStreamId);
        videoStreamId=0;
    }
}
void Manager::sendTouch(const QVector<TouchPoint>& touches){
    if(!grpcReady()||touches.isEmpty())return;
    grpc.call(QStringLiteral("sendTouch"),encodeTouchEvent(touches,0),{});
}
void Manager::sendSystemKey(const QString& keyName){
    if(!active||keyName.isEmpty())return;
    if(grpcReady()){
        grpc.call(QStringLiteral("sendKey"),encodeKeyboardEvent(0,2 /*keypress*/,0,keyName,{}),{});
        return;
    }
    if(current.canInstall()){
        QString code;
        if(keyName==QStringLiteral("GoBack"))code=QStringLiteral("4");
        else if(keyName==QStringLiteral("GoHome"))code=QStringLiteral("3");
        else if(keyName==QStringLiteral("AppSwitch"))code=QStringLiteral("187");
        else if(keyName==QStringLiteral("Power"))code=QStringLiteral("26");
        if(!code.isEmpty())target({"shell","input","keyevent",code},[](Result){},4000);
    }
}
void Manager::sendKeyCode(int winVirtualKey, bool down){
    if(!grpcReady()||winVirtualKey<=0)return;
    grpc.call(QStringLiteral("sendKey"),
              encodeKeyboardEvent(3 /*Win*/,down?0:1,winVirtualKey,{},{}),{});
}
void Manager::sendTextInput(const QString& text){
    if(!grpcReady()||text.isEmpty())return;
    grpc.call(QStringLiteral("sendKey"),encodeKeyboardEvent(0,2,0,{},text),{});
}
void Manager::sendVolumeKey(bool up){
    if(!active||!current.canInstall())return;
    target({"shell","input","keyevent",up?QStringLiteral("24"):QStringLiteral("25")},[](Result){},4000);
}
void Manager::toggleScreenRotation(){
    if(!grpcReady())return;
    landscapeMode=!landscapeMode;
    grpc.call(QStringLiteral("setPhysicalModel"),
              encodeRotationModel(0.0f,0.0f,landscapeMode?90.0f:0.0f),{},
              [this](bool ok,const QString&){
                  if(ok){
                      emit journal(landscapeMode?QStringLiteral("已切换至横屏模式（90°）")
                                                :QStringLiteral("已恢复竖屏模式（0°）"));
                      emit changed();
                  }
              });
}
void Manager::pushClipboardText(const QString& text, bool force){
    if(!grpcReady()||(!clipSyncEnabled&&!force)||text.isEmpty())return;
    if(!force&&text==lastSyncedClip)return;
    lastSyncedClip=text;
    grpc.call(QStringLiteral("setClipboard"),encodeClipData(text),{},
              [this,force](bool ok,const QString& err){
                  if(force){
                      lastTransfer=ok?QStringLiteral("已发送剪贴板内容到模拟器。")
                                     :QStringLiteral("发送剪贴板失败：%1").arg(err);
                      emit journal(lastTransfer);
                      emit changed();
                  }
              });
}
void Manager::pushFileToDevice(const QString& localFilePath){
    if(!canInstall())return;
    if(afterPoll([this,localFilePath]{pushFileToDevice(localFilePath);}))return;
    QFileInfo fi(localFilePath);
    if(!fi.isAbsolute()||!fi.isFile()||!fi.isReadable()){
        lastTransfer="请选择可读取的本地文件。";finish(lastTransfer,true);return;
    }
    if(fi.size()>256LL*1024*1024){
        lastTransfer="单文件快传上限为 256 MB。";finish(lastTransfer,true);return;
    }
    auto cleanName=sanitizeShareFileName(fi.fileName());
    if(cleanName.isEmpty()){
        lastTransfer="文件名包含非法字符，已拒绝传输。";finish(lastTransfer,true);return;
    }
    setBusy(Phase::Ready,QStringLiteral("正在发送文件 %1…").arg(cleanName));
    identify([this,localFilePath,cleanName]{
        target({"shell","mkdir","-p","/sdcard/Download/JoeShared"},[this,localFilePath,cleanName](Result mk){
            if(!mk.ok()){lastTransfer=errorSummary("无法创建设备共享目录",mk);finish(lastTransfer,true);return;}
            const QString remote=QStringLiteral("/sdcard/Download/JoeShared/")+cleanName;
            target({"push",QDir::toNativeSeparators(localFilePath),remote},[this,remote,cleanName](Result pr){
                if(!owns()){unavailable("文件传输结束时无法确认目标归属。");return;}
                if(!pr.ok()){lastTransfer=errorSummary("文件传输失败",pr);finish(lastTransfer,true);return;}
                // Trigger MediaScanner so Gallery/Files sees transferred media immediately
                target({"shell","am","broadcast","-a","android.intent.action.MEDIA_SCANNER_SCAN_FILE",
                        "-d",QStringLiteral("file://")+remote},[this,cleanName](Result){
                    lastTransfer=QStringLiteral("已发送至设备 /sdcard/Download/JoeShared/%1").arg(cleanName);
                    finish(lastTransfer);
                },8000);
            },60000);
        },8000);
    },true);
}
void Manager::setSharedFolder(const QString& dirPath){
    auto clean=cleanPath(dirPath);
    if(clean==shareDirPath)return;
    if(!shareWatcher.directories().isEmpty())shareWatcher.removePaths(shareWatcher.directories());
    shareDirPath=clean;
    syncedLocalMtime.clear();syncedRemoteMtime.clear();
    if(!shareDirPath.isEmpty()){
        QDir().mkpath(shareDirPath);
        if(QFileInfo(shareDirPath).isDir())shareWatcher.addPath(shareDirPath);
    }
    emit changed();
}
void Manager::setSharedSyncEnabled(bool enabled){
    shareSyncEnabled=enabled;
    if(shareSyncEnabled){
        if(!shareDirPath.isEmpty()){
            QDir().mkpath(shareDirPath);
            if(!shareWatcher.directories().contains(shareDirPath)&&QFileInfo(shareDirPath).isDir())
                shareWatcher.addPath(shareDirPath);
        }
        if(active&&current.canInstall()){
            sharePollTimer.start();
            syncSharedFolderNow();
        }
    }else{
        sharePollTimer.stop();
        shareDebounceTimer.stop();
    }
    emit changed();
}
void Manager::syncSharedFolderNow(){
    if(!canInstall()||shareSyncInFlight)return;
    if(shareDirPath.isEmpty()){
        lastTransfer="请先选择本地共享目录。";emit changed();return;
    }
    QDir().mkpath(shareDirPath);
    if(!QFileInfo(shareDirPath).isDir()){
        lastTransfer="本地共享目录不可用。";emit changed();return;
    }
    runSharedSyncStep(current.generation);
}
void Manager::runSharedSyncStep(unsigned long long gen){
    if(shareSyncInFlight||!active||gen!=current.generation||!owns()||shareDirPath.isEmpty())return;
    shareSyncInFlight=true;
    target({"shell","mkdir -p /sdcard/Download/JoeShared && stat -c \"%Y|%s|%n\" /sdcard/Download/JoeShared/* 2>/dev/null || true"},
           [this,gen](Result r){
               if(!active||gen!=current.generation||!owns()){shareSyncInFlight=false;return;}
               auto remoteFiles=parseDeviceShareListing(r.out);
               QMap<QString,RemoteShareFile> remoteMap;
               for(const auto& rf:remoteFiles)remoteMap.insert(rf.name,rf);

               QDir localDir(shareDirPath);
               auto localEntries=localDir.entryInfoList(QDir::Files|QDir::NoDotAndDotDot|QDir::Readable);
               QStringList toPush;
               QVector<RemoteShareFile> toPull;
               QSet<QString> localNames;

               for(const auto& fi:localEntries){
                   auto name=sanitizeShareFileName(fi.fileName());
                   if(name.isEmpty()||name.startsWith('.')||name.endsWith(".tmp",Qt::CaseInsensitive)||
                      name.endsWith(".part",Qt::CaseInsensitive)||fi.size()>256LL*1024*1024)continue;
                   localNames.insert(name);
                   qint64 lm=fi.lastModified().toSecsSinceEpoch();
                   bool localChanged=(!syncedLocalMtime.contains(name)||syncedLocalMtime.value(name)!=lm);
                   if(!remoteMap.contains(name)){
                       // New local file (or not yet on device) -> push to device
                       if(localChanged)toPush.append(name);
                   }else{
                       auto rf=remoteMap.value(name);
                       bool remoteChanged=(!syncedRemoteMtime.contains(name)||syncedRemoteMtime.value(name)!=rf.mtimeSec);
                       if(localChanged&&!remoteChanged){
                           toPush.append(name);
                       }else if(remoteChanged&&!localChanged){
                           toPull.append(rf);
                       }else if(localChanged&&remoteChanged&&rf.sizeBytes!=fi.size()){
                           // Modified on both sides -> preserve remote as conflict copy
                           toPull.append(rf);
                       }else{
                           syncedLocalMtime.insert(name,lm);
                           syncedRemoteMtime.insert(name,rf.mtimeSec);
                       }
                   }
               }
               for(const auto& rf:remoteFiles){
                   if(!localNames.contains(rf.name)&&rf.sizeBytes<=256LL*1024*1024){
                       bool remoteChanged=(!syncedRemoteMtime.contains(rf.name)||syncedRemoteMtime.value(rf.name)!=rf.mtimeSec);
                       if(remoteChanged)toPull.append(rf);
                   }
               }

               pushSharedQueue(std::move(toPush),gen,[this,toPull=std::move(toPull),gen]() mutable {
                   pullSharedQueue(std::move(toPull),gen);
               });
           },12000);
}
void Manager::pushSharedQueue(QStringList files, unsigned long long gen, std::function<void()> done){
    if(!active||gen!=current.generation||!owns()){shareSyncInFlight=false;return;}
    if(files.isEmpty()){done();return;}
    const QString name=files.takeFirst();
    const QString localPath=shareDirPath+QStringLiteral("/")+name;
    const QString remotePath=QStringLiteral("/sdcard/Download/JoeShared/")+name;
    QFileInfo fi(localPath);
    const qint64 lm=fi.lastModified().toSecsSinceEpoch();
    target({"push",QDir::toNativeSeparators(localPath),remotePath},
           [this,name,lm,remotePath,files=std::move(files),gen,done=std::move(done)](Result r) mutable {
               if(!active||gen!=current.generation||!owns()){shareSyncInFlight=false;return;}
               if(r.ok()){
                   syncedLocalMtime.insert(name,lm);
                   target({"shell","stat -c \"%Y\" \""+remotePath+"\" 2>/dev/null || true"},
                          [this,name,remotePath,files=std::move(files),gen,done=std::move(done)](Result sr) mutable {
                              if(sr.ok()){
                                  bool okM=false;
                                  qint64 rm=sr.out.trimmed().toLongLong(&okM);
                                  if(okM)syncedRemoteMtime.insert(name,rm);
                              }
                              target({"shell","am","broadcast","-a","android.intent.action.MEDIA_SCANNER_SCAN_FILE",
                                      "-d",QStringLiteral("file://")+remotePath},
                                     [this,name,files=std::move(files),gen,done=std::move(done)](Result) mutable {
                                         lastTransfer=QStringLiteral("共享目录已同步到设备：%1").arg(name);
                                         emit journal(lastTransfer);
                                         emit changed();
                                         pushSharedQueue(std::move(files),gen,std::move(done));
                                     },6000);
                          },6000);
               }else{
                   pushSharedQueue(std::move(files),gen,std::move(done));
               }
           },60000);
}
void Manager::pullSharedQueue(QVector<RemoteShareFile> files, unsigned long long gen){
    if(!active||gen!=current.generation||!owns()||files.isEmpty()){
        shareSyncInFlight=false;
        return;
    }
    const auto rf=files.takeFirst();
    const QString remotePath=QStringLiteral("/sdcard/Download/JoeShared/")+rf.name;
    QString destPath=shareDirPath+QStringLiteral("/")+rf.name;
    QFileInfo existing(destPath);
    if(existing.exists()){
        qint64 lm=existing.lastModified().toSecsSinceEpoch();
        bool localChanged=(!syncedLocalMtime.contains(rf.name)||syncedLocalMtime.value(rf.name)!=lm);
        if(localChanged&&existing.size()!=rf.sizeBytes){
            // Conflict copy so we never silently overwrite user edits on Windows!
            QFileInfo base(rf.name);
            QString ext=base.completeSuffix();
            QString stem=base.baseName();
            QString conflictName=stem+QStringLiteral("_android_")+QDateTime::currentDateTime().toString("HHmmss")
                                 +(ext.isEmpty()?QString{}:QStringLiteral(".")+ext);
            destPath=shareDirPath+QStringLiteral("/")+conflictName;
        }
    }
    target({"pull",remotePath,QDir::toNativeSeparators(destPath)},
           [this,rf,destPath,files=std::move(files),gen](Result r) mutable {
               if(!active||gen!=current.generation||!owns()){shareSyncInFlight=false;return;}
               if(r.ok()){
                   QFileInfo pulled(destPath);
                   if(pulled.fileName()==rf.name){
                       syncedLocalMtime.insert(rf.name,pulled.lastModified().toSecsSinceEpoch());
                   }
                   syncedRemoteMtime.insert(rf.name,rf.mtimeSec);
                   lastTransfer=QStringLiteral("共享目录已同步到本机：%1").arg(pulled.fileName());
                   emit journal(lastTransfer);
                   emit changed();
               }
               pullSharedQueue(std::move(files),gen);
           },60000);
}
void Manager::startRecording(const QString& targetLocalMp4){
    if(!canInstall()||recorderProc||recordStopping)return;
    if(afterPoll([this,targetLocalMp4]{startRecording(targetLocalMp4);}))return;
    QString outPath=targetLocalMp4;
    if(outPath.isEmpty()){
        auto dir=QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
        if(dir.isEmpty())dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        outPath=dir+QStringLiteral("/JoeAndroidEmulator/Joe_")+QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")+QStringLiteral(".mp4");
    }
    QFileInfo fi(outPath);
    if(!fi.isAbsolute()||fi.suffix().compare("mp4",Qt::CaseInsensitive)!=0||!QDir().mkpath(fi.absolutePath())){
        finish("无法创建 MP4 录屏保存目录。",true);return;
    }
    setBusy(Phase::Ready,"正在启动 MP4 录屏…");
    identify([this,outPath]{
        auto ts=QDateTime::currentDateTime().toString("yyyyMMddHHmmss");
        recordRemotePath=QStringLiteral("/sdcard/Movies/Joe_rec_")+ts+QStringLiteral(".mp4");
        recordLocalPath=outPath;
        recordStopping=false;
        recordingSeconds=0;

        auto* p=new QProcess(this);
        p->setProcessEnvironment(paths.environment());
        p->setWorkingDirectory(QFileInfo(paths.adb()).absolutePath());
        p->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* argsWin){
            argsWin->flags|=0x08000000;
        });
        recorderProc=p;
        connect(p,&QProcess::finished,this,[this,p](int,QProcess::ExitStatus){
            if(recorderProc==p)recorderProc=nullptr;
            p->deleteLater();
            recordTimer.stop();
            finalizeRecording();
        });
        connect(p,&QProcess::errorOccurred,this,[this,p](QProcess::ProcessError e){
            if(e==QProcess::FailedToStart){
                if(recorderProc==p)recorderProc=nullptr;
                p->deleteLater();
                recordTimer.stop();recordStopping=false;recordingSeconds=0;
                finish("无法启动设备录屏进程。",true);
            }
        });
        p->start(paths.adb(),screenrecordArguments(serial(),recordRemotePath,180),QIODevice::ReadOnly);
        recordTimer.start();
        finish("正在录制 MP4 画面（最长 180 秒）…");
    },true);
}
void Manager::stopRecording(){
    if(!recorderProc||recordStopping)return;
    recordStopping=true;
    emit journal("正在安全停止 MP4 录屏并封装文件…");
    emit changed();
    // Send SIGINT (-2) so Android screenrecord flushes moov atom properly
    target({"shell","pkill -2 screenrecord || killall -2 screenrecord || true"},[this](Result){
        QTimer::singleShot(4000,this,[this]{
            if(recorderProc){
                recorderProc->kill();
            }
        });
    },6000);
}
void Manager::finalizeRecording(){
    if(!active||!owns()||recordRemotePath.isEmpty()||recordLocalPath.isEmpty()){
        recordStopping=false;recordingSeconds=0;emit changed();return;
    }
    const QString remote=recordRemotePath;
    const QString local=recordLocalPath;
    recordRemotePath.clear();recordLocalPath.clear();
    // Brief delay to ensure Android finishes flushing the MP4 trailer before adb pull
    QTimer::singleShot(500,this,[this,remote,local]{
        if(!active||!owns()){recordStopping=false;recordingSeconds=0;emit changed();return;}
        target({"pull",remote,QDir::toNativeSeparators(local)},[this,remote,local](Result pr){
            target({"shell","rm","-f",remote},[this,pr,local](Result){
                recordStopping=false;recordingSeconds=0;
                if(pr.ok()&&isValidMp4File(local)){
                    lastRecording=QDir::toNativeSeparators(local);
                    emit recordingSaved(lastRecording);
                    QFileInfo fi(local);
                    finish(QStringLiteral("MP4 录屏已保存：%1（%2 KB）")
                               .arg(fi.fileName())
                               .arg(std::max<qint64>(1,fi.size()/1024)));
                }else{
                    QFile::remove(local);
                    finish(QStringLiteral("MP4 录屏保存失败 · %1").arg(pr.ok()?QStringLiteral("未生成有效 MP4 文件。"):userError(pr)),true);
                }
            },8000);
        },60000);
    });
}
int Manager::routeProgressPercent() const {
    if(!routeActive||routeTotalM<=1e-3)return 0;
    return std::clamp(static_cast<int>(std::round(routeDistM*100.0/routeTotalM)),0,100);
}
void Manager::injectGps(const GeoPoint& pt, double speedMps, double bearingDeg, bool announce){
    if(!active||!current.canInstall()||!isValidCoord(pt.lat,pt.lon))return;
    activeLocation=pt;
    emit locationUpdated(pt.lat,pt.lon);
    auto sendViaAdb=[this,pt,announce]{
        if(!active||!current.canInstall())return;
        target({"emu","geo","fix",
                QString::number(pt.lon,'f',6),
                QString::number(pt.lat,'f',6),
                QString::number(pt.alt,'f',1)},
               [this,pt,announce](Result r){
                   if(announce){
                       lastLocationStatus=(r.ok()&&!r.out.startsWith("KO"))
                           ? QStringLiteral("已通过控制台设置定位：%1, %2（海拔 %3 m）")
                                 .arg(pt.lat,0,'f',5).arg(pt.lon,0,'f',5).arg(pt.alt,0,'f',1)
                           : QStringLiteral("设置定位失败 · %1").arg(userError(r));
                       emit journal(lastLocationStatus);
                       emit changed();
                   }
               },6000);
    };
    if(grpcReady()){
        GpsFix fix;
        fix.passiveUpdate=false;
        fix.latitude=pt.lat;
        fix.longitude=pt.lon;
        fix.speed=std::max(0.0,speedMps);
        fix.bearing=bearingDeg;
        fix.altitude=pt.alt;
        fix.satellites=8;
        grpc.call(QStringLiteral("setGps"),encodeGpsState(fix),{},
                  [this,pt,announce,sendViaAdb](bool ok,const QString&){
                      if(ok){
                          if(announce){
                              lastLocationStatus=QStringLiteral("已通过 gRPC 设置静止定位：%1, %2（海拔 %3 m）")
                                                     .arg(pt.lat,0,'f',5).arg(pt.lon,0,'f',5).arg(pt.alt,0,'f',1);
                              emit journal(lastLocationStatus);
                              emit changed();
                          }
                      }else{
                          sendViaAdb();
                      }
                  });
    }else{
        sendViaAdb();
    }
}
void Manager::setStaticLocation(double lat, double lon, double alt){
    if(!canInstall())return;
    if(!isValidCoord(lat,lon)){
        lastLocationStatus=QStringLiteral("无效经纬度：纬度需在 [-90, 90]，经度需在 [-180, 180]。");
        emit journal(lastLocationStatus);
        emit changed();
        return;
    }
    if(routeActive){
        routeTimer.stop();
        routeActive=false;
        routePausedFlag=false;
    }
    injectGps({lat,lon,alt},0.0,0.0,true);
}
void Manager::startRoutePlayback(const QVector<GeoPoint>& route, double speedMps, bool loop){
    if(!canInstall())return;
    if(route.size()<2){
        lastLocationStatus=QStringLiteral("动态路线至少需要 2 个有效轨迹点。");
        emit changed();
        return;
    }
    activeRoute=route;
    routeTotalM=routeTotalMeters(activeRoute);
    routeDistM=0.0;
    routeSpeedMps=std::clamp(speedMps,0.5,200.0);
    routeLoopFlag=loop;
    routeActive=true;
    routePausedFlag=false;
    auto s=sampleRouteAtDistance(activeRoute,0.0);
    lastLocationStatus=QStringLiteral("路线模拟已启动 · 总长 %1 m · 速度 %2 m/s")
                           .arg(routeTotalM,0,'f',0).arg(routeSpeedMps,0,'f',1);
    emit journal(lastLocationStatus);
    injectGps(s.point,routeSpeedMps,s.bearingDeg,false);
    routeTimer.start();
    emit changed();
}
void Manager::pauseRoutePlayback(){
    if(!routeActive||routePausedFlag)return;
    routePausedFlag=true;
    routeTimer.stop();
    lastLocationStatus=QStringLiteral("路线模拟已暂停（进度 %1%）。").arg(routeProgressPercent());
    emit journal(lastLocationStatus);
    emit changed();
}
void Manager::resumeRoutePlayback(){
    if(!routeActive||!routePausedFlag||!active||!current.canInstall())return;
    routePausedFlag=false;
    routeTimer.start();
    lastLocationStatus=QStringLiteral("路线模拟继续运行（进度 %1%）。").arg(routeProgressPercent());
    emit journal(lastLocationStatus);
    emit changed();
}
void Manager::stopRoutePlayback(){
    if(!routeActive)return;
    routeTimer.stop();
    routeActive=false;
    routePausedFlag=false;
    routeDistM=0.0;
    lastLocationStatus=QStringLiteral("已停止动态路线模拟。");
    emit journal(lastLocationStatus);
    emit changed();
}
void Manager::stepRoutePlayback(){
    if(!routeActive||routePausedFlag)return;
    if(!active||!current.canInstall()){
        stopRoutePlayback();
        return;
    }
    routeDistM+=routeSpeedMps;
    auto s=sampleRouteAtDistance(activeRoute,routeDistM);
    injectGps(s.point,routeSpeedMps,s.bearingDeg,false);
    if(s.finished){
        if(routeLoopFlag&&routeTotalM>1.0){
            routeDistM=0.0;
            lastLocationStatus=QStringLiteral("路线循环播放中 · %1, %2")
                                   .arg(s.point.lat,0,'f',5).arg(s.point.lon,0,'f',5);
            emit changed();
        }else{
            routeTimer.stop();
            routeActive=false;
            routePausedFlag=false;
            lastLocationStatus=QStringLiteral("路线模拟已完成 · 终点 %1, %2")
                                   .arg(s.point.lat,0,'f',5).arg(s.point.lon,0,'f',5);
            emit journal(lastLocationStatus);
            emit changed();
        }
    }else{
        lastLocationStatus=QStringLiteral("路线模拟中（%1%）· %2, %3 · %4 m/s")
                               .arg(routeProgressPercent())
                               .arg(s.point.lat,0,'f',5)
                               .arg(s.point.lon,0,'f',5)
                               .arg(routeSpeedMps,0,'f',1);
        emit changed();
    }
}
void Manager::refreshNetworkStatus(){
    if(!canInstall())return;
    target({"emu","network","status"},[this](Result netRes){
        if(!active||!owns())return;
        auto netLines=netRes.out.split('\n');
        QStringList cleanNet;
        for(auto line:netLines){
            line=line.trimmed();
            if(!line.isEmpty()&&line!=QStringLiteral("OK"))cleanNet<<line;
        }
        target({"shell","echo wifi=$(settings get global wifi_on) data=$(settings get global mobile_data) proxy=$(settings get global http_proxy)"},
               [this,cleanNet](Result stRes){
                   if(!active||!owns())return;
                   QString info=stRes.out.trimmed();
                   deviceNetworkReadout=cleanNet.join(QStringLiteral("  |  "))
                       +(info.isEmpty()?QString{}:(QStringLiteral("\n设备开关  ")+info));
                   emit changed();
               },6000);
    },6000);
}
void Manager::setWifiEnabled(bool enabled){
    if(!canInstall())return;
    if(afterPoll([this,enabled]{setWifiEnabled(enabled);}))return;
    setBusy(Phase::Ready,enabled?"正在开启模拟 Wi-Fi…":"正在关闭模拟 Wi-Fi…");
    identify([this,enabled]{
        target({"shell","svc","wifi",enabled?"enable":"disable"},[this,enabled](Result r){
            if(!owns()){unavailable("网络切换后无法确认目标归属。");return;}
            lastNetworkStatus=r.ok()?(enabled?QStringLiteral("已开启模拟 Wi-Fi。"):QStringLiteral("已关闭模拟 Wi-Fi。"))
                                    :QStringLiteral("切换 Wi-Fi 失败 · %1").arg(userError(r));
            finish(lastNetworkStatus,!r.ok());
            if(r.ok())refreshNetworkStatus();
        },8000);
    },true);
}
void Manager::setMobileDataEnabled(bool enabled){
    if(!canInstall())return;
    if(afterPoll([this,enabled]{setMobileDataEnabled(enabled);}))return;
    setBusy(Phase::Ready,enabled?"正在开启移动数据…":"正在关闭移动数据…");
    identify([this,enabled]{
        target({"shell","svc","data",enabled?"enable":"disable"},[this,enabled](Result r){
            if(!owns()){unavailable("网络切换后无法确认目标归属。");return;}
            lastNetworkStatus=r.ok()?(enabled?QStringLiteral("已开启移动数据。"):QStringLiteral("已关闭移动数据。"))
                                    :QStringLiteral("切换移动数据失败 · %1").arg(userError(r));
            finish(lastNetworkStatus,!r.ok());
            if(r.ok())refreshNetworkStatus();
        },8000);
    },true);
}
void Manager::applyNetworkProfile(const QString& speedSpec, const QString& delaySpec){
    if(!canInstall())return;
    if(afterPoll([this,speedSpec,delaySpec]{applyNetworkProfile(speedSpec,delaySpec);}))return;
    auto cleanSpeed=normalizeNetSpeedSpec(speedSpec);
    auto cleanDelay=normalizeNetDelaySpec(delaySpec);
    if(cleanSpeed.isEmpty()||cleanDelay.isEmpty()){
        lastNetworkStatus=QStringLiteral("带宽或延迟参数格式无效（示例：speed=edge 或 512:1024，delay=none 或 200）。");
        finish(lastNetworkStatus,true);return;
    }
    setBusy(Phase::Ready,QStringLiteral("正在应用弱网配置（带宽 %1 / 延迟 %2）…").arg(cleanSpeed,cleanDelay));
    identify([this,cleanSpeed,cleanDelay]{
        target({"emu","network","speed",cleanSpeed},[this,cleanSpeed,cleanDelay](Result sr){
            if(!owns()){unavailable("配置带宽后无法确认目标归属。");return;}
            if(!sr.ok()||sr.out.startsWith("KO")){
                lastNetworkStatus=errorSummary("设置网络带宽失败",sr);
                finish(lastNetworkStatus,true);return;
            }
            target({"emu","network","delay",cleanDelay},[this,cleanSpeed,cleanDelay](Result dr){
                if(!owns()){unavailable("配置延迟后无法确认目标归属。");return;}
                bool ok=dr.ok()&&!dr.out.startsWith("KO");
                lastNetworkStatus=ok?QStringLiteral("已应用弱网仿真 · 带宽 %1 · 延迟 %2").arg(cleanSpeed,cleanDelay)
                                    :errorSummary("设置网络延迟失败",dr);
                finish(lastNetworkStatus,!ok);
                if(ok)refreshNetworkStatus();
            },8000);
        },8000);
    },true);
}
void Manager::applyHttpProxy(const QString& rawEndpoint){
    if(!canInstall())return;
    if(afterPoll([this,rawEndpoint]{applyHttpProxy(rawEndpoint);}))return;
    auto clean=sanitizeProxyEndpoint(rawEndpoint);
    if(clean.isEmpty()){
        lastNetworkStatus=QStringLiteral("代理地址格式无效，请使用 host:port（如 10.0.2.2:7890）。");
        finish(lastNetworkStatus,true);return;
    }
    setBusy(Phase::Ready,QStringLiteral("正在应用全局 HTTP 代理 %1…").arg(clean));
    identify([this,clean]{
        target({"shell","settings","put","global","http_proxy",clean},[this,clean](Result r){
            if(!owns()){unavailable("设置代理后无法确认目标归属。");return;}
            lastNetworkStatus=r.ok()?QStringLiteral("已设置设备全局 HTTP 代理：%1").arg(clean)
                                    :errorSummary("设置 HTTP 代理失败",r);
            finish(lastNetworkStatus,!r.ok());
            if(r.ok())refreshNetworkStatus();
        },8000);
    },true);
}
void Manager::clearHttpProxy(){
    if(!canInstall())return;
    if(afterPoll([this]{clearHttpProxy();}))return;
    setBusy(Phase::Ready,"正在清除设备全局 HTTP 代理…");
    identify([this]{
        target({"shell","settings","put","global","http_proxy",":0"},[this](Result r){
            if(!owns()){unavailable("清除代理后无法确认目标归属。");return;}
            lastNetworkStatus=r.ok()?QStringLiteral("已清除设备全局 HTTP 代理（恢复直连宿主机 NAT）。")
                                    :errorSummary("清除 HTTP 代理失败",r);
            finish(lastNetworkStatus,!r.ok());
            if(r.ok())refreshNetworkStatus();
        },8000);
    },true);
}
}
