#ifndef DIFFTAB_H
#define DIFFTAB_H

#include <QWidget>
#include <QByteArray>
#include <QStringList>
#include <QVector>

class QPlainTextEdit;
class QPushButton;
class QComboBox;
class QLabel;

// 文件比较：支持“文本(行对齐)”与“二进制(十六进制)”两种模式，
// 结果并排展示并联动滚动（对标 Beyond Compare）
class DiffTab : public QWidget
{
    Q_OBJECT
public:
    explicit DiffTab(QWidget *parent = nullptr);
private slots:
    void openLeft();
    void openRight();
    void compare();
private:
    void compareText();
    void compareBinary();
    void loadInto(int side);
    QByteArray readRaw(const QString &path) const;
    QString decodeBytes(const QByteArray &raw) const;
    void setPreviewText(QPlainTextEdit *view, const QByteArray &raw);
    void resetScroll();

    QString m_leftPath;
    QString m_rightPath;
    QByteArray m_leftRaw;
    QByteArray m_rightRaw;

    QPlainTextEdit *m_leftView = nullptr;
    QPlainTextEdit *m_rightView = nullptr;
    QPlainTextEdit *m_leftNo = nullptr;
    QPlainTextEdit *m_rightNo = nullptr;
    QPlainTextEdit *m_gutter = nullptr;   // 中间差异标记槽
    QPushButton *m_leftOpen = nullptr;
    QPushButton *m_rightOpen = nullptr;
    QPushButton *m_go = nullptr;
    QComboBox *m_mode = nullptr;
    QLabel *m_status = nullptr;
};

#endif // DIFFTAB_H