#include "ui/MainWindow.h"
#include <QApplication>
#include <QTest>
#include <QDir>
#include <iostream>
int main(int argc,char** argv) {
    QApplication a(argc,argv);
    a.setStyle("Fusion");
    joe::MainWindow w(QDir::currentPath()+"/no-sdk");
    w.show();QTest::qWait(120);
    auto b=[&](const char* id){return w.findChild<QPushButton*>(id);};
    if(!b("save")->isVisible()||b("start")->isEnabled()||b("install")->isEnabled())return 1;
    QTest::mouseClick(b("nav0"),Qt::LeftButton);
    if(!b("start")->isVisible()||b("stop")->isEnabled()||b("screenshot")->isEnabled()||b("openShots")->isEnabled())return 2;
    auto* rt=w.findChild<QLabel*>("runtimeInfo");
    if(!rt||!rt->text().contains("未运行"))return 2;
    w.grab().save("device.png");
    QTest::mouseClick(b("nav1"),Qt::LeftButton);
    if(!b("install")->isVisible()||b("reload")->isEnabled()||b("launchApp")->isEnabled()||b("uninstallApp")->isEnabled())return 3;
    QTest::mouseClick(b("nav2"),Qt::LeftButton);
    if(w.findChild<QPlainTextEdit*>("logs")->toPlainText().isEmpty())return 4;
    QTest::mouseClick(b("nav3"),Qt::LeftButton);
    w.grab().save("settings.png");
    QTest::mouseClick(b("save"),Qt::LeftButton);
    if(w.controller().lastError.isEmpty()||!w.close())return 5;
    return 0;
}
