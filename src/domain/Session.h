#pragma once
#include <string>
#include <vector>

namespace joe {
enum class Phase { Missing, Idle, Starting, Waiting, Booting, Ready, Installing,
                   Lost, TimedOut, Stopping, Unconfirmed, Exited };
struct Device {
    std::string serial;
    std::string status;
    std::string transport;
};
std::vector<Device> devices(const std::string& text);
int pickPort(const std::vector<Device>& before,const std::vector<int>& occupied);
bool sameAvd(const std::string& output, const std::string& name);
bool installed(int code, const std::string& out, const std::string& err);
bool bootReady(const std::string& property, const std::string& packagePath);

class Session {
public:
    void start(std::string name, int port);
    void lost();
    bool bind(const Device& device, const std::string& avdReply, bool owned);
    bool mayWrite(const Device& device, const std::string& avdReply, bool owned) const;
    bool canInstall() const;
    std::string avd;
    std::string serial;
    std::string transport;
    Phase phase = Phase::Missing;
    unsigned long long generation = 0;
    bool bound = false;
    bool transportLocked = false;
};
}
