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

namespace joe {
namespace {
QString firstLine(const QString& text){
    return text.split('\n').value(0).trimmed().left(140);
}
QString errorSummary(const QString& title,const Result& result){
    return title+" · "+userError(result);
}
}
Manager::Manager(QObject* parent):QObject(parent) {
    timer.setInterval(2000);
    connect(&timer,&QTimer::timeout,this,&Manager::monitor);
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
    auto launchArgs=buildLaunchArguments(QString::fromStdString(current.avd).toStdWString(),port,options);
    auto rc=job.launch(QDir::toNativeSeparators(paths.emulator()).toStdWString(),
        launchArgs,
        QDir::toNativeSeparators(QFileInfo(paths.emulator()).absolutePath()).toStdWString(),
        env,QDir::toNativeSeparators(engineLog).toStdWString());
    if(rc){current.phase=Phase::Idle;finish(QStringLiteral("引擎启动失败，Windows 错误 %1。").arg(rc),true);return;}
    active=true;stopPending=false;metaDexPushed=false;metaFetching=false;
    elapsed.start();sessionClock.start();timer.start();
    updateMetrics();
    current.phase=Phase::Waiting;
    QStringList optTags;
    optTags<<QStringLiteral("gpu=%1").arg(options.gpuMode);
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
        bool requested=stopPending;
        bool booted=!current.transport.empty();
        active=false;stopPending=false;metaDexPushed=false;metaFetching=false;
        updateMetrics();
        current=Session{};current.phase=Phase::Idle;
        apps.clear();appEntries.clear();packageApkPaths.clear();lastInstall.clear();
        finish(requested?"目标设备已停止。":booted?"设备窗口已关闭。":"引擎在连接前退出，请查看引擎日志。",!requested&&!booted);
        emit ended();
    });
}
void Manager::monitor(){
    if(busy||!active)return;
    updateMetrics();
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
}
