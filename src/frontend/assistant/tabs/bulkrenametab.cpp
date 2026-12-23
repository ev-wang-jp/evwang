#include "bulkrenametab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QListWidget>
#include <QListWidgetItem>
#include <QLabel>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QCheckBox>
#include <QRegularExpression>
#include <QtGlobal>

BulkRenameTab::BulkRenameTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *dirRow = new QHBoxLayout();
    dirRow->addWidget(new QLabel("目录:"));
    m_dir = new QLineEdit();
    m_dir->setPlaceholderText("选择要批量重命名的目录");
    m_browse = new QPushButton("浏览…");
    m_refresh = new QPushButton("刷新");
    dirRow->addWidget(m_dir, 1);
    dirRow->addWidget(m_browse);
    dirRow->addWidget(m_refresh);
    root->addLayout(dirRow);

    m_list = new QListWidget();
    m_list->setAlternatingRowColors(true);
    root->addWidget(m_list, 1);

    auto *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight);
    m_prefix = new QLineEdit();
    m_prefix->setPlaceholderText("例如: img_");
    m_find = new QLineEdit();
    m_find->setPlaceholderText("匹配文本(支持正则)");
    m_replace = new QLineEdit();
    m_replace->setPlaceholderText("替换为");
    m_seq = new QLineEdit();
    m_seq->setPlaceholderText("{n} 或 {n:03d} (0 起始)");
    form->addRow("前缀:", m_prefix);
    form->addRow("查找:", m_find);
    form->addRow("替换:", m_replace);
    form->addRow("序号:", m_seq);
    root->addLayout(form);

    auto *preRow = new QHBoxLayout();
    m_preview = new QLabel("-");
    m_preview->setWordWrap(true);
    m_apply = new QPushButton("应用重命名");
    preRow->addWidget(m_preview, 1);
    preRow->addWidget(m_apply);
    root->addLayout(preRow);

    connect(m_browse, &QPushButton::clicked, this, &BulkRenameTab::chooseDir);
    connect(m_refresh, &QPushButton::clicked, this, &BulkRenameTab::refreshPreview);
    connect(m_dir, &QLineEdit::textChanged, this, &BulkRenameTab::refreshPreview);
    connect(m_prefix, &QLineEdit::textChanged, this, &BulkRenameTab::refreshPreview);
    connect(m_find, &QLineEdit::textChanged, this, &BulkRenameTab::refreshPreview);
    connect(m_replace, &QLineEdit::textChanged, this, &BulkRenameTab::refreshPreview);
    connect(m_seq, &QLineEdit::textChanged, this, &BulkRenameTab::refreshPreview);
    connect(m_apply, &QPushButton::clicked, this, &BulkRenameTab::applyRename);
}

void BulkRenameTab::chooseDir()
{
    QString dir = QFileDialog::getExistingDirectory(this, "选择目录", m_dir->text());
    if (!dir.isEmpty()) m_dir->setText(QDir::toNativeSeparators(dir));
}

void BulkRenameTab::refreshPreview()
{
    m_list->clear();
    QStringList cand = gatherCandidates();
    m_cursor = 0;
    for (int i = 0; i < cand.size(); ++i) {
        if (i >= 200) {
            auto *tail = new QListWidgetItem(QString("… 还有 %1 个文件未显示, 请先减少目录文件数").arg(cand.size() - i));
            tail->setFlags(Qt::NoItemFlags);
            m_list->addItem(tail);
            break;
        }
        auto *item = new QListWidgetItem();
        item->setData(Qt::UserRole, cand.at(i));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
        item->setCheckState(Qt::Checked);
        item->setText(QString("%1  →  %2").arg(cand.at(i), newName(cand.at(i))));
        m_list->addItem(item);
    }
}

QStringList BulkRenameTab::gatherCandidates()
{
    QStringList out;
    QDir dir(m_dir->text());
    if (!dir.exists()) return out;
    QFileInfoList infos = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    std::sort(infos.begin(), infos.end(),
              [](const QFileInfo &a, const QFileInfo &b) { return a.fileName() < b.fileName(); });
    for (const QFileInfo &fi : infos)
        out << fi.fileName();
    return out;
}

QString BulkRenameTab::newName(const QString &oldName) const
{
    QString name = oldName;

    // 查找替换(正则)
    if (!m_find->text().isEmpty()) {
        QRegularExpression re(m_find->text());
        name = name.replace(re, m_replace->text());
    }

    // 序号: {n} 或 {n:03d}, 替换后再拼前缀
    if (!m_seq->text().isEmpty()) {
        int idx = m_cursor++;
        QRegularExpression re("\\{n(?::([0-9]+))?\\}");
        auto m = re.match(m_seq->text());
        if (m.hasMatch()) {
            int width = m.captured(1).isEmpty() ? 0 : m.captured(1).toInt();
            QString num = width > 0 ? QString("%1").arg(idx, width, 10, QChar('0'))
                                    : QString::number(idx);
            QString prefix2 = m_seq->text();
            prefix2.replace(m.capturedStart(), m.capturedLength(), num);
            name = prefix2 + name;
        } else {
            name = m_seq->text() + name;
        }
    }
    // 前缀
    if (!m_prefix->text().isEmpty())
        name = m_prefix->text() + name;
    return name;
}

void BulkRenameTab::applyRename()
{
    QDir dir(m_dir->text());
    if (!dir.exists()) return;
    int done = 0, skipped = 0;
    m_cursor = 0;
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem *item = m_list->item(i);
        if (!item || item->flags().testFlag(Qt::ItemIsUserCheckable) == false) continue;
        if (item->checkState() != Qt::Checked) continue;
        QString oldName = item->data(Qt::UserRole).toString();
        if (oldName.isEmpty()) continue;

        QString name = newName(oldName);
        if (name.isEmpty()) continue;
        if (name == oldName) { skipped++; continue; }
        if (dir.rename(oldName, name)) done++; else skipped++;
    }
    m_preview->setText(QString("完成: 重命名 %1 个, 跳过 %2 个").arg(done).arg(skipped));
    refreshPreview();
}