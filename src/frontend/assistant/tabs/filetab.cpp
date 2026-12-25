#include "filetab.h"
#include "mdtooltab.h"
#include "imagetab.h"
#include "audiotab.h"
#include "hexeditortab.h"
#include "richtexttab.h"
#include "difftab.h"
#include "pdftab.h"

#include <QTabWidget>
#include <QVBoxLayout>
#include <QDebug>

FileTab::FileTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    auto *host = new QTabWidget();
    host->setDocumentMode(true);
    host->setStyleSheet(
        "QTabWidget::pane{border:1px solid #232a33;border-radius:8px;background:#14181d;}"
        "QTabBar::tab{background:transparent;color:#aab2bd;padding:8px 16px;border:none;}"
        "QTabBar::tab:selected{color:#e8eef5;border-bottom:2px solid #4a9eff;}");
    host->addTab(new MdToolTab(), "Markdown");
    host->addTab(new ImageTab(), "图片文件");
    host->addTab(new AudioTab(), "音频文件");
    host->addTab(new HexEditorTab(), "十六进制文件");
    host->addTab(new RichTextTab(), "富文本文件");
    host->addTab(new DiffTab(), "文件对比");
    host->addTab(new PdfTab(), "PDF 文件");

    // 子 tab 切换日志：崩溃时可从最后一条日志定位是哪个子页
    connect(host, &QTabWidget::currentChanged, this, [host](int idx) {
        qDebug("[FileTab] sub-tab switched to idx=%d title=%s",
               idx, host->tabText(idx).toLocal8Bit().constData());
    });

    root->addWidget(host);
}