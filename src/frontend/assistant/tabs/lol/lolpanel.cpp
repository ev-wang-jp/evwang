#include "lolpanel.h"
#include "lcu_client.h"
#include "lol_services.h"
#include "loloverlay.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

LolPanel::LolPanel(QWidget *parent)
    : QScrollArea(parent)
    , m_client(new LcuClient)
    , m_services(new ::lol::LolServices(m_client))
{
    setWidgetResizable(true);
    auto *content = new QWidget(this);
    auto *lay = new QVBoxLayout(content);

    auto *title = new QLabel(QStringLiteral("英雄联盟 · LCU 数据面板"));
    title->setStyleSheet(QStringLiteral("font-size:16px;font-weight:bold;"));
    lay->addWidget(title);

    m_refresh = new QPushButton(QStringLiteral("刷新数据"), this);
    lay->addWidget(m_refresh);

    m_overlayBtn = new QPushButton(QStringLiteral("显示置顶浮层"), this);
    lay->addWidget(m_overlayBtn);
    m_overlay = new ::lol::Overlay(this);
    connect(m_overlayBtn, &QPushButton::clicked, this, [this] {
        m_overlay->showAdvice(adviceText());
        m_overlayBtn->setText(m_overlay->isVisible()
                              ? QStringLiteral("隐藏置顶浮层")
                              : QStringLiteral("显示置顶浮层"));
    });

    m_status = new QLabel(QStringLiteral("点击“刷新数据”读取本机 LCU。"), this);
    m_status->setWordWrap(true);
    lay->addWidget(m_status);

    auto *rTitle = new QLabel(QStringLiteral("—— 排位 ——"));
    lay->addWidget(rTitle);
    m_ranked = new QLabel(this);
    m_ranked->setWordWrap(true);
    lay->addWidget(m_ranked);

    auto *lTitle = new QLabel(QStringLiteral("—— 当前对局 ——"));
    lay->addWidget(lTitle);
    m_live = new QLabel(this);
    m_live->setWordWrap(true);
    lay->addWidget(m_live);

    auto *hTitle = new QLabel(QStringLiteral("—— 近期战绩 ——"));
    lay->addWidget(hTitle);
    m_history = new QLabel(this);
    m_history->setWordWrap(true);
    lay->addWidget(m_history);

    auto *rvTitle = new QLabel(QStringLiteral("—— 对战复盘（我） ——"));
    lay->addWidget(rvTitle);
    m_review = new QLabel(this);
    m_review->setWordWrap(true);
    lay->addWidget(m_review);

    auto *aiTitle = new QLabel(QStringLiteral("—— AI 对局建议 ——"));
    lay->addWidget(aiTitle);
    m_ai = new QLabel(this);
    m_ai->setWordWrap(true);
    lay->addWidget(m_ai);

    lay->addStretch(1);
    setWidget(content);

    connect(m_refresh, &QPushButton::clicked, this, &LolPanel::refresh);
}

void LolPanel::appendStatus(const QString &s)
{
    const QString old = m_status->text();
    m_status->setText(old.isEmpty() ? s : old + QLatin1Char('\n') + s);
}

void LolPanel::refreshAll()
{
    renderRanked();
    renderLive();
    renderHistory();
    renderReview();
    renderAdvice();
}

void LolPanel::refresh()
{
    m_status->clear();
    appendStatus(m_client->tryConnect()
                     ? QStringLiteral("已连接 LCU (端口 %1)").arg(m_client->credentials().port)
                     : QStringLiteral("未发现运行中的客户端（lockfile 不存在或已关闭）。"));
    refreshAll();
}

void LolPanel::renderRanked()
{
    QList<::lol::RankedEntry> entries;
    if (!m_services->rankedStats(entries)) {
        m_ranked->setText(QStringLiteral("（无排位数据）"));
        return;
    }
    QStringList lines;
    for (const auto &e : entries)
        lines << QStringLiteral("%1  %2段%3  %4胜点  胜%5/负%6")
                      .arg(e.queueType == QLatin1String("RANKED_FLEX_SR")
                               ? QStringLiteral("灵活排位")
                               : QStringLiteral("单双排"))
                      .arg(e.tierName, e.divisionName)
                      .arg(e.leaguePoints)
                      .arg(e.wins)
                      .arg(e.losses);
    m_ranked->setText(lines.join(QLatin1Char('\n')));
}

void LolPanel::renderLive()
{
    QList<::lol::ChampSelectPlayer> blue, red;
    if (!m_services->championSelect(blue, red)) {
        m_live->setText(QStringLiteral("当前不在选人阶段（或尚未进入对局）。"));
        return;
    }
    QStringList lines;
    lines << QStringLiteral("—— 蓝方(100) ——");
    for (const auto &p : blue)
        lines << QStringLiteral("%1  [英雄%2 · %3]").arg(p.summonerName)
                                                      .arg(p.championId)
                                                      .arg(p.position);
    lines << QStringLiteral("—— 红方(200) ——");
    for (const auto &p : red)
        lines << QStringLiteral("%1  [英雄%2 · %3]").arg(p.summonerName)
                                                      .arg(p.championId)
                                                      .arg(p.position);

    // 自动配：定位“我”的选中英雄并给出本机模板。
    int myChamp = 0;
    if (m_services->selectedChampion(myChamp)) {
        lines << QStringLiteral("—— 自动配（我·英雄%1）——").arg(myChamp);
        lines << ::lol::LolServices::suggestBuild(myChamp);
    }
    m_live->setText(lines.join(QLatin1Char('\n')));
}

void LolPanel::renderHistory()
{
    // 需当前召唤师 puuid 才能取战绩。
    const ::lol::LcuResult<QJsonDocument> me =
        m_client->getJson(QStringLiteral("/lol-summoner/v1/current-summoner"));
    QString puuid;
    if (me.succeeded())
        puuid = me.data.object().value(QLatin1String("puuid")).toString();

    QList<::lol::MatchEntry> matches;
    if (puuid.isEmpty() || !m_services->recentMatches(puuid, 0, 8, matches)) {
        m_history->setText(QStringLiteral("（暂无战绩）"));
        return;
    }
    QStringList lines;
    for (const auto &m : matches)
        lines << QStringLiteral("队列%1 · %2 · %3s")
                      .arg(m.queueId)
                      .arg(m.mode)
                      .arg(m.gameDuration);
    m_history->setText(lines.join(QLatin1Char('\n')));
}

void LolPanel::renderReview()
{
    const ::lol::LcuResult<QJsonDocument> me =
        m_client->getJson(QStringLiteral("/lol-summoner/v1/current-summoner"));
    QString puuid;
    if (me.succeeded())
        puuid = me.data.object().value(QLatin1String("puuid")).toString();

    QList<::lol::MatchReview> reviews;
    if (puuid.isEmpty() || !m_services->matchReview(puuid, 10, reviews)) {
        m_review->setText(QStringLiteral("（暂无复盘数据）"));
        return;
    }
    int wins = 0;
    QStringList lines;
    for (const auto &r : reviews) {
        if (r.win) ++wins;
        lines << QStringLiteral("%1  [%2·%3]  %4/%5/%6  金币%7  补刀%8  出装 %9")
                      .arg(r.win ? QStringLiteral("胜") : QStringLiteral("负"))
                      .arg(r.mode, QString::number(r.championId))
                      .arg(r.kills).arg(r.deaths).arg(r.assists)
                      .arg(r.gold).arg(r.cs)
                      .arg(r.items.isEmpty() ? QStringLiteral("—") : r.items.join(QLatin1Char(',')));
    }
    if (lines.isEmpty()) {
        m_review->setText(QStringLiteral("（暂无复盘数据）"));
        return;
    }
    lines.prepend(QStringLiteral("最近 %1 场 · 胜 %2 / 负 %3").arg(reviews.size()).arg(wins).arg(reviews.size() - wins));
    m_review->setText(lines.join(QLatin1Char('\n')));
}

void LolPanel::renderAdvice()
{
    m_ai->setText(adviceText());
}

QString LolPanel::adviceText() const
{
    // 基于本地复盘 + 选人英雄，生成一条可执行的 AI 建议文本（可后续接 evwang AI 服务）。
    const ::lol::LcuResult<QJsonDocument> me =
        m_client->getJson(QStringLiteral("/lol-summoner/v1/current-summoner"));
    QString puuid;
    if (me.succeeded())
        puuid = me.data.object().value(QLatin1String("puuid")).toString();

    QList<::lol::MatchReview> reviews;
    if (puuid.isEmpty() || !m_services->matchReview(puuid, 10, reviews))
        return QStringLiteral("（数据不足，暂无法生成建议）");
    int wins = 0, kills = 0, deaths = 0, assists = 0;
    for (const auto &r : reviews) {
        if (r.win) ++wins;
        kills += r.kills; deaths += r.deaths; assists += r.assists;
    }
    const int n = reviews.size();
    const double kda = (deaths == 0) ? double(kills + assists)
                                     : double(kills + assists) / double(deaths);
    const double wr = 100.0 * wins / n;

    int myChamp = 0;
    m_services->selectedChampion(myChamp);

    QStringList tips;
    tips << QStringLiteral("综合胜率 %.1f%%（最近%1场），KDA %.2f。")
                .arg(wr, 0, 'f', 1).arg(n).arg(kda, 0, 'f', 2);
    if (wr < 45.0)
        tips << QStringLiteral("近期胜率偏低：少接逆风团，优先保证补刀落单发育，或练习视野控制。");
    else if (kda < 1.0)
        tips << QStringLiteral("击杀/助攻占比不高：多跟团补伤害，避免单带被抓。");
    else if (wr >= 60.0)
        tips << QStringLiteral("手感在线，保持当前出装节奏，注意对位克制即可。");
    else
        tips << QStringLiteral("状态均衡：稳住对线，中期围绕资源点（小龙/先锋）抱团。");
    if (myChamp > 0)
        tips << QStringLiteral("本局确认英雄[%1]，已同步下方自动配模板。")
                    .arg(myChamp);
    return tips.join(QLatin1Char('\n'));
}