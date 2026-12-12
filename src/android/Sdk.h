#pragma once
#include <QProcessEnvironment>
#include <QObject>
#include <QStringList>
#include <functional>
#include <vector>

namespace joe {
struct Sdk {
    QString root, avdHome;
    QString adb() const;
    QString emulator() const;
    QString check() const;
    QProcessEnvironment environment() const;
    std::vector<wchar_t> winEnvironment() const;
    static QString detect();
};
struct Result {
    int code=-1;
    QString out, err;
    bool ok() const {return code==0;}
    QString detail() const;
};
struct BinaryResult {
    int code=-1;
    QByteArray out;
    QString err;
    bool ok() const {return code==0;}
    QString detail() const;
};
class Runner : public QObject {
public:
    using Callback = std::function<void(Result)>;
    using BinaryCallback = std::function<void(BinaryResult)>;
    explicit Runner(QObject* parent=nullptr):QObject(parent){}
    void run(const QString& program,const QStringList& args,const QProcessEnvironment& env,
             int timeout,Callback callback);
    void runBinary(const QString& program,const QStringList& args,const QProcessEnvironment& env,
                   int timeout,BinaryCallback callback,qsizetype maxBytes=16*1024*1024);
};
QStringList parseAvds(const QString& text);
QStringList packages(const QString& text);
QString cleanPath(const QString& text);
bool isValidPackageName(const QString& pkg);
QStringList installArguments(const QString& serial,const QString& apk);
QStringList launchAppArguments(const QString& serial,const QString& pkg);
QStringList uninstallArguments(const QString& serial,const QString& pkg);
QStringList screenshotArguments(const QString& serial);
bool isPngImage(const QByteArray& bytes);
bool accelerationOk(const Result& result);
QString userError(const Result& result);
}
