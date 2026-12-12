#pragma once
#include "application/Manager.h"
#include <QMainWindow>
#include <QSettings>
#include <QPushButton>
#include <QComboBox>
#include <QListWidget>
#include <QStackedWidget>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>

class QDragEnterEvent;
class QDropEvent;

namespace joe {
class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(const QString& sdk={},const QString& avdHome={});
    Manager& controller(){return manager;}
    void closeEvent(QCloseEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
private:
    Manager manager;
    QSettings prefs;
    QStackedWidget* pages=nullptr;
    QList<QPushButton*> nav;
    QLabel *badge{},*status{},*runtimeInfo{},*connected{},*appStatus{},*checks{},*configInfo{},*count{},*sideStatus{};
    QPlainTextEdit* logs{};
    QComboBox* selector{};
    QPushButton *launch{},*stop{},*screenshot{},*openShots{},*refresh{},*install{},*launchAppBtn{},*uninstallAppBtn{},*reload{},*save{},*logButton{};
    QLineEdit *path{},*avdDir{},*filter{};
    QListWidget* packageList{};
    QWidget* editGroup{};
    bool exitRequested=false,persist=false;
    QStringList shown;
    QWidget* devicePage();
    QWidget* appsPage();
    QWidget* diagnosticsPage();
    QWidget* settingsPage();
    void selectPage(int);
    void syncUi();
    QString selectedPackage() const;
    void updateAppButtons();
    void chooseApk();
    void confirmAndInstallApk(const QString& file);
    void confirmAndUninstallSelected();
    void takeScreenshot();
    void log(const QString&);
};
}
