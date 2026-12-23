#pragma once

#include <QWidget>

class QLineEdit;
class QPushButton;
class QTableWidget;
class QLabel;

// 开黑大厅：经 evwang 后端 /api/v1/squad/* 发布/加入/解散。
// 复刻聊天/会议盘的接线方式，数据全部落库在 evwang，客户端不再直连第三方。
class SquadTab : public QWidget
{
    Q_OBJECT
public:
    explicit SquadTab(QWidget *parent = nullptr);

private slots:
    void refreshList(const QString &type = QString());
    void onCreate();
    void onJoin();
    void onLeaveOrClose();
    void onMembers();

private:
    void renderSquads(const QJsonObject &data);
    QString currentSquadId() const;

    QLineEdit *m_title = nullptr;
    QLineEdit *m_desc = nullptr;
    QLineEdit *m_code = nullptr;
    QPushButton *m_refresh = nullptr;
    QPushButton *m_create = nullptr;
    QPushButton *m_join = nullptr;
    QPushButton *m_leave = nullptr;
    QPushButton *m_close = nullptr;
    QPushButton *m_members = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_membersLabel = nullptr;
};