#include "application/Manager.h"
#include <QCoreApplication>
#include <iostream>
using namespace joe;
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);
    Manager m;
    int changes=0;
    QObject::connect(&m,&Manager::changed,[&]{++changes;});
    m.configure({{},{}});
    if(m.lastError.isEmpty()||m.canLaunch()||m.canInstall()||m.canStop())return 1;
    m.configure({QCoreApplication::applicationDirPath(),{}});
    if(!m.lastError.contains("adb.exe")||m.working())return 2;
    m.install("C:/unknown.apk");m.stop();m.start("Other");m.refreshApps();
    m.launchApp("dev.joe.emulator.check");m.uninstallApp("dev.joe.emulator.check");
    m.captureScreenshot("C:/shot.png");
    if(changes!=2||m.running()||m.session().bound||m.session().phase!=Phase::Missing||!m.lastScreenshot.isEmpty())return 3;
    std::cout<<"Unconfigured writes blocked\n";
}
