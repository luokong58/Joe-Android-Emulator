#include "platform/Host.h"
#include <windows.h>
#include <iostream>
#include <filesystem>
#define CHECK(expr) do{ if(!(expr)){std::cerr<<"failed "<<__LINE__<<": "<<#expr<<"\n";return 1;} }while(0)
int wmain(int argc,wchar_t** argv) {
    using namespace joe;
    if(argc>1){Sleep(750);return 0;}
    CHECK(quoteArg(L"a b\\")==L"\"a b\\\\\"");
    CHECK(quoteArg(L"a\"b")==L"\"a\\\"b\"");
    auto hm=hostMemory();
    CHECK(hm.valid && hm.totalMB>=1024 && hm.availableMB>0 && hm.availableMB<=hm.totalMB);
    Listeners li;
    CHECK(!li.safeServer(L"missing"));
    li.valid=true;CHECK(li.safeServer(L"missing"));
    li.byPort[5037].insert(GetCurrentProcessId());
    CHECK(!li.safeServer(L"missing"));
    EngineJob job;
    std::vector<wchar_t> env;
    auto cwd=std::filesystem::current_path().wstring();
    auto error=job.launch(argv[0],{L"test child"},cwd,env,
                          cwd+L"\\host-child-"+std::to_wstring(GetTickCount64())+L".log");
    if(error)std::cerr<<"Win32 error "<<error<<"\n";
    CHECK(!error && !job.finished());
    CHECK(job.contains(job.pid()) && !job.contains(GetCurrentProcessId()));
    auto runningStats=job.stats();
    CHECK(runningStats.processCount>=1 && runningStats.memoryBytes>0);
    li.byPort[5554].insert(job.pid());
    li.byPort[5555].insert(job.pid());
    CHECK(job.owns(li,5554));
    li.byPort[5555].insert(GetCurrentProcessId());
    CHECK(!job.owns(li,5554));
    for(int i=0;i<80&&!job.finished();i++) Sleep(50);
    CHECK(job.finished());
    CHECK(job.stats().processCount==0);
    std::cout<<"Verified child process isolation and resource stats\n";
}
