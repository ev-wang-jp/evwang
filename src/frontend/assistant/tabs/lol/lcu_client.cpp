#include "lcu_client.h"

#include <QEventLoop>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSslError>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <utility>

namespace {

/// Riot login 进程通常输出的 lockfile 路径（所在目录同时用于检测客户端是否运行）。
QString defaultLockfilePath()
{
    const QString process = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return process + QLatin1String("/Riot Games/League of Legends/lockfile");
}

}  // namespace

LcuClient::LcuClient()
    : m_nam(new QNetworkAccessManager)
    , m_lockfilePath(defaultLockfilePath())
{
}

LcuClient::~LcuClient()
{
    delete m_nam;
}

bool LcuClient::loadCredentials()
{
    // 仅当存在 lockfile 时认为客户端正在运行。
    QFile f(m_lockfilePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;

    const QString line = QString::fromUtf8(f.readLine()).trimmed();
    // IPC 快照: npm|port|token|protocol
    const QStringList parts = line.split(QLatin1Char(':'));
    if (parts.size() < 4)
        return false;

    bool okPort = false;
    const quint16 port = parts.at(1).toUShort(&okPort);
    const QString token = parts.at(2);
    if (!okPort || token.isEmpty())
        return false;

    lol::LcuCredentials cred;
    cred.host = QLatin1String("127.0.0.1");
    cred.port = port;
    cred.token = token;
    cred.baseAuth = QStringLiteral("riot:%1").arg(token).toUtf8().toBase64();
    m_cred = std::move(cred);
    return m_cred.isValid();
}

bool LcuClient::tryConnect()
{
    return loadCredentials();
}

QString LcuClient::lcuUrl(const lol::LcuCredentials &c, const QString &endpoint)
{
    return QStringLiteral("https://%1:%2/%3")
        .arg(c.host)
        .arg(c.port)
        .arg(endpoint.startsWith(QLatin1Char('/')) ? endpoint.mid(1) : endpoint);
}

QByteArray LcuClient::authorizationHeader(const QString &baseAuth)
{
    return QByteArrayLiteral("Basic ") + baseAuth.toUtf8();
}

::lol::LcuResult<QByteArray> LcuClient::sendBytes(const QString &method, const QString &endpoint,
                                           const QByteArray *body)
{
    ::lol::LcuResult<QByteArray> result;
    if (!m_cred.isValid()) {
        result.failure = ::lol::LcuFailure::NoCredentials;
        return result;
    }

    QNetworkRequest request(QUrl(lcuUrl(m_cred, endpoint)));
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/json").toUtf8());
    request.setRawHeader(QByteArrayLiteral("Authorization"),
                         authorizationHeader(m_cred.baseAuth));

    QNetworkReply *reply = nullptr;
    const QByteArray up = method.toUpper().toLatin1();
    if (body)
        reply = m_nam->sendCustomRequest(request, up, *body);
    else
        reply = m_nam->sendCustomRequest(request, up);

    // LCU 通常即有端口又要求 https，但自签证书会握手失败；本地信任链放开即可。
    QObject::connect(reply, &QNetworkReply::sslErrors,
                     [reply](const QList<QSslError> &) { reply->ignoreSslErrors(); });

    // 阻塞式等待（LCU 为本机、响应极快）。超时归为 Timeout。
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    timer.start(8000);
    loop.exec();

    if (!reply->isFinished()) {
        reply->abort();
        result.failure = ::lol::LcuFailure::Timeout;
        reply->deleteLater();
        return result;
    }

    result.statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() == QNetworkReply::NoError) {
        result.data = reply->readAll();
        result.failure = ::lol::LcuFailure::None;
    } else if (reply->error() == QNetworkReply::TimeoutError) {
        result.failure = ::lol::LcuFailure::Timeout;
    } else if (reply->error() == QNetworkReply::ConnectionRefusedError) {
        result.failure = ::lol::LcuFailure::Network;
    } else if (reply->error() == QNetworkReply::TemporaryNetworkFailureError) {
        result.failure = ::lol::LcuFailure::Network;
    } else {
        // 非 2xx 但因“服务器响应了”而保留字节，便于读取 serverErrorCode。
        result.data = reply->readAll();
        result.failure = ::lol::LcuFailure::HttpStatus;
    }
    reply->deleteLater();
    return result;
}

::lol::LcuResult<QJsonDocument> LcuClient::getJson(const QString &endpoint)
{
    ::lol::LcuResult<QJsonDocument> result;
    const ::lol::LcuResult<QByteArray> raw = sendBytes(QStringLiteral("GET"), endpoint);
    result.statusCode = raw.statusCode;
    result.failure = raw.failure;
    result.serverErrorCode = raw.serverErrorCode;
    if (!raw.succeeded())
        return result;

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(raw.data, &err);
    if (err.error != QJsonParseError::NoError || doc.isNull()) {
        result.failure = ::lol::LcuFailure::InvalidJson;
        return result;
    }
    result.data = doc;
    result.failure = ::lol::LcuFailure::None;
    return result;
}