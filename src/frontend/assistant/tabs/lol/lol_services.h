#pragma once

// LOL 模块 - 领域服务（对应 LOL-GameAssistant-master 的 Application 层：
// IRankedStatsService / IMatchHistoryService / IChampionSelectService）。
// 应用用例只表达“要什么数据”，请求发送与鉴权全部下沉到 LcuClient。

#include <QJsonArray>
#include <QList>

#include "lcu_client.h"
#include "lol_domain.h"

namespace lol {

/// 以当前 LCU 客户端为数据源的一组领域服务。
class LolServices
{
public:
    explicit LolServices(LcuClient *client) : m_client(client) {}

    /// 已连接检测。
    bool isAvailable() const { return m_client && m_client->isConnected(); }

    // ---- 排位（IRankedStatsService）----
    /// 读取当前排位统计；失败返回 false，成功填充 entries。
    bool rankedStats(QList<RankedEntry> &entries);

    // ---- 近期战绩（IMatchHistoryService）----
    /// 读取最近一页战绩摘要；失败返回 false。
    bool recentMatches(const QString &puuid, int beginIndex, int count, QList<MatchEntry> &matches);

    // ---- 战绩复盘（对应源 MatchReview）----
    /// 最近 count 场中“我”的逐场复盘数据；失败返回 false。
    bool matchReview(const QString &puuid, int count, QList<MatchReview> &out);

    // ---- 选人伴随（对应源 LiveGame/IChampionSelectService）----
    /// 当前选人 session 里“我”选定的英雄 id；未开选人/未选返回 false。
    bool selectedChampion(int &championId);
    static QString suggestBuild(int championId);   ///< 本机静态符文/出装模板

    /// 由战绩 JSON 解析出玩家 KDA 表格（对局内 players）。
    static QString tableOfPlayers(const QJsonArray &players);

    // ---- 英雄选择（IChampionSelectService）----
    /// 读取选人快照；失败返回 false，成功填充蓝/红两方。
    bool championSelect(QList<ChampSelectPlayer> &blue, QList<ChampSelectPlayer> &red);

private:
    LcuClient *m_client = nullptr;
};

}  // namespace lol