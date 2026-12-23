#include "toolstab.h"

#include "hexeditortab.h"
#include "richtexttab.h"
#include "imagetab.h"
#include "mappingtab.h"
#include "regexptab.h"
#include "encodingtab.h"
// clipboardtab.h 已由 F6 全局热键接管，无需包含
#include "jwttab.h"
#include "logtailtab.h"
#include "dirscantab.h"
#include "timertab.h"
#include "convtab.h"
#include "colorpicktab.h"
#include "mdtooltab.h"
#include "formattab.h"
#include "difftab.h"
#include "bulkrenametab.h"
#include "serialtab.h"
#include "netporttab.h"
#include "settingstab.h"
#include "networktab.h"
#include "filesearchtab.h"
#include "dataconverttab.h"
#include "launchertab.h"
#include "cleantab.h"
#include "screentab.h"
#include "audiotab.h"
#include "httpclienttab.h"
#include "databasetab.h"
#include "../platform/platforminfo.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QTreeWidget>
#include <QStackedWidget>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QFrame>
#include <QTableWidget>
#include <QHeaderView>
#include <QGridLayout>
#include <QDateTime>
#include <QNetworkAccessManager>
#include "../common/appnetwork.h"
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QDebug>
#include <QGuiApplication>
#include <QClipboard>
#include <QUrl>
#include <functional>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTimer>
#include <QDoubleValidator>
#include <QPair>
#include <QList>
#include <QSet>
#include <QSplitter>
#include <QImage>
#include <QPixmap>
#include <QFileDialog>
#include <QMessageBox>
#include <QPixmap>
#include <QBuffer>

QLabel *ToolsTab::mkResultLabel()
{
    auto *l = new QLabel("-");
    l->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    l->setWordWrap(true);
    return l;
}

ToolsTab::~ToolsTab()
{
    // 网络请求已统一走全局共享实例（AppNetwork），随进程退出统一销毁，
    // 此处无需再逐个 delete，避免对共享实例重复释放。
    // 在途 QNetworkReply 均通过各自 finished 回调 deleteLater 释放。
}

QGroupBox *ToolsTab::buildConversion()
{
    auto *g = new QGroupBox("进制转换器");
    auto *layout = new QVBoxLayout(g);

    auto *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);

    m_convInput = new QLineEdit();
    m_convInput->setPlaceholderText("输入数字，如 255 或 FF");
    m_convBase = new QComboBox();
    m_convBase->addItem("十进制", 10);
    m_convBase->addItem("十六进制", 16);
    m_convBase->addItem("八进制", 8);
    m_convBase->addItem("二进制", 2);

    auto *row = new QHBoxLayout();
    row->addWidget(m_convInput, 1);
    row->addWidget(m_convBase);
    form->addRow("输入值:", row);

    m_convBin = mkResultLabel();
    m_convOct = mkResultLabel();
    m_convDec = mkResultLabel();
    m_convHex = mkResultLabel();
    form->addRow("二进制:", m_convBin);
    form->addRow("八进制:", m_convOct);
    form->addRow("十进制:", m_convDec);
    form->addRow("十六进制:", m_convHex);
    layout->addLayout(form);
    layout->addStretch();

    auto convert = [this]() {
        int base = m_convBase->currentData().toInt();
        QString txt = m_convInput->text().trimmed();
        QRegularExpression re;
        switch (base) {
        case 16: re.setPattern("^[0-9a-fA-F]+$"); break;
        case 8:  re.setPattern("^[0-7]+$"); break;
        case 2:  re.setPattern("^[01]+$"); break;
        default: re.setPattern("^[+-]?\\d+$"); break;
        }
        bool convOk = false;
        qlonglong v = 0;
        if (re.match(txt).hasMatch())
            v = txt.toLongLong(&convOk, base);

        if (convOk) {
            m_convBin->setText(QString::number(v, 2));
            m_convOct->setText(QString::number(v, 8));
            m_convDec->setText(QString::number(v, 10));
            m_convHex->setText(QString::number(v, 16).toUpper());
        } else {
            m_convBin->setText("无效数字");
            m_convOct->setText("无效数字");
            m_convDec->setText("无效数字");
            m_convHex->setText("无效数字");
        }
    };
    connect(m_convInput, &QLineEdit::textChanged, this, [convert] { convert(); });
    connect(m_convBase, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [convert] { convert(); });
    convert();

    return g;
}

QGroupBox *ToolsTab::buildCrypto()
{
    auto *g = new QGroupBox("加密 / 编码演示");
    auto *layout = new QVBoxLayout(g);

    auto *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);

    m_cryptoInput = new QTextEdit();
    m_cryptoInput->setPlaceholderText("在此输入明文/待编码文本...");
    m_cryptoInput->setAcceptRichText(false);
    m_cryptoInput->setMaximumHeight(120);
    form->addRow("输入:", m_cryptoInput);

    m_hashMd5 = mkResultLabel();
    m_hashSha1 = mkResultLabel();
    m_hashSha256 = mkResultLabel();
    m_b64Encode = mkResultLabel();
    m_b64Decode = mkResultLabel();
    form->addRow("MD5:", m_hashMd5);
    form->addRow("SHA-1:", m_hashSha1);
    form->addRow("SHA-256:", m_hashSha256);
    form->addRow("Base64 编码:", m_b64Encode);
    form->addRow("Base64 解码:", m_b64Decode);
    layout->addLayout(form);
    layout->addStretch();

    auto calc = [this]() {
        QByteArray ba = m_cryptoInput->toPlainText().toUtf8();
        if (ba.isEmpty()) {
            m_hashMd5->setText("-");
            m_hashSha1->setText("-");
            m_hashSha256->setText("-");
            m_b64Encode->setText("-");
            m_b64Decode->setText("-");
            return;
        }
        m_hashMd5->setText(QString::fromLatin1(QCryptographicHash::hash(ba, QCryptographicHash::Md5).toHex()));
        m_hashSha1->setText(QString::fromLatin1(QCryptographicHash::hash(ba, QCryptographicHash::Sha1).toHex()));
        m_hashSha256->setText(QString::fromLatin1(QCryptographicHash::hash(ba, QCryptographicHash::Sha256).toHex()));
        m_b64Encode->setText(QString::fromLatin1(ba.toBase64()));
        m_b64Decode->setText(QString::fromUtf8(QByteArray::fromBase64(ba)));
    };
    connect(m_cryptoInput, &QTextEdit::textChanged, this, calc);
    calc();

    return g;
}

QGroupBox *ToolsTab::buildTimestamp()
{
    auto *g = new QGroupBox("时间戳 ↔ 日期换算");
    auto *layout = new QVBoxLayout(g);

    auto *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);

    auto *row = new QHBoxLayout();
    m_tsInput = new QLineEdit();
    m_tsInput->setPlaceholderText("时间戳(秒/毫秒/微秒) 或日期(yyyy-MM-dd HH:mm[:ss])");
    row->addWidget(m_tsInput, 1);
    m_tsCurBtn = new QPushButton("当前时间");
    m_tsNowBtn = new QPushButton("复制当前时间戳");
    row->addWidget(m_tsCurBtn);
    row->addWidget(m_tsNowBtn);
    form->addRow("输入:", row);

    m_tsSec  = mkResultLabel();
    m_tsMs   = mkResultLabel();
    m_tsUs   = mkResultLabel();
    m_tsLocal = mkResultLabel();
    m_tsUtc  = mkResultLabel();
    form->addRow("Unix秒:", m_tsSec);
    form->addRow("毫秒:", m_tsMs);
    form->addRow("微秒:", m_tsUs);
    form->addRow("本地时间:", m_tsLocal);
    form->addRow("UTC时间:", m_tsUtc);
    layout->addLayout(form);
    layout->addStretch();

    auto convert = [this]() {
        QString txt = m_tsInput->text().trimmed();
        if (txt.isEmpty()) {
            for (auto l : {m_tsSec, m_tsMs, m_tsUs, m_tsLocal, m_tsUtc}) l->setText("-");
            return;
        }
        bool num = false;
        qlonglong v = txt.toLongLong(&num);
        if (num) {
            // 数字：判断是秒/毫秒/微秒
            qlonglong sec = v; QString unit = "秒";
            if (v > 10'000'000'000LL) { sec = v / 1000; unit = "毫秒"; }
            if (v > 100'000'000'000LL) { sec = v / 1000; unit = "微秒"; }
            QDateTime dt = QDateTime::fromSecsSinceEpoch(sec, Qt::LocalTime);
            QDateTime utc = QDateTime::fromSecsSinceEpoch(sec, Qt::UTC);
            m_tsSec->setText(QString::number(sec));
            m_tsMs->setText(QString::number(sec * 1000));
            m_tsUs->setText(QString::number(sec * 1000000));
            m_tsLocal->setText(dt.toString("yyyy-MM-dd HH:mm:ss") + "  (" + unit + ")");
            m_tsUtc->setText(utc.toString("yyyy-MM-dd HH:mm:ss"));
        } else {
            QDateTime dt = QDateTime::fromString(txt, "yyyy-MM-dd HH:mm:ss");
            if (!dt.isValid()) dt = QDateTime::fromString(txt, "yyyy-MM-dd HH:mm");
            if (dt.isValid()) {
                qint64 sec = dt.toSecsSinceEpoch();
                auto ts = QString::number(sec);
                m_tsSec->setText(ts);
                m_tsMs->setText(ts + "000");
                m_tsUs->setText(ts + "000000");
                m_tsLocal->setText(dt.toString("yyyy-MM-dd HH:mm:ss"));
                m_tsUtc->setText(dt.toUTC().toString("yyyy-MM-dd HH:mm:ss"));
            } else {
                for (auto l : {m_tsSec, m_tsMs, m_tsUs, m_tsLocal, m_tsUtc}) l->setText("无法解析");
            }
        }
    };
    connect(m_tsInput, &QLineEdit::textChanged, this, convert);
    connect(m_tsCurBtn, &QPushButton::clicked, this, [this, convert] {
        m_tsInput->setText(QString::number(QDateTime::currentSecsSinceEpoch()));
        convert();
    });
    connect(m_tsNowBtn, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(QString::number(QDateTime::currentSecsSinceEpoch()));
    });
    convert();

    return g;
}

QGroupBox *ToolsTab::buildWebFetch()
{
    auto *g = new QGroupBox("网页源码抓取 + 链接/图片提取");
    auto *layout = new QVBoxLayout(g);

    auto *row = new QHBoxLayout();
    m_webUrl = new QLineEdit();
    m_webUrl->setPlaceholderText("https://example.com");
    row->addWidget(m_webUrl, 1);
    m_webBtn = new QPushButton("抓取");
    m_webExtractLinks = new QPushButton("提取链接/图片");
    row->addWidget(m_webBtn);
    row->addWidget(m_webExtractLinks);
    layout->addLayout(row);

    m_webOut = new QPlainTextEdit();
    m_webOut->setReadOnly(true);
    m_webOut->setStyleSheet("font-family:Consolas;font-size:12px;");
    layout->addWidget(m_webOut);

    auto *nam = AppNetwork::instance();
    auto fetch = [this, nam](bool extract) {
        QString url = m_webUrl->text().trimmed();
        if (url.isEmpty()) { m_webOut->setPlainText("请输入 URL"); return; }
        if (!url.startsWith("http")) url.prepend("https://");
        QNetworkReply *rep = nam->get(QNetworkRequest(QUrl(url)));
        connect(rep, &QNetworkReply::finished, this, [this, rep, extract] {
            rep->deleteLater();
            if (rep->error() != QNetworkReply::NoError) {
                m_webOut->setPlainText("错误: " + rep->errorString());
                return;
            }
            QByteArray html = rep->readAll();
            if (!extract) {
                m_webOut->setPlainText(QString::fromUtf8(html));
                return;
            }
            QString src = QString::fromUtf8(html);
            QRegularExpression reLinks("href\\s*=\\s*[\"']([^\"']+)[\"']", QRegularExpression::CaseInsensitiveOption);
            QRegularExpression reImgs("src\\s*=\\s*[\"']([^\"']+)[\"']", QRegularExpression::CaseInsensitiveOption);
            QStringList links, imgs;
            auto it = reLinks.globalMatch(src);
            while (it.hasNext()) links << it.next().captured(1);
            it = reImgs.globalMatch(src);
            while (it.hasNext()) imgs << it.next().captured(1);
            links.removeDuplicates(); imgs.removeDuplicates();
            QStringList out;
            out << "### 链接 (" + QString::number(links.size()) + " 个)";
            for (auto &l : links) out << l;
            out << "" << "### 图片 (" + QString::number(imgs.size()) + " 个)";
            for (auto &i : imgs) out << i;
            m_webOut->setPlainText(out.join("\n"));
        });
    };
    connect(m_webBtn, &QPushButton::clicked, this, [fetch] { fetch(false); });
    connect(m_webExtractLinks, &QPushButton::clicked, this, [fetch] { fetch(true); });

    return g;
}

QGroupBox *ToolsTab::buildNumCompare()
{
    auto *g = new QGroupBox("编号对比");
    auto *layout = new QVBoxLayout(g);

    // 顶部操作按钮
    auto *bar = new QHBoxLayout();
    m_ncOnlyDiff = new QCheckBox("仅显示差异（去一致）");
    bar->addWidget(m_ncOnlyDiff);
    bar->addStretch();
    auto *clearBtn = new QPushButton("清空");
    bar->addWidget(clearBtn);
    m_ncGo = new QPushButton("对比");
    bar->addWidget(m_ncGo);
    layout->addLayout(bar);

    // 上方：左右输入框
    auto *inputSplit = new QSplitter(Qt::Horizontal);
    inputSplit->setChildrenCollapsible(false);
    auto buildInput = [](QLabel *&tin, QPlainTextEdit *&in) {
        auto *box = new QWidget();
        auto *v = new QVBoxLayout(box);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(2);
        tin = new QLabel();
        in = new QPlainTextEdit();
        in->setLineWrapMode(QPlainTextEdit::NoWrap);
        in->setPlaceholderText("每行一个编号，粘贴多行…");
        v->addWidget(tin);
        v->addWidget(in, 1);
        return box;
    };
    QLabel *lt = nullptr, *rt = nullptr;
    inputSplit->addWidget(buildInput(lt, m_ncLeftIn));
    inputSplit->addWidget(buildInput(rt, m_ncRightIn));
    inputSplit->setStretchFactor(0, 1);
    inputSplit->setStretchFactor(1, 1);
    layout->addWidget(inputSplit, 1);

    // 下方：并排 diff 结果框
    m_ncDiffOut = new QTextEdit();
    m_ncDiffOut->setReadOnly(true);
    m_ncDiffOut->setAcceptRichText(false);
    m_ncDiffOut->document()->setDocumentMargin(0);
    m_ncDiffOut->setPlaceholderText("点击“对比”：绿条 = 两边都有，红条 = 仅一侧有");
    layout->addWidget(m_ncDiffOut, 1);

    auto resetTitle = [lt, rt]() {
        lt->setText("左侧");
        rt->setText("右侧");
    };
    resetTitle();

    auto compareNow = [this, lt, rt]() {
        auto toItems = [](const QString &raw) {
            QSet<QString> s;
            const QStringList lines = raw.split('\n');
            for (const QString &rawline : lines) {
                const QString line = rawline.trimmed();
                if (!line.isEmpty()) s.insert(line);
            }
            return s;
        };
        const QSet<QString> L = toItems(m_ncLeftIn->toPlainText());
        const QSet<QString> R = toItems(m_ncRightIn->toPlainText());

        // 合并所有唯一编号并排序，作为行序
        QSet<QString> all = L;
        for (const QString &v : R) all.insert(v);
        QStringList rows = all.values();
        rows.sort();

        // 生成并排 diff：绿=共有，红=仅一侧；勾选时去除一致项
        const bool onlyDiff = m_ncOnlyDiff->isChecked();
        QString h;
        h += "<table cellspacing='0' cellpadding='0' width='100%' "
             "style='font-family:Consolas; font-size:13px;'>";
        bool hasDiff = false;
        for (const QString &v : rows) {
            bool inL = L.contains(v), inR = R.contains(v);
            if (inL != inR) hasDiff = true;
            if (onlyDiff && inL && inR) continue; // 跳过两边一致项
            // 每行两列，差值只占一侧，另一侧留空以便对齐
            const QString cellL = inL ? v.toHtmlEscaped() : QString();
            const QString cellR = inR ? v.toHtmlEscaped() : QString();
            QString bg, bar;
            if (inL && inR)      { bg = "#1e3d2a"; bar = "#2e9e4f"; } // 共有 -> 绿
            else                 { bg = "#47282a"; bar = "#d0342c"; } // 独有 -> 红

            auto td = [&](const QString &txt) {
                return QString("<td style='background:%1; border-left:5px solid %2;"
                               " padding:1px 8px; white-space:pre;'>%3</td>")
                        .arg(bg, bar, txt.isEmpty() ? "&nbsp;" : txt);
            };
            h += "<tr>" + td(cellL) + td(cellR) + "</tr>";
        }
        h += "</table>";
        if (onlyDiff && !hasDiff)
            m_ncDiffOut->setHtml("<div style='color:#8892a0; padding:8px;'>两边完全一致，无差异</div>");
        else
            m_ncDiffOut->setHtml(h);

        auto countInput = [](QPlainTextEdit *e) {
            int n = 0;
            const QStringList lines = e->toPlainText().split('\n');
            for (const QString &l : lines) if (!l.trimmed().isEmpty()) ++n;
            return n;
        };
        lt->setText(QString("左侧（%1 项）").arg(countInput(m_ncLeftIn)));
        rt->setText(QString("右侧（%1 项）").arg(countInput(m_ncRightIn)));
    };

    connect(m_ncGo, &QPushButton::clicked, this, compareNow);
    connect(clearBtn, &QPushButton::clicked, this, [this, resetTitle, lt, rt] {
        m_ncLeftIn->clear();
        m_ncRightIn->clear();
        m_ncDiffOut->clear();
        Q_UNUSED(lt); Q_UNUSED(rt);
        resetTitle();
    });

    return g;
}

// 二维码：内容输入 → 调用在线 QR 生成 API 拉取图片 → 可保存
QGroupBox *ToolsTab::buildQrCode()
{
    auto *g = new QGroupBox("二维码生成");
    auto *layout = new QVBoxLayout(g);

    auto *form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);

    m_qrInput = new QLineEdit();
    m_qrInput->setPlaceholderText("输入文本 / 链接，回车生成二维码");
    form->addRow("内容:", m_qrInput);

    m_qrImage = new QLabel();
    m_qrImage->setAlignment(Qt::AlignCenter);
    m_qrImage->setFixedSize(280, 280);
    m_qrImage->setStyleSheet("QLabel{background:#ffffff;border:1px solid #d0d0d0;border-radius:6px;}");
    m_qrImage->setText("（生成后显示二维码）");
    m_qrImage->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow("预览:", m_qrImage);

    layout->addLayout(form);

    auto *row = new QHBoxLayout();
    row->addStretch(1);
    m_qrGen = new QPushButton("生成二维码");
    m_qrGen->setCursor(Qt::PointingHandCursor);
    m_qrSave = new QPushButton("保存图片");
    m_qrSave->setCursor(Qt::PointingHandCursor);
    m_qrSave->setEnabled(false);
    row->addWidget(m_qrGen);
    row->addWidget(m_qrSave);
    row->addStretch(1);
    layout->addLayout(row);

    m_qrNam = new QNetworkAccessManager(this);

    auto generate = [this]() {
        m_qrImage->clear();
        const QString text = m_qrInput->text().trimmed();
        if (text.isEmpty()) {
            QMessageBox::information(this, "提示", "请先输入要生成的内容。");
            return;
        }
        const QUrl url(QStringLiteral("https://api.qrserver.com/v1/create-qr-code/"
            "?size=260x260&margin=8&data=%1").arg(QString::fromLatin1(QUrl::toPercentEncoding(text))));
        QNetworkRequest req(url);
        QNetworkReply *reply = m_qrNam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                QMessageBox::warning(this, "生成失败",
                                     QString("无法获取二维码：%1").arg(reply->errorString()));
                return;
            }
            const QByteArray data = reply->readAll();
            QPixmap pm;
            if (!pm.loadFromData(data)) {
                QMessageBox::warning(this, "生成失败", "返回的数据不是有效图片，请检查内容或网络。");
                return;
            }
            m_qrImage->setPixmap(pm.scaled(m_qrImage->size() - QSize(8, 8),
                                           Qt::KeepAspectRatio, Qt::SmoothTransformation));
            m_qrImage->setText(QString());
            m_qrSave->setEnabled(true);
        });
    };

    auto save = [this]() {
        if (!m_qrImage->pixmap()) return;
        const QString path = QFileDialog::getSaveFileName(this, "保存二维码", "qrcode.png",
                                                          "PNG 图片 (*.png)");
        if (path.isEmpty()) return;
        if (!m_qrImage->pixmap().save(path, "PNG"))
            QMessageBox::warning(this, "保存失败", "保存图片失败。");
    };

    connect(m_qrGen, &QPushButton::clicked, this, generate);
    connect(m_qrInput, &QLineEdit::returnPressed, this, generate);
    connect(m_qrSave, &QPushButton::clicked, this, save);

    return g;
}

// 轻量桌面工具的合并页：屏幕取色 / 定时任务 / 快捷启动
QWidget *ToolsTab::buildDesktopTools()
{
    auto *tabs = new QTabWidget();
    tabs->addTab(new ColorPickTab(), "屏幕取色");
    // 剪贴板历史已由 F6 全局热键接管，不再单独占 tab
    tabs->addTab(new TimerTab(), "定时任务");
    tabs->addTab(new LauncherTab(), "快捷启动");
    return tabs;
}

// 文件处理的合并页（独立大 tab“文件”）：md / 图片 / 音频 / 十六进制 / 富文本 / 文件对比
QWidget *ToolsTab::buildFileTools()
{
    auto *tabs = new QTabWidget();
    tabs->addTab(new MdToolTab(), "Markdown");
    tabs->addTab(new ImageTab(), "图片文件");
    tabs->addTab(new AudioTab(), "音频文件");
    tabs->addTab(new HexEditorTab(), "十六进制文件");
    tabs->addTab(new RichTextTab(), "富文本文件");
    tabs->addTab(buildCompareTool(), "文件对比");
    return tabs;
}



// 编码/安全合并页：加密解码演示 / JWT / 二维码
QWidget *ToolsTab::buildCryptoPack()
{
    auto *tabs = new QTabWidget();
    tabs->addTab(buildCrypto(), "加密/编码");
    tabs->addTab(new JwtTab(), "JWT 解码");
    tabs->addTab(buildQrCode(), "二维码生成");
    return tabs;
}

// 比较合并页：编号对比 / 文件比较
QWidget *ToolsTab::buildCompareTool()
{
    auto *tabs = new QTabWidget();
    tabs->addTab(buildNumCompare(), "编号对比");
    tabs->addTab(new DiffTab(), "文件比较");
    return tabs;
}


static QString weatherCode(int code);
static int precAt(const QJsonObject &daily, int i);

static QString weatherIcon(int code)
{
    if (code == 0) return "☀";
    if (code <= 3) return "⛅";
    if (code == 45 || code == 48) return "🌫";
    if (code <= 57) return "🌦";
    if (code <= 67) return "🌧";
    if (code <= 77) return "🌨";
    if (code <= 82) return "🌧";
    if (code <= 86) return "🌨";
    if (code <= 99) return "⛈";
    return "?";
}

QGroupBox *ToolsTab::buildOnlineTools()
{
    auto *g = new QGroupBox("在线小工具（天气 / IP 归属地 / 汇率）");
    auto *layout = new QVBoxLayout(g);
    auto *tabs = new QTabWidget();

    // ==================== 天气 Tab ====================
    auto *w = new QWidget();
    auto *wl = new QVBoxLayout(w);
    wl->setSpacing(12);

    auto *wrow = new QHBoxLayout();
    wrow->addWidget(new QLabel("城市:"));
    m_weatherCity = new QLineEdit();
    m_weatherCity->setPlaceholderText("e.g. 北京 或 Beijing");
    wrow->addWidget(m_weatherCity, 1);
    auto *wBtn = new QPushButton("查 7 天天气");
    wBtn->setStyleSheet("QPushButton{background:#4a9eff;color:white;border:none;border-radius:6px;padding:8px 20px;}"
                        "QPushButton:hover{background:#3a8eef;}");
    wrow->addWidget(wBtn);
    wl->addLayout(wrow);

    m_weatherCityLabel = new QLabel("请输入城市查询天气");
    m_weatherCityLabel->setStyleSheet("font-size:18px;font-weight:bold;color:#e6edf5;padding:8px 0;");
    wl->addWidget(m_weatherCityLabel);

    // 天气卡片滚动区域
    auto *weatherScroll = new QScrollArea();
    weatherScroll->setWidgetResizable(true);
    weatherScroll->setFrameShape(QFrame::NoFrame);
    weatherScroll->setStyleSheet("QScrollArea{background:transparent;border:none;}");

    m_weatherCardArea = new QWidget();
    m_weatherCardArea->setStyleSheet("QWidget{background:transparent;}");
    auto *weatherGrid = new QHBoxLayout(m_weatherCardArea);
    weatherGrid->setSpacing(10);
    weatherGrid->setContentsMargins(0, 0, 0, 0);
    weatherScroll->setWidget(m_weatherCardArea);
    wl->addWidget(weatherScroll, 1);

    tabs->addTab(w, "天气");

    auto *wnam = AppNetwork::instance();
    connect(wBtn, &QPushButton::clicked, this, [this, wnam, weatherGrid] {
        QString city = m_weatherCity->text().trimmed();
        if (city.isEmpty()) { m_weatherCityLabel->setText("请输入城市名"); return; }
        m_weatherCityLabel->setText("查询中...");
        QUrl url(QString("https://geocoding-api.open-meteo.com/v1/search?name=%1&count=1&language=zh&format=json")
                 .arg(QUrl::toPercentEncoding(city)));
        QNetworkReply *rep = wnam->get(QNetworkRequest(url));
        connect(rep, &QNetworkReply::finished, this, [this, wnam, rep, weatherGrid] {
            rep->deleteLater();
            if (rep->error() != QNetworkReply::NoError) {
                m_weatherCityLabel->setText("地理编码失败: " + rep->errorString()); return;
            }
            double lat = 0, lon = 0;
            QString name;
            auto doc = QJsonDocument::fromJson(rep->readAll());
            auto results = doc.object().value("results").toArray();
            if (results.isEmpty()) { m_weatherCityLabel->setText("未找到该城市"); return; }
            auto r = results.at(0).toObject();
            lat = r.value("latitude").toDouble();
            lon = r.value("longitude").toDouble();
            name = r.value("name").toString();
            m_weatherCityLabel->setText(name);

            QUrl f(QString("https://api.open-meteo.com/v1/forecast?latitude=%1&longitude=%2&daily=weathercode,temperature_2m_max,temperature_2m_min,precipitation_probability_max&timezone=auto&forecast_days=7")
                    .arg(lat, 0, 'f', 6).arg(lon, 0, 'f', 6));
            QNetworkReply *rep2 = wnam->get(QNetworkRequest(f));
            connect(rep2, &QNetworkReply::finished, this, [this, name, rep2, weatherGrid] {
                rep2->deleteLater();
                if (rep2->error() != QNetworkReply::NoError) {
                    m_weatherCityLabel->setText("天气请求失败: " + rep2->errorString()); return;
                }
                auto o = QJsonDocument::fromJson(rep2->readAll()).object();
                auto daily = o.value("daily").toObject();
                auto dates = daily.value("time").toArray();
                auto max = daily.value("temperature_2m_max").toArray();
                auto min = daily.value("temperature_2m_min").toArray();
                auto wc = daily.value("weathercode").toArray();
                auto prec = daily.value("precipitation_probability_max").toArray();

                // 清空旧卡片
                QLayoutItem *child;
                while ((child = weatherGrid->takeAt(0)) != nullptr) {
                    if (child->widget()) child->widget()->deleteLater();
                    delete child;
                }

                const int n = qMin(dates.size(), qMin(wc.size(), qMin(min.size(), max.size())));
                for (int i = 0; i < n; ++i) {
                    const int code = wc.at(i).toInt();
                    const QString desc = weatherCode(code);
                    const int tMax = max.at(i).toInt();
                    const int tMin = min.at(i).toInt();
                    const int p = (i < prec.size()) ? prec.at(i).toInt() : 0;

                    // 天气卡片
                    auto *card = new QFrame();
                    card->setFrameShape(QFrame::StyledPanel);
                    card->setStyleSheet(
                        "QFrame{background:#1e2430;border-radius:10px;padding:12px;}"
                        "QFrame:hover{background:#252d3a;}");
                    card->setFixedWidth(110);
                    auto *cardLay = new QVBoxLayout(card);
                    cardLay->setSpacing(6);
                    cardLay->setContentsMargins(8, 8, 8, 8);

                    // 日期
                    auto *dateLbl = new QLabel(dates.at(i).toString().mid(5));
                    dateLbl->setAlignment(Qt::AlignCenter);
                    dateLbl->setStyleSheet("color:#8b95a1;font-size:12px;");
                    cardLay->addWidget(dateLbl);

                    // 天气图标（文字表情）
                    auto *iconLbl = new QLabel(weatherIcon(code));
                    iconLbl->setAlignment(Qt::AlignCenter);
                    iconLbl->setStyleSheet("font-size:32px;");
                    cardLay->addWidget(iconLbl);

                    // 天气描述
                    auto *descLbl = new QLabel(desc);
                    descLbl->setAlignment(Qt::AlignCenter);
                    descLbl->setStyleSheet("color:#cfd6df;font-size:12px;");
                    cardLay->addWidget(descLbl);

                    // 温度范围
                    auto *tempLbl = new QLabel(QString("%1°~%2°").arg(tMin).arg(tMax));
                    tempLbl->setAlignment(Qt::AlignCenter);
                    tempLbl->setStyleSheet("color:#ffcc66;font-size:14px;font-weight:bold;");
                    cardLay->addWidget(tempLbl);

                    // 降水概率
                    auto *precLbl = new QLabel(QString("💧 %1%").arg(p));
                    precLbl->setAlignment(Qt::AlignCenter);
                    precLbl->setStyleSheet("color:#66aaff;font-size:11px;");
                    cardLay->addWidget(precLbl);

                    weatherGrid->addWidget(card);
                }
                weatherGrid->addStretch();
            });
        });
    });

    // ==================== IP 归属地 Tab ====================
    auto *p = new QWidget();
    auto *pl = new QVBoxLayout(p);
    pl->setSpacing(12);

    auto *prow = new QHBoxLayout();
    prow->addWidget(new QLabel("IP:"));
    m_onlineIp = new QLineEdit();
    m_onlineIp->setPlaceholderText("留空查本机公网 IP，或输入任意 IP");
    prow->addWidget(m_onlineIp, 1);
    auto *pBtn = new QPushButton("查询归属");
    pBtn->setStyleSheet("QPushButton{background:#4a9eff;color:white;border:none;border-radius:6px;padding:8px 20px;}"
                        "QPushButton:hover{background:#3a8eef;}");
    prow->addWidget(pBtn);
    pl->addLayout(prow);

    // IP 信息卡片网格
    auto *ipScroll = new QScrollArea();
    ipScroll->setWidgetResizable(true);
    ipScroll->setFrameShape(QFrame::NoFrame);
    ipScroll->setStyleSheet("QScrollArea{background:transparent;border:none;}");

    m_ipInfoGrid = new QWidget();
    m_ipInfoGrid->setStyleSheet("QWidget{background:transparent;}");
    auto *ipGrid = new QGridLayout(m_ipInfoGrid);
    ipGrid->setSpacing(10);
    ipGrid->setContentsMargins(0, 0, 0, 0);
    ipScroll->setWidget(m_ipInfoGrid);
    pl->addWidget(ipScroll, 1);

    tabs->addTab(p, "IP 归属地");

    auto *pnam = AppNetwork::instance();
    connect(pBtn, &QPushButton::clicked, this, [this, pnam, ipGrid] {
        QString ip = m_onlineIp->text().trimmed();
        QString q = ip.isEmpty() ? "" : "/" + ip;
        QUrl url("http://ip-api.com/json" + q + "?fields=status,query,country,city,regionName,isp,as,lat,lon,timezone");
        QNetworkReply *rep = pnam->get(QNetworkRequest(url));
        connect(rep, &QNetworkReply::finished, this, [this, rep, ipGrid] {
            rep->deleteLater();
            if (rep->error() != QNetworkReply::NoError) {
                // 清空显示错误
                QLayoutItem *child;
                while ((child = ipGrid->takeAt(0)) != nullptr) {
                    if (child->widget()) child->widget()->deleteLater();
                    delete child;
                }
                auto *errLbl = new QLabel("请求失败: " + rep->errorString());
                errLbl->setStyleSheet("color:#ff6b6b;font-size:14px;padding:20px;");
                ipGrid->addWidget(errLbl, 0, 0);
                return;
            }
            auto o = QJsonDocument::fromJson(rep->readAll()).object();

            // 清空旧卡片
            QLayoutItem *child;
            while ((child = ipGrid->takeAt(0)) != nullptr) {
                if (child->widget()) child->widget()->deleteLater();
                delete child;
            }

            // 创建信息卡片
            auto makeCard = [](const QString &icon, const QString &label, const QString &value) {
                auto *card = new QFrame();
                card->setFrameShape(QFrame::StyledPanel);
                card->setStyleSheet(
                    "QFrame{background:#1e2430;border-radius:8px;padding:14px;}"
                    "QFrame:hover{background:#252d3a;}");
                auto *lay = new QVBoxLayout(card);
                lay->setSpacing(6);

                auto *topLbl = new QLabel(QString("%1  %2").arg(icon, label));
                topLbl->setStyleSheet("color:#8b95a1;font-size:12px;");
                lay->addWidget(topLbl);

                auto *valLbl = new QLabel(value.isEmpty() ? "—" : value);
                valLbl->setWordWrap(true);
                valLbl->setStyleSheet("color:#e6edf5;font-size:14px;font-weight:bold;");
                lay->addWidget(valLbl);
                return card;
            };

            ipGrid->addWidget(makeCard("🌐", "IP 地址", o.value("query").toString()), 0, 0);
            ipGrid->addWidget(makeCard("📍", "国家", o.value("country").toString()), 0, 1);
            ipGrid->addWidget(makeCard("🏙️", "地区", o.value("regionName").toString()), 0, 2);
            ipGrid->addWidget(makeCard("🏠", "城市", o.value("city").toString()), 1, 0);
            ipGrid->addWidget(makeCard("🏢", "运营商", o.value("isp").toString()), 1, 1);
            ipGrid->addWidget(makeCard("🔢", "ASN", o.value("as").toString()), 1, 2);
            ipGrid->addWidget(makeCard("🕐", "时区", o.value("timezone").toString()), 2, 0);
            ipGrid->addWidget(makeCard("📏", "坐标", o.value("lat").toString() + ", " + o.value("lon").toString()), 2, 1);

            ipGrid->setColumnStretch(0, 1);
            ipGrid->setColumnStretch(1, 1);
            ipGrid->setColumnStretch(2, 1);
        });
    });

    // ==================== 汇率 Tab ====================
    static const QList<QPair<QString, QString>> kCurrencies = {
        {"USD", "美元 - 美国"},    {"CNY", "人民币 - 中国"},
        {"EUR", "欧元 - 欧元区"},  {"JPY", "日元 - 日本"},
        {"GBP", "英镑 - 英国"},    {"HKD", "港元 - 中国香港"},
        {"AUD", "澳元 - 澳大利亚"},{"CAD", "加元 - 加拿大"},
        {"KRW", "韩元 - 韩国"},    {"INR", "印度卢比 - 印度"},
        {"RUB", "卢布 - 俄罗斯"},  {"SGD", "新加坡元 - 新加坡"},
        {"THB", "泰铢 - 泰国"},    {"TWD", "新台币 - 中国台湾"},
        {"MYR", "林吉特 - 马来西亚"},{"IDR", "印尼盾 - 印度尼西亚"},
        {"PHP", "比索 - 菲律宾"},  {"VND", "越南盾 - 越南"},
        {"MOP", "澳门元 - 中国澳门"},{"NZD", "纽元 - 新西兰"},
        {"CHF", "瑞士法郎 - 瑞士"},{"SEK", "瑞典克朗 - 瑞典"},
        {"NOK", "挪威克朗 - 挪威"},{"DKK", "丹麦克朗 - 丹麦"},
        {"PLN", "兹罗提 - 波兰"},  {"CZK", "克朗 - 捷克"},
        {"TRY", "里拉 - 土耳其"},  {"AED", "迪拉姆 - 阿联酋"},
        {"SAR", "里亚尔 - 沙特"},  {"ZAR", "兰特 - 南非"},
        {"BRL", "雷亚尔 - 巴西"},  {"MXN", "比索 - 墨西哥"},
    };

    auto *r = new QWidget();
    auto *rl = new QVBoxLayout(r);
    rl->setSpacing(12);

    auto makeCombo = [&](int idx) {
        auto *cb = new QComboBox();
        for (const auto &c : kCurrencies)
            cb->addItem(QString("%1  %2").arg(c.first).arg(c.second), c.first);
        cb->setMinimumContentsLength(20);
        cb->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        cb->setCurrentIndex(idx);
        return cb;
    };
    m_rateFrom = makeCombo(0);
    m_rateTo = makeCombo(1);
    m_rateViewBase = makeCombo(0);

    m_rateAmount = new QLineEdit("100");
    m_rateAmount->setPlaceholderText("输入金额…");
    m_rateAmount->setValidator(new QDoubleValidator(0, 1e15, 4, this));
    m_rateAmount->setFixedWidth(120);

    m_rateResult = new QLabel("—");
    m_rateResult->setStyleSheet("font-size:24px; font-weight:bold; color:#4a9eff;");
    m_rateResult->setMinimumWidth(120);
    m_rateResult->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    auto *rBtn = new QPushButton("刷新汇率表");
    rBtn->setStyleSheet("QPushButton{background:#2d333b;color:#cfd6df;border:1px solid #3a4149;border-radius:6px;padding:8px 16px;}"
                        "QPushButton:hover{background:#3a4149;}");

    // 第一行：实时换算
    auto *row1 = new QHBoxLayout();
    row1->addWidget(new QLabel("从"));
    row1->addWidget(m_rateFrom);
    row1->addWidget(m_rateAmount);
    row1->addSpacing(8);
    row1->addWidget(new QLabel("="));
    row1->addWidget(m_rateResult, 1);
    row1->addWidget(new QLabel("→"));
    row1->addWidget(new QLabel("到"));
    row1->addWidget(m_rateTo);
    rl->addLayout(row1);

    // 第二行：汇率表基准
    auto *row2 = new QHBoxLayout();
    row2->addWidget(new QLabel("汇率表基准:"));
    row2->addWidget(m_rateViewBase);
    row2->addWidget(rBtn);
    row2->addStretch();
    rl->addLayout(row2);

    // 汇率表格
    m_rateTable = new QTableWidget();
    m_rateTable->setColumnCount(3);
    m_rateTable->setHorizontalHeaderLabels({"币种", "名称", "汇率"});
    m_rateTable->horizontalHeader()->setStretchLastSection(true);
    m_rateTable->verticalHeader()->setVisible(false);
    m_rateTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_rateTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_rateTable->setStyleSheet(
        "QTableWidget{background:#1e2430;border:1px solid #2a333d;border-radius:8px;gridline-color:#2a333d;}"
        "QTableWidget::item{padding:8px;border-bottom:1px solid #2a333d;}"
        "QTableWidget::item:selected{background:#1f6feb;}"
        "QHeaderView::section{background:#252d3a;color:#8b95a1;padding:8px;border:none;font-weight:bold;}");
    rl->addWidget(m_rateTable, 1);

    tabs->addTab(r, "汇率");

    // 实时换算
    m_rateNam = AppNetwork::instance();
    auto recalc = [this]() {
        if (!m_rateAmount || !m_rateFrom || !m_rateTo || !m_rateResult) return;
        const QString from = m_rateFrom->currentData().toString();
        const QString to = m_rateTo->currentData().toString();
        if (from.isEmpty() || to.isEmpty()) return;
        const double amount = m_rateAmount->text().toDouble();
        if (from == to) {
            m_rateResult->setText(QString("%1 %2").arg(amount, 0, 'f', 2).arg(to));
            return;
        }
        QNetworkRequest req(QUrl("https://open.er-api.com/v6/latest/" + from));
        QNetworkReply *tmp = m_rateNam->get(req);
        connect(tmp, &QNetworkReply::finished, this, [this, tmp, from, to]() {
            tmp->deleteLater();
            if (tmp->error() != QNetworkReply::NoError) {
                m_rateResult->setText("网络错误");
                return;
            }
            auto o = QJsonDocument::fromJson(tmp->readAll()).object();
            auto rates = o.value("rates").toObject();
            if (!rates.contains(to)) { m_rateResult->setText("无该币种"); return; }
            const double rate = rates.value(to).toDouble();
            const double amount = m_rateAmount->text().toDouble();
            const double r = amount * rate;
            m_rateResult->setText(QString("%1 %2").arg(r, 0, 'f', 2).arg(to));
            m_rateResult->setToolTip(QString("1 %1 = %2 %3\n更新: %4")
                                         .arg(from)
                                         .arg(rate, 0, 'f', 4)
                                         .arg(to)
                                         .arg(o.value("time_last_update_utc").toString()));
        });
    };

    connect(m_rateFrom, QOverload<int>::of(&QComboBox::currentIndexChanged), this, recalc);
    connect(m_rateTo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, recalc);
    connect(m_rateAmount, &QLineEdit::textChanged, this, recalc);

    // 汇率表刷新
    m_rateViewNam = AppNetwork::instance();
    auto refreshView = [this]() {
        const QString base = m_rateViewBase->currentData().toString();
        QNetworkRequest req(QUrl("https://open.er-api.com/v6/latest/" + base));
        QNetworkReply *rep = m_rateViewNam->get(req);
        connect(rep, &QNetworkReply::finished, this, [this, rep, base] {
            rep->deleteLater();
            m_rateTable->setRowCount(0);
            if (rep->error() != QNetworkReply::NoError) {
                int row = m_rateTable->rowCount();
                m_rateTable->insertRow(row);
                m_rateTable->setItem(row, 0, new QTableWidgetItem("错误"));
                m_rateTable->setItem(row, 1, new QTableWidgetItem(rep->errorString()));
                return;
            }
            auto o = QJsonDocument::fromJson(rep->readAll()).object();
            auto rates = o.value("rates").toObject();

            for (const auto &c : kCurrencies) {
                if (c.first == base) continue;
                if (!rates.contains(c.first)) continue;
                const double v = rates.value(c.first).toDouble();
                int row = m_rateTable->rowCount();
                m_rateTable->insertRow(row);
                m_rateTable->setItem(row, 0, new QTableWidgetItem(c.first));
                m_rateTable->setItem(row, 1, new QTableWidgetItem(c.second));
                m_rateTable->setItem(row, 2, new QTableWidgetItem(QString("1 %1 = %2").arg(base).arg(v, 0, 'f', 4)));
            }
        });
    };
    connect(rBtn, &QPushButton::clicked, this, refreshView);

    QTimer::singleShot(0, this, recalc);
    QTimer::singleShot(0, this, refreshView);

    layout->addWidget(tabs);
    return g;
}

static QString weatherCode(int code)
{
    if (code == 0) return "晴";
    if (code <= 3) return "多云";
    if (code == 45 || code == 48) return "雾";
    if (code <= 57) return "毛毛雨";
    if (code <= 67) return "雨";
    if (code <= 77) return "雪";
    if (code <= 82) return "阵雨";
    if (code <= 86) return "阵雪";
    if (code <= 99) return "雷暴";
    return "未知";
}

static int precAt(const QJsonObject &daily, int i)
{
    const auto arr = daily.value("precipitation_probability_max").toArray();
    return (i >= 0 && i < arr.size()) ? arr.at(i).toInt() : 0;
}

ToolsTab::ToolsTab(PlatformInfo *platform, QWidget *parent)
    : QWidget(parent)
    , m_platform(platform)
{
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *tree = new QTreeWidget();
    tree->setHeaderHidden(true);
    tree->setFixedWidth(160);
    tree->setStyleSheet("QTreeWidget{border:none;border-right:1px solid palette(mid);font-size:15px;padding:4px;}"
                        "QTreeWidget::item{padding:6px 2px;}");
    auto *stack = new QStackedWidget();

    // 左侧分类导航 + 右侧工具视图
    auto indexOf = [](QTreeWidget *t, const QString &cat, QTreeWidgetItem *&out) {
        for (int i = 0; i < t->topLevelItemCount(); ++i)
            if (t->topLevelItem(i)->text(0) == cat) { out = t->topLevelItem(i); return true; }
        out = new QTreeWidgetItem({cat});
        t->addTopLevelItem(out);
        return false;
    };
    auto addTool = [&](const QString &cat, const QString &name, QWidget *w) {
        QTreeWidgetItem *catItem = nullptr;
        indexOf(tree, cat, catItem);
        stack->addWidget(w);
        auto *child = new QTreeWidgetItem(catItem, {name});
        child->setData(0, Qt::UserRole, stack->count() - 1);
        tree->setCurrentItem(child);
    };

    // 数据转换：单一页面，平铺进制 / 时间戳 / 单位 / 编码批量 / JSON↔XML·CSV
    auto *dcTabs = new QTabWidget();
    dcTabs->addTab(buildConversion(), "进制转换");
    dcTabs->addTab(buildTimestamp(), "时间戳换算");
    dcTabs->addTab(new ConvTab(), "单位换算");
    dcTabs->addTab(new EncodingTab(), "编码批量转换");
    dcTabs->addTab(new DataConvertTab(), "JSON/XML/CSV");
    addTool("本地工具", "数据转换", dcTabs);

    // 安全工具归入系统工具
    addTool("本地工具", "安全工具", buildCryptoPack());

    // 正则（保留）归入系统工具
    addTool("本地工具", "正则测试", new RegexpTab());

    // 在线工具：网页抓取 / 在线小工具 / 导航地图 / HTTP 客户端
    addTool("在线工具", "HTTP 客户端", new HttpClientTab());
    addTool("在线工具", "网页抓取", buildWebFetch());
    addTool("在线工具", "在线小工具", buildOnlineTools());
    addTool("在线工具", "导航地图", new MappingTab());

    // 本地工具：桌面小工具 / 截图管家(最近10张) / 文件整理 / 清理 / 串口 / 网口
    addTool("本地工具", "桌面小工具", buildDesktopTools());
    addTool("本地工具", "截图管家", new ScreenManagerTab());

    auto *dirTabs = new QTabWidget();
    dirTabs->addTab(new DirScanTab(), "目录占用");
    dirTabs->addTab(new FileSearchTab(), "文件搜索");
    dirTabs->addTab(new BulkRenameTab(), "批量重命名");
    addTool("本地工具", "文件整理", dirTabs);

    addTool("本地工具", "系统清理", new CleanTab());
    addTool("本地工具", "串口助手", new SerialTab());
    addTool("本地工具", "网口助手", new NetPortTab());
    addTool("本地工具", "数据库", new DatabaseTab());

    addTool("设置", "设置", new SettingsTab());

    tree->expandAll();
    // 默认选中第一个工具
    if (tree->topLevelItemCount() && tree->topLevelItem(0)->childCount())
        tree->setCurrentItem(tree->topLevelItem(0)->child(0));

    connect(tree, &QTreeWidget::currentItemChanged, this, [stack](QTreeWidgetItem *cur, QTreeWidgetItem *) {
        if (!cur) return;
        QVariant v = cur->data(0, Qt::UserRole);
        if (!v.isValid()) return;   // 点击分类本身，不切
        stack->setCurrentIndex(v.toInt());
    });

    root->addWidget(tree);
    root->addWidget(stack, 1);
}
