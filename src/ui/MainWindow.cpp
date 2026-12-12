#include "MainWindow.h"
#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QCloseEvent>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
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
QString singleDroppedApk(const QMimeData* mime){
    if(!mime||!mime->hasUrls())return {};
    auto urls=mime->urls();
    if(urls.size()!=1||!urls.first().isLocalFile())return {};
    auto file=urls.first().toLocalFile();
    return file.endsWith(QStringLiteral(".apk"),Qt::CaseInsensitive)?file:QString{};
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
QLabel#badge{background:#E2F4EE;color:#076854;border-radius:11px;padding:4px 12px;font-size:13px;font-weight:600;}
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
QLineEdit,QComboBox,QListWidget,QPlainTextEdit{background:white;border:1px solid #CFDAE2;border-radius:8px;selection-background-color:#087963;padding:8px;}
QLineEdit:focus,QComboBox:focus,QPushButton:focus{border:1px solid #399D91;}
QLineEdit:disabled,QComboBox:disabled{color:#63798A;background:#F0F4F7;}
QComboBox{font:600 16px "Segoe UI","Microsoft YaHei UI";padding:8px 12px;}
QComboBox QAbstractItemView{background:white;outline:none;}
QListWidget::item{padding:10px;border-bottom:1px solid #EEF2F5;}
QListWidget::item:selected{background:#E3F4F0;color:#076854;}
QPlainTextEdit{background:#112D40;color:#D8F1ED;font:13px "Consolas","Microsoft YaHei UI";border:0;padding:12px;}
)QSS";
}
MainWindow::MainWindow(const QString& sdk,const QString& avdHome):
    prefs(QSettings::IniFormat,QSettings::UserScope,"Joe","JoeAndroidEmulator"){
    setObjectName("JoeMain");setWindowTitle("Joe Android Emulator");setWindowIcon(glyph(4));
    setAcceptDrops(true);
    setMinimumSize(860,602);resize(1010,680);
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
    const QStringList names={"虚拟设备","应用管理","运行诊断","环境设置"};
    for(int i=0;i<names.size();i++){
        auto navBtn=button("   "+names.at(i),"nav","nav");
        navBtn->setObjectName("nav"+QString::number(i));navBtn->setCheckable(true);
        navBtn->setIcon(glyph(i));navBtn->setIconSize({22,22});
        nav<<navBtn;group->addButton(navBtn,i);left->addWidget(navBtn);
        connect(navBtn,&QPushButton::clicked,this,[this,i]{selectPage(i);});
    }
    left->addStretch();sideStatus=label("","sideStatus");left->addWidget(sideStatus);
    left->addWidget(label("  v1.1.0    /    Windows x64","caption"));
    pages=new QStackedWidget;row->addWidget(pages,1);
    pages->addWidget(devicePage());pages->addWidget(appsPage());
    pages->addWidget(diagnosticsPage());pages->addWidget(settingsPage());
    connect(&manager,&Manager::journal,this,&MainWindow::log);
    connect(&manager,&Manager::changed,this,&MainWindow::syncUi);
    connect(&manager,&Manager::settingsValid,this,[this]{
        if(!persist)return;
        prefs.setValue("sdk",manager.sdk().root);prefs.setValue("avd",manager.sdk().avdHome);
        prefs.sync();persist=false;
        if(prefs.status()!=QSettings::NoError)log("无法写入用户配置。");
        else selectPage(0);
    });
    connect(&manager,&Manager::ended,this,[this]{if(exitRequested)QTimer::singleShot(0,this,&QWidget::close);});
    auto root=sdk.isEmpty()?prefs.value("sdk").toString():sdk;
    if(root.isEmpty())root=Sdk::detect();
    auto avd=sdk.isEmpty()&&avdHome.isEmpty()?prefs.value("avd").toString():avdHome;
    path->setText(QDir::toNativeSeparators(root));avdDir->setText(QDir::toNativeSeparators(avd));
    selectPage(Sdk{root,avd}.check().isEmpty()?0:3);
    manager.configure({root,avd});
}
void MainWindow::selectPage(int index){
    pages->setCurrentIndex(index);nav.at(index)->setChecked(true);
}
QWidget* MainWindow::devicePage(){
    auto page=new QWidget;
    refresh=button("刷新状态","refresh");
    auto v=pageLayout(page,"虚拟设备","选择一台已有的 Android 虚拟设备，画面将在独立窗口中打开。",refresh);
    auto hero=panel();auto h=new QHBoxLayout(hero);h->setContentsMargins(24,20,24,20);h->setSpacing(28);
    h->addWidget(new DeviceArt);
    auto info=new QVBoxLayout;info->setSpacing(12);h->addLayout(info,1);
    auto header=new QHBoxLayout;header->addWidget(label("当前设备","sub"),1);
    badge=label("","badge");header->addWidget(badge);info->addLayout(header);
    selector=new QComboBox;selector->setObjectName("avds");selector->setMinimumWidth(190);
    selector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    selector->setPlaceholderText("暂无可用设备");info->addWidget(selector);
    connected=label("","muted");info->addWidget(connected);
    auto actions=new QHBoxLayout;launch=button("启动设备","start","primary");stop=button("停止设备","stop","stop");
    screenshot=button("截取画面","screenshot");openShots=button("截图目录","openShots");
    actions->addWidget(launch);actions->addWidget(stop);actions->addWidget(screenshot);actions->addWidget(openShots);actions->addStretch();info->addLayout(actions);
    v->addWidget(hero);auto card=panel();auto stack=new QVBoxLayout(card);stack->setContentsMargins(21,18,21,18);
    auto line=new QHBoxLayout;line->addWidget(label("运行状态","sub"),1);
    auto more=button("查看诊断","details");line->addWidget(more);stack->addLayout(line);
    status=label("");status->setObjectName("summary");stack->addWidget(status);
    runtimeInfo=label("未运行  ·  等待启动","muted");runtimeInfo->setObjectName("runtimeInfo");stack->addWidget(runtimeInfo);
    v->addWidget(card);
    v->addWidget(label("只管理由 Joe 启动的实例。其他模拟器和 USB 设备不会被接管。","muted"));v->addStretch();
    connect(more,&QPushButton::clicked,this,[this]{selectPage(2);});
    connect(refresh,&QPushButton::clicked,this,[this]{persist=false;manager.inspect();});
    connect(launch,&QPushButton::clicked,this,[this]{manager.start(selector->currentText());});
    connect(stop,&QPushButton::clicked,&manager,&Manager::stop);
    connect(screenshot,&QPushButton::clicked,this,&MainWindow::takeScreenshot);
    connect(openShots,&QPushButton::clicked,this,[this]{
        if(!manager.lastScreenshot.isEmpty()){
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(manager.lastScreenshot).absolutePath()));
        }
    });
    return page;
}
QWidget* MainWindow::appsPage(){
    auto page=new QWidget;
    install=button("安装 APK","install","primary");
    auto v=pageLayout(page,"应用管理","仅支持单个 APK（可点击按钮或直接拖入窗口）。支持启动与卸载第三方应用，安装默认拒绝覆盖。",install);
    appStatus=label("");appStatus->setObjectName("installStatus");v->addWidget(appStatus);
    auto line=new QHBoxLayout;
    count=label("第三方应用","sub");line->addWidget(count);
    filter=new QLineEdit;filter->setPlaceholderText("按包名筛选");filter->setClearButtonEnabled(true);line->addWidget(filter,1);
    launchAppBtn=button("启动应用","launchApp");
    uninstallAppBtn=button("卸载应用","uninstallApp","stop");
    reload=button("刷新列表","reload");
    line->addWidget(launchAppBtn);line->addWidget(uninstallAppBtn);line->addWidget(reload);v->addLayout(line);
    packageList=new QListWidget;packageList->setObjectName("packages");v->addWidget(packageList,1);
    connect(filter,&QLineEdit::textChanged,this,[this](const QString& t){
        for(int i=0;i<packageList->count();++i){
            auto item=packageList->item(i);item->setHidden(!item->text().contains(t,Qt::CaseInsensitive));
        }
    });
    connect(packageList,&QListWidget::currentItemChanged,this,[this]{updateAppButtons();});
    connect(packageList,&QListWidget::itemSelectionChanged,this,[this]{updateAppButtons();});
    connect(packageList,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item){
        if(item&&manager.canInstall())manager.launchApp(item->text());
    });
    connect(install,&QPushButton::clicked,this,&MainWindow::chooseApk);
    connect(launchAppBtn,&QPushButton::clicked,this,[this]{
        auto pkg=selectedPackage();
        if(!pkg.isEmpty())manager.launchApp(pkg);
    });
    connect(uninstallAppBtn,&QPushButton::clicked,this,&MainWindow::confirmAndUninstallSelected);
    connect(reload,&QPushButton::clicked,&manager,&Manager::refreshApps);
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
    bool ready=manager.canInstall();
    selector->setEnabled(!manager.running()&&!manager.working()&&selector->count()>0);
    launch->setEnabled(manager.canLaunch());
    stop->setEnabled(manager.canStop());
    screenshot->setEnabled(ready);
    openShots->setEnabled(!manager.lastScreenshot.isEmpty());
    install->setEnabled(ready);reload->setEnabled(ready);
    refresh->setEnabled(!manager.working());editGroup->setEnabled(!manager.running()&&!manager.working());
    status->setText(manager.summary);configInfo->setText(manager.summary);
    runtimeInfo->setText(manager.running()
        ? QStringLiteral("运行时长 %1   ·   引擎内存 %2 MB   ·   进程数 %3")
              .arg(formatDuration(manager.uptimeSeconds))
              .arg(manager.engineMemoryMB)
              .arg(manager.engineProcessCount)
        : QStringLiteral("未运行   ·   等待启动"));
    connected->setText(manager.running()?QString::fromStdString(s.serial)+"   /   "+(s.bound?"身份已确认":"等待核验"):"单实例    /    独立窗口");
    appStatus->setText(s.phase==Phase::Installing?"安装进行中…":
        (!manager.lastInstall.isEmpty()?manager.lastInstall:(ready?"已连接 "+QString::fromStdString(s.serial):"设备就绪后可安装 APK、启动或卸载应用。")));
    if(shown!=manager.apps){
        auto prev=packageList->currentItem()?packageList->currentItem()->text():QString{};
        shown=manager.apps;packageList->clear();packageList->addItems(shown);filter->clear();
        if(!prev.isEmpty()){
            auto matches=packageList->findItems(prev,Qt::MatchExactly);
            if(!matches.isEmpty())packageList->setCurrentItem(matches.first());
        }
    }
    updateAppButtons();
    count->setText(QStringLiteral("第三方应用  ·  %1").arg(manager.apps.size()));
    logButton->setEnabled(!manager.engineLog.isEmpty());
    auto val=[](const QString& text){return text.isEmpty()?QStringLiteral("未检测"):text;};
    checks->setText("Engine     "+val(manager.engineVersion)+"\nADB         "+val(manager.adbVersion)+
        "\n加速         "+val(manager.acceleration)+"\n设备         "+(manager.attached.isEmpty()?"无连接记录":manager.attached.join("，"))+
        "\n状态         "+manager.summary);
    if(exitRequested&&!manager.working()&&manager.running()&&s.phase!=Phase::Stopping)exitRequested=false;
}
QString MainWindow::selectedPackage() const {
    if(!packageList)return {};
    auto selected=packageList->selectedItems();
    if(!selected.isEmpty())return selected.first()->text();
    if(auto* item=packageList->currentItem())return item->text();
    return {};
}
void MainWindow::updateAppButtons(){
    bool hasSelection=manager.canInstall()&&!selectedPackage().isEmpty();
    if(launchAppBtn)launchAppBtn->setEnabled(hasSelection);
    if(uninstallAppBtn)uninstallAppBtn->setEnabled(hasSelection);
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
    if(manager.canInstall()&&!singleDroppedApk(e->mimeData()).isEmpty())e->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent* e){
    auto file=singleDroppedApk(e->mimeData());
    if(file.isEmpty()||!manager.canInstall())return;
    e->acceptProposedAction();
    selectPage(1);
    confirmAndInstallApk(file);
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
