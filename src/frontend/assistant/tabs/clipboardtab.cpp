#include "clipboardtab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QTimer>
#include <QSettings>
#include <QFileInfo>
#include <QIcon>
#include <QtMath>

namespace {
constexpr int kMaxItems = 100;     // 历史总条数上限
constexpr int kMaxImages = 20;     // 图片历史最多保留条数（控制内存占用）
constexpr int kMaxImageDim = 1024; // 存储时图片最大边长，超出则缩放
constexpr int kMaxLabel = 120;     // 列表显示标签截断长度
}

ClipboardTab::ClipboardTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    // 顶部工具栏：搜索框 + 操作按钮
    auto *bar = new QHBoxLayout();
    m_search = new QLineEdit();
    m_search->setPlaceholderText("搜索历史…（支持回车立即过滤）");
    m_search->setClearButtonEnabled(true);
    auto *pinBtn = new QPushButton("暂停监听");
    auto *clearBtn = new QPushButton("清空");
    bar->addWidget(m_search, 1);
    bar->addWidget(pinBtn);
    bar->addWidget(clearBtn);
    root->addLayout(bar);

    m_list = new QListWidget();
    m_list->setWordWrap(true);
    m_list->setAlternatingRowColors(true);
    root->addWidget(m_list, 1);

    m_status = new QLabel();
    root->addWidget(m_status);

    // 合并高频剪贴板变化的去抖定时器：连续复制只重建一次
    m_rebuildTimer = new QTimer(this);
    m_rebuildTimer->setSingleShot(true);
    m_rebuildTimer->setInterval(150);
    connect(m_rebuildTimer, &QTimer::timeout, this, &ClipboardTab::rebuild);

    // 启动时读回上次会话保存的历史（仅文本类；图片/文件不跨重启持久化）
    QSettings s;
    const QStringList saved = s.value("clipboard/history").toStringList();
    for (const QString &line : saved) {
        if (line.isEmpty())
            continue;
        Item it;
        it.kind = QStringLiteral("文本");
        it.label = line;
        it.plain = line;
        m_history.append(it);
    }
    // 再把当前剪贴板内容补到最前（若不为空）
    if (QGuiApplication::clipboard()->mimeData()
        && QGuiApplication::clipboard()->mimeData()->hasText()
        && !QGuiApplication::clipboard()->text().isEmpty()) {
        Item cur;
        cur.kind = QStringLiteral("文本");
        cur.plain = QGuiApplication::clipboard()->text();
        cur.label = cur.plain;
        m_history.prepend(cur);
        while (m_history.size() > kMaxItems)
            m_history.removeLast();
    }
    rebuild();

    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged,
            this, &ClipboardTab::onDataChanged);
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *it) {
        const int row = m_list->row(it);
        if (row >= 0 && row < m_filtered.size())
            onItemActivated(row);
    });
    connect(m_search, &QLineEdit::textChanged, this, [this]() { rebuild(); });

    connect(clearBtn, &QPushButton::clicked, this, [this]() {
        if (m_paused) { // 暂停期间仍允许清空
            m_history.clear();
            rebuild();
            return;
        }
        m_history.clear();
        rebuild();
    });

    connect(pinBtn, &QPushButton::clicked, this, [this, pinBtn]() mutable {
        m_paused = !m_paused;
        if (m_paused) {
            disconnect(QGuiApplication::clipboard(), &QClipboard::dataChanged,
                        this, &ClipboardTab::onDataChanged);
            pinBtn->setText("恢复监听");
            m_list->setEnabled(false);
        } else {
            connect(QGuiApplication::clipboard(), &QClipboard::dataChanged,
                    this, &ClipboardTab::onDataChanged);
            pinBtn->setText("暂停监听");
            m_list->setEnabled(true);
            m_selfCopy = false; // 恢复后允许继续记录
        }
        rebuild();
    });
}

ClipboardTab::~ClipboardTab()
{
    // 仅把文本类历史（前 50 条）落到配置，防止下次启动历史过大/序列化非文本
    QStringList texts;
    for (const Item &it : m_history) {
        if (it.plain.isEmpty() && it.urls.isEmpty() && it.image.isNull())
            continue;
        texts.append(it.plain.isEmpty() ? it.label : it.plain);
        if (texts.size() >= 50)
            break;
    }
    if (texts.size() > 1) {
        QSettings s;
        s.setValue("clipboard/history", texts);
    }
}

void ClipboardTab::onDataChanged()
{
    // 由“恢复历史”触发的剪贴板变化：不入历史、不乱序
    if (m_selfCopy)
        return;

    const QMimeData *md = QGuiApplication::clipboard()->mimeData();
    if (!md)
        return;

    Item it;

    // 图片
    if (md->hasImage()) {
        it.image = qvariant_cast<QImage>(md->imageData());
        if (!it.image.isNull()) {
            it.image = limitImageSize(it.image); // 缩放超大图，控制内存与图标生成开销
            it.kind = QStringLiteral("图片");
            it.label = QStringLiteral("\U0001F5BC 图片 %1×%2")
                            .arg(it.image.width()).arg(it.image.height());
        }
    }

    // 文件
    if (md->hasUrls()) {
        it.urls = md->urls();
        it.kind = QStringLiteral("文件");
        QStringList names;
        for (const QUrl &u : it.urls) {
            const QString fileName = QFileInfo(u.toLocalFile()).fileName();
            names.append(fileName.isEmpty() ? u.toString() : fileName);
        }
        QString label = QStringLiteral("\U0001F4C4 ") + names.join(", ");
        if (label.size() > kMaxLabel)
            label = label.left(kMaxLabel) + QStringLiteral("…");
        it.label = label;
    }

    // 文本 / 富文本
    if (md->hasHtml())
        it.html = md->html();
    if (md->hasText())
        it.plain = md->text();
    if (!it.html.isEmpty() && !it.plain.isEmpty())
        it.kind = QStringLiteral("富文本");
    else if (!it.plain.isEmpty())
        it.kind = QStringLiteral("文本");

    // 其余原始格式，用于无损还原
    const QStringList fmts = md->formats();
    for (const QString &f : fmts) {
        if (f == QLatin1String("text/plain") || f == QLatin1String("text/html")
            || f.startsWith(QLatin1String("image/")) || f.startsWith(QLatin1String("text/uri-list")))
            continue;
        it.mime.insert(f, md->data(f));
    }

    // 完全没有内容时不记录
    if (it.plain.isEmpty() && it.html.isEmpty() && it.urls.isEmpty()
        && it.image.isNull() && it.mime.isEmpty())
        return;

    // 取一个用于乱序文本的显示标签
    if (it.label.isEmpty())
        it.label = it.plain.left(kMaxLabel).replace(QLatin1Char('\n'), QLatin1Char(' '));

    // 不去重：每次复制都保留一条，最新在前
    m_history.prepend(it);
    ensureImageBudget(it);
    if (m_history.size() > kMaxItems)
        m_history.removeLast();
    scheduleRebuild();
}

QImage ClipboardTab::limitImageSize(QImage img)
{
    const qreal w = img.width();
    const qreal h = img.height();
    if (w > 0 && h > 0 && (w > kMaxImageDim || h > kMaxImageDim)) {
        const qreal scale = qMin(kMaxImageDim / w, kMaxImageDim / h);
        img = img.scaled(qRound(w * scale), qRound(h * scale),
                         Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    return img;
}

void ClipboardTab::ensureImageBudget(const Item &recent)
{
    if (recent.kind != QLatin1String("图片"))
        return;
    int count = 0;
    for (const Item &it : m_history)
        if (it.kind == QLatin1String("图片"))
            ++count;
    // 超出预算时，从最旧往前逐条淘汰图片
    while (count > kMaxImages) {
        for (int i = m_history.size() - 1; i >= 0; --i) {
            if (m_history.at(i).kind == QLatin1String("图片")) {
                m_history.removeAt(i);
                --count;
                break;
            }
        }
    }
}

void ClipboardTab::scheduleRebuild()
{
    if (m_rebuildTimer)
        m_rebuildTimer->start();
}

void ClipboardTab::onItemActivated(int row)
{
    if (row < 0 || row >= m_filtered.size())
        return;
    restore(m_filtered.at(row));
}

void ClipboardTab::restore(const Item &item)
{
    // RAII：函数结束（含异常/提前返回）自动复位 m_selfCopy，
    // 避免中途 return 导致后续剪贴板变化被误屏蔽。
    RestoreGuard guard(this);
    QMimeData *md = new QMimeData;
    if (!item.plain.isEmpty())
        md->setText(item.plain);
    if (!item.html.isEmpty())
        md->setHtml(item.html);
    if (!item.urls.isEmpty())
        md->setUrls(item.urls);
    if (!item.image.isNull())
        md->setImageData(item.image);
    for (auto it = item.mime.constBegin(); it != item.mime.constEnd(); ++it)
        md->setData(it.key(), it.value());
    // setMimeData 会接管 md 的所有权并同步触发 dataChanged；
    // dataChanged 因 guard 而被屏蔽，不再入历史。
    QGuiApplication::clipboard()->setMimeData(md);
    m_status->setText(QStringLiteral("已恢复：%1  (共 %2 条)")
                          .arg(item.label.left(kMaxLabel)).arg(m_history.size()));
}

void ClipboardTab::rebuild()
{
    m_list->clear();
    m_filtered.clear();

    for (const Item &it : m_history)
        m_filtered.append(it);

    // 搜索过滤
    const QString kw = m_search ? m_search->text().trimmed() : QString();
    if (!kw.isEmpty()) {
        m_filtered.clear();
        for (const Item &it : m_history) {
            if (it.label.contains(kw, Qt::CaseInsensitive)
                || it.plain.contains(kw, Qt::CaseInsensitive))
                m_filtered.append(it);
        }
    }

    for (const Item &it : m_filtered) {
        auto *row = new QListWidgetItem(it.kind == QLatin1String("图片") ? "" : it.label);
        if (it.kind == QLatin1String("图片")) {
            row->setIcon(QIcon(QPixmap::fromImage(it.image)));
            row->setText(QStringLiteral("[图片 %1×%2]").arg(it.image.width()).arg(it.image.height()));
        }
        row->setToolTip(it.plain.isEmpty() ? it.label : it.plain);
        row->setData(Qt::UserRole, it.kind);
        m_list->addItem(row);
    }

    QString state = m_paused ? QStringLiteral("已暂停监听") : QStringLiteral("监听中");
    if (m_filtered.size() != m_history.size())
        m_status->setText(QStringLiteral("%1 — 显示 %2 / 共 %3 条")
                              .arg(state).arg(m_filtered.size()).arg(m_history.size()));
    else
        m_status->setText(QStringLiteral("%1 — 共 %2 条").arg(state).arg(m_history.size()));
}