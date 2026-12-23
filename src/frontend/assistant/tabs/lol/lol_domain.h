#pragma once

// LOL 模块 - 领域模型（对应 LOL-GameAssistant-master 的 Domain 层数据结构）。
// 纯数据、无逻辑，字段名与 LCU 返回的 JSON 对齐，解析用大小写不敏感匹配。

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace lol {

// ---------- 排位 ----------
/// 排位队列中的单一条目（段位用 LCU 整数层级表达，源 RankedStats 同约定）。
struct RankedEntry {
    QString queueType;     ///< RANKED_SOLO_5x5 / RANKED_FLEX_SR
    int tier = -1;         ///< 0=黑铁 ... 7=最强王者（LCU rankedTier）
    int division = 0;      ///< 0..3 -> 显示为 1..4
    int leaguePoints = 0;
    int wins = 0;
    int losses = 0;
    QString tierName;      ///< 语义化段位名
    QString divisionName;  ///< 语义化小段
};

/// 解析 /lol-ranked/v1/current-ranked-stats 数组中的单条。
inline RankedEntry rankedEntryFromJson(const QJsonObject &o)
{
    static const QStringList tierNames = {
        QStringLiteral("坚韧黑铁"), QStringLiteral("英勇黄铜"), QStringLiteral("不屈白银"),
        QStringLiteral("荣耀黄金"), QStringLiteral("璀璨钻石"), QStringLiteral("超凡大师"),
        QStringLiteral("傲世宗师"), QStringLiteral("最强王者"),
    };
    RankedEntry e;
    e.queueType = o.value(QLatin1String("queueType")).toString();
    e.tier = o.value(QLatin1String("rankedTier")).toInt();
    e.division = o.value(QLatin1String("rankedDivision")).toInt() + 1;
    e.leaguePoints = o.value(QLatin1String("leaguePoints")).toInt();
    e.wins = o.value(QLatin1String("wins")).toInt();
    e.losses = o.value(QLatin1String("losses")).toInt();
    if (e.tier >= 0 && e.tier < tierNames.size())
        e.tierName = tierNames.at(e.tier);
    else
        e.tierName = QStringLiteral("层级%1").arg(e.tier);
    e.divisionName = (e.division >= 1 && e.division <= 4)
            ? QString::number(e.division) : QStringLiteral("—");
    return e;
}

// ---------- 近期战绩 ----------
struct MatchPlayer {
    int championId = 0;
    QString championName;
    QString summonerName;
    QString position;
    int team = 0;
    int kills = 0, deaths = 0, assists = 0;
    int totalMinionsKilled = 0;
    bool win = false;
};

/// 对应源 MatchHistory 摘要卡片所需的最小字段集。
struct MatchEntry {
    QString matchId;
    QString mode;           ///< gameMode
    int queueId = 0;
    qint64 timestamp = 0;
    bool win = false;
    QString championName;
    int kills = 0, deaths = 0, assists = 0;
    int totalMinionsKilled = 0;
    int gameDuration = 0;   ///< 秒
    QString lane;           ///< lane/position
    QJsonObject raw;        ///< 保留原始 JSON 供细节展开
};

/// 单场复盘（对局内“我”的数据，对应源 MatchReview）。
struct MatchReview {
    bool win = false;
    int championId = 0;
    int kills = 0, deaths = 0, assists = 0;
    int gold = 0;            ///< goldEarned
    int cs = 0;              ///< totalMinionsKilled
    QString lane;
    QStringList items;       ///< item0..item6 组装的 7 件装备 id
    QString mode;
    int queueId = 0;
    int gameDuration = 0;    ///< 秒
};

// ---------- 英雄选择 ----------
struct ChampSelectPlayer {
    int championId = 0;
    QString summonerName;
    int team = 0;           ///< 100 蓝 / 200 红
    QString position;
    bool isSelf = false;
    QString spellsJson;     ///< 对局召唤师技能 JSON（源 ChampionSelectionSnapshot）
};

inline MatchPlayer matchPlayerFromJson(const QJsonObject &o)
{
    MatchPlayer p;
    p.championId = o.value(QLatin1String("championId")).toInt();
    p.summonerName = o.value(QLatin1String("summonerName")).toString();
    p.position = o.value(QLatin1String("position")).toString();
    p.team = o.value(QLatin1String("team")).toInt();
    p.kills = o.value(QLatin1String("kills")).toInt();
    p.deaths = o.value(QLatin1String("deaths")).toInt();
    p.assists = o.value(QLatin1String("assists")).toInt();
    p.totalMinionsKilled = o.value(QLatin1String("totalMinionsKilled")).toInt();
    p.win = o.value(QLatin1String("win")).toBool();
    return p;
}

}  // namespace lol