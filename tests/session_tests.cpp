#include "domain/Session.h"
#include <iostream>
#define CHECK(expr) do{ if(!(expr)){std::cerr << "Failed at " << __LINE__ << ": " #expr "\n"; return 1;} }while(0)
int main(){
    using namespace joe;
    auto list=devices("* daemon started successfully *\nList of devices attached\r\n"
        "USB-1 device model:Pixel transport_id:1\nemulator-5554 offline transport_id:42\r\n");
    CHECK(list.size()==2 && list.back().transport=="42");
    CHECK(devices("error\nemulator-5554 device").empty());
    CHECK(pickPort(list,{5557,5558})==5560);
    std::vector<int> full;
    for(int i=5554;i<=5584;i+=2)full.push_back(i);
    CHECK(pickPort({},full)==0);
    Session s; s.start("Joe_Test",5554);
    CHECK(!s.canInstall());
    Device ours{"emulator-5554","device","7"};
    CHECK(!s.bind(list.front(),"Joe_Test",true));
    CHECK(!s.bind(list.back(),"Joe_Test",true));
    CHECK(!s.bind(ours,"Joe_Test",false));
    CHECK(!s.bind(ours,"Joe_Test_2\nOK",true));
    CHECK(sameAvd("Joe_API_35\r\r\n\r\nOK\r\r\n","Joe_API_35"));
    CHECK(!sameAvd("Joe_API_35\nOthers\nOK","Joe_API_35"));
    CHECK(!sameAvd("Joe_API_35\r\nKO\r\n","Joe_API_35"));
    CHECK(!sameAvd("Joe_API_35\r\nOK\r\nOK","Joe_API_35"));
    CHECK(s.bind(ours,"Joe_Test\r\nOK\r\n",true));
    CHECK(!s.canInstall());
    s.phase=Phase::Ready;
    CHECK(s.canInstall() && s.mayWrite(ours,"Joe_Test",true));
    CHECK(!s.mayWrite(ours,"Joe_Test",false));
    s.lost();
    CHECK(!s.canInstall() && !s.mayWrite(ours,"Joe_Test",true));
    ours.transport="8";
    CHECK(!s.bind(ours,"Joe_Test",true));
    CHECK(!bootReady("1","error") && !bootReady("0","package:/system/framework.apk"));
    CHECK(bootReady("1\r\n","package:/system/framework.apk"));
    CHECK(installed(0,"Performing Streamed Install\nSuccess\r\n",""));
    CHECK(!installed(0,"Success","Failure [INSTALL_FAILED_ALREADY_EXISTS]"));
    CHECK(!installed(1,"Success","") && !installed(0,"Not a Success",""));
    s.start("Next",5556);
    CHECK(s.generation==2 && !s.bound && s.transport.empty());
    // Pre-Ready adbd restart on Google Play user builds may assign a new transport_id while Job Object ownership holds.
    Device bootDev{"emulator-5556","device","11"};
    s.phase=Phase::Booting;
    CHECK(s.bind(bootDev,"Next\r\nOK",true));
    s.lost();
    bootDev.transport="12";
    CHECK(s.bind(bootDev,"Next\r\nOK",true) && s.transport=="12");
    std::cout<<"Session safety tests passed\n";
}
