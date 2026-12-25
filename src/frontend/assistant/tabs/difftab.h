#ifndef DIFFTAB_H
#define DIFFTAB_H

#include <QWidget>
#include <QByteArray>
#include <QStringList>
#include <QVector>
#include <QColor>

class QPlainTextEdit;
class QPushButton;
class QComboBox;
class QLabel;
class QCheckBox;

// 文件比较：支持"文本(行对齐+词级高亮)"与"二进制(十六进制)"两种模式，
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
    void nextDiff();
    void prevDiff();
private:
    void compareText();
    void compareBinary();
    void loadInto(int side);
    QByteArray readRaw(const QString &path) const;
    QString decodeBytes(const QByteArray &raw) const;
    void setPreviewText(QPlainTextEdit *view, const QByteArray &raw);
    void resetScroll();
    void jumpToDiff(int forward);

    // 差异导航：记录每个渲染行的 kind，供跳转
    QVector<int> m_diffKinds;

    QString m_leftPath;
    QString m_rightPath;
    QByteArray m_leftRaw;
    QByteArray m_rightRaw;

    QPlainTextEdit *m_leftView = nullptr;
    QPlainTextEdit *m_rightView = nullptr;
    QPlainTextEdit *m_leftNo = nullptr;
    QPlainTextEdit *m_rightNo = nullptr;
    QPlainTextEdit *m_gutter = nullptr;
    QPushButton *m_leftOpen = nullptr;
    QPushButton *m_rightOpen = nullptr;
    QPushButton *m_go = nullptr;
    QPushButton *m_nextBtn = nullptr;
    QPushButton *m_prevBtn = nullptr;
    QComboBox *m_mode = nullptr;
    QCheckBox *m_ignoreSpace = nullptr;
    QCheckBox *m_ignoreCase = nullptr;
    QCheckBox *m_onlyDiff = nullptr;
    QLabel *m_status = nullptr;
};

#endif // DIFFTAB_H