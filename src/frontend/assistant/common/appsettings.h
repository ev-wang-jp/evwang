#ifndef APPSETTINGS_H
#define APPSETTINGS_H

#include <QObject>
#include <QSettings>
#include <QString>
#include <QVector>

// 全局应用设置：基于本地 INI 配置文件/QSettings 持久化，并可跨各功能 tab 广播变化信号。
// 核心用途：控制各功能 tab 的常驻轮询定时器（自动刷新）是否启动，及全局配置。
// 本软件所有配置统一经 QSettings(INI 文件) 保存。
class AppSettings : public QObject
{
    Q_OBJECT
public:
    static AppSettings *instance();

    // 各定时器开关的 key 常量
    static QString keyStock()       { return QStringLiteral("timer/stock"); }
    static QString keyProcess()     { return QStringLiteral("timer/process"); }
    static QString keySerial()      { return QStringLiteral("timer/serial"); }
    static QString keyLogTail()     { return QStringLiteral("timer/logtail"); }
    static QString keyColorPicker() { return QStringLiteral("timer/colorpicker"); }

    bool timerEnabled(const QString &key) const;
    void setTimerEnabled(const QString &key, bool on);

    // AI 配置 key
    static QString keyAiModel()     { return QStringLiteral("ai/model"); }
    static QString keyAiApiKey()    { return QStringLiteral("ai/apikey"); }

    // 各模块分组配置 key
    static QString keyStockServer()    { return QStringLiteral("stock/server"); }
    static QString keyVideoAutoCam()   { return QStringLiteral("video/autocam"); }
    static QString keyVideoAutoMic()   { return QStringLiteral("video/automic"); }
    static QString keyChatAutoScroll() { return QStringLiteral("chat/autoscroll"); }
    static QString keyLeagueDir()      { return QStringLiteral("game/loldir"); }
    static QString keyLeagueAutoStart(){ return QStringLiteral("game/autostart"); }

    // 远程连接默认参数 key（登录页预填）
    static QString keyRemoteUser()     { return QStringLiteral("remote/defaultuser"); }
    static QString keyRemotePort()     { return QStringLiteral("remote/defaultport"); }
    static QString keyRemoteSaveHistory() { return QStringLiteral("remote/savehistory"); }
    static QString keyRemoteRememberPwd() { return QStringLiteral("remote/rememberpwd"); }

    // 文件浏览配置 key
    static QString keyFileSaveHistory()  { return QStringLiteral("file/savehistory"); }
    static QString keyFileShowHidden()   { return QStringLiteral("file/showhidden"); }

    // 分析配置 key
    static QString keyAnalysisAutoScan() { return QStringLiteral("analysis/autoscan"); }

    // 通用分组配置读写
    QString stringValue(const QString &key, const QString &def = QString()) const;
    void setStringValue(const QString &key, const QString &v);
    bool boolValue(const QString &key, bool def = true) const;
    void setBoolValue(const QString &key, bool v);

    // 内置 AI 模型 -> 供应商 映射；模型名与 provider 一一对应。
    struct AiPreset { QString name; QString provider; };
    static QVector<AiPreset> aiPresets();
    // 根据模型名取对应供应商（未内置则返回空串）
    QString providerForModel(const QString &model) const;
    QString aiModel() const;
    void setAiModel(const QString &model);
    QString aiApiKey() const;
    void setAiApiKey(const QString &key);

signals:
    void timerToggled(const QString &key, bool on);

private:
    explicit AppSettings(QObject *parent = nullptr);
    static AppSettings *s_self;
    QSettings m_settings;
};

#endif // APPSETTINGS_H