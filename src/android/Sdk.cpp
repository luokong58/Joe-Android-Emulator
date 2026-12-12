#include "Sdk.h"
#include <QCoreApplication>
#include <QDir>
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
