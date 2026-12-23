#include "pty.h"

#include <QThread>
#include <QSocketNotifier>
#include <QDebug>

#include <unistd.h>
#include <pty.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <termios.h>

class UnixForkPty : public IPty
{
    Q_OBJECT

public:
    explicit UnixForkPty(QObject *parent = nullptr);
    ~UnixForkPty() override;

    bool start(const QString &program,
               const QStringList &args,
               const QProcessEnvironment &env = QProcessEnvironment(),
               int cols = 80, int rows = 24) override;
    void write(const QByteArray &data) override;
    void resize(int cols, int rows) override;
    bool isRunning() const override { return m_running; }
    void kill() override;

private slots:
    void onReadyRead();

private:
    pid_t m_pid = -1;
    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
    bool m_running = false;
};

UnixForkPty::UnixForkPty(QObject *parent) : IPty(parent)
{
}

UnixForkPty::~UnixForkPty()
{
    kill();
}

bool UnixForkPty::start(const QString &program,
                        const QStringList &args,
                        const QProcessEnvironment &env,
                        int cols, int rows)
{
    if (m_running) return false;

    struct winsize ws{};
    ws.ws_col = (unsigned short)qMax(10, cols);
    ws.ws_row = (unsigned short)qMax(5, rows);

    int master = -1;
    pid_t pid = forkpty(&master, nullptr, nullptr, &ws);

    if (pid < 0) {
        emit error("forkpty 失败");
        return false;
    }
    if (pid == 0) {
        // 子进程
        QByteArray progUtf8 = program.toLocal8Bit();
        const char *argv[256];
        argv[0] = progUtf8.constData();
        int i = 1;
        for (const QString &a : args)
            argv[i++] = qstrdup(a.toLocal8Bit().constData());
        argv[i] = nullptr;

        execvp(argv[0], (char *const *)argv);
        _exit(127);
        return false;
    }

    // 父进程
    m_pid = pid;
    m_fd = master;

    // 非阻塞
    int flags = fcntl(m_fd, F_GETFL);
    fcntl(m_fd, F_SETFL, flags | O_NONBLOCK);

    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &UnixForkPty::onReadyRead);

    m_running = true;
    return true;
}

void UnixForkPty::write(const QByteArray &data)
{
    if (!m_running || m_fd < 0) return;
    ssize_t written = ::write(m_fd, data.constData(), data.size());
    Q_UNUSED(written);
}

void UnixForkPty::resize(int cols, int rows)
{
    if (m_fd < 0) return;
    struct winsize ws{};
    ws.ws_col = (unsigned short)cols;
    ws.ws_row = (unsigned short)rows;
    ioctl(m_fd, TIOCSWINSZ, &ws);
}

void UnixForkPty::onReadyRead()
{
    char buf[4096];
    ssize_t n = ::read(m_fd, buf, sizeof(buf));
    if (n > 0) {
        emit output(QByteArray(buf, n));
    } else if (n == 0) {
        // EOF — 子进程退出
        int status = 0;
        waitpid(m_pid, &status, 0);
        m_running = false;
        emit finished(WIFEXITED(status) ? WEXITSTATUS(status) : -1);
        delete m_notifier; m_notifier = nullptr;
        ::close(m_fd); m_fd = -1; m_pid = -1;
    } else {
        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            // 错误
            m_running = false;
            emit finished(-1);
            delete m_notifier; m_notifier = nullptr;
            ::close(m_fd); m_fd = -1; m_pid = -1;
        }
    }
}

void UnixForkPty::kill()
{
    if (!m_running) return;
    if (m_pid > 0) {
        ::kill(m_pid, SIGHUP);
        usleep(50000);
        ::kill(m_pid, SIGKILL);
        waitpid(m_pid, nullptr, 0);
    }
    m_running = false;
    if (m_notifier) { delete m_notifier; m_notifier = nullptr; }
    if (m_fd >= 0) { ::close(m_fd); m_fd = -1; }
    m_pid = -1;
    emit finished(0);
}

#include "pty_unix.moc"

IPty *createPty(QObject *parent)
{
    return new UnixForkPty(parent);
}