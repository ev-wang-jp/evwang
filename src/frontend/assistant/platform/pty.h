#ifndef PTY_H
#define PTY_H

#include <QObject>
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QProcessEnvironment>

class IPty : public QObject
{
    Q_OBJECT

public:
    explicit IPty(QObject *parent = nullptr) : QObject(parent) {}
    ~IPty() override = default;

    virtual bool start(const QString &program,
                       const QStringList &args,
                       const QProcessEnvironment &env = QProcessEnvironment(),
                       int cols = 80, int rows = 24) = 0;
    virtual void write(const QByteArray &data) = 0;
    virtual void resize(int cols, int rows) = 0;
    virtual bool isRunning() const = 0;
    virtual void kill() = 0;

signals:
    void output(const QByteArray &data);
    void finished(int exitCode);
    void error(const QString &message);
};

IPty *createPty(QObject *parent = nullptr);

#endif // PTY_H