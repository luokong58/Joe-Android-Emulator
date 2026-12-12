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

namespace joe {
class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(const QString& sdk={},const QString& avdHome={});
    Manager& controller(){return manager;}
    void closeEvent(QCloseEvent*) override;
private:
    Manager manager;
    QSettings prefs;
    QStackedWidget* pages=nullptr;
    QList<QPushButton*> nav;
    QLabel *badge{},*status{},*connected{},*appStatus{},*checks{},*configInfo{},*count{},*sideStatus{};
    QPlainTextEdit* logs{};
    QComboBox* selector{};
    QPushButton *launch{},*stop{},*refresh{},*install{},*reload{},*save{},*logButton{};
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
    void chooseApk();
    void log(const QString&);
};
}
