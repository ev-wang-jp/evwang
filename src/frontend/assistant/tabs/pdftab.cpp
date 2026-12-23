#include "pdftab.h"
#include "../common/pdfparser.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QTextEdit>
#include <QFileDialog>

PdfTab::PdfTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    auto *bar = new QHBoxLayout();
    m_path = new QLineEdit();
    m_path->setPlaceholderText("PDF 文件路径");
    auto *browse = new QPushButton("打开…");
    browse->setCursor(Qt::PointingHandCursor);
    bar->addWidget(m_path, 1);
    bar->addWidget(browse);
    root->addLayout(bar);

    m_meta = new QLabel("尚未打开 PDF");
    m_meta->setWordWrap(true);
    m_meta->setStyleSheet("color:#cfd6df;font-size:13px;");
    root->addWidget(m_meta);

    m_text = new QTextEdit();
    m_text->setReadOnly(true);
    m_text->setStyleSheet(
        "QTextEdit{background:#1e1e1e;color:#e0e0e0;"
        "font-family:'Consolas','Courier New';font-size:13px;}");
    root->addWidget(m_text, 1);

    connect(browse, &QPushButton::clicked, this, &PdfTab::openFile);
    connect(m_path, &QLineEdit::returnPressed, this, &PdfTab::openFile);
}

void PdfTab::openFile()
{
    QString path = m_path->text().trimmed();
    if (path.isEmpty()) {
        path = QFileDialog::getOpenFileName(this, "打开 PDF", QString(), "PDF 文件 (*.pdf)");
        if (path.isEmpty())
            return;
        m_path->setText(path);
    }

    QString err;
    PdfParser::Info info;
    if (!PdfParser::parse(path, &info, &err)) {
        m_meta->setText("解析失败: " + err);
        m_text->clear();
        return;
    }

    const QString dash = QStringLiteral("-");
    m_meta->setText(
        QStringLiteral("标题: %1    作者: %2\n创建者: %3    生成器: %4\n创建时间: %5    页数: %6%7")
            .arg(info.title.isEmpty() ? dash : info.title,
                 info.author.isEmpty() ? dash : info.author,
                 info.creator.isEmpty() ? dash : info.creator,
                 info.producer.isEmpty() ? dash : info.producer,
                 info.creationDate.isEmpty() ? dash : info.creationDate)
            .arg(info.pageCount)
            .arg(info.encrypted ? QStringLiteral("    （已加密）") : QString()));

    const QString text = PdfParser::extractText(path, &err);
    m_text->setPlainText(text.isEmpty() && !err.isEmpty()
                             ? QStringLiteral("（正文提取）") + err
                             : text);
}