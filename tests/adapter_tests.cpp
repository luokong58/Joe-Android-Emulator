#include "android/Sdk.h"
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QTimer>
#include <QThread>
#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <iostream>
using namespace joe;
#define REQUIRE(x) do{if(!(x)){std::cerr << "failed " << __LINE__ << ": " #x << "\n";return 1;}}while(0)
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if(args.contains("slow")){QThread::msleep(1200);return 0;}
    if(args.contains("echo")){
        std::cout<<args.last().toUtf8().constData()<<std::flush;
        std::cerr<<"diagnostic";return 7;
    }
    if(args.contains("png")){
        _setmode(_fileno(stdout),_O_BINARY);
        QByteArray fakePng("\x89PNG\r\n\x1a\n",8);
        fakePng.append(QByteArray(40,'X'));
        std::fwrite(fakePng.constData(),1,static_cast<size_t>(fakePng.size()),stdout);
        std::fflush(stdout);
        return 0;
    }
    Sdk sdk{"C:/empty path",{}};
    REQUIRE(!sdk.check().isEmpty());
    REQUIRE(sdk.environment().value("ANDROID_HOME")=="C:\\empty path");
    REQUIRE(parseAvds("Joe_35\r\nINFO | Hello\nTest.AVD\nTest.AVD\n../bad\n-qemu\n").size()==2);
    REQUIRE(packages("package:com.test\r\nError\npackage:com.test\npackage:me.foo\n").size()==2);
    REQUIRE(accelerationOk({0,"accel:\n0\nWHPX(10.0) is installed and usable.\naccel",{}}));
    REQUIRE(!accelerationOk({0,"accel:\n1\nnot installed and usable",{}}));
    auto params=installArguments("emulator-5554","C:/demo 1/测试.apk");
    REQUIRE(params.size()==5&&params[3]=="-R"&&!params.contains("-r"));
    REQUIRE(isValidPackageName("dev.joe.emulator.check"));
    REQUIRE(!isValidPackageName("bad;whoami")&&!isValidPackageName("nodot")&&!isValidPackageName("1.bad"));
    auto launchArgs=launchAppArguments("emulator-5554","dev.joe.emulator.check");
    REQUIRE(launchArgs.contains("monkey")&&launchArgs.contains("dev.joe.emulator.check"));
    auto uninstArgs=uninstallArguments("emulator-5554","dev.joe.emulator.check");
    REQUIRE(uninstArgs==QStringList({"-s","emulator-5554","uninstall","dev.joe.emulator.check"}));
    auto shotArgs=screenshotArguments("emulator-5554");
    REQUIRE(shotArgs==QStringList({"-s","emulator-5554","exec-out","screencap","-p"}));
    REQUIRE(!isPngImage("not a png"));
    auto pkgPaths=parsePackagesWithPaths("package:/data/app/~~abc/com.demo-1/base.apk=com.demo.app\r\npackage:bad=bad\n");
    REQUIRE(pkgPaths.size()==1 && pkgPaths.value("com.demo.app")=="/data/app/~~abc/com.demo-1/base.apk");
    QByteArray fakePng("\x89PNG\r\n\x1a\n",8);fakePng.append(QByteArray(40,'P'));
    auto metaOut=QString("META\tcom.demo.app\t42\t%1\t%2\t%3\r\nMETA\tcom.noicon.app\t1\tMS4w\t%2\t\r\n")
        .arg(QString::fromLatin1(QByteArray("2.1").toBase64()),
             QString::fromLatin1(QByteArray("测试应用").toBase64()),
             QString::fromLatin1(fakePng.toBase64()));
    auto metas=parseAppMetaOutput(metaOut);
    REQUIRE(metas.contains("com.demo.app") && metas["com.demo.app"].label=="测试应用"
            && metas["com.demo.app"].versionCode==42 && isPngImage(metas["com.demo.app"].iconPng));
    REQUIRE(metas.contains("com.noicon.app") && metas["com.noicon.app"].label=="测试应用"
            && metas["com.noicon.app"].iconPng.isEmpty());
    auto avdProf=parseAvdConfigText("Joe_API_35","PlayStore.enabled=no\nabi.type=x86_64\ntarget=android-35\nhw.lcd.width=1080\nhw.lcd.height=2280\nhw.lcd.density=440\nhw.ramSize=2G\nhw.cpu.ncore=4\n");
    REQUIRE(avdProf.valid && !avdProf.playStore && avdProf.width==1080 && avdProf.summaryText().contains("[AOSP]") && avdProf.summaryText().contains("1080×2280"));
    auto playProf=parseAvdConfigText("Joe_Play","PlayStore.enabled=yes\ntarget=android-35\n");
    REQUIRE(playProf.valid && playProf.playStore && playProf.summaryText().contains("[Google Play]"));
    LaunchOptions rawOpt;rawOpt.gpuMode="invalid_mode";rawOpt.memoryMb=3072;rawOpt.cores=4;rawOpt.coldBoot=true;rawOpt.noAudio=true;
    auto normOpt=normalizeLaunchOptions(rawOpt);
    REQUIRE(normOpt.gpuMode=="auto" && normOpt.memoryMb==3072 && normOpt.cores==4 && normOpt.coldBoot && normOpt.noAudio);
    auto launchFlags=buildLaunchArguments(L"Joe_API_35",5554,rawOpt);
    REQUIRE(std::find(launchFlags.begin(),launchFlags.end(),L"-no-snapshot-load")!=launchFlags.end());
    REQUIRE(std::find(launchFlags.begin(),launchFlags.end(),L"-no-audio")!=launchFlags.end());
    REQUIRE(std::find(launchFlags.begin(),launchFlags.end(),L"3072")!=launchFlags.end());
    auto badging=parseAapt2Badging("package: name='com.foo' versionCode='7' versionName='1.7'\napplication-label:'Foo'\napplication-label-zh-CN:'福应用'\napplication-icon-320:'res/a.png'\napplication-icon-480:'res/b.png'\n");
    REQUIRE(badging.packageName=="com.foo" && badging.label=="福应用" && badging.iconEntryPath=="res/b.png");
    auto badging2=parseAapt2Badging("package: name='com.min' versionCode='1' versionName='1.0'\napplication: label='Joe Device Check' icon=''\n");
    REQUIRE(badging2.label=="Joe Device Check");
    QFile dexRes(":/joe/joe-appmeta.dex");
    REQUIRE(dexRes.open(QIODevice::ReadOnly) && dexRes.read(4)=="dex\n");
    REQUIRE(userError({1,{},"Failure [INSTALL_FAILED_ALREADY_EXISTS]"}).contains("拒绝覆盖"));
    Runner runner;
    auto run=[&](QString exe,QStringList a,int timeout){
        Result response;
        QEventLoop loop;
        int calls=0;
        QTimer::singleShot(6000,&loop,&QEventLoop::quit);
        runner.run(exe,a,sdk.environment(),timeout,[&](Result r){++calls;response=r;loop.quit();});
        if(!calls)loop.exec();
        if(calls!=1)response.code=-100;
        return response;
    };
    auto echo=run(app.applicationFilePath(),{"echo","中文 & with spaces"},2000);
    REQUIRE(echo.code==7 && echo.out=="中文 & with spaces" && echo.err=="diagnostic");
    BinaryResult binResp;
    {
        QEventLoop loop;
        QTimer::singleShot(4000,&loop,&QEventLoop::quit);
        runner.runBinary(app.applicationFilePath(),{"png"},sdk.environment(),2000,[&](BinaryResult r){
            binResp=std::move(r);loop.quit();
        });
        loop.exec();
    }
    REQUIRE(binResp.ok() && isPngImage(binResp.out));
    REQUIRE(run(app.applicationFilePath(),{"slow"},100).code==-2);
    REQUIRE(run(app.applicationDirPath()+"/does-not-exist.exe",{},1000).code==-1);
    return 0;
}
