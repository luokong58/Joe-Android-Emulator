#pragma once
#include "application/Manager.h"
#include <QCheckBox>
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
    QLabel *badge{},*status{},*runtimeInfo{},*connected{},*avdSpecs{},*hostRam{};
    QLabel *appStatus{},*checks{},*configInfo{},*count{},*sideStatus{};
    QPlainTextEdit* logs{};
    QComboBox *selector{},*gpuCombo{},*ramCombo{},*cpuCombo{};
    QCheckBox *coldBootCheck{},*noAudioCheck{};
    QPushButton *launch{},*stop{},*screenshot{},*openShots{},*refresh{};
    QPushButton *install{},*viewToggle{},*launchAppBtn{},*appDetailBtn{},*uninstallAppBtn{},*reload{},*save{},*logButton{};
    QLineEdit *path{},*avdDir{},*filter{};
    QListWidget* packageList{};
    QWidget *editGroup{},*launchGroup{};
    bool exitRequested=false,persist=false,gridView=true,loadingLaunchOpts=false;
    QStringList shownSignatures;
    QWidget* devicePage();
    QWidget* appsPage();
    QWidget* diagnosticsPage();
    QWidget* settingsPage();
    void selectPage(int);
    void syncUi();
    void syncAvdSpecs();
    void loadLaunchOptions();
    void applyLaunchOptionsFromUi();
    void rebuildPackageList();
    void applyPackageFilter();
    void applyViewMode();
    QString selectedPackage() const;
    void updateAppButtons();
    void showSelectedAppDetails();
    void chooseApk();
    void confirmAndInstallApk(const QString& file);
    void confirmAndUninstallSelected();
    void takeScreenshot();
    void log(const QString&);
};
}
