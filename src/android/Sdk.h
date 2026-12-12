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
class Runner : public QObject {
public:
    using Callback = std::function<void(Result)>;
    explicit Runner(QObject* parent=nullptr):QObject(parent){}
    void run(const QString& program,const QStringList& args,const QProcessEnvironment& env,
             int timeout,Callback callback);
};
QStringList parseAvds(const QString& text);
QStringList packages(const QString& text);
QString cleanPath(const QString& text);
QStringList installArguments(const QString& serial,const QString& apk);
bool accelerationOk(const Result& result);
QString userError(const Result& result);
}
