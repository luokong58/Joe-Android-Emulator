#include "android/LocationRoute.h"
#include "android/ProtoWire.h"
#include "android/Sdk.h"
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QTimer>
#include <QThread>
#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <iostream>
using namespace joe;
#define REQUIRE(x) do{if(!(x)){std::cerr << "failed " << __LINE__ << ": " #x << "\n";return 1;}}while(0)
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if(args.contains("slow")){QThread::msleep(1200);return 0;}
    if(args.contains("echo")){
        std::cout<<args.last().toUtf8().constData()<<std::flush;
        std::cerr<<"diagnostic";return 7;
    }
    if(args.contains("png")){
        _setmode(_fileno(stdout),_O_BINARY);
        QByteArray fakePng("\x89PNG\r\n\x1a\n",8);
        fakePng.append(QByteArray(40,'X'));
        std::fwrite(fakePng.constData(),1,static_cast<size_t>(fakePng.size()),stdout);
        std::fflush(stdout);
        return 0;
    }
    Sdk sdk{"C:/empty path",{}};
    REQUIRE(!sdk.check().isEmpty());
    REQUIRE(sdk.environment().value("ANDROID_HOME")=="C:\\empty path");
    REQUIRE(parseAvds("Joe_35\r\nINFO | Hello\nTest.AVD\nTest.AVD\n../bad\n-qemu\n").size()==2);
    REQUIRE(packages("package:com.test\r\nError\npackage:com.test\npackage:me.foo\n").size()==2);
    REQUIRE(accelerationOk({0,"accel:\n0\nWHPX(10.0) is installed and usable.\naccel",{}}));
    REQUIRE(!accelerationOk({0,"accel:\n1\nnot installed and usable",{}}));
    auto params=installArguments("emulator-5554","C:/demo 1/测试.apk");
    REQUIRE(params.size()==5&&params[3]=="-R"&&!params.contains("-r"));
    REQUIRE(isValidPackageName("dev.joe.emulator.check"));
    REQUIRE(!isValidPackageName("bad;whoami")&&!isValidPackageName("nodot")&&!isValidPackageName("1.bad"));
    auto launchArgs=launchAppArguments("emulator-5554","dev.joe.emulator.check");
    REQUIRE(launchArgs.contains("monkey")&&launchArgs.contains("dev.joe.emulator.check"));
    auto uninstArgs=uninstallArguments("emulator-5554","dev.joe.emulator.check");
    REQUIRE(uninstArgs==QStringList({"-s","emulator-5554","uninstall","dev.joe.emulator.check"}));
    auto shotArgs=screenshotArguments("emulator-5554");
    REQUIRE(shotArgs==QStringList({"-s","emulator-5554","exec-out","screencap","-p"}));
    REQUIRE(!isPngImage("not a png"));
    auto pkgPaths=parsePackagesWithPaths("package:/data/app/~~abc/com.demo-1/base.apk=com.demo.app\r\npackage:bad=bad\n");
    REQUIRE(pkgPaths.size()==1 && pkgPaths.value("com.demo.app")=="/data/app/~~abc/com.demo-1/base.apk");
    QByteArray fakePng("\x89PNG\r\n\x1a\n",8);fakePng.append(QByteArray(40,'P'));
    auto metaOut=QString("META\tcom.demo.app\t42\t%1\t%2\t%3\r\nMETA\tcom.noicon.app\t1\tMS4w\t%2\t\r\n")
        .arg(QString::fromLatin1(QByteArray("2.1").toBase64()),
             QString::fromLatin1(QByteArray("测试应用").toBase64()),
             QString::fromLatin1(fakePng.toBase64()));
    auto metas=parseAppMetaOutput(metaOut);
    REQUIRE(metas.contains("com.demo.app") && metas["com.demo.app"].label=="测试应用"
            && metas["com.demo.app"].versionCode==42 && isPngImage(metas["com.demo.app"].iconPng));
    REQUIRE(metas.contains("com.noicon.app") && metas["com.noicon.app"].label=="测试应用"
            && metas["com.noicon.app"].iconPng.isEmpty());
    auto avdProf=parseAvdConfigText("Joe_API_35","PlayStore.enabled=no\nabi.type=x86_64\ntarget=android-35\nhw.lcd.width=1080\nhw.lcd.height=2280\nhw.lcd.density=440\nhw.ramSize=2G\nhw.cpu.ncore=4\n");
    REQUIRE(avdProf.valid && !avdProf.playStore && avdProf.width==1080 && avdProf.summaryText().contains("[AOSP]") && avdProf.summaryText().contains("1080×2280"));
    auto playProf=parseAvdConfigText("Joe_Play","PlayStore.enabled=yes\ntarget=android-35\n");
    REQUIRE(playProf.valid && playProf.playStore && playProf.summaryText().contains("[Google Play]"));
    LaunchOptions rawOpt;rawOpt.gpuMode="invalid_mode";rawOpt.memoryMb=3072;rawOpt.cores=4;rawOpt.coldBoot=true;rawOpt.noAudio=true;
    auto normOpt=normalizeLaunchOptions(rawOpt);
    REQUIRE(normOpt.gpuMode=="auto" && normOpt.memoryMb==3072 && normOpt.cores==4 && normOpt.coldBoot && normOpt.noAudio);
    auto launchFlags=buildLaunchArguments(L"Joe_API_35",5554,rawOpt);
    REQUIRE(std::find(launchFlags.begin(),launchFlags.end(),L"-no-snapshot-load")!=launchFlags.end());
    REQUIRE(std::find(launchFlags.begin(),launchFlags.end(),L"-no-audio")!=launchFlags.end());
    REQUIRE(std::find(launchFlags.begin(),launchFlags.end(),L"3072")!=launchFlags.end());
    auto badging=parseAapt2Badging("package: name='com.foo' versionCode='7' versionName='1.7'\napplication-label:'Foo'\napplication-label-zh-CN:'福应用'\napplication-icon-320:'res/a.png'\napplication-icon-480:'res/b.png'\n");
    REQUIRE(badging.packageName=="com.foo" && badging.label=="福应用" && badging.iconEntryPath=="res/b.png");
    auto badging2=parseAapt2Badging("package: name='com.min' versionCode='1' versionName='1.0'\napplication: label='Joe Device Check' icon=''\n");
    REQUIRE(badging2.label=="Joe Device Check");
    QFile dexRes(":/joe/joe-appmeta.dex");
    REQUIRE(dexRes.open(QIODevice::ReadOnly) && dexRes.read(4)=="dex\n");
    REQUIRE(decodeClipData(encodeClipData("你好 Joe Clipboard 123"))=="你好 Joe Clipboard 123");
    GpsFix gf;gf.passiveUpdate=false;gf.latitude=31.2304;gf.longitude=121.4737;gf.altitude=12.5;gf.speed=3.2;gf.bearing=90.0;gf.satellites=9;
    auto gf2=decodeGpsState(encodeGpsState(gf));
    REQUIRE(!gf2.passiveUpdate && std::abs(gf2.latitude-31.2304)<1e-6 && std::abs(gf2.longitude-121.4737)<1e-6 && gf2.satellites==9);
    REQUIRE(pickGrpcPort({8554,8555})==8556);
    REQUIRE(sanitizeShareFileName("photo_01.jpg")=="photo_01.jpg");
    REQUIRE(sanitizeShareFileName("../evil.txt").isEmpty() && sanitizeShareFileName("a/b").isEmpty());
    auto shareList=parseDeviceShareListing("1700000001|1024|/sdcard/Download/JoeShared/doc.txt\n1700000002|50|/sdcard/Download/JoeShared/.hidden\n");
    REQUIRE(shareList.size()==1 && shareList[0].name=="doc.txt" && shareList[0].sizeBytes==1024);
    auto recArgs=screenrecordArguments("emulator-5554","/sdcard/Movies/t.mp4",300);
    REQUIRE(recArgs.contains("screenrecord") && recArgs.contains("180"));
    auto grpcFlags=buildLaunchArguments(L"Joe_API_35",5554,rawOpt,8554);
    REQUIRE(std::find(grpcFlags.begin(),grpcFlags.end(),L"-grpc")!=grpcFlags.end());
    REQUIRE(std::find(grpcFlags.begin(),grpcFlags.end(),L"-grpc-use-token")!=grpcFlags.end());
    REQUIRE(std::find(grpcFlags.begin(),grpcFlags.end(),L"-qt-hide-window")!=grpcFlags.end());
    LaunchOptions indepOpt=rawOpt;indepOpt.unifiedWindow=false;
    auto indepFlags=buildLaunchArguments(L"Joe_API_35",5554,indepOpt,8554);
    REQUIRE(std::find(indepFlags.begin(),indepFlags.end(),L"-qt-hide-window")==indepFlags.end());
    // ProtoWire V2.0 video/input/rotation wire tests
    REQUIRE(!encodeImageFormat(1,1080,1080,0).isEmpty());
    REQUIRE(!encodeTouchEvent({{100,200,0,1024}}).isEmpty());
    REQUIRE(!encodeKeyboardEvent(0,2,0,"GoHome",{}).isEmpty());
    REQUIRE(!encodeRotationModel(0.0f,0.0f,90.0f).isEmpty());
    REQUIRE(parseGrpcTokenFromDiscoveryIni("port.serial=5554\ngrpc.port=8554\ngrpc.token=secret-tok-123\n",8554)=="secret-tok-123");
    REQUIRE(parseGrpcTokenFromDiscoveryIni("grpc.port=8555\ngrpc.token=wrong\n",8554).isEmpty());
    REQUIRE(isValidCoord(31.2304,121.4737) && !isValidCoord(95.0,120.0) && !isValidCoord(31.0,190.0));
    auto gpx=parseGpxXml("<gpx><trk><trkseg><trkpt lat=\"31.2304\" lon=\"121.4737\"><ele>12.5</ele></trkpt><trkpt lat=\"31.2404\" lon=\"121.4837\"><ele>15.0</ele></trkpt></trkseg></trk></gpx>");
    REQUIRE(gpx.size()==2 && std::abs(gpx[0].alt-12.5)<1e-6 && routeTotalMeters(gpx)>1200.0);
    auto mid=sampleRouteAtDistance(gpx,routeTotalMeters(gpx)*0.5);
    REQUIRE(!mid.finished && std::abs(mid.point.lat-31.2354)<0.001 && std::abs(mid.point.lon-121.4787)<0.001);
    auto endSample=sampleRouteAtDistance(gpx,routeTotalMeters(gpx)+100.0);
    REQUIRE(endSample.finished && std::abs(endSample.point.lat-31.2404)<1e-6);
    auto kml=parseKmlXml("<kml><Document><Placemark><LineString><coordinates>121.4737,31.2304,10 121.4837,31.2404,20</coordinates></LineString></Placemark></Document></kml>");
    REQUIRE(kml.size()==2 && std::abs(kml[0].lat-31.2304)<1e-6 && std::abs(kml[1].lon-121.4837)<1e-6);
    auto gcj=wgs84ToGcj02(31.2304,121.4737);
    auto wgsBack=gcj02ToWgs84(gcj.lat,gcj.lon);
    REQUIRE(std::abs(wgsBack.lat-31.2304)<0.0002 && std::abs(wgsBack.lon-121.4737)<0.0002);
    REQUIRE(normalizeNetSpeedSpec("EDGE")=="edge" && normalizeNetSpeedSpec("512:1024")=="512:1024" && normalizeNetSpeedSpec("bad;rm").isEmpty());
    REQUIRE(normalizeNetDelaySpec("200")=="200" && normalizeNetDelaySpec("50:250")=="50:250" && normalizeNetDelaySpec("oops").isEmpty());
    REQUIRE(sanitizeProxyEndpoint("http://10.0.2.2:7890/")=="10.0.2.2:7890" && sanitizeProxyEndpoint("bad:99999").isEmpty());
    REQUIRE(mapHostProxyForEmulator("127.0.0.1:7890")=="10.0.2.2:7890");
    REQUIRE(mapHostProxyForEmulator("http=localhost:10809;https=localhost:10809")=="10.0.2.2:10809");
    REQUIRE(isValidAvdName("Joe_Play_API_35") && !isValidAvdName("../evil") && !isValidAvdName("bad name"));
    {
        QString tmpRoot=QDir::tempPath()+"/joe_avd_test_"+QString::number(QCoreApplication::applicationPid());
        QDir(tmpRoot).removeRecursively();
        QString sysImg=tmpRoot+"/sdk/system-images/android-35/google_apis_playstore/x86_64";
        QDir().mkpath(sysImg);
        QFile f(sysImg+"/system.img");REQUIRE(f.open(QIODevice::WriteOnly));f.write("img");f.close();
        auto imgs=listInstalledSystemImages(tmpRoot+"/sdk");
        REQUIRE(imgs.size()==1 && imgs[0].playStore && imgs[0].abi=="x86_64");
        Sdk testSdk{tmpRoot+"/sdk",tmpRoot+"/avd"};
        CreateAvdSpec spec;spec.name="Joe_Play_Test";spec.image=imgs[0];spec.ramMb=3072;spec.cores=4;
        REQUIRE(createManagedAvd(testSdk,spec).isEmpty());
        // Must refuse overwriting an existing AVD
        REQUIRE(!createManagedAvd(testSdk,spec).isEmpty());
        auto prof=readAvdProfile(testSdk,"Joe_Play_Test");
        REQUIRE(prof.valid && prof.playStore && prof.ramSize=="3072M" && prof.cpuCores==4);
        QDir(tmpRoot).removeRecursively();
    }
    REQUIRE(userError({1,{},"Failure [INSTALL_FAILED_ALREADY_EXISTS]"}).contains("拒绝覆盖"));
    Runner runner;
    auto run=[&](QString exe,QStringList a,int timeout){
        Result response;
        QEventLoop loop;
        int calls=0;
        QTimer::singleShot(6000,&loop,&QEventLoop::quit);
        runner.run(exe,a,sdk.environment(),timeout,[&](Result r){++calls;response=r;loop.quit();});
        if(!calls)loop.exec();
        if(calls!=1)response.code=-100;
        return response;
    };
    auto echo=run(app.applicationFilePath(),{"echo","中文 & with spaces"},2000);
    REQUIRE(echo.code==7 && echo.out=="中文 & with spaces" && echo.err=="diagnostic");
    BinaryResult binResp;
    {
        QEventLoop loop;
        QTimer::singleShot(4000,&loop,&QEventLoop::quit);
        runner.runBinary(app.applicationFilePath(),{"png"},sdk.environment(),2000,[&](BinaryResult r){
            binResp=std::move(r);loop.quit();
        });
        loop.exec();
    }
    REQUIRE(binResp.ok() && isPngImage(binResp.out));
    REQUIRE(run(app.applicationFilePath(),{"slow"},100).code==-2);
    REQUIRE(run(app.applicationDirPath()+"/does-not-exist.exe",{},1000).code==-1);
    return 0;
}
