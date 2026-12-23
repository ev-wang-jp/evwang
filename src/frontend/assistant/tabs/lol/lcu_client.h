#pragma once

// LOL 模块 - LCU 客户端核心层
// 从 LOL-GameAssistant-master (Application/LeagueClient) 忠实移植到 Qt/C++。
// 职责边界与源工程一致：
//   - 本机 League Client 认证信息检测（lockfile）-> ILeagueClientConnection
//   - 应用用例只表达“发什么请求”，不绑定 HttpClient/token/具体 URL -> ILcuRequestSender
//   - 明确区分“空响应”与“传输失败” -> LcuResponse<T>

#include <QByteArray>
#include <QJsonDocument>
#include <QString>

class QNetworkAccessManager;

namespace lol {

/// 请求/解析失败分类，与源 LcuFailure 枚举对齐。
enum class LcuFailure {
    None,
    NoCredentials,  ///< 未获取到 lockfile 认证信息，客户端未启动
    HttpStatus,     ///< HTTP 状态非 2xx
    Timeout,
    Network,
    Unexpected,
    InvalidJson     ///< 2xx 但正文无法解析为期望结构
};

/// 应用可读取的结果；空成功正文与传输失败明确区分（对应源 LcuResponse<T>）。
template <typename T>
struct LcuResult {
    T data{};                      ///< 解析后的数据；失败时为空
    int statusCode = 0;            ///< HTTP 状态码，0 表示未收到
    LcuFailure failure = LcuFailure::None;
    QString serverErrorCode;       ///< LCU 错误码（如 RPC_ERROR）

    bool succeeded() const {
        return failure == LcuFailure::None && statusCode >= 200 && statusCode < 300;
    }
};

/// 由 lockfile 解析出的本机 LCU 连接元信息。
struct LcuCredentials {
    QString host;      ///< 通常 127.0.0.1，源自 lockfile
    quint16 port = 0;  ///< LCU 应用端口
    QString token;     ///< Remoting-Auth-Token（lockfile 第 3 段）
    QString baseAuth;  ///< "riot:" + token 的 base64，用于 Basic 鉴权

    bool isValid() const { return port > 0 && !token.isEmpty(); }
};

}  // namespace lol

/// 同步/异步 LCU 请求核心。等价于源 ILcuRequestSender + ILcuResultRequestSender。
class LcuClient
{
public:
    explicit LcuClient();
    ~LcuClient();

    LcuClient(const LcuClient &) = delete;
    LcuClient &operator=(const LcuClient &) = delete;

    /// 检测并应用当前 LCU 认证信息；客户端未启动时返回 false（ILeagueClientConnection::TryConnect）。
    bool tryConnect();

    /// 读取 LCU JSON 响应为字节数组（源 GetBytesAsync 语义，失败返回空）。
    ::lol::LcuResult<QByteArray> sendBytes(const QString &method, const QString &endpoint,
                                         const QByteArray *body = nullptr);

    /// 加载 lockfile 并解析认证信息（可在 tryConnect 前单独调用）。
    bool loadCredentials();

    const ::lol::LcuCredentials &credentials() const { return m_cred; }
    bool isConnected() const { return m_cred.isValid(); }

    /// 便捷：读取并解析 JSON 文档；失败返回空文档（源 GetJsonAsync<T> 语义）。
    ::lol::LcuResult<QJsonDocument> getJson(const QString &endpoint);

    static QString lcuUrl(const ::lol::LcuCredentials &c, const QString &endpoint);
    static QByteArray authorizationHeader(const QString &baseAuth);

private:
    QNetworkAccessManager *m_nam = nullptr;
    ::lol::LcuCredentials m_cred;
    QString m_lockfilePath;
};