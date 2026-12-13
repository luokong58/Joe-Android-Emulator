#include "Host.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define PSAPI_VERSION 2
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <psapi.h>
#include <algorithm>

namespace joe {
namespace {
struct Handle {
    HANDLE h;
    explicit Handle(HANDLE v):h(v){}
    ~Handle(){if(h && h!=INVALID_HANDLE_VALUE) CloseHandle(h);}
    Handle(const Handle&)=delete;
};
bool isSameBinary(DWORD pid,const std::wstring& exe) {
    Handle proc(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
    if (!proc.h) return false;
    wchar_t buf[32768]; DWORD n=32768;
    FILETIME start{},exit{},kernel{},user{};
    if(!QueryFullProcessImageNameW(proc.h,0,buf,&n) ||
       !GetProcessTimes(proc.h,&start,&exit,&kernel,&user))return false;
    if(CompareStringOrdinal(buf,static_cast<int>(n),exe.c_str(),-1,TRUE)!=CSTR_EQUAL)return false;
    WIN32_FILE_ATTRIBUTE_DATA file{};
    return GetFileAttributesExW(exe.c_str(),GetFileExInfoStandard,&file) &&
           CompareFileTime(&file.ftLastWriteTime,&start)<=0;
}
template<class Table> bool collect(ULONG family, Listeners& result) {
    DWORD size=0;
    auto rc=GetExtendedTcpTable(nullptr,&size,FALSE,family,TCP_TABLE_OWNER_PID_LISTENER,0);
    for(int attempt=0;rc==ERROR_INSUFFICIENT_BUFFER && attempt<4; ++attempt){
        std::vector<unsigned char> data(size);
        rc=GetExtendedTcpTable(data.data(),&size,FALSE,family,TCP_TABLE_OWNER_PID_LISTENER,0);
        if(rc!=NO_ERROR)continue;
        const auto table=reinterpret_cast<const Table*>(data.data());
        for(DWORD i=0;i<table->dwNumEntries;++i){
            auto& row=table->table[i];
            int port=ntohs(static_cast<u_short>(row.dwLocalPort));
            result.byPort[port].insert(row.dwOwningPid);
        }
        return true;
    }
    return false;
}
}
Listeners listeners(){
    Listeners l;
    l.valid=collect<MIB_TCPTABLE_OWNER_PID>(AF_INET,l) && collect<MIB_TCP6TABLE_OWNER_PID>(AF_INET6,l);
    return l;
}
std::vector<int> Listeners::ports() const {
    std::vector<int> result;
    for(const auto& entry:byPort)result.push_back(entry.first);
    return result;
}
bool Listeners::safeServer(const std::wstring& adb) const {
    if(!valid || adb.empty())return false;
    auto it=byPort.find(5037);
    if(it==byPort.end())return true;
    return it->second.size()==1 && isSameBinary(*it->second.begin(),adb);
}
std::wstring quoteArg(const std::wstring& arg) {
    std::wstring s=L"\"";
    size_t slashes=0;
    for(auto ch:arg) {
        if(ch==L'\\'){++slashes;continue;}
        s.append(ch==L'"'?2*slashes+1:slashes,L'\\');
        s+=ch; slashes=0;
    }
    s.append(slashes*2,L'\\');
    return s+L'"';
}
EngineJob::~EngineJob(){
    // No JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE. A closing UI must not kill a VM.
    if(job_)CloseHandle(job_);
}
unsigned long EngineJob::launch(const std::wstring& exe,const std::vector<std::wstring>& args,
        const std::wstring& cwd,std::vector<wchar_t>& env,const std::wstring& logPath) {
    if(job_&&!finished())return ERROR_BUSY;
    if(job_){CloseHandle(job_);job_=nullptr;}
    pid_=0;
    std::wstring cmd=quoteArg(exe);
    for(auto& a:args)cmd+=L" "+quoteArg(a);
    SECURITY_ATTRIBUTES sec{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
    Handle log(CreateFileW(logPath.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                    &sec,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(log.h==INVALID_HANDLE_VALUE)return GetLastError();
    Handle input(CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,
                      &sec,OPEN_EXISTING,0,nullptr));
    if(input.h==INVALID_HANDLE_VALUE)return GetLastError();
    job_=CreateJobObjectW(nullptr,nullptr);
    if(!job_)return GetLastError();
    SIZE_T count=0;
    InitializeProcThreadAttributeList(nullptr,2,0,&count);
    std::vector<unsigned char> storage(count);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb=sizeof(si);
    si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput=input.h;
    si.StartupInfo.hStdOutput=si.StartupInfo.hStdError=log.h;
    si.lpAttributeList=reinterpret_cast<PPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if(!InitializeProcThreadAttributeList(si.lpAttributeList,2,0,&count))return GetLastError();
    PROCESS_INFORMATION pi{};
    HANDLE handles[]={input.h,log.h};
    // Join the job atomically so a short-lived launcher cannot lose its children.
    BOOL ok=UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_JOB_LIST,
            &job_,sizeof(job_),nullptr,nullptr)
        && UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            handles,sizeof(handles),nullptr,nullptr)
        && CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,
            EXTENDED_STARTUPINFO_PRESENT|CREATE_UNICODE_ENVIRONMENT|CREATE_NO_WINDOW,
            env.empty()?nullptr:env.data(),cwd.c_str(),&si.StartupInfo,&pi);
    auto error=ok?ERROR_SUCCESS:GetLastError();
    DeleteProcThreadAttributeList(si.lpAttributeList);
    if(ok) { pid_=pi.dwProcessId;CloseHandle(pi.hThread);CloseHandle(pi.hProcess); }
    return error;
}
bool EngineJob::contains(DWORD pid) const {
    if(!job_||!pid)return false;
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));
    BOOL yes=FALSE;
    return process.h && IsProcessInJob(process.h,job_,&yes) && yes;
}
bool EngineJob::owns(const Listeners& l,int port) const {
    if(!l.valid||port<5554||port>5584||port%2)return false;
    return ownsPort(l,port) && ownsPort(l,port+1);
}
bool EngineJob::ownsPort(const Listeners& l,int port) const {
    if(!l.valid||port<=0||port>65535)return false;
    auto it=l.byPort.find(port);
    if(it==l.byPort.end()||it->second.empty())return false;
    for(auto pid:it->second)if(!contains(pid))return false;
    return true;
}
bool EngineJob::finished() const {
    if(!job_)return true;
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};
    return QueryInformationJobObject(job_,JobObjectBasicAccountingInformation,
            &info,sizeof(info),nullptr) && !info.ActiveProcesses;
}
JobStats EngineJob::stats() const {
    JobStats result;
    if(!job_)return result;
    constexpr DWORD kMaxPids=64;
    std::vector<unsigned char> buf(sizeof(JOBOBJECT_BASIC_PROCESS_ID_LIST)+kMaxPids*sizeof(ULONG_PTR));
    auto* list=reinterpret_cast<JOBOBJECT_BASIC_PROCESS_ID_LIST*>(buf.data());
    if(!QueryInformationJobObject(job_,JobObjectBasicProcessIdList,list,static_cast<DWORD>(buf.size()),nullptr)){
        if(GetLastError()!=ERROR_MORE_DATA)return result;
    }
    result.processCount=list->NumberOfProcessIdsInList;
    for(DWORD i=0;i<list->NumberOfProcessIdsInList;++i){
        Handle proc(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,static_cast<DWORD>(list->ProcessIdList[i])));
        if(!proc.h)continue;
        PROCESS_MEMORY_COUNTERS pmc{};
        if(GetProcessMemoryInfo(proc.h,&pmc,sizeof(pmc))){
            result.memoryBytes+=static_cast<std::uint64_t>(pmc.WorkingSetSize);
        }
    }
    return result;
}
HostMemoryInfo hostMemory() {
    HostMemoryInfo info;
    MEMORYSTATUSEX ms{};
    ms.dwLength=sizeof(ms);
    if(GlobalMemoryStatusEx(&ms)){
        info.valid=true;
        info.totalMB=static_cast<std::uint64_t>(ms.ullTotalPhys)/(1024ULL*1024ULL);
        info.availableMB=static_cast<std::uint64_t>(ms.ullAvailPhys)/(1024ULL*1024ULL);
    }
    return info;
}
HostNetworkInfo readHostNetworkInfo() {
    HostNetworkInfo info;
    // Strictly read-only inspection of current user's WinINet proxy settings
    DWORD enabled = 0;
    DWORD cbEnabled = sizeof(enabled);
    const wchar_t* subKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings";
    if (RegGetValueW(HKEY_CURRENT_USER, subKey, L"ProxyEnable", RRF_RT_REG_DWORD, nullptr, &enabled, &cbEnabled) == ERROR_SUCCESS) {
        info.proxyEnabled = (enabled != 0);
    }
    wchar_t serverBuf[1024]{};
    DWORD cbServer = sizeof(serverBuf);
    if (RegGetValueW(HKEY_CURRENT_USER, subKey, L"ProxyServer", RRF_RT_REG_SZ, nullptr, serverBuf, &cbServer) == ERROR_SUCCESS) {
        info.proxyServer = serverBuf;
    }
    // Strictly read-only discovery of the active non-loopback network adapter
    ULONG bufLen = 16384;
    std::vector<unsigned char> buf(bufLen);
    ULONG rc = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                    nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &bufLen);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buf.resize(bufLen);
        rc = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                  nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &bufLen);
    }
    if (rc == NO_ERROR) {
        for (auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()); a != nullptr; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp) continue;
            if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK || a->IfType == IF_TYPE_TUNNEL) continue;
            if (a->FriendlyName && a->FriendlyName[0]) {
                info.activeAdapter = a->FriendlyName;
                if (a->IfType == IF_TYPE_IEEE80211 || a->IfType == IF_TYPE_ETHERNET_CSMACD) break;
            }
        }
    }
    return info;
}
}
