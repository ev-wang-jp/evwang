#ifndef VIDEOMEETINGTAB_H
#define VIDEOMEETINGTAB_H

#include <QWidget>
#include <QJsonObject>

class QLabel;
class QPushButton;
class QGridLayout;
class QVBoxLayout;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QStackedWidget;
class QCamera;
class QMediaCaptureSession;
class QVideoWidget;
class QAudioInput;
class LiveService;

// 视频 tab：直播间列表 / 创建 / 进入均由后端虚拟接口驱动（LiveService）。
//   - 页面0（大厅）：后端返回直播间列表，可进入或创建；
//   - 页面1（会议室）：主讲人大头 + 自己和其他参会者的小头缩略图 + 底部控制栏。
// 创建房间者即主讲人，房间号由后端返回并展示。
class VideoMeetingTab : public QWidget
{
    Q_OBJECT

public:
    explicit VideoMeetingTab(QWidget *parent = nullptr);
    // 从聊天页直接进入：按项目名创建/加入专属视频组（一个项目对应一个视频组）
    void joinProjectMeeting(const QString &projectName);

signals:
    // 离开/关闭直播间后发出，宿主页（ChatTab）可借此切回聊天视图
    void meetingExited();

private slots:
    void enterSelectedRoom();
    void createRoom();
    void leaveRoom();
    void closeRoom();
    void copyRoomNo();
    void renameRoom();
    void onAuthChanged(bool authorized);
    void toggleMic();
    void toggleCamera();
    // LiveService 回调
    void onRooms(const QJsonObject &data);
    void onRoomCreated(const QJsonObject &data);
    void onRoomEntered(const QJsonObject &data);
    void onRoomLeft(const QString &roomNo);
    void onRoomClosed(const QString &roomNo);
    void onRoomRenamed(const QString &roomNo, const QString &newName);

private:
    QWidget *buildLobby();       // 直播间大厅
    QWidget *buildMeetingPage(); // 会议室
    QWidget *buildSpeakerArea();
    QWidget *buildThumbStrip();
    QWidget *buildControlBar();
    QLabel *makeVideoTile(const QString &name, bool isSpeaker = false);
    void addThumb(const QString &name);
    void clearThumbs();
    void applyMeeting(const QJsonObject &data); // 用后端返回填充会议室
    void refreshRooms();
    void resetMeetingUi(); // 离开/关闭后的本地 UI 清理
    void startLocalCapture();  // 进入直播间接通本地摄像头/麦克风
    void stopLocalCapture();   // 离开/关闭直播间停止采集
    void updateDeviceButtons(); // 同步麦克风/摄像头按钮状态

private:
    QStackedWidget *m_stack;     // 大厅 / 会议室
    QListWidget *m_roomList;     // 直播间列表（大厅）
    QLineEdit *m_roomInput;      // 房间名/ID 输入（大厅）
    QLabel *m_title;             // 会议标题
    QLabel *m_roomIdLabel;       // 房间号
    QLabel *m_countLabel;        // 参会人数
    QLabel *m_speakerVideo;      // 主讲人大视频
    QLabel *m_speakerName;       // 主讲人名
    QVBoxLayout *m_speakerLayout = nullptr; // 主讲人容器（用于插入本地视频）
    QGridLayout *m_thumbGrid;    // 他人缩略网格（右侧竖排）
    int m_thumbCount = 0;
    LiveService *m_api;          // 后端业务接口封装
    QString m_currentRoomNo;     // 当前房间号
    bool m_isHost = false;       // 当前用户是否主讲人

    // 摄像头 / 麦克风（Qt Multimedia，真实设备）
    QCamera *m_camera = nullptr;
    QMediaCaptureSession *m_session = nullptr;
    QVideoWidget *m_localVideo = nullptr;
    QAudioInput *m_micInput = nullptr;
    QPushButton *m_micBtn = nullptr;
    QPushButton *m_camBtn = nullptr;
    QPushButton *m_closeRoomBtn = nullptr;   // 主讲人专属：关闭直播间
    QPushButton *m_copyRoomBtn = nullptr;    // 复制房间号
    bool m_micOn = true;
    bool m_camOn = true;
};

#endif // VIDEOMEETINGTAB_H