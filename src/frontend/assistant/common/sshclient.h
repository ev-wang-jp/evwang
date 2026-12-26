#ifndef SSHCLIENT_H
#define SSHCLIENT_H

#include <QString>
#include <QStringList>
#include <QCoreApplication>
#include <QFileInfo>
#include <QProcessEnvironment>
#include "sshaskpass.h"

namespace SshClient {

enum class Type { None, OpenSsh, Plink };

struct Client {
    Type type = Type::None;
    QString sshExe;
    QString scpExe;
    QString error;
    bool isValid() const { return type != Type::None; }
};

inline Client detect()
{
    Client c;

    // 1. 优先系统 OpenSSH（Win10 1809+ 自带，无需随包分发 plink.exe）
    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QString systemRoot = env.value(QStringLiteral("SystemRoot"), QStringLiteral("C:\\Windows"));
    const QString sysSsh = systemRoot + QStringLiteral("/System32/OpenSSH/ssh.exe");
    const QString sysScp = systemRoot + QStringLiteral("/System32/OpenSSH/scp.exe");
    if (QFileInfo::exists(sysSsh)) {
        c.type = Type::OpenSsh;
        c.sshExe = sysSsh;
        c.scpExe = QFileInfo::exists(sysScp) ? sysScp : QString();
        return c;
    }

    // 2. 随包分发的 plink.exe / pscp.exe（PuTTY 套件）
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString plink = appDir + QStringLiteral("/plink.exe");
    const QString pscp  = appDir + QStringLiteral("/pscp.exe");
    if (QFileInfo::exists(plink)) {
        c.type = Type::Plink;
        c.sshExe = plink;
        c.scpExe = QFileInfo::exists(pscp) ? pscp : QString();
        return c;
    }

    // 3. 也尝试 PATH 里的 ssh
    c.error = QStringLiteral("未找到 SSH 客户端：请确认系统已安装 OpenSSH（%1），或在程序目录放置 plink.exe")
                  .arg(sysSsh);
    return c;
}

inline QStringList sshArgs(const Client &c, const QString &user, const QString &host,
                            int port, const QString &keyFile, bool tty)
{
    QStringList args;
    if (c.type == Type::OpenSsh) {
        args << QStringLiteral("-p") << QString::number(port)
             << QStringLiteral("-o") << QStringLiteral("StrictHostKeyChecking=no")
             << QStringLiteral("-o") << QStringLiteral("UserKnownHostsFile=NUL")
             << QStringLiteral("-o") << QStringLiteral("LogLevel=ERROR");
        if (tty) args << QStringLiteral("-tt");
        if (!keyFile.isEmpty()) args << QStringLiteral("-i") << keyFile;
        args << user + QStringLiteral("@") + host;
    } else {
        args << QStringLiteral("-ssh")
             << QStringLiteral("-P") << QString::number(port)
             << QStringLiteral("-no-antispoof")
             << QStringLiteral("-batch");
        if (tty) args << QStringLiteral("-t");
        if (!keyFile.isEmpty()) args << QStringLiteral("-i") << keyFile;
        args << user + QStringLiteral("@") + host;
    }
    return args;
}

inline QStringList scpArgs(const Client &c, const QString &user, const QString &host,
                           int port, const QString &keyFile,
                           const QString &localPath, const QString &remoteSpec,
                           bool isDir, bool isUpload)
{
    QStringList args;
    if (c.type == Type::OpenSsh) {
        args << QStringLiteral("-P") << QString::number(port)
             << QStringLiteral("-o") << QStringLiteral("StrictHostKeyChecking=no")
             << QStringLiteral("-o") << QStringLiteral("UserKnownHostsFile=NUL");
        if (isDir) args << QStringLiteral("-r");
        if (!keyFile.isEmpty()) args << QStringLiteral("-i") << keyFile;
        if (isUpload) {
            args << localPath << (user + QStringLiteral("@") + host + QStringLiteral(":") + remoteSpec);
        } else {
            args << (user + QStringLiteral("@") + host + QStringLiteral(":") + remoteSpec) << localPath;
        }
    } else {
        args << QStringLiteral("-P") << QString::number(port)
             << QStringLiteral("-no-antispoof")
             << QStringLiteral("-batch");
        if (isDir) args << QStringLiteral("-r");
        if (!keyFile.isEmpty()) args << QStringLiteral("-i") << keyFile;
        if (isUpload) {
            args << localPath << (host + QStringLiteral(":") + remoteSpec);
        } else {
            args << (host + QStringLiteral(":") + remoteSpec) << localPath;
        }
    }
    return args;
}

// OpenSSH：密码通过 sshaskpass helper 注入（不进命令行）。
// plink：密码走 -pw 参数（由调用方拼到 args 末尾）。
// 非交互式（无 TTY）调用前检测能否自动完成认证。
// 返回空串表示可行；否则返回可向用户展示的中文失败原因。
inline QString nonInteractiveAuthCheck(const Client &c, const QString &keyFile,
                                       const QString &pass)
{
    if (!c.isValid())
        return c.error;
    if (c.type == Type::Plink)
        return QString();  // 密码走 -pw、密钥走 -i，均无需 askpass
    if (!keyFile.isEmpty())
        return QString();  // 已有私钥，交由 ssh 读取
    if (pass.isEmpty())
        return QStringLiteral("未填写密码或私钥，非交互式操作无法自动登录");
    if (SshAskPass::helperPath().isEmpty())
        return QStringLiteral("缺少 sshaskpass.exe 辅助程序，无法自动注入密码（请重新打包或将 sshaskpass.exe 放到程序目录）");
    return QString();
}

inline QString applyPasswordEnv(const Client &c, QProcessEnvironment &env,
                                const QString &password)
{
    if (c.type != Type::OpenSsh) return QString();
    if (password.isEmpty()) return QString();
    const QString file = SshAskPass::create(password);
    if (file.isEmpty()) return QString();
    SshAskPass::applyEnv(env, file);
    return file;
}

inline QStringList appendPlinkPassword(const Client &c, QStringList args, const QString &password)
{
    if (c.type == Type::Plink && !password.isEmpty()) {
        args << QStringLiteral("-pw") << password;
    }
    return args;
}

}  // namespace SshClient

#endif  // SSHCLIENT_H