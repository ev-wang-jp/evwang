#include "videomeetingtab.h"

#include "../common/liveapi.h"
#include "../common/authmanager.h"

#include <QLabel>
#include <QPushButton>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QListWidget>
#include <QLineEdit>
#include <QInputDialog>
#include <QFont>
#include <QJsonArray>
#include <QJsonValue>
#include <QClipboard>
#include <QApplication>
#include <QMediaDevices>
#include <QCamera>
#include <QMediaCaptureSession>
#include <QVideoWidget>
#include <QAudioInput>
#include <QAudioDevice>
#include <QMessageBox>

// item 角色：UserRole 存直播间 id（用于进入）
namespace {
constexpr int kRoleRoom = int(Qt::UserRole);
constexpr int kMaxTiles = 8; // 小头缩略图数量上限（占位）
} // namespace

VideoMeetingTab::VideoMeetingTab(QWidget *parent)
    : QWidget(parent)
    , m_stack(new QStackedWidget(this))
    , m_api(LiveService::instance())
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    // 页面0：直播间大厅
    m_stack->addWidget(buildLobby());
    // 页面1：会议室
    m_stack->addWidget(buildMeetingPage());

    root->addWidget(m_stack);

    connect(m_api, &LiveService::roomsReceived, this, &VideoMeetingTab::onRooms);
    connect(m_api, &LiveService::roomCreated, this, &VideoMeetingTab::onRoomCreated);
    connect(m_api, &LiveService::roomEntered, this, &VideoMeetingTab::onRoomEntered);
    connect(m_api, &LiveService::roomLeft, this, &VideoMeetingTab::onRoomLeft);
    connect(m_api, &LiveService::roomClosed, this, &VideoMeetingTab::onRoomClosed);
    connect(m_api, &LiveService::roomRenamed, this, &VideoMeetingTab::onRoomRenamed);

    // 登录成功后才向后端发起业务请求；未授权前本 tab 不触碰任何接口
    connect(AuthManager::instance(), &AuthManager::authorizationChanged,
            this, &VideoMeetingTab::onAuthChanged);
    if (AuthManager::instance()->isAuthorized())
        onAuthChanged(true);
}

// 授权状态变化：授权后首次拉取直播间列表；未授权时清理并回到大厅
void VideoMeetingTab::onAuthChanged(bool authorized)
{
    if (authorized) {
        refreshRooms();
    } else {
        leaveRoom(); // 撤回到大厅并停止本地摄像头/麦克风采集
        m_roomList->clear();
    }
}

// 直播间大厅：后端返回的直播间列表 + 输入框 + 进入/创建按钮
QWidget *VideoMeetingTab::buildLobby()
{
    auto *page = new QWidget;

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    auto *title = new QLabel(tr("视频 · 直播间大厅"));
    QFont f = title->font();
    f.setPointSizeF(14);
    f.setBold(true);
    title->setFont(f);
    layout->addWidget(title);

    auto *hint = new QLabel(tr("选择一个直播间加入，或输入名称创建一个新的直播间。"));
    hint->setStyleSheet("color:#8b95a1;");
    layout->addWidget(hint);

    m_roomList = new QListWidget;
    m_roomList->setStyleSheet(
        "QListWidget{background:#171d24;border:1px solid #2a323b;border-radius:8px;outline:none;}"
        "QListWidget::item{padding:12px;border-radius:6px;color:#dfe6ee;margin:2px;}"
        "QListWidget::item:hover{background:#1f2730;}"
        "QListWidget::item:selected{background:#2f3946;color:#ffffff;}");
    m_roomList->setMinimumHeight(180);
    layout->addWidget(m_roomList, 1);

    // 底部：输入 + 按钮
    auto *row = new QHBoxLayout;
    row->setSpacing(8);

    m_roomInput = new QLineEdit;
    m_roomInput->setPlaceholderText(tr("直播间名称 / 房间号"));
    m_roomInput->setStyleSheet(
        "QLineEdit{background:#171d24;border:1px solid #2a323b;border-radius:6px;"
        "padding:9px 10px;color:#dfe6ee;}"
        "QLineEdit:focus{border-color:#4a9eff;}");
    row->addWidget(m_roomInput, 1);

    auto *enterBtn = new QPushButton(tr("进入直播间"));
    auto *createBtn = new QPushButton(tr("＋ 创建直播间"));
    for (auto *b : {enterBtn, createBtn}) {
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setStyleSheet(
            "QPushButton{background:#2f3946;color:#dfe6ee;border:none;border-radius:6px;"
            "padding:9px 18px;font-size:13px;}"
            "QPushButton:hover{background:#3a4652;}");
    }
    createBtn->setStyleSheet(
        "QPushButton{background:#4a9eff;color:#ffffff;font-weight:bold;border:none;"
        "border-radius:6px;padding:9px 18px;font-size:13px;}"
        "QPushButton:hover{background:#66adff;}");
    row->addWidget(enterBtn);
    row->addWidget(createBtn);

    layout->addLayout(row);

    connect(enterBtn, &QPushButton::clicked, this, &VideoMeetingTab::enterSelectedRoom);
    connect(createBtn, &QPushButton::clicked, this, &VideoMeetingTab::createRoom);
    connect(m_roomInput, &QLineEdit::returnPressed, this, &VideoMeetingTab::enterSelectedRoom);

    return page;
}

// 会议室：标题（含房间号）+ 主讲人大头 + 小头缩略图 + 控制栏
QWidget *VideoMeetingTab::buildMeetingPage()
{
    auto *page = new QWidget;

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    m_title = new QLabel(tr("直播间"));
    QFont f = m_title->font();
    f.setPointSizeF(14);
    f.setBold(true);
    m_title->setFont(f);

    m_countLabel = new QLabel(tr("1 人"));
    m_countLabel->setStyleSheet("color:#8b95a1;");

    m_roomIdLabel = new QLabel();
    m_roomIdLabel->setStyleSheet(
        "background:#262e37;color:#7fd0a0;border:1px solid #2a323b;border-radius:6px;"
        "padding:3px 10px;font-family:Consolas,monospace;");

    auto *titleRow = new QHBoxLayout;
    titleRow->addWidget(m_title);
    titleRow->addWidget(m_roomIdLabel);
    titleRow->addWidget(m_countLabel);
    titleRow->addStretch(1);
    layout->addLayout(titleRow);

    // 左右布局：主讲人大屏（左，占满）+ 右侧他人缩略列
    auto *body = new QHBoxLayout;
    body->setSpacing(8);
    body->addWidget(buildSpeakerArea(), 1);
    body->addWidget(buildThumbStrip());
    layout->addLayout(body, 1);

    layout->addWidget(buildControlBar());
    return page;
}

void VideoMeetingTab::refreshRooms()
{
    m_api->fetchRooms();
}

// 直播间列表返回：填充大厅
void VideoMeetingTab::onRooms(const QJsonObject &data)
{
    m_roomList->clear();
    const QJsonArray rooms = data.value("rooms").toArray();
    for (const QJsonValue &v : rooms) {
        const QJsonObject o = v.toObject();
        const QString name = o.value("name").toString();
        const QString host = o.value("hostName").toString();
        const int members = o.value("members").toInt();
        auto *it = new QListWidgetItem(tr("%1 · 主持人 %2 · %3 人")
                                           .arg(name)
                                           .arg(host.isEmpty() ? tr("未知") : host)
                                           .arg(members),
                                       m_roomList);
        it->setData(kRoleRoom, o.value("id").toString());
    }
}

void VideoMeetingTab::enterSelectedRoom()
{
    QListWidgetItem *sel = m_roomList->currentItem();
    const QString id = sel ? sel->data(kRoleRoom).toString() : QString();
    const QString input = m_roomInput->text().trimmed();
    if (!id.isEmpty()) {
        m_api->enterRoom(id);
        return;
    }
    if (!input.isEmpty())
        m_api->enterRoom(input);
}

// 聊天页右上角「加入视频会议」：为当前项目创建的房间号由后端生成并自动进入
void VideoMeetingTab::joinProjectMeeting(const QString &projectName)
{
    if (!m_currentRoomNo.isEmpty())
        return; // 已在会议中，避免重复创建
    QString name = projectName.trimmed();
    if (name.isEmpty())
        name = tr("项目视频组");
    m_api->createRoom(name);
}

void VideoMeetingTab::createRoom()
{
    QString name = m_roomInput->text().trimmed();
    if (name.isEmpty())
        name = tr("新直播间") + QString::number(m_roomList->count() + 1);
    m_roomInput->clear();
    m_api->createRoom(name);
}

// 创建房间返回：进入会议室（创建者即主讲人）
void VideoMeetingTab::onRoomCreated(const QJsonObject &data)
{
    applyMeeting(data);
    refreshRooms();
}

// 进入房间返回：进入会议室
void VideoMeetingTab::onRoomEntered(const QJsonObject &data)
{
    applyMeeting(data);
}

// 用后端返回填充会议室界面
void VideoMeetingTab::applyMeeting(const QJsonObject &data)
{
    const QString name = data.value("roomName").toString();
    const QString roomNo = data.value("roomNo").toString();
    const QString host = data.value("host").toString();
    const bool isHost = data.value("isHost").toBool();
    const int members = data.value("members").toInt();

    m_currentRoomNo = roomNo;
    m_isHost = isHost;
    m_title->setText(tr("直播间：%1").arg(name.isEmpty() ? tr("会议") : name));
    m_roomIdLabel->setText(tr("房间号  %1").arg(roomNo));
    m_roomIdLabel->setToolTip(roomNo);
    m_countLabel->setText(tr("%1 人").arg(members));

    if (m_speakerVideo && m_speakerName) {
        if (isHost) {
            m_speakerVideo->setText(tr("主讲人（我）"));
            m_speakerName->setText(tr("我 · 主讲人"));
        } else {
            m_speakerVideo->setText(tr("主讲人"));
            m_speakerName->setText(tr("%1 · 主讲人").arg(host.isEmpty() ? tr("会议主持") : host));
        }
    }
    if (m_closeRoomBtn)
        m_closeRoomBtn->setVisible(isHost);

    startLocalCapture(); // 进入直播间接通本地摄像头/麦克风
    m_stack->setCurrentIndex(1);
}

// 进入直播间：初始化摄像头与麦克风，本地画面铺到主讲人头像格
void VideoMeetingTab::startLocalCapture()
{
    stopLocalCapture();

    const QList<QCameraDevice> cams = QMediaDevices::videoInputs();
    if (cams.isEmpty())
        return;

    m_camera = new QCamera(cams.first(), this);
    m_session = new QMediaCaptureSession(this);
    m_session->setCamera(m_camera);

    m_localVideo = new QVideoWidget;
    m_localVideo->setStyleSheet("background:#000000;border:1px solid #2a323b;border-radius:8px;");
    m_localVideo->setMinimumHeight(120);

    // 本地画面插入主讲人大屏容器顶部（替换占位标签）
    if (m_speakerLayout) {
        if (m_speakerVideo)
            m_speakerVideo->hide();
        m_speakerLayout->insertWidget(0, m_localVideo, 1);
    }

    m_session->setVideoOutput(m_localVideo);
    m_micInput = new QAudioInput(QMediaDevices::defaultAudioInput(), this);
    m_session->setAudioInput(m_micInput);
    m_camera->start();

    // 对标腾讯会议：参会者默认静音，需手动点「麦克风」开启
    m_micOn = false;
    m_micInput->setMuted(true);
    updateDeviceButtons();
}

// 停止本地摄像头/麦克风采集
void VideoMeetingTab::stopLocalCapture()
{
    if (m_camera) {
        m_camera->stop();
        delete m_camera;
        m_camera = nullptr;
    }
    if (m_micInput) {
        delete m_micInput;
        m_micInput = nullptr;
    }
    if (m_localVideo) {
        delete m_localVideo;
        m_localVideo = nullptr;
    }
    if (m_session) {
        delete m_session;
        m_session = nullptr;
    }
}

// 麦克风开关
void VideoMeetingTab::toggleMic()
{
    if (!m_micInput) {
        if (!m_camera) startLocalCapture();
        return;
    }
    m_micOn = !m_micOn;
    m_micInput->setMuted(!m_micOn);
    m_micBtn->setText(m_micOn ? tr("🎤 麦克风") : tr("🔇 麦克风已关"));
    m_micBtn->setStyleSheet(m_micOn
        ? "QPushButton{background:#262e37;color:#dfe6ee;border:none;border-radius:6px;padding:8px 16px;font-size:13px;}"
        : "QPushButton{background:#c0392b;color:#ffffff;border:none;border-radius:6px;padding:8px 16px;font-size:13px;}");
}

// 摄像头开关
void VideoMeetingTab::toggleCamera()
{
    if (!m_camera) {
        if (!m_micInput) startLocalCapture();
        return;
    }
    m_camOn = !m_camOn;
    m_camera->setActive(m_camOn);
    m_camBtn->setChecked(m_camOn);
    m_camBtn->setText(m_camOn ? tr("📷 摄像头") : tr("📷 摄像头已关"));
    m_camBtn->setStyleSheet(m_camOn
        ? "QPushButton{background:#262e37;color:#dfe6ee;border:none;border-radius:6px;padding:8px 16px;font-size:13px;}"
        : "QPushButton{background:#c0392b;color:#ffffff;border:none;border-radius:6px;padding:8px 16px;font-size:13px;}");
}

// 同步麦克风/摄像头按钮初始样式
void VideoMeetingTab::updateDeviceButtons()
{
    if (m_micBtn)
        m_micBtn->setText(m_micOn ? tr("🎤 麦克风") : tr("🔇 麦克风已关"));
    if (m_camBtn)
        m_camBtn->setText(m_camOn ? tr("📷 摄像头") : tr("📷 摄像头已关"));
}

// 复制当前房间号到剪贴板
void VideoMeetingTab::copyRoomNo()
{
    if (m_currentRoomNo.isEmpty())
        return;
    QApplication::clipboard()->setText(m_currentRoomNo);
}

// 主讲人关闭直播间：销毁直播间并离开（列表刷新等后端确认后由 onRoomClosed 完成）
void VideoMeetingTab::closeRoom()
{
    const QString roomNo = m_currentRoomNo;
    if (!roomNo.isEmpty())
        m_api->closeRoom(roomNo);
    resetMeetingUi();
}

// 参会者退出直播间（列表刷新等后端确认后由 onRoomLeft 完成）
void VideoMeetingTab::leaveRoom()
{
    const QString roomNo = m_currentRoomNo;
    if (!roomNo.isEmpty())
        m_api->leaveRoom(roomNo);
    resetMeetingUi();
}

// 离开/关闭直播间后的本地 UI 清理（返回大厅）
void VideoMeetingTab::resetMeetingUi()
{
    stopLocalCapture();
    m_currentRoomNo.clear();
    m_isHost = false;
    if (m_speakerVideo)
        m_speakerVideo->show();
    if (m_closeRoomBtn) m_closeRoomBtn->hide();
    m_stack->setCurrentIndex(0);
    emit meetingExited(); // 通知宿主页切回聊天视图
}

// 后端确认退出成功后：回到大厅并刷新列表，避免竞态导致房间仍显示
void VideoMeetingTab::onRoomLeft(const QString &roomNo)
{
    Q_UNUSED(roomNo);
    refreshRooms();
}

// 后端确认关闭（销毁）成功后：回到大厅并刷新列表
void VideoMeetingTab::onRoomClosed(const QString &roomNo)
{
    Q_UNUSED(roomNo);
    refreshRooms();
}

// 进入者均可重命名直播间：弹窗输入新名称并请求后端，成功后同步标题与列表
void VideoMeetingTab::renameRoom()
{
    if (m_currentRoomNo.isEmpty()) {
        QMessageBox::information(this, tr("提示"), tr("尚未进入直播间，无法重命名。"));
        return;
    }
    const QString current = m_title->text();
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("重命名直播间"),
                                               tr("新的直播间名称："), QLineEdit::Normal,
                                               current, &ok);
    if (ok && !name.trimmed().isEmpty())
        m_api->renameRoom(m_currentRoomNo, name.trimmed());
}

// 后端确认改名成功：同步标题 / 房间号 / 列表，并给出明确反馈
void VideoMeetingTab::onRoomRenamed(const QString &roomNo, const QString &newName)
{
    if (roomNo == m_currentRoomNo) {
        m_title->setText(tr("直播间：%1").arg(newName));
        // 更新主讲人标签，避免仍显示旧名
        if (m_isHost && m_speakerName)
            m_speakerName->setText(tr("我 · 主讲人"));
    }
    refreshRooms();
    const bool same = (roomNo == m_currentRoomNo);
    QMessageBox::information(this, tr("重命名"),
        same ? tr("直播间已改名为：%1").arg(newName)
             : tr("请求已发送（当前名下为其它房间）。"));
}

// 主讲人区域：左侧大视频（占满），右侧带名字标签
QWidget *VideoMeetingTab::buildSpeakerArea()
{
    m_speakerVideo = makeVideoTile(tr("主讲人"), true);
    m_speakerName = new QLabel(tr("主讲人"));
    m_speakerName->setStyleSheet("color:#dfe6ee;font-weight:bold;padding:4px 2px;");

    auto *container = new QWidget;
    m_speakerLayout = new QVBoxLayout(container);
    m_speakerLayout->setContentsMargins(0, 0, 0, 0);
    m_speakerLayout->setSpacing(4);
    m_speakerLayout->addWidget(m_speakerVideo, 1);
    m_speakerLayout->addWidget(m_speakerName);
    return container;
}

// 他人缩略图列：右侧竖排（当前仅占位「我」，后续接入真实参会者）
QWidget *VideoMeetingTab::buildThumbStrip()
{
    auto *container = new QWidget;
    container->setFixedWidth(220);
    auto *outer = new QVBoxLayout(container);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(4);

    auto *hint = new QLabel(tr("参会者"));
    hint->setStyleSheet("color:#8b95a1;");
    outer->addWidget(hint);

    m_thumbGrid = new QGridLayout;
    m_thumbGrid->setContentsMargins(0, 0, 0, 0);
    m_thumbGrid->setSpacing(6);
    m_thumbGrid->addWidget(makeVideoTile(tr("我"), false), 0, 0);
    m_thumbCount = 1;

    outer->addLayout(m_thumbGrid);
    outer->addStretch(1);
    return container;
}

// 底部控制栏
QWidget *VideoMeetingTab::buildControlBar()
{
    auto *bar = new QWidget;
    bar->setObjectName("meetingControlBar");
    bar->setStyleSheet(
        "#meetingControlBar{background:#1c2229;border:1px solid #2a323b;border-radius:8px;}");

    auto *layout = new QHBoxLayout(bar);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(8);
    layout->addStretch(1);

    auto styleBtn = [](QPushButton *b) {
        b->setStyleSheet(
            "QPushButton{background:#262e37;color:#dfe6ee;border:none;border-radius:6px;"
            "padding:8px 16px;font-size:13px;}"
            "QPushButton:hover{background:#2f3946;}");
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
    };
    auto makeBtn = [](const QString &text) { return new QPushButton(text); };

    // 麦克风 / 摄像头：真实控制本地采集（开=绿，关=红）
    m_micBtn = makeBtn(tr("🎤 麦克风"));
    m_camBtn = makeBtn(tr("📷 摄像头"));
    m_camBtn->setCheckable(true);
    m_camBtn->setChecked(true);
    for (auto *b : {m_micBtn, m_camBtn})
        styleBtn(b);

    m_copyRoomBtn = makeBtn(tr("📋 复制房间号"));
    styleBtn(m_copyRoomBtn);

    auto *renameBtn = makeBtn(tr("✏️ 重命名"));
    styleBtn(renameBtn);

    m_closeRoomBtn = makeBtn(tr("关闭直播间"));
    m_closeRoomBtn->setStyleSheet(
        "QPushButton{background:#e5484d;color:#ffffff;font-weight:bold;border:none;"
        "border-radius:6px;padding:8px 16px;font-size:13px;}"
        "QPushButton:hover{background:#f0545a;}");
    m_closeRoomBtn->setCursor(Qt::PointingHandCursor);
    m_closeRoomBtn->setFocusPolicy(Qt::NoFocus);
    m_closeRoomBtn->hide(); // 仅主讲人可见

    QPushButton *share = makeBtn(tr("共享"));
    share->setEnabled(false); // 预留共享屏幕
    styleBtn(share);

    auto *leaveBtn = new QPushButton(tr("退出直播间"));
    leaveBtn->setStyleSheet(
        "QPushButton{background:#e5484d;color:#ffffff;font-weight:bold;border:none;"
        "border-radius:6px;padding:8px 20px;font-size:13px;}"
        "QPushButton:hover{background:#f0545a;}");
    leaveBtn->setCursor(Qt::PointingHandCursor);
    leaveBtn->setFocusPolicy(Qt::NoFocus);

    layout->addWidget(m_micBtn);
    layout->addWidget(m_camBtn);
    layout->addWidget(share);
    layout->addStretch(1);
    layout->addWidget(m_copyRoomBtn);
    layout->addWidget(renameBtn);
    layout->addWidget(m_closeRoomBtn);
    layout->addWidget(leaveBtn);
    layout->addSpacing(2);

    connect(leaveBtn, &QPushButton::clicked, this, &VideoMeetingTab::leaveRoom);
    connect(m_closeRoomBtn, &QPushButton::clicked, this, &VideoMeetingTab::closeRoom);
    connect(m_copyRoomBtn, &QPushButton::clicked, this, &VideoMeetingTab::copyRoomNo);
    connect(renameBtn, &QPushButton::clicked, this, &VideoMeetingTab::renameRoom);
    connect(m_micBtn, &QPushButton::clicked, this, &VideoMeetingTab::toggleMic);
    connect(m_camBtn, &QPushButton::clicked, this, &VideoMeetingTab::toggleCamera);

    return bar;
}

// 生成一个视频格子（占位）：深色底 + 中央姓名
QLabel *VideoMeetingTab::makeVideoTile(const QString &name, bool isSpeaker)
{
    auto *tile = new QLabel;
    tile->setAlignment(Qt::AlignCenter);
    QString bg = isSpeaker ? QStringLiteral("#10141a") : QStringLiteral("#171d24");
    QString textColor = isSpeaker ? QStringLiteral("#dfe6ee") : QStringLiteral("#9aa6b2");
    tile->setStyleSheet(
        QString("QLabel{background:%1;border:1px solid #2a323b;border-radius:8px;color:%2;}")
            .arg(bg, textColor));
    tile->setMinimumHeight(48);
    if (isSpeaker) {
        QFont f = tile->font();
        f.setPointSizeF(20);
        f.setBold(true);
        tile->setFont(f);
    }
    tile->setText(name);
    return tile;
}

// 动态追加一个小头缩略图（后续由真实参会者逻辑复用）
void VideoMeetingTab::addThumb(const QString &name)
{
    if (!m_thumbGrid || m_thumbCount >= kMaxTiles)
        return;
    int row = m_thumbCount / 4;
    int col = m_thumbCount % 4;
    m_thumbGrid->addWidget(makeVideoTile(name, false), row, col);
    ++m_thumbCount;
}

void VideoMeetingTab::clearThumbs()
{
    // 占位：后续清除所有非自身的小头缩略图
    m_thumbCount = 1;
}