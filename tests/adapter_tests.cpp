#include "android/Sdk.h"
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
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
