#include "mdtooltab.h"
#include "../common/mdrender.h"

#include <QSplitter>
#include <QPlainTextEdit>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QMessageBox>

MdToolTab::MdToolTab(QWidget *parent)
    : QWidget(parent)
{
    auto *split = new QSplitter(Qt::Horizontal, this);
    split->setChildrenCollapsible(false);

    m_edit = new QPlainTextEdit();
    m_edit->setPlaceholderText("# 标题\n\n输入 Markdown，右侧实时预览…\n\n- 列表\n- **加粗**\n\n```cpp\nint main(){}\n```");
    m_edit->setStyleSheet("QPlainTextEdit{background:#1e1e1e;color:#dcdcdc;"
            "font-family:Consolas,'Microsoft YaHei';font-size:13px;}");

    m_view = new QTextBrowser();
    m_view->setOpenExternalLinks(true);

    split->addWidget(m_edit);
    split->addWidget(m_view);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 1);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->addWidget(split);

    auto *btnBar = new QHBoxLayout();
    auto *btnExportHtml = new QPushButton("导出为 HTML");
    auto *btnImport = new QPushButton("打开 .md…");
    btnBar->addWidget(btnImport);
    btnBar->addStretch();
    btnBar->addWidget(btnExportHtml);
    lay->addLayout(btnBar);

    connect(btnExportHtml, &QPushButton::clicked, this, [this] {
        QString file = QFileDialog::getSaveFileName(this, "导出 HTML", "export.html", "HTML (*.html);;所有文件 (*)");
        if (file.isEmpty()) return;
        QString html = MdRender::pageHtml(MdRender::render(m_edit->toPlainText()));
        QFile f(file);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream ts(&f);
            ts << html;
            f.close();
            QMessageBox::information(this, "导出", "已导出到:\n" + file);
        } else {
            QMessageBox::warning(this, "导出", "写入失败");
        }
    });
    connect(btnImport, &QPushButton::clicked, this, [this] {
        QString file = QFileDialog::getOpenFileName(this, "打开 Markdown", QString(), "Markdown (*.md *.markdown);;所有文件 (*)");
        if (file.isEmpty()) return;
        QFile f(file);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            m_edit->setPlainText(QString::fromUtf8(f.readAll()));
        }
    });

    connect(m_edit, &QPlainTextEdit::textChanged, this, &MdToolTab::updatePreview);
    // 示例文本，先触发一次预览
    m_edit->setPlainText("# 你好，Markdown\n\n这是 **加粗** 和 *斜体* 以及 `行内代码`。\n\n"
                         "- 无序列表项\n- 第二项\n\n1. 有序一\n2. 有序二\n\n"
                         "> 引用一句名言\n\n```python\nprint(\"hello\")\n```\n\n"
                         "[一个链接](https://www.baidu.com)\n\n---\n\n普通段落：*终* 于能写文档了。");
}

void MdToolTab::updatePreview()
{
    m_view->setHtml(MdRender::pageHtml(MdRender::render(m_edit->toPlainText())));
}