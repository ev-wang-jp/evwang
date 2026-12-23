#include "squadtab.h"

#include "../common/authmanager.h"
#include "../common/liveapi.h"

#include <QAbstractItemView>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

SquadTab::SquadTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);

    auto *title = new QLabel(QStringLiteral("开黑大厅（evwang 后端）"));
    title->setStyleSheet(QStringLiteral("font-size:16px;font-weight:bold;"));
    root->addWidget(title);

    // 创建区
    auto *createRow = new QHBoxLayout;
    m_title = new QLineEdit(this);
    m_title->setPlaceholderText(QStringLiteral("房间标题，如：匹配 / 大乱斗"));
    m_desc = new QLineEdit(this);
    m_desc->setPlaceholderText(QStringLiteral("描述（可选）"));
    m_create = new QPushButton(QStringLiteral("创建开黑房"), this);
    createRow->addWidget(m_title, 3);
    createRow->addWidget(m_desc, 3);
    createRow->addWidget(m_create, 1);
    root->addLayout(createRow);

    // 加入 / 操作区
    auto *opRow = new QHBoxLayout;
    m_code = new QLineEdit(this);
    m_code->setPlaceholderText(QStringLiteral("6位邀请码"));
    m_code->setMaxLength(6);
    m_join = new QPushButton(QStringLiteral("加入"), this);
    m_refresh = new QPushButton(QStringLiteral("刷新列表"), this);
    m_members = new QPushButton(QStringLiteral("成员"), this);
    m_leave = new QPushButton(QStringLiteral("退出"), this);
    m_close = new QPushButton(QStringLiteral("解散(房主)"), this);
    opRow->addWidget(m_code, 2);
    opRow->addWidget(m_join);
    opRow->addWidget(m_refresh);
    opRow->addWidget(m_members);
    opRow->addWidget(m_leave);
    opRow->addWidget(m_close);
    root->addLayout(opRow);

    m_table = new QTableWidget(0, 4, this);
    m_table->setHorizontalHeaderLabels({QStringLiteral("标题"), QStringLiteral("邀请码"),
                                        QStringLiteral("房主"), QStringLiteral("人数")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    root->addWidget(m_table, 1);

    m_membersLabel = new QLabel(this);
    m_membersLabel->setWordWrap(true);
    root->addWidget(m_membersLabel);

    connect(m_create, &QPushButton::clicked, this, &SquadTab::onCreate);
    connect(m_join, &QPushButton::clicked, this, &SquadTab::onJoin);
    connect(m_refresh, &QPushButton::clicked, this, [this] { refreshList(); });
    connect(m_members, &QPushButton::clicked, this, &SquadTab::onMembers);
    connect(m_leave, &QPushButton::clicked, this, &SquadTab::onLeaveOrClose);
    connect(m_close, &QPushButton::clicked, this, &SquadTab::onLeaveOrClose);

    LiveService *svc = LiveService::instance();
    svc->setToken(AuthManager::instance()->token());
    connect(svc, &LiveService::squadsReceived, this, &SquadTab::renderSquads);
    connect(svc, &LiveService::squadCreated, this, [this] { refreshList(); });
    connect(svc, &LiveService::squadJoined, this, [this] { refreshList(); });
    connect(svc, &LiveService::squadLeft, this, [this] { refreshList(); });
    connect(svc, &LiveService::squadClosed, this, [this] {
        m_membersLabel->setText(QStringLiteral("该房间已解散。"));
        refreshList();
    });
    connect(svc, &LiveService::squadMembersReceived, this, [this](const QJsonObject &d) {
        const QJsonArray arr = d.value(QLatin1String("members")).toArray();
        QStringList names;
        for (const QJsonValue &v : arr)
            names << v.toObject().value(QLatin1String("displayName")).toString();
        m_membersLabel->setText(QStringLiteral("成员(%1)：%2")
                                .arg(arr.size())
                                .arg(names.join(QLatin1Char('，'))));
    });

    refreshList();
}

QString SquadTab::currentSquadId() const
{
    const int row = m_table->currentRow();
    if (row < 0) return QString();
    const auto *it = m_table->item(row, 1);
    return it ? it->data(Qt::UserRole).toString() : QString();
}

void SquadTab::onCreate()
{
    const QString title = m_title->text().trimmed();
    if (title.isEmpty()) {
        m_membersLabel->setText(QStringLiteral("请先填写房间标题。"));
        return;
    }
    LiveService::instance()->createSquad(title, m_desc->text().trimmed());
}

void SquadTab::onJoin()
{
    const QString code = m_code->text().trimmed();
    if (code.isEmpty()) {
        m_membersLabel->setText(QStringLiteral("请填写邀请码或先选中列表一行。"));
        return;
    }
    LiveService::instance()->joinSquad(code, QString());
}

void SquadTab::onLeaveOrClose()
{
    const QString id = currentSquadId();
    if (id.isEmpty()) {
        m_membersLabel->setText(QStringLiteral("未选择房间。「解散」仅房主可用。"));
        return;
    }
    if (sender() == m_close)
        LiveService::instance()->closeSquad(id);
    else
        LiveService::instance()->leaveSquad(id);
}

void SquadTab::onMembers()
{
    const QString id = currentSquadId();
    if (id.isEmpty()) {
        m_membersLabel->setText(QStringLiteral("未选择房间。"));
        return;
    }
    LiveService::instance()->squadMembers(id);
}

void SquadTab::refreshList(const QString &type)
{
    LiveService::instance()->listSquads(type);
}

void SquadTab::renderSquads(const QJsonObject &data)
{
    const QJsonArray arr = data.value(QLatin1String("squads")).toArray();
    m_table->setRowCount(arr.size());
    for (int i = 0; i < arr.size(); ++i) {
        const QJsonObject o = arr.at(i).toObject();
        auto *t = new QTableWidgetItem(o.value(QLatin1String("title")).toString());
        auto *c = new QTableWidgetItem(o.value(QLatin1String("code")).toString());
        c->setData(Qt::UserRole, o.value(QLatin1String("id")).toString());
        auto *h = new QTableWidgetItem(o.value(QLatin1String("hostName")).toString());
        auto *n = new QTableWidgetItem(QStringLiteral("%1 人").arg(
            o.value(QLatin1String("memberCount")).toString()));
        m_table->setItem(i, 0, t);
        m_table->setItem(i, 1, c);
        m_table->setItem(i, 2, h);
        m_table->setItem(i, 3, n);
    }
}