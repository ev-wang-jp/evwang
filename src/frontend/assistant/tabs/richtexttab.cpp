#include "richtexttab.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QToolBar>
#include <QAction>
#include <QActionGroup>
#include <QComboBox>
#include <QColorDialog>
#include <QFile>
#include <QFileDialog>
#include <QMessageBox>
#include <QTextCharFormat>
#include <QTextBlockFormat>

RichTextTab::RichTextTab(QWidget *parent)
    : QWidget(parent)
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);

    // 格式工具条
    auto *toolbar = new QToolBar();
    toolbar->setIconSize(QSize(16, 16));
    toolbar->setMovable(false);

    auto boldAct   = toolbar->addAction("粗体");
    auto italicAct = toolbar->addAction("斜体");
    auto underAct  = toolbar->addAction("下划线");
    boldAct->setCheckable(true);
    italicAct->setCheckable(true);
    underAct->setCheckable(true);

    toolbar->addSeparator();

    // 用常见字体下拉，避免 QFontComboBox 全量枚举系统字体（慢且触发
    // DirectWrite Fixedsys 警告）。
    m_fontBox = new QComboBox();
    const QStringList families = {
        QStringLiteral("Microsoft YaHei"), QStringLiteral("Segoe UI"),
        QStringLiteral("Arial"), QStringLiteral("SimSun"),
        QStringLiteral("SimHei"), QStringLiteral("KaiTi"),
        QStringLiteral("FangSong"), QStringLiteral("Consolas"),
        QStringLiteral("Courier New"), QStringLiteral("Times New Roman"),
        QStringLiteral("Georgia"), QStringLiteral("Verdana"),
    };
    for (const QString &f : families)
        m_fontBox->addItem(f, f);
    QString def = QFont().defaultFamily();
    if (def.isEmpty() || m_fontBox->findText(def) == -1)
        def = QStringLiteral("Microsoft YaHei");
    m_fontBox->setCurrentText(def);
    m_fontBox->setMinimumWidth(140);
    toolbar->addWidget(m_fontBox);

    m_sizeBox = new QComboBox();
    const int sizes[] = {8, 9, 10, 12, 14, 16, 18, 24, 32, 48, 64};
    for (int sz : sizes) m_sizeBox->addItem(QString::number(sz), sz);
    m_sizeBox->setCurrentText("12");
    m_sizeBox->setMinimumWidth(70);
    toolbar->addWidget(m_sizeBox);

    toolbar->addSeparator();

    m_colorBox = new QComboBox();
    QList<QPair<QString, QColor>> colors = {
        {"黑色", QColor(0, 0, 0)}, {"白色", QColor(255, 255, 255)},
        {"红色", QColor(200, 30, 30)}, {"橙色", QColor(230, 120, 0)},
        {"黄色", QColor(255, 200, 0)}, {"绿色", QColor(30, 160, 60)},
        {"蓝色", QColor(30, 90, 220)}, {"紫色", QColor(140, 60, 190)},
    };
    for (const auto &c : colors) m_colorBox->addItem(c.first, c.second);
    m_colorBox->setFixedWidth(90);
    toolbar->addWidget(m_colorBox);

    toolbar->addSeparator();

    auto *leftAct   = toolbar->addAction("左对齐");
    auto *centerAct = toolbar->addAction("居中");
    auto *rightAct  = toolbar->addAction("右对齐");
    leftAct->setCheckable(true);
    centerAct->setCheckable(true);
    rightAct->setCheckable(true);
    auto *grp = new QActionGroup(this);
    grp->addAction(leftAct);
    grp->addAction(centerAct);
    grp->addAction(rightAct);
    leftAct->setChecked(true);

    toolbar->addSeparator();

    auto *openBtn = new QAction("打开", this);
    auto *saveBtn = new QAction("保存", this);
    auto *saveHtmlAct = new QAction("导出 HTML", this);
    toolbar->addAction(openBtn);
    toolbar->addAction(saveBtn);
    toolbar->addAction(saveHtmlAct);

    mainLayout->addWidget(toolbar);

    // 编辑器
    m_editor = new QTextEdit();
    m_status = new QLabel("字数: 0");
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mainLayout->addWidget(m_editor, 1);
    mainLayout->addWidget(m_status, 0, Qt::AlignRight);

    auto setFormat = [this]() {
        QTextCharFormat fmt;
        QFont font = QFont(m_fontBox->currentText());
        fmt.setFontFamilies({font.family()});
        bool ok = false;
        int size = m_sizeBox->currentData().toInt(&ok);
        if (ok) fmt.setFontPointSize(size);
        fmt.setFontWeight(QFont::Normal);
        fmt.setForeground(m_colorBox->currentData().value<QColor>());
        mergeFormat(fmt);
        QFontMetrics fm(font);
        Q_UNUSED(fm);
    };

    connect(m_fontBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [setFormat](int) { setFormat(); });
    connect(m_sizeBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [setFormat](int) { setFormat(); });
    connect(m_colorBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [setFormat](int) { setFormat(); });

    connect(boldAct, &QAction::triggered, this, [this, boldAct]() {
        QTextCharFormat fmt;
        fmt.setFontWeight(boldAct->isChecked() ? QFont::Bold : QFont::Normal);
        mergeFormat(fmt);
    });
    connect(italicAct, &QAction::triggered, this, [this, italicAct]() {
        QTextCharFormat fmt;
        fmt.setFontItalic(italicAct->isChecked());
        mergeFormat(fmt);
    });
    connect(underAct, &QAction::triggered, this, [this, underAct]() {
        QTextCharFormat fmt;
        fmt.setFontUnderline(underAct->isChecked());
        mergeFormat(fmt);
    });

    connect(leftAct, &QAction::triggered, this, [this]() { alignText(Qt::AlignLeft); });
    connect(centerAct, &QAction::triggered, this, [this]() { alignText(Qt::AlignHCenter); });
    connect(rightAct, &QAction::triggered, this, [this]() { alignText(Qt::AlignRight); });

    connect(openBtn, &QAction::triggered, this, [this]() {
        QString path = QFileDialog::getOpenFileName(this, "打开文本", QString(), "文本文件 (*.txt *.html *.htm *.md);;所有文件 (*)");
        if (path.isEmpty()) return;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return;
        if (path.endsWith(".html", Qt::CaseInsensitive) || path.endsWith(".htm", Qt::CaseInsensitive))
            m_editor->setHtml(QString::fromUtf8(f.readAll()));
        else
            m_editor->setPlainText(QString::fromUtf8(f.readAll()));
        f.close();
        updateWidgets();
    });

    connect(saveBtn, &QAction::triggered, this, [this]() {
        QString path = QFileDialog::getSaveFileName(this, "保存文本", "untitled.txt", "文本文件 (*.txt)");
        if (path.isEmpty()) return;
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
        f.write(m_editor->toPlainText().toUtf8());
        f.close();
    });

    connect(saveHtmlAct, &QAction::triggered, this, [this]() {
        QString path = QFileDialog::getSaveFileName(this, "导出 HTML", "untitled.html", "HTML 文件 (*.html)");
        if (path.isEmpty()) return;
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
        f.write(m_editor->toHtml().toUtf8());
        f.close();
    });

    connect(m_editor, &QTextEdit::currentCharFormatChanged, this, [this](const QTextCharFormat &fmt) {
        bool bold = fmt.fontWeight() >= QFont::Bold;
        // 通过 action 状态更新即可，少量同步
        Q_UNUSED(bold);
    });
    connect(m_editor, &QTextEdit::textChanged, this, [this]() {
        m_status->setText(QString("字数: %1").arg(m_editor->toPlainText().length()));
    });
}

void RichTextTab::mergeFormat(const QTextCharFormat &fmt)
{
    QTextCursor cur = m_editor->textCursor();
    if (!cur.hasSelection())
        cur.select(QTextCursor::WordUnderCursor);
    cur.mergeCharFormat(fmt);
    m_editor->mergeCurrentCharFormat(fmt);
}

void RichTextTab::alignText(Qt::Alignment a)
{
    QTextBlockFormat fmt;
    fmt.setAlignment(a);
    QTextCursor cur = m_editor->textCursor();
    cur.mergeBlockFormat(fmt);
}

void RichTextTab::updateWidgets()
{
    m_status->setText(QString("字数: %1").arg(m_editor->toPlainText().length()));
}