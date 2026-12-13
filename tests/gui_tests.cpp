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
    if(!b("start")->isVisible()||b("stop")->isEnabled()||b("screenshot")->isEnabled()||b("openShots")->isEnabled()||!b("createAvd")||b("createAvd")->isEnabled())return 2;
    auto* rt=w.findChild<QLabel*>("runtimeInfo");
    auto* hram=w.findChild<QLabel*>("hostRam");
    auto* gpu=w.findChild<QComboBox*>("gpuCombo");
    auto* cold=w.findChild<QCheckBox*>("coldBootCheck");
    auto* indep=w.findChild<QCheckBox*>("independentWinCheck");
    auto* canvas=w.findChild<joe::ScreenCanvas*>("screenCanvas");
    if(!rt||!rt->text().contains("未运行")||!hram||!gpu||!cold||!indep||!canvas)return 2;
    w.grab().save("device.png");
    QTest::mouseClick(b("nav1"),Qt::LeftButton);
    if(!b("install")->isVisible()||b("reload")->isEnabled()||b("launchApp")->isEnabled()||b("appDetail")->isEnabled()||b("uninstallApp")->isEnabled())return 3;
    QTest::mouseClick(b("viewToggle"),Qt::LeftButton);
    QTest::mouseClick(b("viewToggle"),Qt::LeftButton);
    QTest::mouseClick(b("nav4"),Qt::LeftButton);
    if(!b("recordBtn")->isVisible()||b("recordBtn")->isEnabled()||b("sendFile")->isEnabled()||b("pushClip")->isEnabled())return 6;
    QTest::mouseClick(b("nav5"),Qt::LeftButton);
    if(!b("applyGps")->isVisible()||b("applyGps")->isEnabled()||b("playRoute")->isEnabled()||!w.findChild<joe::MapWidget*>("mapWidget"))return 7;
    QTest::mouseClick(b("nav6"),Qt::LeftButton);
    if(!b("applyNet")->isVisible()||b("applyNet")->isEnabled()||b("applyProxy")->isEnabled()||!w.findChild<QLabel*>("hostNetInfo"))return 8;
    QTest::mouseClick(b("nav2"),Qt::LeftButton);
    if(w.findChild<QPlainTextEdit*>("logs")->toPlainText().isEmpty())return 4;
    QTest::mouseClick(b("nav3"),Qt::LeftButton);
    w.grab().save("settings.png");
    QTest::mouseClick(b("save"),Qt::LeftButton);
    if(w.controller().lastError.isEmpty()||!w.close())return 5;
    return 0;
}
