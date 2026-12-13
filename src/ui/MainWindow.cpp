#include "MainWindow.h"
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QCloseEvent>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QStyle>
#include <QStandardPaths>
#include <QButtonGroup>
#include <QFile>
#include <QRegularExpression>
#include <QTextStream>
#include <QUrl>
#include <cmath>

namespace joe {
namespace {
QIcon glyph(int id,QColor ink=QColor("#D2DFEE")){
    QPixmap pm(64,64);pm.fill(Qt::transparent);
    QPainter p(&pm);p.scale(2,2);p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink,2.2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if(id==0){
        p.drawRoundedRect(QRectF(7.5,3.5,17,25),3,3);p.drawLine(14,25,18,25);
    }else if(id==1){
        for(int x:{5,18})for(int y:{5,18})p.drawRoundedRect(QRectF(x,y,9,9),2,2);
    }else if(id==2){
        p.drawPolyline(QPolygonF{{2,17},{9,17},{13,7},{18,25},{22,14},{25,17},{30,17}});
    }else if(id==3){
        for(int y:{8,16,24}){int x=y==16?21:11;p.drawLine(4,y,x-3,y);p.drawEllipse(QPoint(x,y),3,3);p.drawLine(x+3,y,28,y);}
    }else if(id==4){
        p.setPen(Qt::NoPen);p.setBrush(QColor("#5FE1C4"));p.drawRoundedRect(QRectF(1,1,30,30),8,8);
        p.setPen(QPen(QColor("#10283C"),4.0,Qt::SolidLine,Qt::RoundCap));
        p.drawLine(20,9,20,18);p.drawArc(QRectF(9,12.5,11,11),0,-164*16);
        p.drawLine(14,9,20,9);
    }else if(id==5){
        p.drawLine(6,11,26,11);p.drawPolyline(QPolygonF{{20,6},{26,11},{20,16}});
        p.drawLine(26,21,6,21);p.drawPolyline(QPolygonF{{12,16},{6,21},{12,26}});
    }else if(id==6){
        p.drawEllipse(QPointF(16,12),7,7);
        p.drawPolyline(QPolygonF{{10.5,16.5},{16,27.5},{21.5,16.5}});
        p.drawEllipse(QPointF(16,12),2.2,2.2);
    }else if(id==7){
        p.drawArc(QRectF(4,7,24,24),40*16,100*16);
        p.drawArc(QRectF(9,12,14,14),40*16,100*16);
        p.setBrush(ink);
        p.drawEllipse(QPointF(16,23.5),2,2);
    }
    QIcon icon(pm);icon.addPixmap(pm,QIcon::Disabled);return icon;
}
QLabel* label(const QString& text,const char* name="body"){
    auto l=new QLabel(text);l->setTextFormat(Qt::PlainText);
    l->setObjectName(name);l->setWordWrap(true);return l;
}
QPushButton* button(const QString& text,const char* name,const char* role="regular"){
    auto b=new QPushButton(text);b->setObjectName(name);b->setProperty("role",role);
    b->setMinimumHeight(38);b->setCursor(Qt::PointingHandCursor);return b;
}
QVBoxLayout* pageLayout(QWidget* page,const QString& title,const QString& help,QPushButton* action=nullptr){
    auto v=new QVBoxLayout(page);v->setContentsMargins(30,28,30,28);v->setSpacing(18);
    auto line=new QHBoxLayout;line->addWidget(label(title,"title"),1);if(action)line->addWidget(action);
    v->addLayout(line);v->addWidget(label(help,"muted"));return v;
}
QFrame* panel(){
    auto f=new QFrame;f->setObjectName("panel");return f;
}
QString formatDuration(qint64 seconds){
    auto h=seconds/3600;
    auto m=(seconds%3600)/60;
    auto s=seconds%60;
    return QStringLiteral("%1:%2:%3")
        .arg(h,2,10,QChar('0'))
        .arg(m,2,10,QChar('0'))
        .arg(s,2,10,QChar('0'));
}
QString singleDroppedFile(const QMimeData* mime){
    if(!mime||!mime->hasUrls())return {};
    auto urls=mime->urls();
    if(urls.size()!=1||!urls.first().isLocalFile())return {};
    auto file=urls.first().toLocalFile();
    return QFileInfo(file).isFile()?file:QString{};
}
QIcon makeRoundedAppIcon(const AppEntry& entry){
    constexpr int sz=96;
    QPixmap pm(sz,sz);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing,true);
    p.setRenderHint(QPainter::SmoothPixmapTransform,true);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(2,2,sz-4,sz-4),22,22);
    p.setClipPath(clip);

    QImage img;
    if(!entry.iconPath.isEmpty()&&img.load(entry.iconPath)&&!img.isNull()){
        p.drawImage(QRect(2,2,sz-4,sz-4),img);
    }else{
        static const QList<QColor> palette={
            QColor("#0F766E"),QColor("#1D4ED8"),QColor("#0369A1"),
            QColor("#6D28D9"),QColor("#B45309"),QColor("#BE123C")
        };
        const auto h=qHash(entry.packageName);
        QColor base=palette.at(static_cast<int>(h%palette.size()));
        QLinearGradient grad(0,0,sz,sz);
        grad.setColorAt(0,base.lighter(118));
        grad.setColorAt(1,base.darker(112));
        p.fillRect(0,0,sz,sz,grad);
        p.setPen(Qt::white);
        QFont f(QStringLiteral("Microsoft YaHei UI"),34,QFont::Bold);
        p.setFont(f);
        auto ch=entry.displayName().trimmed().left(1).toUpper();
        if(ch.isEmpty())ch=QStringLiteral("A");
        p.drawText(QRect(0,0,sz,sz),Qt::AlignCenter,ch);
    }
    return QIcon(pm);
}
QString phaseName(Phase phase){
    switch(phase){
    case Phase::Missing:return "待配置";
    case Phase::Idle:return "未启动";
    case Phase::Starting:return "正在启动";
    case Phase::Waiting:return "等待连接";
    case Phase::Booting:return "正在开机";
    case Phase::Ready:return "已就绪";
    case Phase::Installing:return "正在安装";
    case Phase::Lost:return "连接受限";
    case Phase::TimedOut:return "启动超时";
    case Phase::Stopping:return "正在停止";
    case Phase::Unconfirmed:return "停止未确认";
    default:return "已退出";
    }
}
class DeviceArt final:public QWidget{
public:
    DeviceArt(){setFixedSize(142,192);setAccessibleName("独立窗口模式");}
    void paintEvent(QPaintEvent*) override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setPen(Qt::NoPen);
        p.setBrush(QColor("#E7F4F2"));p.drawEllipse(QPointF(71,98),70,70);
        p.setBrush(QColor("#D6E3E6"));p.drawRoundedRect(QRectF(31,17,88,168),16,16);
        p.setBrush(QColor("#18384B"));p.drawRoundedRect(QRectF(27,11,88,168),16,16);
        QPainterPath screen;screen.addRoundedRect(QRectF(32,16,78,158),12,12);
        p.setClipPath(screen);
        QLinearGradient sky(35,16,105,170);sky.setColorAt(0,QColor("#92F1CE"));sky.setColorAt(1,QColor("#36B1B2"));
        p.fillPath(screen,sky);
        p.setBrush(QColor("#FDFADE"));p.drawEllipse(QPointF(84,61),15,15);
        p.setBrush(QColor("#219B9B"));p.drawPolygon(QPolygonF{{25,108},{54,73},{98,122},{118,90},{118,180},{25,180}});
        p.setBrush(QColor("#16637A"));p.drawPolygon(QPolygonF{{25,155},{100,85},{120,121},{120,186},{25,186}});
        p.setBrush(QColor("#144258"));p.drawPolygon(QPolygonF{{25,110},{120,170},{120,190},{25,190}});
        p.setBrush(QColor("#18384B"));p.drawRoundedRect(QRectF(59,20,24,6),3,3);
        p.setBrush(Qt::white);p.drawRoundedRect(QRectF(57,166,28,2),1,1);
    }
};
const char* styleSheetText=R"QSS(
QWidget{font: 14px "Microsoft YaHei UI";color:#17354A;}
QWidget#base,QStackedWidget{background:#F3F6F9;}
QFrame#rail{background:#10283C;}
QLabel{background:transparent;}
QLabel#brand{color:white;font:700 23px "Segoe UI";}
QLabel#caption{color:#ABC1D2;font:12px "Segoe UI";}
QLabel#section{font-size:12px;color:#879EB1;}
QLabel#sideStatus{color:#A6F0DA;font-size:13px;}
QLabel#title{font-size:25px;font-weight:700; color:#10283C;}
QLabel#sub{font-size:16px;font-weight:600;}
QLabel#muted{color:#526B7F;font-size:13px;}
QFrame#panel{background:white;border:1px solid #D8E3EC;border-radius:14px;}
QLabel#badge,QLabel#unifiedBadge{background:#E2F4EE;color:#076854;border-radius:11px;padding:4px 12px;font-size:13px;font-weight:600;}
QPushButton{border:1px solid #C9D7E1;border-radius:8px;padding:6px 16px;background:white;color:#17394D;font-weight:500;}
QPushButton:hover{background:#E9F2F6;border-color:#9BBDCB;}
QPushButton[role="primary"]{background:#087963;border-color:#087963;color:white;font-weight:600;}
QPushButton[role="primary"]:hover{background:#066452;}
QPushButton[role="stop"]{color:#9E3737;border-color:#E8C9C9;}
QPushButton[role="stop"]:hover{background:#FFF0EF;}
QPushButton:disabled{background:#E8EEF3;color:#8294A4;border-color:#DEE6EC;}
QPushButton[role="nav"]{background:transparent;border:0;color:#C7D8E5;padding:11px 15px;text-align:left;}
QPushButton[role="nav"]:hover{background:#1B394E;}
QPushButton[role="nav"]:checked{background:#214A5D;color:white;font-weight:600;}
QFrame#emuToolbar{background:#142F44;border-radius:12px;}
QPushButton[role="tool"]{background:transparent;border:0;border-radius:8px;color:#D6E5F0;padding:6px 4px;font-size:12px;font-weight:500;}
QPushButton[role="tool"]:hover{background:#214A5D;color:white;}
QPushButton[role="tool"]:disabled{background:transparent;color:#5D778B;}
QLineEdit,QComboBox,QListWidget,QPlainTextEdit{background:white;border:1px solid #CFDAE2;border-radius:8px;selection-background-color:#087963;padding:8px;}
QLineEdit:focus,QComboBox:focus,QPushButton:focus{border:1px solid #399D91;}
QLineEdit:disabled,QComboBox:disabled{color:#63798A;background:#F0F4F7;}
QComboBox{font:600 15px "Segoe UI","Microsoft YaHei UI";padding:7px 12px;}
QComboBox QAbstractItemView{background:white;outline:none;}
QCheckBox{spacing:7px;font-size:13px;color:#17354A;}
QListWidget::item{padding:8px;border-radius:10px;}
QListWidget::item:hover{background:#EEF5F7;}
QListWidget::item:selected{background:#DFF3EE;color:#076854;border:1px solid #96D4C4;}
QPlainTextEdit{background:#112D40;color:#D8F1ED;font:13px "Consolas","Microsoft YaHei UI";border:0;padding:12px;}
)QSS";
}
MainWindow::MainWindow(const QString& sdk,const QString& avdHome):
    prefs(QSettings::IniFormat,QSettings::UserScope,"Joe","JoeAndroidEmulator"){
    setObjectName("JoeMain");setWindowTitle("Joe Android Emulator");setWindowIcon(glyph(4));
    setAcceptDrops(true);
    setMinimumSize(880,620);resize(1080,740);
    auto base=new QWidget;setCentralWidget(base);base->setObjectName("base");
    base->setStyleSheet(QString::fromUtf8(styleSheetText));
    auto row=new QHBoxLayout(base);row->setSpacing(0);row->setContentsMargins(0,0,0,0);
    auto rail=new QFrame;rail->setFixedWidth(209);rail->setObjectName("rail");row->addWidget(rail);
    auto left=new QVBoxLayout(rail);left->setContentsMargins(15,28,15,23);left->setSpacing(7);
    auto brand=new QHBoxLayout;auto mark=label({});mark->setPixmap(glyph(4).pixmap(43,43));brand->addWidget(mark);
    auto text=new QVBoxLayout;text->setSpacing(0);text->addWidget(label("Joe","brand"));text->addWidget(label("Android Emulator","caption"));
    brand->addLayout(text,1);left->addLayout(brand);left->addSpacing(25);
    left->addWidget(label("   工作区","section"));left->addSpacing(2);
    auto group=new QButtonGroup(this);
    struct NavItem { int page; int iconId; const char* objName; QString title; };
    const QList<NavItem> navItems={
        {0,0,"nav0","虚拟设备"},
        {1,1,"nav1","应用桌面"},
        {4,5,"nav4","互通工具"},
        {5,6,"nav5","虚拟定位"},
        {6,7,"nav6","网络仿真"},
        {2,2,"nav2","运行诊断"},
        {3,3,"nav3","环境设置"},
    };
    for(const auto& item:navItems){
        auto navBtn=button("   "+item.title,"nav","nav");
        navBtn->setObjectName(item.objName);navBtn->setCheckable(true);
        navBtn->setIcon(glyph(item.iconId));navBtn->setIconSize({22,22});
        nav.insert(item.page,navBtn);group->addButton(navBtn,item.page);left->addWidget(navBtn);
        int pageIdx=item.page;
        connect(navBtn,&QPushButton::clicked,this,[this,pageIdx]{selectPage(pageIdx);});
    }
    left->addStretch();sideStatus=label("","sideStatus");left->addWidget(sideStatus);
    left->addWidget(label("  v2.0.0    /    Windows x64","caption"));
    pages=new QStackedWidget;row->addWidget(pages,1);
    pages->addWidget(devicePage());       // 0
    pages->addWidget(appsPage());         // 1
    pages->addWidget(diagnosticsPage());  // 2
    pages->addWidget(settingsPage());     // 3
    pages->addWidget(interopPage());      // 4
    pages->addWidget(locationPage());     // 5
    pages->addWidget(networkPage());      // 6
    connect(&manager,&Manager::journal,this,&MainWindow::log);
    connect(&manager,&Manager::changed,this,&MainWindow::syncUi);
    connect(&manager,&Manager::locationUpdated,this,[this](double lat,double lon){
        if(mapWidget)mapWidget->setActiveRoutePoint(lat,lon);
        if(manager.routePlaying()){
            if(latEdit)latEdit->setText(QString::number(lat,'f',6));
            if(lonEdit)lonEdit->setText(QString::number(lon,'f',6));
        }
    });
    connect(&manager,&Manager::videoFrameReceived,this,[this](const FrameImage& frame){
        if(screenCanvas)screenCanvas->setFrame(frame);
    });
    connect(&manager,&Manager::ended,this,[this]{
        if(screenCanvas)screenCanvas->clearFrame();
    });
    connect(&manager,&Manager::guestClipboardReceived,this,[this](const QString& text){
        if(auto* cb=QApplication::clipboard()){
            ignoreHostClip=true;
            cb->setText(text);
            ignoreHostClip=false;
        }
    });
    if(auto* cb=QApplication::clipboard()){
        connect(cb,&QClipboard::dataChanged,this,[this,cb]{
            if(ignoreHostClip)return;
            auto t=cb->text();
            if(!t.isEmpty())manager.pushClipboardText(t,false);
        });
    }
    connect(&manager,&Manager::settingsValid,this,[this]{
        if(!persist)return;
        prefs.setValue("sdk",manager.sdk().root);prefs.setValue("avd",manager.sdk().avdHome);
        prefs.sync();persist=false;
        if(prefs.status()!=QSettings::NoError)log("无法写入用户配置。");
        else selectPage(0);
    });
    connect(&manager,&Manager::ended,this,[this]{if(exitRequested)QTimer::singleShot(0,this,&QWidget::close);});
    loadLaunchOptions();
    loadInteropOptions();
    auto root=sdk.isEmpty()?prefs.value("sdk").toString():sdk;
    if(root.isEmpty())root=Sdk::detect();
    auto avd=sdk.isEmpty()&&avdHome.isEmpty()?prefs.value("avd").toString():avdHome;
    path->setText(QDir::toNativeSeparators(root));avdDir->setText(QDir::toNativeSeparators(avd));
    selectPage(Sdk{root,avd}.check().isEmpty()?0:3);
    manager.configure({root,avd});
}
void MainWindow::selectPage(int index){
    pages->setCurrentIndex(index);
    if(auto* b=nav.value(index))b->setChecked(true);
}
QWidget* MainWindow::devicePage(){
    auto rootPage=new QWidget;
    auto rootLay=new QVBoxLayout(rootPage);rootLay->setContentsMargins(0,0,0,0);rootLay->setSpacing(0);
    deviceModeStack=new QStackedWidget;deviceModeStack->setObjectName("deviceModeStack");
    rootLay->addWidget(deviceModeStack,1);

    // Mode 0: Launcher / Independent Window dashboard
    auto page=new QWidget;
    refresh=button("刷新状态","refresh");
    auto v=pageLayout(page,"虚拟设备","选择或新建 Android 虚拟设备；V2.0 默认在统一窗口内直接显示画面与工具栏，也可切换独立窗口兼容模式。",refresh);
    auto hero=panel();auto h=new QHBoxLayout(hero);h->setContentsMargins(24,20,24,20);h->setSpacing(28);
    h->addWidget(new DeviceArt);
    auto info=new QVBoxLayout;info->setSpacing(12);h->addLayout(info,1);
    auto header=new QHBoxLayout;header->addWidget(label("当前设备","sub"),1);
    badge=label("","badge");header->addWidget(badge);info->addLayout(header);
    selector=new QComboBox;selector->setObjectName("avds");selector->setMinimumWidth(190);
    selector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    selector->setPlaceholderText("暂无可用设备");
    createAvdBtn=button("新建设备…","createAvd");
    auto selRow=new QHBoxLayout;selRow->setSpacing(10);selRow->addWidget(selector,1);selRow->addWidget(createAvdBtn);
    info->addLayout(selRow);
    avdSpecs=label("","muted");avdSpecs->setObjectName("avdSpecs");info->addWidget(avdSpecs);
    playNotice=label("Google Play 官方非 Root 镜像 · 内置 GMS 与 Play 商店（国内登录请于“网络仿真”页配置代理；模拟器不含硬件 Play Integrity 认证）。","muted");
    playNotice->setObjectName("playNotice");playNotice->setStyleSheet("color:#076854;font-size:12px;");playNotice->setVisible(false);
    info->addWidget(playNotice);
    connected=label("","muted");info->addWidget(connected);
    auto actions=new QHBoxLayout;launch=button("启动设备","start","primary");stop=button("停止设备","stop","stop");
    screenshot=button("截取画面","screenshot");quickRecordBtn=button("开始录屏","quickRecord");openShots=button("截图目录","openShots");
    actions->addWidget(launch);actions->addWidget(stop);actions->addWidget(screenshot);actions->addWidget(quickRecordBtn);actions->addWidget(openShots);actions->addStretch();info->addLayout(actions);
    v->addWidget(hero);

    launchGroup=panel();
    auto lStack=new QVBoxLayout(launchGroup);lStack->setContentsMargins(21,15,21,15);lStack->setSpacing(10);
    auto lHead=new QHBoxLayout;lHead->addWidget(label("高级启动配置","sub"),1);
    hostRam=label("","muted");hostRam->setObjectName("hostRam");lHead->addWidget(hostRam);
    lStack->addLayout(lHead);
    auto optRow1=new QHBoxLayout;optRow1->setSpacing(12);
    optRow1->addWidget(label("图形","muted"));
    gpuCombo=new QComboBox;gpuCombo->setObjectName("gpuCombo");
    gpuCombo->addItem("自动 (auto)","auto");
    gpuCombo->addItem("硬件 GPU (host)","host");
    gpuCombo->addItem("软件渲染 (swiftshader)","swiftshader_indirect");
    optRow1->addWidget(gpuCombo,1);
    optRow1->addWidget(label("内存","muted"));
    ramCombo=new QComboBox;ramCombo->setObjectName("ramCombo");
    ramCombo->addItem("跟随 AVD 默认",0);
    ramCombo->addItem("2048 MB",2048);
    ramCombo->addItem("3072 MB",3072);
    ramCombo->addItem("4096 MB",4096);
    optRow1->addWidget(ramCombo,1);
    optRow1->addWidget(label("CPU","muted"));
    cpuCombo=new QComboBox;cpuCombo->setObjectName("cpuCombo");
    cpuCombo->addItem("跟随 AVD 默认",0);
    cpuCombo->addItem("2 核",2);
    cpuCombo->addItem("4 核",4);
    cpuCombo->addItem("6 核",6);
    optRow1->addWidget(cpuCombo,1);
    lStack->addLayout(optRow1);
    auto optRow2=new QHBoxLayout;optRow2->setSpacing(20);
    coldBootCheck=new QCheckBox("冷启动（忽略快照）");coldBootCheck->setObjectName("coldBootCheck");
    noAudioCheck=new QCheckBox("静音启动（禁用音频）");noAudioCheck->setObjectName("noAudioCheck");
    independentWinCheck=new QCheckBox("独立窗口兼容模式（使用 Emulator 原生窗口）");independentWinCheck->setObjectName("independentWinCheck");
    optRow2->addWidget(coldBootCheck);optRow2->addWidget(noAudioCheck);optRow2->addWidget(independentWinCheck);optRow2->addStretch();
    lStack->addLayout(optRow2);
    v->addWidget(launchGroup);

    auto card=panel();auto stack=new QVBoxLayout(card);stack->setContentsMargins(21,16,21,16);
    auto line=new QHBoxLayout;line->addWidget(label("运行状态","sub"),1);
    auto more=button("查看诊断","details");line->addWidget(more);stack->addLayout(line);
    status=label("");status->setObjectName("summary");stack->addWidget(status);
    runtimeInfo=label("未运行  ·  等待启动","muted");runtimeInfo->setObjectName("runtimeInfo");stack->addWidget(runtimeInfo);
    v->addWidget(card);
    v->addWidget(label("只管理由 Joe 启动的实例。配置仅保存于当前用户，不修改原始 AVD 配置文件。","muted"));v->addStretch();
    deviceModeStack->addWidget(page);  // index 0

    // Mode 1: V2.0 Unified Window Desktop Emulator Workspace
    auto uPage=new QWidget;uPage->setObjectName("unifiedView");
    auto uLay=new QVBoxLayout(uPage);uLay->setContentsMargins(18,14,18,12);uLay->setSpacing(10);

    auto uTop=panel();
    auto uTopRow=new QHBoxLayout(uTop);uTopRow->setContentsMargins(16,10,16,10);uTopRow->setSpacing(12);
    unifiedTitle=label("统一窗口模拟器","sub");unifiedTitle->setObjectName("unifiedTitle");unifiedTitle->setWordWrap(false);
    unifiedBadge=label("","badge");unifiedBadge->setObjectName("unifiedBadge");unifiedBadge->setWordWrap(false);
    unifiedStats=label("等待画面流…","muted");unifiedStats->setObjectName("unifiedStats");unifiedStats->setWordWrap(false);
    unifiedStopBtn=button("安全停止","unifiedStop","stop");unifiedStopBtn->setMinimumHeight(32);
    uTopRow->addWidget(unifiedTitle);uTopRow->addWidget(unifiedBadge);uTopRow->addWidget(unifiedStats,1);uTopRow->addWidget(unifiedStopBtn);
    uLay->addWidget(uTop);

    auto uBody=new QHBoxLayout;uBody->setSpacing(12);
    screenCanvas=new ScreenCanvas;screenCanvas->setObjectName("screenCanvas");
    uBody->addWidget(screenCanvas,1);

    auto tb=new QFrame;tb->setObjectName("emuToolbar");tb->setFixedWidth(84);
    auto tbLay=new QVBoxLayout(tb);tbLay->setContentsMargins(6,10,6,10);tbLay->setSpacing(5);
    auto makeToolBtn=[&](const QString& text,const char* id){
        auto b=new QPushButton(text);b->setObjectName(id);b->setProperty("role","tool");
        b->setMinimumHeight(34);b->setCursor(Qt::PointingHandCursor);
        tbLay->addWidget(b);
        return b;
    };
    tbBack=makeToolBtn("◀ 返回","tbBack");
    tbHome=makeToolBtn("● 主页","tbHome");
    tbRecents=makeToolBtn("▣ 多任务","tbRecents");
    tbRotate=makeToolBtn("↻ 旋转","tbRotate");
    tbVolUp=makeToolBtn("🔊 音量+","tbVolUp");
    tbVolDown=makeToolBtn("🔉 音量-","tbVolDown");
    tbShot=makeToolBtn("📷 截图","tbShot");
    tbRecord=makeToolBtn("⏺ 录屏","tbRecord");
    auto tbApps=makeToolBtn("⊞ 应用","tbApps");
    auto tbGps=makeToolBtn("📍 定位","tbGps");
    auto tbNet=makeToolBtn("📶 网络","tbNet");
    auto tbShare=makeToolBtn("⇄ 互通","tbShare");
    tbLay->addStretch();
    uBody->addWidget(tb);
    uLay->addLayout(uBody,1);

    unifiedStatus=label("左键点击/拖动触控 · 滚轮滑动 · Ctrl+滚轮双指缩放 · 右键/Esc 返回 · Home 主页","muted");
    unifiedStatus->setObjectName("unifiedStatus");
    uLay->addWidget(unifiedStatus);
    deviceModeStack->addWidget(uPage);  // index 1

    connect(selector,&QComboBox::currentTextChanged,this,[this]{syncAvdSpecs();});
    connect(createAvdBtn,&QPushButton::clicked,this,&MainWindow::showCreateAvdDialog);
    connect(gpuCombo,&QComboBox::currentIndexChanged,this,[this]{applyLaunchOptionsFromUi();});
    connect(ramCombo,&QComboBox::currentIndexChanged,this,[this]{applyLaunchOptionsFromUi();});
    connect(cpuCombo,&QComboBox::currentIndexChanged,this,[this]{applyLaunchOptionsFromUi();});
    connect(coldBootCheck,&QCheckBox::toggled,this,[this]{applyLaunchOptionsFromUi();});
    connect(noAudioCheck,&QCheckBox::toggled,this,[this]{applyLaunchOptionsFromUi();});
    connect(independentWinCheck,&QCheckBox::toggled,this,[this]{applyLaunchOptionsFromUi();});
    connect(more,&QPushButton::clicked,this,[this]{selectPage(2);});
    connect(refresh,&QPushButton::clicked,this,[this]{persist=false;manager.inspect();});
    connect(launch,&QPushButton::clicked,this,[this]{
        auto name=selector->currentText();
        auto prof=manager.avdProfile(name);
        if(screenCanvas){
            screenCanvas->clearFrame();
            if(prof.valid&&prof.width>0&&prof.height>0)screenCanvas->setDeviceNaturalSize(prof.width,prof.height);
            screenCanvas->setPlaceholderText(QStringLiteral("正在启动 %1 并建立统一画面通道…").arg(name));
        }
        manager.start(name);
    });
    connect(stop,&QPushButton::clicked,&manager,&Manager::stop);
    connect(unifiedStopBtn,&QPushButton::clicked,&manager,&Manager::stop);
    connect(screenshot,&QPushButton::clicked,this,&MainWindow::takeScreenshot);
    connect(quickRecordBtn,&QPushButton::clicked,this,[this]{
        if(manager.recording())manager.stopRecording();
        else manager.startRecording();
    });
    connect(openShots,&QPushButton::clicked,this,[this]{
        if(!manager.lastScreenshot.isEmpty()){
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(manager.lastScreenshot).absolutePath()));
        }
    });

    // Unified canvas & toolbar wiring
    connect(screenCanvas,&ScreenCanvas::touchRequested,&manager,&Manager::sendTouch);
    connect(screenCanvas,&ScreenCanvas::systemKeyRequested,&manager,&Manager::sendSystemKey);
    connect(screenCanvas,&ScreenCanvas::keyEventRequested,&manager,&Manager::sendKeyCode);
    connect(screenCanvas,&ScreenCanvas::textInputRequested,&manager,&Manager::sendTextInput);
    connect(screenCanvas,&ScreenCanvas::statsUpdated,this,&MainWindow::syncUnifiedStats);
    connect(tbBack,&QPushButton::clicked,this,[this]{manager.sendSystemKey(QStringLiteral("GoBack"));});
    connect(tbHome,&QPushButton::clicked,this,[this]{manager.sendSystemKey(QStringLiteral("GoHome"));});
    connect(tbRecents,&QPushButton::clicked,this,[this]{manager.sendSystemKey(QStringLiteral("AppSwitch"));});
    connect(tbRotate,&QPushButton::clicked,&manager,&Manager::toggleScreenRotation);
    connect(tbVolUp,&QPushButton::clicked,this,[this]{manager.sendVolumeKey(true);});
    connect(tbVolDown,&QPushButton::clicked,this,[this]{manager.sendVolumeKey(false);});
    connect(tbShot,&QPushButton::clicked,this,&MainWindow::takeScreenshot);
    connect(tbRecord,&QPushButton::clicked,this,[this]{
        if(manager.recording())manager.stopRecording();
        else manager.startRecording();
    });
    connect(tbApps,&QPushButton::clicked,this,[this]{selectPage(1);});
    connect(tbGps,&QPushButton::clicked,this,[this]{selectPage(5);});
    connect(tbNet,&QPushButton::clicked,this,[this]{selectPage(6);});
    connect(tbShare,&QPushButton::clicked,this,[this]{selectPage(4);});
    return rootPage;
}
QWidget* MainWindow::appsPage(){
    auto page=new QWidget;
    install=button("安装 APK","install","primary");
    auto v=pageLayout(page,"应用桌面","展示已安装第三方应用的真实图标与名称（可点击或双击启动，拖入单个 .apk 即可安装，默认拒绝覆盖）。",install);
    appStatus=label("");appStatus->setObjectName("installStatus");v->addWidget(appStatus);
    auto line=new QHBoxLayout;
    count=label("第三方应用","sub");line->addWidget(count);
    filter=new QLineEdit;filter->setObjectName("appFilter");filter->setPlaceholderText("按应用名或包名搜索");filter->setClearButtonEnabled(true);line->addWidget(filter,1);
    viewToggle=button("列表视图","viewToggle");
    launchAppBtn=button("启动应用","launchApp");
    appDetailBtn=button("详情","appDetail");
    uninstallAppBtn=button("卸载应用","uninstallApp","stop");
    reload=button("刷新","reload");
    line->addWidget(viewToggle);line->addWidget(launchAppBtn);line->addWidget(appDetailBtn);line->addWidget(uninstallAppBtn);line->addWidget(reload);v->addLayout(line);
    packageList=new QListWidget;packageList->setObjectName("packages");
    packageList->setContextMenuPolicy(Qt::CustomContextMenu);
    applyViewMode();
    v->addWidget(packageList,1);
    connect(filter,&QLineEdit::textChanged,this,[this]{applyPackageFilter();});
    connect(viewToggle,&QPushButton::clicked,this,[this]{
        gridView=!gridView;
        applyViewMode();
        rebuildPackageList();
    });
    connect(packageList,&QListWidget::currentItemChanged,this,[this]{updateAppButtons();});
    connect(packageList,&QListWidget::itemSelectionChanged,this,[this]{updateAppButtons();});
    connect(packageList,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item){
        if(!item||!manager.canInstall())return;
        auto pkg=item->data(Qt::UserRole).toString();
        if(!pkg.isEmpty()){
            manager.launchApp(pkg);
            if(manager.unifiedSession())selectPage(0);
        }
    });
    connect(packageList,&QListWidget::customContextMenuRequested,this,[this](const QPoint& pos){
        auto* item=packageList->itemAt(pos);
        if(!item||!manager.canInstall())return;
        packageList->setCurrentItem(item);
        QMenu menu(this);
        auto* aLaunch=menu.addAction("启动应用");
        auto* aDetail=menu.addAction("查看应用详情");
        menu.addSeparator();
        auto* aUninst=menu.addAction("卸载应用");
        auto* chosen=menu.exec(packageList->viewport()->mapToGlobal(pos));
        if(chosen==aLaunch){
            manager.launchApp(selectedPackage());
            if(manager.unifiedSession())selectPage(0);
        }
        else if(chosen==aDetail)showSelectedAppDetails();
        else if(chosen==aUninst)confirmAndUninstallSelected();
    });
    connect(install,&QPushButton::clicked,this,&MainWindow::chooseApk);
    connect(launchAppBtn,&QPushButton::clicked,this,[this]{
        auto pkg=selectedPackage();
        if(!pkg.isEmpty()){
            manager.launchApp(pkg);
            if(manager.unifiedSession())selectPage(0);
        }
    });
    connect(appDetailBtn,&QPushButton::clicked,this,&MainWindow::showSelectedAppDetails);
    connect(uninstallAppBtn,&QPushButton::clicked,this,&MainWindow::confirmAndUninstallSelected);
    connect(reload,&QPushButton::clicked,&manager,&Manager::refreshApps);
    return page;
}
QWidget* MainWindow::interopPage(){
    auto page=new QWidget;
    auto v=pageLayout(page,"互通工具","支持文件快传、可控双向同步共享目录、基于官方 gRPC 的双向剪贴板及原生 H.264 MP4 录屏。");

    // 1. 双向剪贴板卡片
    auto clipCard=panel();
    auto cLayout=new QVBoxLayout(clipCard);cLayout->setContentsMargins(20,16,20,16);cLayout->setSpacing(10);
    auto cRow=new QHBoxLayout;
    cRow->addWidget(label("双向剪贴板（官方 gRPC）","sub"),1);
    clipSyncCheck=new QCheckBox("自动双向同步");clipSyncCheck->setObjectName("clipSyncCheck");
    pushClipBtn=button("发送本机剪贴板","pushClip");
    cRow->addWidget(clipSyncCheck);cRow->addWidget(pushClipBtn);
    cLayout->addLayout(cRow);
    clipStatus=label("未连接 · 启动模拟器后自动建立 gRPC 剪贴板通道","muted");clipStatus->setObjectName("clipStatus");
    cLayout->addWidget(clipStatus);
    v->addWidget(clipCard);

    // 2. MP4 录屏卡片
    auto recCard=panel();
    auto rLayout=new QVBoxLayout(recCard);rLayout->setContentsMargins(20,16,20,16);rLayout->setSpacing(10);
    auto rRow=new QHBoxLayout;
    rRow->addWidget(label("MP4 录屏（原生 H.264，单段上限 180 秒）","sub"),1);
    recordBtn=button("开始录屏","recordBtn","primary");
    openVideosBtn=button("视频目录","openVideos");
    rRow->addWidget(recordBtn);rRow->addWidget(openVideosBtn);
    rLayout->addLayout(rRow);
    recordStatus=label("未录制 · 停止后自动拉回至本机“视频\\JoeAndroidEmulator”目录","muted");recordStatus->setObjectName("recordStatus");
    rLayout->addWidget(recordStatus);
    v->addWidget(recCard);

    // 3. 文件互传与可控双向同步共享目录卡片
    auto shareCard=panel();
    auto sLayout=new QVBoxLayout(shareCard);sLayout->setContentsMargins(20,16,20,16);sLayout->setSpacing(10);
    auto sHead=new QHBoxLayout;
    sHead->addWidget(label("文件快传与双向同步共享目录","sub"),1);
    sendFileBtn=button("发送单个文件到设备","sendFile");
    sHead->addWidget(sendFileBtn);
    sLayout->addLayout(sHead);
    auto pRow=new QHBoxLayout;
    sharePathEdit=new QLineEdit;sharePathEdit->setObjectName("sharePathEdit");
    sharePathEdit->setPlaceholderText("选择本机共享目录，与设备 /sdcard/Download/JoeShared 同步");
    auto browseShare=button("浏览…","browseShare");
    pRow->addWidget(sharePathEdit,1);pRow->addWidget(browseShare);
    sLayout->addLayout(pRow);
    auto sCtrl=new QHBoxLayout;
    shareSyncCheck=new QCheckBox("开启自动双向同步（冲突保留副本，不改内核）");shareSyncCheck->setObjectName("shareSyncCheck");
    syncShareBtn=button("立即双向同步","syncShare");
    openShareBtn=button("打开共享目录","openShare");
    sCtrl->addWidget(shareSyncCheck,1);sCtrl->addWidget(syncShareBtn);sCtrl->addWidget(openShareBtn);
    sLayout->addLayout(sCtrl);
    shareStatus=label("拖入非 .apk 文件到主窗口也可直接快传至设备共享目录。","muted");shareStatus->setObjectName("shareStatus");
    sLayout->addWidget(shareStatus);
    v->addWidget(shareCard);
    v->addStretch();

    connect(clipSyncCheck,&QCheckBox::toggled,this,[this](bool on){
        prefs.setValue("interop/clipSync",on);prefs.sync();
        manager.setClipboardSyncEnabled(on);
    });
    connect(pushClipBtn,&QPushButton::clicked,this,[this]{
        if(auto* cb=QApplication::clipboard()){
            auto t=cb->text();
            if(t.isEmpty()){clipStatus->setText("当前 Windows 剪贴板为空。");return;}
            manager.pushClipboardText(t,true);
        }
    });
    connect(recordBtn,&QPushButton::clicked,this,[this]{
        if(manager.recording())manager.stopRecording();
        else manager.startRecording();
    });
    connect(openVideosBtn,&QPushButton::clicked,this,[this]{
        if(!manager.lastRecording.isEmpty()){
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(manager.lastRecording).absolutePath()));
        }
    });
    connect(sendFileBtn,&QPushButton::clicked,this,[this]{
        if(!manager.canInstall())return;
        auto initial=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        auto file=QFileDialog::getOpenFileName(this,"选择要发送到模拟器的文件",initial,"所有文件 (*.*)",nullptr,QFileDialog::DontUseNativeDialog);
        if(!file.isEmpty())manager.pushFileToDevice(file);
    });
    connect(browseShare,&QPushButton::clicked,this,[this]{
        auto choice=QFileDialog::getExistingDirectory(this,"选择本机共享目录",sharePathEdit->text());
        if(!choice.isEmpty()){
            sharePathEdit->setText(QDir::toNativeSeparators(choice));
            prefs.setValue("interop/shareDir",cleanPath(choice));prefs.sync();
            manager.setSharedFolder(choice);
        }
    });
    connect(sharePathEdit,&QLineEdit::editingFinished,this,[this]{
        auto p=cleanPath(sharePathEdit->text());
        if(!p.isEmpty()){
            prefs.setValue("interop/shareDir",p);prefs.sync();
            manager.setSharedFolder(p);
        }
    });
    connect(shareSyncCheck,&QCheckBox::toggled,this,[this](bool on){
        prefs.setValue("interop/shareSync",on);prefs.sync();
        manager.setSharedSyncEnabled(on);
    });
    connect(syncShareBtn,&QPushButton::clicked,&manager,&Manager::syncSharedFolderNow);
    connect(openShareBtn,&QPushButton::clicked,this,[this]{
        auto dir=manager.sharedFolder();
        if(!dir.isEmpty()){
            QDir().mkpath(dir);
            QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
        }
    });
    return page;
}
QWidget* MainWindow::locationPage(){
    auto page=new QWidget;
    auto v=pageLayout(page,"虚拟定位","支持手动输入经纬度、轻量级地图选点（离线网格回退）与 GPX / KML 动态路线模拟。");

    auto coordCard=panel();
    auto cLayout=new QVBoxLayout(coordCard);cLayout->setContentsMargins(18,14,18,14);cLayout->setSpacing(10);
    auto row1=new QHBoxLayout;row1->setSpacing(10);
    row1->addWidget(label("纬度","muted"));
    latEdit=new QLineEdit("31.230400");latEdit->setObjectName("latEdit");latEdit->setMaximumWidth(130);
    row1->addWidget(latEdit);
    row1->addWidget(label("经度","muted"));
    lonEdit=new QLineEdit("121.473700");lonEdit->setObjectName("lonEdit");lonEdit->setMaximumWidth(135);
    row1->addWidget(lonEdit);
    row1->addWidget(label("海拔(m)","muted"));
    altEdit=new QLineEdit("12.0");altEdit->setObjectName("altEdit");altEdit->setMaximumWidth(75);
    row1->addWidget(altEdit);
    cityCombo=new QComboBox;cityCombo->setObjectName("cityCombo");
    cityCombo->addItem("常用城市预设…","");
    cityCombo->addItem("上海 · 外滩","31.239700,121.490600");
    cityCombo->addItem("北京 · 天安门","39.908700,116.397500");
    cityCombo->addItem("深圳 · 市民中心","22.543100,114.057900");
    cityCombo->addItem("东京 · 东京塔","35.658600,139.745400");
    cityCombo->addItem("旧金山 · 金门大桥","37.819900,-122.478300");
    cityCombo->addItem("伦敦 · 大本钟","51.500700,-0.124600");
    row1->addWidget(cityCombo,1);
    applyGpsBtn=button("应用定位","applyGps","primary");
    row1->addWidget(applyGpsBtn);
    cLayout->addLayout(row1);

    auto row2=new QHBoxLayout;row2->setSpacing(12);
    gcj02Check=new QCheckBox("输入为火星坐标 (GCJ-02)，发送前自动转 WGS-84");gcj02Check->setObjectName("gcj02Check");
    auto zoomInBtn=button("放大 +","mapZoomIn");zoomInBtn->setMinimumHeight(30);
    auto zoomOutBtn=button("缩小 -","mapZoomOut");zoomOutBtn->setMinimumHeight(30);
    row2->addWidget(gcj02Check,1);row2->addWidget(zoomOutBtn);row2->addWidget(zoomInBtn);
    cLayout->addLayout(row2);
    v->addWidget(coordCard);

    mapWidget=new MapWidget;mapWidget->setObjectName("mapWidget");
    mapWidget->setMarker(31.2304,121.4737,true);
    v->addWidget(mapWidget,1);

    auto routeCard=panel();
    auto rLayout=new QVBoxLayout(routeCard);rLayout->setContentsMargins(18,12,18,12);rLayout->setSpacing(8);
    auto rRow=new QHBoxLayout;rRow->setSpacing(10);
    importRouteBtn=button("导入 GPX / KML","importRoute");
    routeSpeedCombo=new QComboBox;routeSpeedCombo->setObjectName("routeSpeedCombo");
    routeSpeedCombo->addItem("步行 (1.4 m/s)",1.4);
    routeSpeedCombo->addItem("骑行 (5.0 m/s)",5.0);
    routeSpeedCombo->addItem("驾车 (15.0 m/s)",15.0);
    routeSpeedCombo->addItem("高速 (30.0 m/s)",30.0);
    routeSpeedCombo->setCurrentIndex(2);
    routeLoopCheck=new QCheckBox("循环播放");routeLoopCheck->setObjectName("routeLoopCheck");
    playRouteBtn=button("开始路线模拟","playRoute","primary");
    stopRouteBtn=button("停止路线","stopRoute","stop");
    rRow->addWidget(importRouteBtn);rRow->addWidget(routeSpeedCombo);rRow->addWidget(routeLoopCheck);
    rRow->addStretch();rRow->addWidget(playRouteBtn);rRow->addWidget(stopRouteBtn);
    rLayout->addLayout(rRow);
    routeInfo=label("尚未导入轨迹文件（支持标准 GPX / KML，也可直接拖入主窗口）","muted");routeInfo->setObjectName("routeInfo");
    rLayout->addWidget(routeInfo);
    gpsStatus=label("设备就绪后即可通过 gRPC（含防回滚锁）或控制台注入实时定位。","muted");gpsStatus->setObjectName("gpsStatus");
    rLayout->addWidget(gpsStatus);
    v->addWidget(routeCard);

    connect(cityCombo,&QComboBox::currentIndexChanged,this,[this]{
        auto data=cityCombo->currentData().toString();
        if(data.isEmpty())return;
        auto parts=data.split(',');
        if(parts.size()==2){
            gcj02Check->setChecked(false);
            latEdit->setText(parts[0]);
            lonEdit->setText(parts[1]);
            mapWidget->setMarker(parts[0].toDouble(),parts[1].toDouble(),true);
        }
    });
    connect(mapWidget,&MapWidget::pointPicked,this,[this](double lat,double lon){
        gcj02Check->setChecked(false);
        latEdit->setText(QString::number(lat,'f',6));
        lonEdit->setText(QString::number(lon,'f',6));
    });
    connect(zoomInBtn,&QPushButton::clicked,this,[this]{mapWidget->setZoom(mapWidget->zoom()+1);});
    connect(zoomOutBtn,&QPushButton::clicked,this,[this]{mapWidget->setZoom(mapWidget->zoom()-1);});
    connect(applyGpsBtn,&QPushButton::clicked,this,[this]{
        bool okLat=false,okLon=false;
        double lat=latEdit->text().trimmed().toDouble(&okLat);
        double lon=lonEdit->text().trimmed().toDouble(&okLon);
        double alt=altEdit->text().trimmed().toDouble();
        if(!okLat||!okLon||!isValidCoord(lat,lon)){
            gpsStatus->setText("请输入有效经纬度（纬度 -90~90，经度 -180~180）。");
            return;
        }
        if(gcj02Check->isChecked()){
            auto wgs=gcj02ToWgs84(lat,lon);
            lat=wgs.lat;lon=wgs.lon;
        }
        mapWidget->setMarker(lat,lon,true);
        manager.setStaticLocation(lat,lon,std::isfinite(alt)?alt:0.0);
    });
    connect(importRouteBtn,&QPushButton::clicked,this,[this]{
        auto initial=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        auto file=QFileDialog::getOpenFileName(this,"导入 GPX / KML 轨迹文件",initial,"轨迹文件 (*.gpx *.kml)",nullptr,QFileDialog::DontUseNativeDialog);
        if(!file.isEmpty())loadRouteFromFile(file);
    });
    connect(playRouteBtn,&QPushButton::clicked,this,[this]{
        if(!manager.routePlaying()){
            if(loadedRoute.size()<2){
                gpsStatus->setText("请先导入包含至少 2 个坐标点的 GPX 或 KML 文件。");
                return;
            }
            double speed=routeSpeedCombo->currentData().toDouble();
            manager.startRoutePlayback(loadedRoute,speed,routeLoopCheck->isChecked());
        }else if(manager.routePaused()){
            manager.resumeRoutePlayback();
        }else{
            manager.pauseRoutePlayback();
        }
    });
    connect(stopRouteBtn,&QPushButton::clicked,&manager,&Manager::stopRoutePlayback);
    return page;
}
void MainWindow::loadRouteFromFile(const QString& filePath){
    QString err;
    auto pts=loadTrackFile(filePath,&err);
    if(pts.size()<2){
        gpsStatus->setText(err.isEmpty()?QStringLiteral("轨迹点数不足（至少需要 2 个点）。"):err);
        return;
    }
    loadedRoute=std::move(pts);
    loadedRouteName=QFileInfo(filePath).fileName();
    const double meters=routeTotalMeters(loadedRoute);
    mapWidget->setRoute(loadedRoute);
    latEdit->setText(QString::number(loadedRoute.first().lat,'f',6));
    lonEdit->setText(QString::number(loadedRoute.first().lon,'f',6));
    routeInfo->setText(QStringLiteral("已加载轨迹：%1 · %2 个节点 · 全长 %3 m")
                           .arg(loadedRouteName).arg(loadedRoute.size()).arg(meters,0,'f',0));
    gpsStatus->setText("轨迹已就绪，点击“开始路线模拟”即可按设定速度移动。");
    syncUi();
}
QWidget* MainWindow::networkPage(){
    auto page=new QWidget;
    refreshNetBtn=button("刷新网络状态","refreshNet");
    auto v=pageLayout(page,"网络仿真","复用宿主机 NAT 安全上网，支持实时切换 Wi-Fi/移动数据、弱网带宽延迟仿真及 HTTP 代理设置。",refreshNetBtn);

    auto hostCard=panel();
    auto hLayout=new QVBoxLayout(hostCard);hLayout->setContentsMargins(18,14,18,14);hLayout->setSpacing(6);
    hLayout->addWidget(label("宿主机网络接入状态（只读检测）","sub"));
    hostNetInfo=label("正在读取宿主机网络状态…","muted");hostNetInfo->setObjectName("hostNetInfo");
    hLayout->addWidget(hostNetInfo);
    hLayout->addWidget(label("技术说明：引擎通过 QEMU SLIRP/NAT 透明复用宿主机 Wi-Fi/以太网与 VPN，不桥接或修改 Windows 物理网卡，避免系统断网风险。","muted"));
    v->addWidget(hostCard);

    auto swCard=panel();
    auto swLayout=new QHBoxLayout(swCard);swLayout->setContentsMargins(18,14,18,14);swLayout->setSpacing(10);
    swLayout->addWidget(label("设备无线与数据开关","sub"),1);
    wifiOnBtn=button("开启 Wi-Fi","wifiOn");
    wifiOffBtn=button("关闭 Wi-Fi","wifiOff");
    dataOnBtn=button("开启移动数据","dataOn");
    dataOffBtn=button("关闭移动数据","dataOff");
    swLayout->addWidget(wifiOnBtn);swLayout->addWidget(wifiOffBtn);swLayout->addWidget(dataOnBtn);swLayout->addWidget(dataOffBtn);
    v->addWidget(swCard);

    auto qosCard=panel();
    auto qLayout=new QVBoxLayout(qosCard);qLayout->setContentsMargins(18,14,18,14);qLayout->setSpacing(10);
    qLayout->addWidget(label("弱网带宽与延迟仿真（adb emu network）","sub"));
    auto qRow1=new QHBoxLayout;qRow1->setSpacing(10);
    qRow1->addWidget(label("带宽档位","muted"));
    netSpeedCombo=new QComboBox;netSpeedCombo->setObjectName("netSpeedCombo");
    netSpeedCombo->addItem("满速 (full)","full");
    netSpeedCombo->addItem("5G","5g");
    netSpeedCombo->addItem("LTE / 4G","lte");
    netSpeedCombo->addItem("3G (umts)","umts");
    netSpeedCombo->addItem("2.5G (edge)","edge");
    netSpeedCombo->addItem("2G (gprs)","gprs");
    netSpeedCombo->addItem("自定义 kbps","custom");
    qRow1->addWidget(netSpeedCombo,1);
    customUpEdit=new QLineEdit("512");customUpEdit->setObjectName("customUpEdit");customUpEdit->setPlaceholderText("上行 kbps");customUpEdit->setMaximumWidth(86);
    customDownEdit=new QLineEdit("1024");customDownEdit->setObjectName("customDownEdit");customDownEdit->setPlaceholderText("下行 kbps");customDownEdit->setMaximumWidth(86);
    qRow1->addWidget(label("上/下行","muted"));qRow1->addWidget(customUpEdit);qRow1->addWidget(customDownEdit);
    qLayout->addLayout(qRow1);

    auto qRow2=new QHBoxLayout;qRow2->setSpacing(10);
    qRow2->addWidget(label("延迟档位","muted"));
    netDelayCombo=new QComboBox;netDelayCombo->setObjectName("netDelayCombo");
    netDelayCombo->addItem("无延迟 (none)","none");
    netDelayCombo->addItem("3G (umts · 35~200ms)","umts");
    netDelayCombo->addItem("2.5G (edge · 80~400ms)","edge");
    netDelayCombo->addItem("2G (gprs · 150~550ms)","gprs");
    netDelayCombo->addItem("自定义 ms","custom");
    qRow2->addWidget(netDelayCombo,1);
    customDelayEdit=new QLineEdit("200");customDelayEdit->setObjectName("customDelayEdit");customDelayEdit->setPlaceholderText("ms");customDelayEdit->setMaximumWidth(86);
    applyNetBtn=button("应用弱网参数","applyNet","primary");
    resetNetBtn=button("恢复满速","resetNet");
    qRow2->addWidget(label("延迟(ms)","muted"));qRow2->addWidget(customDelayEdit);qRow2->addWidget(applyNetBtn);qRow2->addWidget(resetNetBtn);
    qLayout->addLayout(qRow2);
    v->addWidget(qosCard);

    auto proxyCard=panel();
    auto pLayout=new QVBoxLayout(proxyCard);pLayout->setContentsMargins(18,14,18,14);pLayout->setSpacing(10);
    pLayout->addWidget(label("设备全局 HTTP 代理（支持 10.0.2.2 映射宿主机本地代理）","sub"));
    auto pRow=new QHBoxLayout;pRow->setSpacing(10);
    proxyEdit=new QLineEdit;proxyEdit->setObjectName("proxyEdit");
    proxyEdit->setPlaceholderText("示例：10.0.2.2:7890（访问宿主机 127.0.0.1 代理请使用 10.0.2.2）");
    fillHostProxyBtn=button("填入宿主代理","fillHostProxy");
    applyProxyBtn=button("应用代理","applyProxy","primary");
    clearProxyBtn=button("清除代理","clearProxy");
    pRow->addWidget(proxyEdit,1);pRow->addWidget(fillHostProxyBtn);pRow->addWidget(applyProxyBtn);pRow->addWidget(clearProxyBtn);
    pLayout->addLayout(pRow);
    netStatus=label("设备就绪后可实时调整网络参数，无需重启模拟器。","muted");netStatus->setObjectName("netStatus");
    netReadout=label("当前模拟器网络读数：等待设备就绪…","muted");netReadout->setObjectName("netReadout");
    pLayout->addWidget(netStatus);pLayout->addWidget(netReadout);
    v->addWidget(proxyCard);
    v->addStretch();

    auto updateCustomEdits=[this]{
        bool customSp=netSpeedCombo->currentData().toString()==QStringLiteral("custom");
        customUpEdit->setEnabled(customSp);customDownEdit->setEnabled(customSp);
        bool customDl=netDelayCombo->currentData().toString()==QStringLiteral("custom");
        customDelayEdit->setEnabled(customDl);
    };
    updateCustomEdits();
    connect(netSpeedCombo,&QComboBox::currentIndexChanged,this,updateCustomEdits);
    connect(netDelayCombo,&QComboBox::currentIndexChanged,this,updateCustomEdits);
    connect(refreshNetBtn,&QPushButton::clicked,&manager,&Manager::refreshNetworkStatus);
    connect(wifiOnBtn,&QPushButton::clicked,this,[this]{manager.setWifiEnabled(true);});
    connect(wifiOffBtn,&QPushButton::clicked,this,[this]{manager.setWifiEnabled(false);});
    connect(dataOnBtn,&QPushButton::clicked,this,[this]{manager.setMobileDataEnabled(true);});
    connect(dataOffBtn,&QPushButton::clicked,this,[this]{manager.setMobileDataEnabled(false);});
    connect(applyNetBtn,&QPushButton::clicked,this,[this]{
        QString sp=netSpeedCombo->currentData().toString();
        if(sp==QStringLiteral("custom"))sp=customUpEdit->text().trimmed()+QStringLiteral(":")+customDownEdit->text().trimmed();
        QString dl=netDelayCombo->currentData().toString();
        if(dl==QStringLiteral("custom"))dl=customDelayEdit->text().trimmed();
        manager.applyNetworkProfile(sp,dl);
    });
    connect(resetNetBtn,&QPushButton::clicked,this,[this]{
        netSpeedCombo->setCurrentIndex(0);
        netDelayCombo->setCurrentIndex(0);
        manager.applyNetworkProfile(QStringLiteral("full"),QStringLiteral("none"));
    });
    connect(fillHostProxyBtn,&QPushButton::clicked,this,[this]{
        auto hn=readHostNetworkInfo();
        auto mapped=mapHostProxyForEmulator(QString::fromStdWString(hn.proxyServer));
        if(!mapped.isEmpty()){
            proxyEdit->setText(mapped);
            netStatus->setText(QStringLiteral("已映射宿主机代理为 %1，点击“应用代理”生效。").arg(mapped));
        }else{
            proxyEdit->setText(QStringLiteral("10.0.2.2:7890"));
            netStatus->setText("当前 Windows 未启用系统代理，已填入默认模板 10.0.2.2:7890（请按实际端口修改）。");
        }
    });
    connect(applyProxyBtn,&QPushButton::clicked,this,[this]{manager.applyHttpProxy(proxyEdit->text());});
    connect(clearProxyBtn,&QPushButton::clicked,&manager,&Manager::clearHttpProxy);
    return page;
}
QWidget* MainWindow::diagnosticsPage(){
    auto page=new QWidget;
    auto v=pageLayout(page,"运行诊断","查看工具版本、加速状态和本次会话的设备事件。");
    auto card=panel();auto layout=new QVBoxLayout(card);layout->setContentsMargins(20,18,20,18);
    checks=label("");checks->setTextInteractionFlags(Qt::TextSelectableByMouse);layout->addWidget(checks);v->addWidget(card);
    auto line=new QHBoxLayout;
    line->addWidget(label("最近事件","sub"),1);
    logButton=button("查看引擎日志","engineLog");line->addWidget(logButton);
    v->addLayout(line);
    logs=new QPlainTextEdit;logs->setReadOnly(true);logs->setMaximumBlockCount(300);logs->setObjectName("logs");
    v->addWidget(logs,1);
    connect(logButton,&QPushButton::clicked,this,[this]{
        QFile f(manager.engineLog);
        if(!f.open(QIODevice::ReadOnly)){log("日志文件暂时无法打开。");return;}
        f.seek(std::max<qint64>(0,f.size()-16000));
        QDialog dialog(this);dialog.setWindowTitle("本地引擎日志 · 最近 16 KB");dialog.resize(780,460);
        auto box=new QVBoxLayout(&dialog);auto output=new QPlainTextEdit;output->setReadOnly(true);
        output->setPlainText(QString::fromUtf8(f.readAll()));box->addWidget(output);dialog.exec();
    });
    return page;
}
QWidget* MainWindow::settingsPage(){
    auto page=new QWidget;
    auto v=pageLayout(page,"环境设置","指定本机的 Android SDK。配置只保存在当前用户下。");
    editGroup=panel();auto layout=new QVBoxLayout(editGroup);layout->setContentsMargins(22,22,22,22);layout->setSpacing(12);
    auto field=[&](const QString& title,const QString& placeholder,const char* id){
        layout->addWidget(label(title,"sub"));
        auto line=new QHBoxLayout;auto edit=new QLineEdit;edit->setObjectName(id);edit->setPlaceholderText(placeholder);
        auto browse=button("浏览…","browse");line->addWidget(edit,1);line->addWidget(browse);layout->addLayout(line);
        connect(browse,&QPushButton::clicked,this,[this,edit,title]{
            auto choice=QFileDialog::getExistingDirectory(this,title,edit->text());
            if(!choice.isEmpty())edit->setText(QDir::toNativeSeparators(choice));
        });
        return edit;
    };
    path=field("Android SDK 根目录","需包含 emulator 和 platform-tools","sdkPath");
    avdDir=field("AVD 目录（可选）","留空使用系统默认目录","avdPath");
    auto line=new QHBoxLayout;save=button("验证并保存","save","primary");line->addWidget(save);
    auto detect=button("自动检测","detect");line->addWidget(detect);line->addStretch();layout->addLayout(line);
    v->addWidget(editGroup);
    configInfo=label("");v->addWidget(configInfo);
    v->addWidget(label("运行中不能切换 SDK。Joe 不会自动下载引擎、修改虚拟化选项或结束其他 ADB 服务。","muted"));
    v->addStretch();
    connect(save,&QPushButton::clicked,this,[this]{
        persist=true;manager.configure({path->text(),avdDir->text()});
    });
    connect(detect,&QPushButton::clicked,this,[this]{
        auto found=Sdk::detect();
        if(found.isEmpty())configInfo->setText("未找到唯一可用的 SDK，请手动选择根目录。");
        else {path->setText(QDir::toNativeSeparators(found));configInfo->setText("已找到 SDK，点击“验证并保存”以使用。");}
    });
    return page;
}
void MainWindow::log(const QString& line){
    auto display=line;
    display.replace(QDir::toNativeSeparators(QDir::homePath()),"%USERPROFILE%",Qt::CaseInsensitive);
    display.replace(QDir::homePath(),"%USERPROFILE%",Qt::CaseInsensitive);
    logs->appendPlainText(QTime::currentTime().toString("HH:mm:ss")+"   "+display.left(600));
}
void MainWindow::loadInteropOptions(){
    bool clipOn=prefs.value("interop/clipSync",true).toBool();
    clipSyncCheck->setChecked(clipOn);
    manager.setClipboardSyncEnabled(clipOn);

    QString defaultShare=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)+QStringLiteral("/JoeShared");
    QString shareDir=cleanPath(prefs.value("interop/shareDir",defaultShare).toString());
    if(shareDir.isEmpty())shareDir=cleanPath(defaultShare);
    sharePathEdit->setText(QDir::toNativeSeparators(shareDir));
    manager.setSharedFolder(shareDir);

    bool shareOn=prefs.value("interop/shareSync",false).toBool();
    shareSyncCheck->setChecked(shareOn);
    manager.setSharedSyncEnabled(shareOn);
}
void MainWindow::loadLaunchOptions(){
    loadingLaunchOpts=true;
    LaunchOptions opt;
    opt.gpuMode=prefs.value("launch/gpu","auto").toString();
    opt.memoryMb=prefs.value("launch/memoryMb",0).toInt();
    opt.cores=prefs.value("launch/cores",0).toInt();
    opt.coldBoot=prefs.value("launch/coldBoot",false).toBool();
    opt.noAudio=prefs.value("launch/noAudio",false).toBool();
    opt.unifiedWindow=prefs.value("launch/unifiedWindow",true).toBool();
    opt=normalizeLaunchOptions(opt);

    if(int idx=gpuCombo->findData(opt.gpuMode);idx>=0)gpuCombo->setCurrentIndex(idx);
    if(int idx=ramCombo->findData(opt.memoryMb);idx>=0)ramCombo->setCurrentIndex(idx);
    if(int idx=cpuCombo->findData(opt.cores);idx>=0)cpuCombo->setCurrentIndex(idx);
    coldBootCheck->setChecked(opt.coldBoot);
    noAudioCheck->setChecked(opt.noAudio);
    if(independentWinCheck)independentWinCheck->setChecked(!opt.unifiedWindow);
    loadingLaunchOpts=false;
    manager.setLaunchOptions(opt);
}
void MainWindow::applyLaunchOptionsFromUi(){
    if(loadingLaunchOpts||manager.running()||manager.working())return;
    LaunchOptions opt;
    opt.gpuMode=gpuCombo->currentData().toString();
    opt.memoryMb=ramCombo->currentData().toInt();
    opt.cores=cpuCombo->currentData().toInt();
    opt.coldBoot=coldBootCheck->isChecked();
    opt.noAudio=noAudioCheck->isChecked();
    opt.unifiedWindow=independentWinCheck?!independentWinCheck->isChecked():true;
    opt=normalizeLaunchOptions(opt);
    prefs.setValue("launch/gpu",opt.gpuMode);
    prefs.setValue("launch/memoryMb",opt.memoryMb);
    prefs.setValue("launch/cores",opt.cores);
    prefs.setValue("launch/coldBoot",opt.coldBoot);
    prefs.setValue("launch/noAudio",opt.noAudio);
    prefs.setValue("launch/unifiedWindow",opt.unifiedWindow);
    prefs.sync();
    manager.setLaunchOptions(opt);
}
void MainWindow::syncAvdSpecs(){
    if(!avdSpecs)return;
    auto name=selector?selector->currentText():QString{};
    if(name.isEmpty()){
        avdSpecs->setText("尚未选择虚拟设备");
        if(playNotice)playNotice->setVisible(false);
    }else{
        auto prof=manager.avdProfile(name);
        avdSpecs->setText(prof.summaryText());
        if(playNotice)playNotice->setVisible(prof.valid&&prof.playStore);
    }
}
void MainWindow::showCreateAvdDialog(){
    if(manager.running()||manager.working())return;
    if(manager.systemImages.isEmpty()){
        QMessageBox::information(this,"新建虚拟设备","当前 Android SDK 的 system-images 目录下未发现可用系统镜像。\n请先在本地 SDK 目录准备官方系统镜像后再创建设备。");
        return;
    }
    QDialog dlg(this);
    dlg.setObjectName("createAvdDialog");
    dlg.setWindowTitle("新建独立虚拟设备（不覆盖已有 AVD）");
    dlg.resize(540,370);
    auto v=new QVBoxLayout(&dlg);v->setContentsMargins(20,18,20,18);v->setSpacing(12);
    v->addWidget(label("选择已安装的官方系统镜像并创建新的独立 AVD，绝不覆盖或修改已有设备。","muted"));

    auto form=new QFormLayout;form->setSpacing(10);
    auto imgCombo=new QComboBox;imgCombo->setObjectName("newAvdImage");
    for(int i=0;i<manager.systemImages.size();++i){
        imgCombo->addItem(manager.systemImages[i].displayName(),i);
    }
    auto nameEdit=new QLineEdit;nameEdit->setObjectName("newAvdName");
    auto suggestName=[&](int idx){
        if(idx<0||idx>=manager.systemImages.size())return;
        const auto& im=manager.systemImages[idx];
        QString api=im.target;
        if(api.startsWith("android-"))api="API_"+api.mid(8);
        QString base=im.playStore?("Joe_Play_"+api):("Joe_"+api);
        QString cand=base;
        for(int n=2;manager.avds.contains(cand)&&n<50;++n)cand=QStringLiteral("%1_%2").arg(base).arg(n);
        nameEdit->setText(cand);
    };
    suggestName(0);
    auto ramBox=new QComboBox;ramBox->setObjectName("newAvdRam");
    ramBox->addItem("3072 MB（Google Play / 16GB 宿主机推荐）",3072);
    ramBox->addItem("2048 MB（轻量 AOSP 推荐）",2048);
    ramBox->addItem("4096 MB（高性能）",4096);
    auto cpuBox=new QComboBox;cpuBox->setObjectName("newAvdCores");
    cpuBox->addItem("4 核（推荐）",4);
    cpuBox->addItem("2 核",2);
    cpuBox->addItem("6 核",6);
    connect(imgCombo,&QComboBox::currentIndexChanged,&dlg,[&](int idx){
        suggestName(idx);
        if(idx>=0&&idx<manager.systemImages.size()){
            ramBox->setCurrentIndex(manager.systemImages[idx].playStore?0:1);
        }
    });
    if(!manager.systemImages.isEmpty()&&!manager.systemImages.first().playStore)ramBox->setCurrentIndex(1);

    form->addRow("系统镜像",imgCombo);
    form->addRow("设备名称",nameEdit);
    form->addRow("内存上限",ramBox);
    form->addRow("CPU 核数",cpuBox);
    v->addLayout(form);

    auto note=label("提示：Google Play 镜像为官方非 Root user 构建，支持登录 Google 账号与安装 Play 商店应用；受官方模拟器硬件限制，无法通过设备级 Play Integrity 强完整性认证。","muted");
    v->addWidget(note);
    auto errLabel=label("","muted");errLabel->setObjectName("newAvdError");errLabel->setStyleSheet("color:#9E3737;");
    v->addWidget(errLabel);
    v->addStretch();

    auto btns=new QHBoxLayout;btns->addStretch();
    auto cancelBtn=button("取消","cancelCreateAvd");
    auto okBtn=button("创建设备","confirmCreateAvd","primary");
    btns->addWidget(cancelBtn);btns->addWidget(okBtn);
    v->addLayout(btns);

    connect(cancelBtn,&QPushButton::clicked,&dlg,&QDialog::reject);
    connect(okBtn,&QPushButton::clicked,&dlg,[&]{
        int idx=imgCombo->currentData().toInt();
        if(idx<0||idx>=manager.systemImages.size())return;
        CreateAvdSpec spec;
        spec.name=nameEdit->text().trimmed();
        spec.image=manager.systemImages[idx];
        spec.ramMb=ramBox->currentData().toInt();
        spec.cores=cpuBox->currentData().toInt();
        auto err=manager.createAvd(spec);
        if(!err.isEmpty()){
            errLabel->setText(err);
        }else{
            dlg.accept();
        }
    });
    dlg.exec();
}
void MainWindow::applyViewMode(){
    if(!packageList)return;
    if(gridView){
        packageList->setViewMode(QListView::IconMode);
        packageList->setResizeMode(QListView::Adjust);
        packageList->setMovement(QListView::Static);
        packageList->setFlow(QListView::LeftToRight);
        packageList->setWrapping(true);
        packageList->setWordWrap(true);
        packageList->setIconSize({54,54});
        packageList->setGridSize({124,112});
        packageList->setSpacing(10);
        if(viewToggle)viewToggle->setText("列表视图");
    }else{
        packageList->setViewMode(QListView::ListMode);
        packageList->setResizeMode(QListView::Adjust);
        packageList->setMovement(QListView::Static);
        packageList->setWrapping(false);
        packageList->setWordWrap(false);
        packageList->setIconSize({32,32});
        packageList->setGridSize({});
        packageList->setSpacing(2);
        if(viewToggle)viewToggle->setText("图标网格");
    }
}
void MainWindow::rebuildPackageList(){
    if(!packageList)return;
    auto prevPkg=selectedPackage();
    packageList->clear();
    for(const auto& entry:manager.appEntries){
        auto title=gridView?entry.displayName()
                           :QStringLiteral("%1   (%2)").arg(entry.displayName(),entry.packageName);
        auto* item=new QListWidgetItem(makeRoundedAppIcon(entry),title,packageList);
        item->setData(Qt::UserRole,entry.packageName);
        item->setData(Qt::UserRole+1,entry.displayName());
        item->setData(Qt::UserRole+2,entry.versionName);
        item->setData(Qt::UserRole+3,entry.versionCode);
        item->setData(Qt::UserRole+4,entry.apkPath);
        item->setData(Qt::UserRole+5,!entry.iconPath.isEmpty());
        if(gridView)item->setTextAlignment(Qt::AlignHCenter|Qt::AlignTop);
        QString ver=entry.versionName.isEmpty()?QStringLiteral("未知")
                    :QStringLiteral("%1 (%2)").arg(entry.versionName).arg(entry.versionCode);
        item->setToolTip(QStringLiteral("应用名称：%1\n包名：%2\n版本：%3")
                             .arg(entry.displayName(),entry.packageName,ver));
        if(!prevPkg.isEmpty()&&entry.packageName==prevPkg){
            packageList->setCurrentItem(item);
            item->setSelected(true);
        }
    }
    applyPackageFilter();
    updateAppButtons();
}
void MainWindow::applyPackageFilter(){
    if(!packageList||!filter)return;
    auto needle=filter->text().trimmed();
    for(int i=0;i<packageList->count();++i){
        auto* item=packageList->item(i);
        auto pkg=item->data(Qt::UserRole).toString();
        auto name=item->data(Qt::UserRole+1).toString();
        bool match=needle.isEmpty()||name.contains(needle,Qt::CaseInsensitive)||pkg.contains(needle,Qt::CaseInsensitive);
        item->setHidden(!match);
    }
}
void MainWindow::syncUi(){
    const auto& s=manager.session();
    auto state=phaseName(s.phase);
    badge->setText(state);
    badge->setStyleSheet(manager.lastError.isEmpty()?"":"QLabel#badge {background:#FDEEE1;color:#9D5019;}");
    sideStatus->setText("  ●  "+state);
    QStringList items;
    for(int i=0;i<selector->count();++i)items<<selector->itemText(i);
    if(items!=manager.avds){
        auto old=selector->currentText();
        selector->clear();selector->addItems(manager.avds);
        if(selector->count())selector->setCurrentIndex(std::max(0,selector->findText(old)));
    }
    syncAvdSpecs();
    auto hm=hostMemory();
    if(hm.valid&&hostRam){
        double availGb=static_cast<double>(hm.availableMB)/1024.0;
        double totalGb=static_cast<double>(hm.totalMB)/1024.0;
        hostRam->setText(QStringLiteral("宿主机可用内存 %1 / %2 GB%3")
                             .arg(availGb,0,'f',1)
                             .arg(totalGb,0,'f',1)
                             .arg(availGb<3.5?QStringLiteral("（余量偏低）"):QString{}));
        hostRam->setStyleSheet(availGb<3.5?"color:#9D5019;font-weight:600;":"");
    }
    bool ready=manager.canInstall();
    bool isRec=manager.recording();
    selector->setEnabled(!manager.running()&&!manager.working()&&selector->count()>0);
    if(createAvdBtn)createAvdBtn->setEnabled(!manager.running()&&!manager.working()&&!manager.systemImages.isEmpty());
    if(launchGroup)launchGroup->setEnabled(!manager.running()&&!manager.working());
    launch->setEnabled(manager.canLaunch());
    stop->setEnabled(manager.canStop());
    screenshot->setEnabled(ready);
    openShots->setEnabled(!manager.lastScreenshot.isEmpty());
    if(quickRecordBtn){
        quickRecordBtn->setEnabled(ready||isRec);
        quickRecordBtn->setText(isRec?QStringLiteral("停止录屏 (%1s)").arg(manager.recordingSeconds):QStringLiteral("开始录屏"));
    }
    if(recordBtn){
        recordBtn->setEnabled(ready||isRec);
        recordBtn->setText(isRec?QStringLiteral("停止录屏 (%1:%2 / 03:00)")
                                     .arg(manager.recordingSeconds/60,2,10,QChar('0'))
                                     .arg(manager.recordingSeconds%60,2,10,QChar('0'))
                                :QStringLiteral("开始录屏"));
    }
    if(openVideosBtn)openVideosBtn->setEnabled(!manager.lastRecording.isEmpty());
    if(recordStatus){
        recordStatus->setText(isRec
            ? QStringLiteral("正在录制 H.264 MP4 · 已录 %1 秒（最长 180 秒）").arg(manager.recordingSeconds)
            : (!manager.lastRecording.isEmpty()?QStringLiteral("最近录屏：%1").arg(QFileInfo(manager.lastRecording).fileName())
                                               :QStringLiteral("未录制 · 停止后自动拉回至本机“视频\\JoeAndroidEmulator”目录")));
    }
    if(pushClipBtn)pushClipBtn->setEnabled(manager.grpcReady());
    if(clipStatus){
        clipStatus->setText(manager.grpcReady()
            ? QStringLiteral("gRPC 剪贴板通道已连接 · %1").arg(manager.clipboardSync()?QStringLiteral("自动双向同步中"):QStringLiteral("自动同步已暂停"))
            : QStringLiteral("未连接 · 启动模拟器就绪后自动建立 gRPC 剪贴板通道"));
    }
    if(sendFileBtn)sendFileBtn->setEnabled(ready);
    if(syncShareBtn)syncShareBtn->setEnabled(ready&&!manager.sharedFolder().isEmpty());
    if(openShareBtn)openShareBtn->setEnabled(!manager.sharedFolder().isEmpty());
    if(shareStatus&&!manager.lastTransfer.isEmpty())shareStatus->setText(manager.lastTransfer);
    if(applyGpsBtn)applyGpsBtn->setEnabled(ready);
    if(playRouteBtn){
        bool playing=manager.routePlaying();
        bool paused=manager.routePaused();
        playRouteBtn->setEnabled(ready&&(playing||loadedRoute.size()>=2));
        playRouteBtn->setText(!playing?QStringLiteral("开始路线模拟")
                                      :(paused?QStringLiteral("继续模拟"):QStringLiteral("暂停模拟")));
    }
    if(stopRouteBtn)stopRouteBtn->setEnabled(manager.routePlaying());
    if(gpsStatus&&!manager.lastLocationStatus.isEmpty())gpsStatus->setText(manager.lastLocationStatus);
    if(hostNetInfo){
        auto hn=readHostNetworkInfo();
        QString adapter=hn.activeAdapter.empty()?QStringLiteral("未检测到活动物理网卡"):QString::fromStdWString(hn.activeAdapter);
        QString proxyDesc=hn.proxyEnabled&&!hn.proxyServer.empty()
            ? QStringLiteral("已开启（%1）").arg(QString::fromStdWString(hn.proxyServer))
            : QStringLiteral("未开启");
        hostNetInfo->setText(QStringLiteral("活动适配器：%1   ·   Windows 系统代理：%2").arg(adapter,proxyDesc));
    }
    if(refreshNetBtn)refreshNetBtn->setEnabled(ready);
    if(wifiOnBtn)wifiOnBtn->setEnabled(ready);
    if(wifiOffBtn)wifiOffBtn->setEnabled(ready);
    if(dataOnBtn)dataOnBtn->setEnabled(ready);
    if(dataOffBtn)dataOffBtn->setEnabled(ready);
    if(applyNetBtn)applyNetBtn->setEnabled(ready);
    if(resetNetBtn)resetNetBtn->setEnabled(ready);
    if(applyProxyBtn)applyProxyBtn->setEnabled(ready);
    if(clearProxyBtn)clearProxyBtn->setEnabled(ready);
    if(netStatus&&!manager.lastNetworkStatus.isEmpty())netStatus->setText(manager.lastNetworkStatus);
    if(netReadout){
        netReadout->setText(manager.deviceNetworkReadout.isEmpty()
            ? (ready?QStringLiteral("当前模拟器网络读数：点击右上角“刷新网络状态”查看实时带宽/延迟。"):QStringLiteral("当前模拟器网络读数：等待设备就绪…"))
            : manager.deviceNetworkReadout);
    }
    install->setEnabled(ready);reload->setEnabled(ready);
    refresh->setEnabled(!manager.working());editGroup->setEnabled(!manager.running()&&!manager.working());
    status->setText(manager.summary);configInfo->setText(manager.summary);
    runtimeInfo->setText(manager.running()
        ? QStringLiteral("运行时长 %1   ·   引擎内存 %2 MB   ·   进程数 %3")
              .arg(formatDuration(manager.uptimeSeconds))
              .arg(manager.engineMemoryMB)
              .arg(manager.engineProcessCount)
        : QStringLiteral("未运行   ·   等待启动"));
    connected->setText(manager.running()?QString::fromStdString(s.serial)+"   /   "+(s.bound?"身份已确认":"等待核验")
        :(manager.launchOptions().unifiedWindow?"单实例    /    统一窗口（支持兼容回退）":"单实例    /    独立窗口兼容模式"));
    if(deviceModeStack){
        deviceModeStack->setCurrentIndex(manager.unifiedSession()?1:0);
    }
    if(unifiedTitle){
        unifiedTitle->setText(QStringLiteral("%1 · 统一窗口").arg(QString::fromStdString(s.avd)));
    }
    if(unifiedBadge){
        unifiedBadge->setText(state);
        unifiedBadge->setStyleSheet(manager.lastError.isEmpty()?"":"QLabel#unifiedBadge {background:#FDEEE1;color:#9D5019;}");
    }
    if(unifiedStopBtn)unifiedStopBtn->setEnabled(manager.canStop());
    bool grpcOn=manager.grpcReady();
    if(tbBack)tbBack->setEnabled(grpcOn||ready);
    if(tbHome)tbHome->setEnabled(grpcOn||ready);
    if(tbRecents)tbRecents->setEnabled(grpcOn||ready);
    if(tbRotate)tbRotate->setEnabled(grpcOn);
    if(tbVolUp)tbVolUp->setEnabled(ready);
    if(tbVolDown)tbVolDown->setEnabled(ready);
    if(tbShot)tbShot->setEnabled(ready);
    if(tbRecord){
        tbRecord->setEnabled(ready||isRec);
        tbRecord->setText(isRec?QStringLiteral("⏹ %1s").arg(manager.recordingSeconds):QStringLiteral("⏺ 录屏"));
    }
    if(unifiedStatus){
        unifiedStatus->setText(manager.summary.isEmpty()
            ? QStringLiteral("左键点击/拖动触控 · 滚轮滑动 · Ctrl+滚轮双指缩放 · 右键/Esc 返回 · Home 主页")
            : (manager.summary + QStringLiteral("   |   左键触控 · 滚轮滑动 · 右键返回")));
    }
    syncUnifiedStats();
    appStatus->setText(s.phase==Phase::Installing?"安装进行中…":
        (!manager.lastInstall.isEmpty()?manager.lastInstall:(ready?"已连接 "+QString::fromStdString(s.serial):"设备就绪后可浏览应用桌面、安装 APK、启动或卸载应用。")));
    QStringList sigs;
    sigs.reserve(manager.appEntries.size());
    for(const auto& e:manager.appEntries){
        sigs<<QStringLiteral("%1|%2|%3|%4").arg(e.packageName,e.label,e.versionName,e.iconPath);
    }
    if(shownSignatures!=sigs){
        shownSignatures=std::move(sigs);
        rebuildPackageList();
    }else{
        updateAppButtons();
    }
    count->setText(QStringLiteral("第三方应用  ·  %1").arg(manager.appEntries.size()));
    logButton->setEnabled(!manager.engineLog.isEmpty());
    auto val=[](const QString& text){return text.isEmpty()?QStringLiteral("未检测"):text;};
    QStringList imgTags;
    for(const auto& im:manager.systemImages)imgTags<<im.displayName();
    checks->setText("Engine     "+val(manager.engineVersion)+"\nADB         "+val(manager.adbVersion)+
        "\n加速         "+val(manager.acceleration)+"\n系统镜像   "+(imgTags.isEmpty()?QStringLiteral("未发现已安装系统镜像"):imgTags.join("；"))+
        "\n设备         "+(manager.attached.isEmpty()?"无连接记录":manager.attached.join("，"))+
        "\n状态         "+manager.summary);
    if(exitRequested&&!manager.working()&&manager.running()&&s.phase!=Phase::Stopping)exitRequested=false;
}
void MainWindow::syncUnifiedStats(){
    if(!unifiedStats)return;
    if(!manager.unifiedSession()){
        unifiedStats->setText("等待画面流…");
        return;
    }
    QStringList parts;
    if(screenCanvas&&!screenCanvas->frameSize().isEmpty()){
        auto sz=screenCanvas->frameSize();
        parts<<QStringLiteral("%1×%2").arg(sz.width()).arg(sz.height());
        if(screenCanvas->fps()>0)parts<<QStringLiteral("%1 fps · %2 帧").arg(screenCanvas->fps()).arg(screenCanvas->frameCount());
        else parts<<QStringLiteral("画面就绪 · %1 帧").arg(screenCanvas->frameCount());
    }else{
        parts<<QStringLiteral("画面通道连接中");
    }
    parts<<QStringLiteral("内存 %1 MB").arg(manager.engineMemoryMB);
    parts<<formatDuration(manager.uptimeSeconds);
    unifiedStats->setText(parts.join(QStringLiteral("  ·  ")));
}
QString MainWindow::selectedPackage() const {
    if(!packageList)return {};
    auto selected=packageList->selectedItems();
    QListWidgetItem* item=!selected.isEmpty()?selected.first():packageList->currentItem();
    if(!item||item->isHidden())return {};
    return item->data(Qt::UserRole).toString();
}
void MainWindow::updateAppButtons(){
    bool hasSelection=manager.canInstall()&&!selectedPackage().isEmpty();
    if(launchAppBtn)launchAppBtn->setEnabled(hasSelection);
    if(appDetailBtn)appDetailBtn->setEnabled(hasSelection);
    if(uninstallAppBtn)uninstallAppBtn->setEnabled(hasSelection);
}
void MainWindow::showSelectedAppDetails(){
    auto pkg=selectedPackage();
    if(pkg.isEmpty()||!packageList)return;
    auto selected=packageList->selectedItems();
    QListWidgetItem* item=!selected.isEmpty()?selected.first():packageList->currentItem();
    if(!item)return;
    auto name=item->data(Qt::UserRole+1).toString();
    auto verName=item->data(Qt::UserRole+2).toString();
    auto verCode=item->data(Qt::UserRole+3).toLongLong();
    auto apkPath=item->data(Qt::UserRole+4).toString();
    bool hasRealIcon=item->data(Qt::UserRole+5).toBool();
    QMessageBox box(QMessageBox::Information,"应用详情",{},QMessageBox::Ok,this);
    box.setTextFormat(Qt::PlainText);
    box.setText(QStringLiteral("应用名称   %1\n包名   %2\n版本   %3 (%4)\n图标来源   %5\n设备路径   %6")
                    .arg(name,pkg,verName.isEmpty()?QStringLiteral("未知"):verName)
                    .arg(verCode)
                    .arg(hasRealIcon?QStringLiteral("已提取真实应用图标（本地缓存）"):QStringLiteral("默认占位图标（包内无图标资源）"),
                         apkPath.isEmpty()?QStringLiteral("未知"):apkPath));
    box.exec();
}
void MainWindow::chooseApk(){
    if(!manager.canInstall())return;
    auto initial=QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    auto file=QFileDialog::getOpenFileName(this,"选择一个 APK",initial,"Android 应用 (*.apk)",nullptr,QFileDialog::DontUseNativeDialog);
    if(!file.isEmpty())confirmAndInstallApk(file);
}
void MainWindow::confirmAndInstallApk(const QString& file){
    if(!manager.canInstall())return;
    auto name=QString::fromStdString(manager.session().avd);
    auto serial=QString::fromStdString(manager.session().serial);
    QMessageBox confirm(QMessageBox::Question,"确认安装",{},QMessageBox::Yes|QMessageBox::Cancel,this);
    confirm.setTextFormat(Qt::PlainText);
    confirm.setText("目标设备   "+name+"  ·  "+serial+"\n文件   "+QDir::toNativeSeparators(file)+"\n\n仅首次安装，拒绝覆盖已有应用。");
    confirm.setDefaultButton(QMessageBox::Cancel);confirm.button(QMessageBox::Yes)->setText("安装");
    confirm.button(QMessageBox::Cancel)->setText("取消");
    if(confirm.exec()==QMessageBox::Yes)manager.install(file);
}
void MainWindow::confirmAndUninstallSelected(){
    if(!manager.canInstall())return;
    auto pkg=selectedPackage();
    if(pkg.isEmpty())return;
    auto name=QString::fromStdString(manager.session().avd);
    auto serial=QString::fromStdString(manager.session().serial);
    QMessageBox confirm(QMessageBox::Warning,"确认卸载",{},QMessageBox::Yes|QMessageBox::Cancel,this);
    confirm.setTextFormat(Qt::PlainText);
    confirm.setText("目标设备   "+name+"  ·  "+serial+"\n包名   "+pkg+"\n\n将从受管虚拟设备卸载该第三方应用，确认继续？");
    confirm.setDefaultButton(QMessageBox::Cancel);confirm.button(QMessageBox::Yes)->setText("卸载");
    confirm.button(QMessageBox::Cancel)->setText("取消");
    if(confirm.exec()==QMessageBox::Yes)manager.uninstallApp(pkg);
}
void MainWindow::takeScreenshot(){
    if(!manager.canInstall())return;
    auto dir=QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if(dir.isEmpty())dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    auto file=dir+"/JoeAndroidEmulator/Joe_"+QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")+".png";
    manager.captureScreenshot(file);
}
void MainWindow::dragEnterEvent(QDragEnterEvent* e){
    if(manager.canInstall()&&!singleDroppedFile(e->mimeData()).isEmpty())e->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent* e){
    auto file=singleDroppedFile(e->mimeData());
    if(file.isEmpty()||!manager.canInstall())return;
    e->acceptProposedAction();
    if(file.endsWith(QStringLiteral(".apk"),Qt::CaseInsensitive)){
        selectPage(1);
        confirmAndInstallApk(file);
    }else if(file.endsWith(QStringLiteral(".gpx"),Qt::CaseInsensitive)||
             file.endsWith(QStringLiteral(".kml"),Qt::CaseInsensitive)){
        selectPage(5);
        loadRouteFromFile(file);
    }else{
        selectPage(4);
        manager.pushFileToDevice(file);
    }
}
void MainWindow::closeEvent(QCloseEvent* e){
    if(!manager.running()&&!manager.working()){e->accept();return;}
    e->ignore();
    if(!manager.canStop()){
        selectPage(0);
        status->setText("请等待当前操作完成。若始终未能确认设备身份，请手动关闭 Android 窗口后再退出。");
        return;
    }
    QMessageBox confirm(QMessageBox::Question,"退出 Joe","停止本次启动的设备并退出？",QMessageBox::Yes|QMessageBox::Cancel,this);
    confirm.setDefaultButton(QMessageBox::Cancel);confirm.button(QMessageBox::Yes)->setText("停止后退出");
    confirm.button(QMessageBox::Cancel)->setText("取消");
    if(confirm.exec()==QMessageBox::Yes&&manager.canStop()){exitRequested=true;manager.stop();}
}
}
