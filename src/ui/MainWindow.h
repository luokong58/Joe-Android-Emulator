#pragma once
#include "application/Manager.h"
#include "ui/MapWidget.h"
#include "ui/ScreenCanvas.h"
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
    QStackedWidget* deviceModeStack=nullptr;
    QMap<int,QPushButton*> nav;
    QLabel *badge{},*status{},*runtimeInfo{},*connected{},*avdSpecs{},*playNotice{},*hostRam{};
    QLabel *unifiedTitle{},*unifiedBadge{},*unifiedStats{},*unifiedStatus{};
    QLabel *appStatus{},*checks{},*configInfo{},*count{},*sideStatus{};
    QLabel *clipStatus{},*recordStatus{},*shareStatus{},*gpsStatus{},*routeInfo{};
    QLabel *hostNetInfo{},*netStatus{},*netReadout{};
    QPlainTextEdit* logs{};
    QComboBox *selector{},*gpuCombo{},*ramCombo{},*cpuCombo{},*cityCombo{},*routeSpeedCombo{},*netSpeedCombo{},*netDelayCombo{};
    QCheckBox *coldBootCheck{},*noAudioCheck{},*independentWinCheck{},*clipSyncCheck{},*shareSyncCheck{},*gcj02Check{},*routeLoopCheck{};
    QPushButton *launch{},*stop{},*screenshot{},*openShots{},*quickRecordBtn{},*refresh{},*createAvdBtn{};
    QPushButton *unifiedStopBtn{},*tbBack{},*tbHome{},*tbRecents{},*tbRotate{},*tbVolUp{},*tbVolDown{},*tbShot{},*tbRecord{};
    QPushButton *install{},*viewToggle{},*launchAppBtn{},*appDetailBtn{},*uninstallAppBtn{},*reload{},*save{},*logButton{};
    QPushButton *pushClipBtn{},*recordBtn{},*openVideosBtn{},*sendFileBtn{},*syncShareBtn{},*openShareBtn{};
    QPushButton *applyGpsBtn{},*importRouteBtn{},*playRouteBtn{},*stopRouteBtn{};
    QPushButton *wifiOnBtn{},*wifiOffBtn{},*dataOnBtn{},*dataOffBtn{},*refreshNetBtn{},*applyNetBtn{},*resetNetBtn{};
    QPushButton *fillHostProxyBtn{},*applyProxyBtn{},*clearProxyBtn{};
    QLineEdit *path{},*avdDir{},*filter{},*sharePathEdit{},*latEdit{},*lonEdit{},*altEdit{};
    QLineEdit *customUpEdit{},*customDownEdit{},*customDelayEdit{},*proxyEdit{};
    MapWidget* mapWidget{};
    ScreenCanvas* screenCanvas{};
    QVector<GeoPoint> loadedRoute;
    QString loadedRouteName;
    QListWidget* packageList{};
    QWidget *editGroup{},*launchGroup{};
    bool exitRequested=false,persist=false,gridView=true,loadingLaunchOpts=false,ignoreHostClip=false;
    QStringList shownSignatures;
    QWidget* devicePage();
    QWidget* appsPage();
    QWidget* interopPage();
    QWidget* locationPage();
    QWidget* networkPage();
    QWidget* diagnosticsPage();
    QWidget* settingsPage();
    void loadRouteFromFile(const QString& filePath);
    void selectPage(int);
    void syncUi();
    void syncUnifiedStats();
    void syncAvdSpecs();
    void loadLaunchOptions();
    void loadInteropOptions();
    void applyLaunchOptionsFromUi();
    void rebuildPackageList();
    void applyPackageFilter();
    void applyViewMode();
    QString selectedPackage() const;
    void updateAppButtons();
    void showSelectedAppDetails();
    void showCreateAvdDialog();
    void chooseApk();
    void confirmAndInstallApk(const QString& file);
    void confirmAndUninstallSelected();
    void takeScreenshot();
    void log(const QString&);
};
}
