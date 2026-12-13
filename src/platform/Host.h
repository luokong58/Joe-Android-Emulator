#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace joe {
struct Listeners {
    bool valid = false;
    std::map<int,std::set<unsigned long>> byPort;
    std::vector<int> ports() const;
    bool safeServer(const std::wstring& adb) const;
};
Listeners listeners();
std::wstring quoteArg(const std::wstring& arg);
struct JobStats {
    std::uint64_t memoryBytes = 0;
    std::uint32_t processCount = 0;
};
struct HostMemoryInfo {
    bool valid = false;
    std::uint64_t totalMB = 0;
    std::uint64_t availableMB = 0;
};
HostMemoryInfo hostMemory();
struct HostNetworkInfo {
    bool proxyEnabled = false;
    std::wstring proxyServer;
    std::wstring activeAdapter;
};
HostNetworkInfo readHostNetworkInfo();
class EngineJob final {
public:
    EngineJob()=default;
    EngineJob(const EngineJob&)=delete;
    EngineJob& operator=(const EngineJob&)=delete;
    ~EngineJob();
    unsigned long launch(const std::wstring& exe, const std::vector<std::wstring>& args,
                         const std::wstring& cwd, std::vector<wchar_t>& environment,
                         const std::wstring& logPath);
    bool owns(const Listeners&, int port) const;
    bool ownsPort(const Listeners&, int port) const;
    bool contains(unsigned long pid) const;
    bool finished() const;
    JobStats stats() const;
    unsigned long pid() const {return pid_;}
private:
    void* job_ = nullptr;
    unsigned long pid_=0;
};
}
