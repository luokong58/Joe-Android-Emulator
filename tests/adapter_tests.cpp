#include "android/Sdk.h"
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QTimer>
#include <QThread>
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
    Sdk sdk{"C:/empty path",{}};
    REQUIRE(!sdk.check().isEmpty());
    REQUIRE(sdk.environment().value("ANDROID_HOME")=="C:\\empty path");
    REQUIRE(parseAvds("Joe_35\r\nINFO | Hello\nTest.AVD\nTest.AVD\n../bad\n-qemu\n").size()==2);
    REQUIRE(packages("package:com.test\r\nError\npackage:com.test\npackage:me.foo\n").size()==2);
    REQUIRE(accelerationOk({0,"accel:\n0\nWHPX(10.0) is installed and usable.\naccel",{}}));
    REQUIRE(!accelerationOk({0,"accel:\n1\nnot installed and usable",{}}));
    auto params=installArguments("emulator-5554","C:/demo 1/测试.apk");
    REQUIRE(params.size()==5&&params[3]=="-R"&&!params.contains("-r"));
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
    REQUIRE(run(app.applicationFilePath(),{"slow"},100).code==-2);
    REQUIRE(run(app.applicationDirPath()+"/does-not-exist.exe",{},1000).code==-1);
    return 0;
}
