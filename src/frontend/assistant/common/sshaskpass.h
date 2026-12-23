#ifndef SSHASKPASS_H
#define SSHASKPASS_H

#include <QProcessEnvironment>
#include <QString>
#include <QFile>
#include <QDir>
#include <QUuid>
#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>

namespace SshAskPass {

inline QString helperPath()
{
#ifdef Q_OS_WIN
    const QString p = QCoreApplication::applicationDirPath()
                      + QStringLiteral("/sshaskpass.exe");
    return QFileInfo::exists(p) ? p : QString();
#else
    return QString();
#endif
}

inline QString create(const QString &password)
{
    if (password.isEmpty()) return QString();
    if (helperPath().isEmpty()) return QString();

    const QString path = QDir::temp().filePath(
        QStringLiteral("assistant_askpass_%1.txt")
            .arg(QUuid::createUuid().toString(QUuid::Id128)));

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return QString();
    f.write(password.toUtf8());
    f.close();
    return path;
}

inline void applyEnv(QProcessEnvironment &env, const QString &passwordFile)
{
    env.remove(QStringLiteral("SSH_ASKPASS"));
    env.remove(QStringLiteral("SSH_ASKPASS_REQUIRE"));
    env.remove(QStringLiteral("ASSISTANT_ASKPASS_FILE"));
    if (!passwordFile.isEmpty()) {
        env.insert(QStringLiteral("SSH_ASKPASS"), helperPath());
        env.insert(QStringLiteral("SSH_ASKPASS_REQUIRE"), QStringLiteral("force"));
        env.insert(QStringLiteral("ASSISTANT_ASKPASS_FILE"), passwordFile);
        env.insert(QStringLiteral("DISPLAY"), QStringLiteral("localhost:0"));
    }
}

inline void applyProcess(QProcess *proc, const QString &passwordFile)
{
    if (!proc) return;
    QProcessEnvironment env = proc->processEnvironment();
    applyEnv(env, passwordFile);
    proc->setProcessEnvironment(env);
}

inline void cleanup()
{
    QDir temp = QDir::temp();
    const QStringList matches = temp.entryList(QStringList() << "assistant_askpass_*.txt",
                                               QDir::Files, QDir::Name);
    for (const QString &m : matches)
        QFile::remove(temp.filePath(m));
}

}

#endif // SSHASKPASS_H