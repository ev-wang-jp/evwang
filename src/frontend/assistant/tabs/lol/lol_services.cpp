#include "lol_services.h"

#include <QJsonDocument>

namespace lol {

bool LolServices::rankedStats(QList<RankedEntry> &entries)
{
    if (!isAvailable())
        return false;

    const LcuResult<QJsonDocument> res =
        m_client->getJson(QStringLiteral("/lol-ranked/v1/current-ranked-stats"));
    if (!res.succeeded() || !res.data.isArray())
        return false;

    const QJsonArray arr = res.data.array();
    entries.clear();
    for (const QJsonValue &v : arr) {
        const RankedEntry e = rankedEntryFromJson(v.toObject());
        if (e.queueType == QLatin1String("RANKED_SOLO_5x5")
            || e.queueType == QLatin1String("RANKED_FLEX_SR"))
            entries.append(e);
    }
    return entries.size() > 0;
}

bool LolServices::recentMatches(const QString &puuid, int beginIndex, int count, QList<MatchEntry> &matches)
{
    if (!isAvailable() || puuid.isEmpty())
        return false;

    QString endpoint = QStringLiteral(
        "/lol-match-history/v1/products/lol/%1/matches?begIndex=%2&endIndex=%3")
        .arg(puuid)
        .arg(beginIndex)
        .arg(beginIndex + count);
    const LcuResult<QJsonDocument> res = m_client->getJson(endpoint);
    if (!res.succeeded())
        return false;

    // 战果 JSON：games.game 含 gameDate、gameMode、queue、participantIdentities 等。
    const QJsonArray games = res.data.object()
            .value(QLatin1String("games"))
            .toObject()
            .value(QLatin1String("games"))
            .toArray();

    matches.clear();
    for (const QJsonValue &gv : games) {
        const QJsonObject g = gv.toObject();
        MatchEntry m;
        m.timestamp = static_cast<qint64>(g.value(QLatin1String("gameDate")).toDouble());
        m.mode = g.value(QLatin1String("gameMode")).toString();
        m.queueId = g.value(QLatin1String("queue")).toInt();
        m.gameDuration = g.value(QLatin1String("gameDuration")).toInt();
        m.raw = gv.toObject();
        matches.append(m);
    }
    return matches.size() > 0;
}

bool LolServices::matchReview(const QString &puuid, int count, QList<MatchReview> &out)
{
    out.clear();
    if (!isAvailable() || puuid.isEmpty())
        return false;

    QString endpoint = QStringLiteral(
        "/lol-match-history/v1/products/lol/%1/matches?begIndex=0&endIndex=%2")
        .arg(puuid)
        .arg(count);
    const LcuResult<QJsonDocument> res = m_client->getJson(endpoint);
    if (!res.succeeded())
        return false;

    const QJsonArray games = res.data.object()
            .value(QLatin1String("games"))
            .toObject()
            .value(QLatin1String("games"))
            .toArray();
    static const QStringList itemSlots = {
        QStringLiteral("item0"), QStringLiteral("item1"), QStringLiteral("item2"),
        QStringLiteral("item3"), QStringLiteral("item4"), QStringLiteral("item5"),
        QStringLiteral("item6"),
    };

    for (const QJsonValue &gv : games) {
        const QJsonObject g = gv.toObject();
        const QJsonArray ids = g.value(QLatin1String("participantIdentities")).toArray();
        const QJsonArray parts = g.value(QLatin1String("participants")).toArray();

        // 先按 puuid 定位“我”的 participantId。
        int myIndex = -1;
        for (const QJsonValue &iv : ids) {
            const QJsonObject player = iv.toObject()
                    .value(QLatin1String("player")).toObject();
            if (player.value(QLatin1String("puuid")).toString() == puuid) {
                myIndex = iv.toObject().value(QLatin1String("participantId")).toInt() - 1;
                break;
            }
        }
        if (myIndex < 0 || myIndex >= parts.size())
            continue;

        const QJsonObject me = parts.at(myIndex).toObject();
        const QJsonObject stats = me.value(QLatin1String("stats")).toObject();
        MatchReview r;
        r.win = stats.value(QLatin1String("win")).toBool();
        r.championId = me.value(QLatin1String("championId")).toInt();
        r.kills = stats.value(QLatin1String("kills")).toInt();
        r.deaths = stats.value(QLatin1String("deaths")).toInt();
        r.assists = stats.value(QLatin1String("assists")).toInt();
        r.gold = stats.value(QLatin1String("goldEarned")).toInt();
        r.cs = stats.value(QLatin1String("totalMinionsKilled")).toInt();
        r.lane = me.value(QLatin1String("lane")).toString();
        r.mode = g.value(QLatin1String("gameMode")).toString();
        r.queueId = g.value(QLatin1String("queue")).toInt();
        r.gameDuration = g.value(QLatin1String("gameDuration")).toInt();
        for (const QString &slot : itemSlots) {
            const int id = stats.value(slot).toInt();
            if (id > 0 && id < 2000)
                r.items << QString::number(id);
        }
        out.append(r);
    }
    return out.size() > 0;
}

QString LolServices::tableOfPlayers(const QJsonArray &players)
{
    QStringList lines;
    for (const QJsonValue &v : players) {
        const MatchPlayer p = matchPlayerFromJson(v.toObject());
        lines << QStringLiteral("%1  %2/%3/%4  %5")
                    .arg(p.summonerName)
                    .arg(p.kills).arg(p.deaths).arg(p.assists)
                    .arg(p.championName.isEmpty() ? QString::number(p.championId) : p.championName);
    }
    return lines.isEmpty() ? QString() : lines.join(QLatin1Char('\n'));
}

bool LolServices::championSelect(QList<ChampSelectPlayer> &blue, QList<ChampSelectPlayer> &red)
{
    blue.clear();
    red.clear();
    if (!isAvailable())
        return false;

    const LcuResult<QJsonDocument> res =
        m_client->getJson(QStringLiteral("/lol-gameflow/v1/session"));
    if (!res.succeeded())
        return false;

    const QJsonArray players = res.data.object()
            .value(QLatin1String("gameData"))
            .toObject()
            .value(QLatin1String("players"))
            .toArray();
    for (const QJsonValue &v : players) {
        const QJsonObject o = v.toObject();
        const QString name = o.value(QLatin1String("summonerName")).toString();
        if (name.isEmpty())
            continue;
        ChampSelectPlayer p;
        p.championId = o.value(QLatin1String("championId")).toInt();
        p.summonerName = name;
        p.team = o.value(QLatin1String("team")).toInt();
        p.position = o.value(QLatin1String("position")).toString();
        if (p.team == 100)
            blue.append(p);
        else if (p.team == 200)
            red.append(p);
    }
    return !blue.isEmpty() || !red.isEmpty();
}

bool LolServices::selectedChampion(int &championId)
{
    championId = 0;
    if (!isAvailable())
        return false;

    const LcuResult<QJsonDocument> res =
        m_client->getJson(QStringLiteral("/lol-champ-select/v1/session"));
    if (!res.succeeded())
        return false;

    const QJsonObject session = res.data.object();
    const int myCell = session.value(QLatin1String("localPlayerCellId")).toInt();
    const QJsonArray myTeam = session.value(QLatin1String("myTeam")).toArray();
    for (const QJsonValue &v : myTeam) {
        const QJsonObject o = v.toObject();
        if (o.value(QLatin1String("cellId")).toInt() == myCell) {
            championId = o.value(QLatin1String("championId")).toInt();
            return championId > 0;
        }
    }
    return false;
}

QString LolServices::suggestBuild(int championId)
{
    // 本机静态符文/出装模板（自动配的本地底座，可后续替换为 evwang 云端推荐）。
    struct Build {
        int id;
        QString runes;
        QString items;
    };
    static const Build presets[] = {
        { 266, "强攻→凯旋→传说:欢欣→致命一击 / 副系:绝对专注·风暴聚集 / 攻速·自适应·生命",
          "多兰剑→锯齿→幽梦→收集者→赛瑞尔达→夜之锋刃" },
        { 122, "征服者→凯旋→传说:欢欣→砍倒 / 副系:血之滋味·灵验猎手 / 攻速·自适应·生命",
          "多兰剑→三相→死亡之舞→复活甲→守护天使" },
        { 76, "强攻→气定神闲→传说:韧性→坚毅不倒 / 副系:血之滋味·贪欲猎手 / 攻速·自适应·魔抗",
          "多兰剑→破败→智慧末刃→冰霜之锤" },
    };
    const Build *fallback = nullptr;
    for (const Build &b : presets)
        if (b.id == championId) fallback = &b;
    if (!fallback)
        return QStringLiteral("（无本英雄预设，使用通用模板）\n主系:征服者→凯旋→韧性→坚毅不倒\n副系:血之滋味·贪欲猎手");
    return QStringLiteral("符文:\n%1\n出装:\n%2").arg(fallback->runes, fallback->items);
}

}  // namespace lol