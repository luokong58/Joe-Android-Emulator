#include "Session.h"
#include <algorithm>
#include <sstream>
#include <utility>

namespace joe {
namespace {
std::string trim(const std::string& s) {
    auto pos=s.find_first_not_of(" \n\r\t");
    if (pos==std::string::npos) return {};
    return s.substr(pos, s.find_last_not_of(" \n\r\t")-pos+1);
}
}
std::vector<Device> devices(const std::string& text) {
    std::istringstream lines(text);
    std::vector<Device> result;
    std::string l;
    bool header=false;
    while(std::getline(lines,l)) {
        if (trim(l)=="List of devices attached") {header=true;continue;}
        if (!header || l.empty() || l.front()=='*') continue;
        std::istringstream data(l);
        Device d;
        if (!(data>>d.serial>>d.status)) continue;
        std::string field;
        while(data>>field)
            if(field.rfind("transport_id:",0)==0) d.transport=field.substr(13);
        result.push_back(d);
    }
    return result;
}
int pickPort(const std::vector<Device>& before,const std::vector<int>& occupied) {
    for(int p=5554;p<=5584;p+=2) {
        auto serial="emulator-"+std::to_string(p);
        if(std::any_of(before.begin(),before.end(),[&](const Device& d){return d.serial==serial;}))continue;
        if(std::none_of(occupied.begin(),occupied.end(),[&](int q){return p==q||p+1==q;}))return p;
    }
    return 0;
}
bool sameAvd(const std::string& output, const std::string& name) {
    // adb emu can deliver CR CR LF on Windows. Strip only blank lines
    // and accept exactly one name followed by at most one acknowledgement.
    std::istringstream stream(output);
    std::string line;
    int fields=0;
    while(std::getline(stream,line)){
        auto t=trim(line);
        if(t.empty())continue;
        if(++fields>2 || t!=(fields==1?name:"OK"))return false;
    }
    return !name.empty() && fields>=1;
}
bool installed(int code,const std::string& out, const std::string& err) {
    if(code || out.find("Failure")!=std::string::npos || err.find("Failure")!=std::string::npos
        || err.find("error:")!=std::string::npos) return false;
    std::istringstream lines(out);
    std::string l;
    while(std::getline(lines,l))if(trim(l)=="Success")return true;
    return false;
}
bool bootReady(const std::string& property,const std::string& packagePath) {
    return trim(property)=="1" && trim(packagePath).rfind("package:/",0)==0;
}
void Session::start(std::string name,int port) {
    ++generation; avd=std::move(name); serial="emulator-"+std::to_string(port);
    transport.clear(); bound=false; transportLocked=false; phase=Phase::Starting;
}
void Session::lost() {
    if(phase==Phase::Ready||phase==Phase::Installing) transportLocked=true;
    bound=false; phase=Phase::Lost;
}
bool Session::bind(const Device& d,const std::string& reply,bool owned) {
    if(phase==Phase::Ready||phase==Phase::Installing) transportLocked=true;
    const bool transportOk = transport.empty() || d.transport==transport || !transportLocked;
    bound=owned && !d.transport.empty() && transportOk
        && d.serial==serial && d.status=="device" && sameAvd(reply,avd);
    if(bound) transport=d.transport;
    return bound;
}
bool Session::mayWrite(const Device& d,const std::string& reply,bool owned) const {
    return bound && owned && !transport.empty() && d.transport==transport
        && d.serial==serial && d.status=="device" && sameAvd(reply,avd);
}
bool Session::canInstall() const {return bound && phase==Phase::Ready;}
}
