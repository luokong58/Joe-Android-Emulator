#include "ui/MainWindow.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QMessageBox>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <memory>
int main(int argc,char** argv){
    QApplication a(argc,argv);
    a.setApplicationName("Joe Android Emulator");a.setOrganizationName("Joe");a.setApplicationVersion("1.2.0");
    a.setStyle("Fusion");
    QCommandLineParser cli;
    cli.addHelpOption();cli.addVersionOption();
    cli.addOption({"sdk","Use this local Android SDK for this session.","path"});
    cli.addOption({"avd-home","Use this existing AVD directory for this session.","path"});
    cli.process(a);
    // Per interactive session, also covers copies launched from other folders.
    HANDLE token=CreateMutexW(nullptr,FALSE,L"Local\\JoeAndroidEmulator-56b6ea10-a966-4aa9-85fa-a0dd680587eb");
    const auto error=GetLastError();
    std::unique_ptr<void,decltype(&CloseHandle)> lock(token,CloseHandle);
    if(!token || error==ERROR_ALREADY_EXISTS){
        QMessageBox::information(nullptr,"Joe Android Emulator",token?
            "Joe 已在本次 Windows 会话中运行，请使用已打开的管理窗口。":
            "无法确认管理器是否已运行，为避免重复操作，本次启动已取消。");
        return token?0:1;
    }
    joe::MainWindow window(cli.value("sdk"),cli.value("avd-home"));
    window.show();
    return a.exec();
}
