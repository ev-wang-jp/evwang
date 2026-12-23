#include "diagtab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QTextBrowser>
#include <QPushButton>
#include <QLabel>
#include <QHostInfo>
#include <QProcess>
#include <QSslSocket>
#include <QHostAddress>
#include <QSslConfiguration>
#include <QDateTime>
#include <QScrollBar>
#include <QStringList>

DiagTab::DiagTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *bar = new QHBoxLayout();
    bar->addWidget(new QLabel("目标(Host/IP):"));
    m_hostEdit = new QLineEdit();
    m_hostEdit->setPlaceholderText("e.g. www.baidu.com 或 39.107.238.87");
    bar->addWidget(m_hostEdit, 1);
    m_runBtn = new QPushButton("开始诊断");
    bar->addWidget(m_runBtn);
    root->addLayout(bar);

    m_out = new QTextBrowser();
    m_out->setOpenExternalLinks(true);
    m_out->setStyleSheet("QTextBrowser{background:#1e1e1e;color:#d6d6d6;"
            "font-family:Consolas,'Microsoft YaHei';font-size:13px;}");
    root->addWidget(m_out, 1);

    m_status = new QLabel("就绪");
    root->addWidget(m_status);

    connect(m_runBtn, &QPushButton::clicked, this, &DiagTab::run);
    connect(m_hostEdit, &QLineEdit::returnPressed, this, &DiagTab::run);
}

void DiagTab::run()
{
    m_host = m_hostEdit->text().trimmed();
    if (m_host.isEmpty()) { m_status->setText("请输入目标"); return; }
    m_out->clear();
    m_runBtn->setEnabled(false);
    append(QString("<h4 style='color:#4a9eff;margin:4px 0;'>=== 正在诊断: %1 ===</h4>").arg(m_host.toHtmlEscaped()));
    doDnsLookup();
}

void DiagTab::append(const QString &html)
{
    m_out->append(html);
    m_out->verticalScrollBar()->setValue(m_out->verticalScrollBar()->maximum());
}

static bool isIpLike(const QString &s)
{
    QHostAddress a; return a.setAddress(s) && a.protocol() == QAbstractSocket::IPv4Protocol;
}

void DiagTab::doDnsLookup()
{
    append("<div style='color:#7ee787'><b>[1/4] DNS 解析</b></div>");
    if (isIpLike(m_host)) {
        append("目标为 IP，跳过 DNS 正向解析。<br>");
        doPing();
        return;
    }
    QHostInfo::lookupHost(m_host, this, [this](const QHostInfo &hi) {
        if (hi.error() != QHostInfo::NoError) {
            append("<span style='color:#ff8080'>DNS 解析失败: " + hi.errorString().toHtmlEscaped() + "</span><br>");
        } else {
            QString addrs;
            for (const QHostAddress &a : hi.addresses())
                addrs += a.toString() + "  ";
            append("解析到: <b>" + addrs.toHtmlEscaped() + "</b><br>");
        }
        doPing();
    });
}

void DiagTab::doPing()
{
    append("<div style='color:#7ee787'><b>[2/4] Ping 连通性</b></div>");
#ifdef Q_OS_WIN
    QStringList args{"-n", "4", m_host};
#else
    QStringList args{"-c", "4", m_host};
#endif
    m_proc = new QProcess(this);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int, QProcess::ExitStatus) {
        QByteArray out = m_proc->readAllStandardOutput() + m_proc->readAllStandardError();
        append("<pre style='margin:2px 0;'>" + QString::fromUtf8(out).toHtmlEscaped() + "</pre>");
        m_proc->deleteLater(); m_proc = nullptr;
        doTracert();
    });
    m_proc->start("ping", args);
    if (!m_proc->waitForStarted(1500)) append("无法启动 ping。<br>");
}

void DiagTab::doTracert()
{
    append("<div style='color:#7ee787'><b>[3/4] 路由跟踪</b></div>");
#ifdef Q_OS_WIN
    QString cmd = "tracert", arg = "tracert";
#else
    QString cmd = "traceroute", arg = "traceroute";
#endif
    Q_UNUSED(cmd);
    m_proc = new QProcess(this);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int, QProcess::ExitStatus) {
        QByteArray out = m_proc->readAllStandardOutput() + m_proc->readAllStandardError();
        append("<pre style='margin:2px 0;'>" + QString::fromUtf8(out).toHtmlEscaped() + "</pre>");
        m_proc->deleteLater(); m_proc = nullptr;
        doSecureProbe();
    });
#ifdef Q_OS_WIN
    m_proc->start("tracert", QStringList{m_host});
#else
    m_proc->start("traceroute", QStringList{m_host});
#endif
    if (!m_proc->waitForStarted(1500)) append("无法启动路由跟踪。<br>");
}

void DiagTab::doSecureProbe()
{
    append("<div style='color:#7ee787'><b>[4/4] TLS/端口 443 探测</b></div>");
    m_sock = new QSslSocket(this);
    m_sock->setPeerVerifyMode(QSslSocket::QueryPeer);
    QObject::connect(m_sock, &QSslSocket::encrypted, this, [this]() {
        QSslCertificate cert = m_sock->peerCertificate();
        if (cert.isNull()) {
            append("TLS 握手成功，但未返回证书。<br>");
        } else {
            QDateTime exp = cert.expiryDate();
            bool valid = QDateTime::currentDateTime() < exp;
            append(QString("TLS 加密连接成功。<br>")
                   + "签发者: " + cert.issuerDisplayName().toHtmlEscaped() + "<br>"
                   + "主题: " + cert.subjectDisplayName().toHtmlEscaped() + "<br>"
                   + "有效期至: " + exp.toString("yyyy-MM-dd hh:mm:ss").toHtmlEscaped()
                   + (valid ? " <span style='color:#7ee787'>(有效)</span>"
                            : " <span style='color:#ff8080'>(已过期)</span>") + "<br>");
        }
        m_sock->disconnectFromHost();
        finish("诊断完成");
    });
    QObject::connect(m_sock, QOverload<const QList<QSslError>&>::of(&QSslSocket::sslErrors),
            this, [this](const QList<QSslError>&) {
        m_sock->ignoreSslErrors();
    });
    m_sock->connectToHostEncrypted(m_host, 443);
    m_sock->waitForEncrypted(4000);
    if (m_sock->state() != QAbstractSocket::ConnectedState)
        append("<span style='color:#ff8080'>端口 443 无法建立 TLS 连接（可能未开放或非 HTTPS 服务）。</span><br>");
    m_sock->deleteLater(); m_sock = nullptr;
    finish("诊断完成");
}

void DiagTab::finish(const QString &status)
{
    m_runBtn->setEnabled(true);
    m_status->setText(status);
}