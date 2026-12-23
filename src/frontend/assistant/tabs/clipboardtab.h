#ifndef CLIPBOARDTAB_H
#define CLIPBOARDTAB_H

#include <QWidget>
#include <QImage>
#include <QMap>
#include <QStringList>
#include <QList>
#include <QUrl>

class QListWidget;
class QListWidgetItem;
class QLabel;
class QLineEdit;
class QTimer;

// 剪贴板历史管理器
class ClipboardTab : public QWidget
{
    Q_OBJECT
public:
    explicit ClipboardTab(QWidget *parent = nullptr);
    ~ClipboardTab() override;
private slots:
    void onDataChanged();
    void onItemActivated(int row);
private:
    // 一条历史：既保存可显示文本，也保存原始 MIME 供完整还原
    struct Item {
        QString label;                  // 在列表中显示的内容
        QString kind;                   // 文本 / 富文本 / 图片 / 文件
        QString plain;                  // 纯文本（如果有）
        QString html;                   // 富文本（如果有）
        QList<QUrl> urls;               // 文件 URL（如果有）
        QImage image;                   // 图片（如果有）
        QMap<QString, QByteArray> mime; // 其余原始格式，用于无损还原
    };
    void rebuild();
    void restore(const Item &item);
    void scheduleRebuild();
    void ensureImageBudget(const Item &recent);
    static QImage limitImageSize(QImage img);

    // “恢复历史”期间对外部 dataChanged 屏蔽，函数结束自动复位（RAII）
    struct RestoreGuard {
        ClipboardTab *self;
        explicit RestoreGuard(ClipboardTab *s) : self(s) { self->m_selfCopy = true; }
        ~RestoreGuard() { self->m_selfCopy = false; }
    };

    QListWidget *m_list = nullptr;
    QLabel *m_status = nullptr;
    QLineEdit *m_search = nullptr;
    QTimer *m_rebuildTimer = nullptr;  // 合并高频剪贴板变化的去抖定时器
    QList<Item> m_history;   // 全量（最新在前）
    QList<Item> m_filtered;  // 按搜索词过滤后的显示子集
    bool m_selfCopy = false; // 由“恢复历史”触发的剪贴板变化，不入历史
    bool m_paused = false;   // 暂停监听
};

#endif