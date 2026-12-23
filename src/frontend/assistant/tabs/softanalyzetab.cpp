#include "softanalyzetab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QFileDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QUrl>
#include <QFile>
#include <QFileInfo>
#include <QByteArray>
#include <QDateTime>
#include <QDebug>
#include <QSet>
#include <QVector>
#include <QTabWidget>
#include <QStackedWidget>
#include <QSize>
#include <QApplication>
#include <QDir>
#include <QListWidget>
#include <QListWidgetItem>
#include <QBrush>
#include <QColor>
#include <QHash>
#include <QQueue>
#include <QFont>

#include <cstring>

// 小端读取辅助
static inline quint16 dl16(const QByteArray &d, int o)
{
    if (o < 0 || o + 1 >= d.size())
        return 0;
    const unsigned char *b = reinterpret_cast<const unsigned char *>(d.constData());
    return quint16(b[o] | (b[o + 1] << 8));
}

static inline quint32 dl32(const QByteArray &d, int o)
{
    if (o < 0 || o + 3 >= d.size())
        return 0;
    const unsigned char *b = reinterpret_cast<const unsigned char *>(d.constData());
    return quint32(b[o]) | (quint32(b[o + 1]) << 8)
         | (quint32(b[o + 2]) << 16) | (quint32(b[o + 3]) << 24);
}

static QString machineName(quint16 m)
{
    switch (m) {
    case 0x014c: return "x86 (i386)";
    case 0x8664: return "x86-64 (AMD64)";
    case 0x01c4: return "ARM";
    case 0x01c0: return "ARM (Thumb)";
    case 0xaa64: return "ARM64";
    case 0x0200: return "IA64";
    case 0x01a2: return "SH3";
    case 0x5032: return "RISC-V 32";
    case 0x5064: return "RISC-V 64";
    case 0x5074: return "RISC-V 128";
    case 0xebc: return "EBC (UEFI)";
    case 0x00d0: return "MIPS";
    case 0x0166: return "MIPS WCE";
    case 0x0f00: return "PowerPC";
    case 0x01f0: return "PowerPC (LE)";
    case 0x01f1: return "PowerPC64";
    case 0x9041: return "M32R";
    default: return QString("未知 (0x%1)").arg(m, 4, 16, QLatin1Char('0'));
    }
}

static QStringList fileCharNames(quint16 c)
{
    QStringList l;
    if (c & 0x0001) l << "RELOCS_STRIPPED";
    if (c & 0x0002) l << "EXECUTABLE_IMAGE";
    if (c & 0x0004) l << "LINE_NUMS_STRIPPED";
    if (c & 0x0008) l << "LOCAL_SYMS_STRIPPED";
    if (c & 0x0010) l << "AGGRESSIVE_WS_TRIM(32位)";
    if (c & 0x0020) l << "LARGE_ADDRESS_AWARE";
    if (c & 0x0040) l << "16BIT";
    if (c & 0x0080) l << "BYTES_REVERSED_LO";
    if (c & 0x0100) l << "MACHINE_32BIT";
    if (c & 0x0200) l << "DEBUG_STRIPPED";
    if (c & 0x0400) l << "REMOVABLE_RUN_FROM_SWAP";
    if (c & 0x0800) l << "NET_RUN_FROM_SWAP";
    if (c & 0x1000) l << "SYSTEM";
    if (c & 0x2000) l << "DLL";
    if (c & 0x4000) l << "UP_SYSTEM_ONLY";
    if (c & 0x8000) l << "BYTES_REVERSED_HI";
    if (l.isEmpty()) l << "无";
    return l;
}

static QString subsystemName(quint16 s)
{
    switch (s) {
    case 0: return "未知";
    case 1: return "NATIVE";
    case 2: return "Windows GUI";
    case 3: return "Windows 控制台 (CUI)";
    case 5: return "OS2_CUI";
    case 7: return "POSIX_CUI";
    case 9: return "Windows CE GUI";
    case 10: return "EFI Application";
    case 11: return "EFI Boot Service Driver";
    case 12: return "EFI Runtime Driver";
    case 13: return "EFI ROM";
    case 14: return "XBOX";
    case 16: return "Windows Boot Application";
    case 17: return "Xbox Code Catalog";
    default: return QString("未知(%1)").arg(s);
    }
}

static QStringList dllCharNames(quint16 c)
{
    QStringList l;
    if (c & 0x0020) l << "HIGH_ENTROPY_VA(ASLR 高熵)";
    if (c & 0x0040) l << "DYNAMIC_BASE(ASLR)";
    if (c & 0x0080) l << "FORCE_INTEGRITY";
    if (c & 0x0100) l << "NX_COMPAT(DEP)";
    if (c & 0x0200) l << "NO_ISOLATION";
    if (c & 0x0400) l << "NO_SEH";
    if (c & 0x0800) l << "NO_BIND";
    if (c & 0x1000) l << "APPCONTAINER";
    if (c & 0x2000) l << "WDM_DRIVER";
    if (c & 0x4000) l << "GUARD_CF(控制流保护)";
    if (c & 0x8000) l << "TERMINAL_SERVER_AWARE";
    if (l.isEmpty()) l << "无";
    return l;
}

// 常见图片格式的尺寸识别（PNG/GIF/BMP/JPEG），失败返回无效 QSize
static QSize imageSize(const QByteArray &d)
{
    if (d.size() < 26)
        return QSize();
    // PNG: 8 字节签名 + 4 长度 + "IHDR"，宽高为大端 32 位 @16/20
    if (d.startsWith("\x89PNG\r\n\x1a\n")) {
        quint32 w = (quint32(uchar(d[16])) << 24) | (quint32(uchar(d[17])) << 16)
                  | (quint32(uchar(d[18])) << 8) | quint32(uchar(d[19]));
        quint32 h = (quint32(uchar(d[20])) << 24) | (quint32(uchar(d[21])) << 16)
                  | (quint32(uchar(d[22])) << 8) | quint32(uchar(d[23]));
        return QSize(int(w), int(h));
    }
    // GIF: "GIF87a"/"GIF89a"，宽高为小端 16 位 @6/8
    if (d.startsWith("GIF8")) {
        quint16 w = quint16(uchar(d[6])) | (quint16(uchar(d[7])) << 8);
        quint16 h = quint16(uchar(d[8])) | (quint16(uchar(d[9])) << 8);
        return QSize(int(w), int(h));
    }
    // BMP: 宽高为小端 32 位（带符号）@18/22
    if (d.startsWith("BM")) {
        qint32 w = qint32(uchar(d[18])) | (qint32(uchar(d[19])) << 8)
                 | (qint32(uchar(d[20])) << 16) | (qint32(uchar(d[21])) << 24);
        qint32 h = qint32(uchar(d[22])) | (qint32(uchar(d[23])) << 8)
                 | (qint32(uchar(d[24])) << 16) | (qint32(uchar(d[25])) << 24);
        if (w > 0 && h != 0)
            return QSize(int(w), int(qAbs(h)));
        return QSize();
    }
    // JPEG: 扫描 SOFn 标记获取尺寸
    if (d.startsWith("\xff\xd8")) {
        int i = 2;
        while (i + 9 < d.size()) {
            if (uchar(d[i]) != 0xFF) { ++i; continue; }
            const int marker = uchar(d[i + 1]);
            if (marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD7)) { i += 2; continue; }
            if (marker == 0xD9 || marker == 0xDA)  // EOI / SOS
                break;
            const int len = (uchar(d[i + 2]) << 8) | uchar(d[i + 3]);
            if (len < 2 || i + 2 + len > d.size())
                break;
            const bool isSof = marker >= 0xC0 && marker <= 0xCF
                               && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
            if (isSof && len >= 7) {
                const int h = (uchar(d[i + 5]) << 8) | uchar(d[i + 6]);
                const int w = (uchar(d[i + 7]) << 8) | uchar(d[i + 8]);
                return QSize(w, h);
            }
            i += 2 + len;
        }
        return QSize();
    }
    return QSize();
}

static const qint64 PE_READ_LIMIT = 128LL * 1024 * 1024;

SoftAnalyzeTab::SoftAnalyzeTab(QWidget *parent)
    : QWidget(parent)
{
    setAcceptDrops(true);

    m_stack = new QStackedWidget();

    // ---------- 第 0 页：居中拖放区 ----------
    auto *dropPage = new QWidget();
    auto *dropPageLay = new QVBoxLayout(dropPage);
    dropPageLay->setContentsMargins(24, 24, 24, 24);
    dropPageLay->addStretch();
    m_dropArea = new QLabel("把文件或文件夹拖到这里\n自动识别 源码 / 二进制 / 资源");
    m_dropArea->setAlignment(Qt::AlignCenter);
    m_dropArea->setMinimumSize(440, 220);
    m_dropArea->setAcceptDrops(false);
    m_dropArea->setStyleSheet(
        "QLabel{border:2px dashed #4a9eff;border-radius:14px;color:#a9c3dd;"
        "background:#151a21;font-size:15px;}");
    dropPageLay->addWidget(m_dropArea, 0, Qt::AlignCenter);
    dropPageLay->addStretch();
    m_stack->addWidget(dropPage);

    // ---------- 第 1 页：文件列表页（拖入文件夹时显示） ----------
    auto *listPage = new QWidget();
    auto *listLay = new QVBoxLayout(listPage);
    listLay->setContentsMargins(0, 0, 0, 0);

    auto *listTitle = new QLabel("已扫描到的文件（按类型分类），点击单个文件进行分析：");
    listTitle->setStyleSheet("color:#c9d1d9;padding:6px 10px;font-weight:bold;");
    listLay->addWidget(listTitle);

    m_fileList = new QListWidget();
    m_fileList->setStyleSheet(
        "QListWidget{background:#0d1117;color:#e0e0e0;border:none;"
        "font-family:'Consolas','Courier New';font-size:13px;}"
        "QListWidget::item{padding:6px 10px;border-bottom:1px solid #21262d;}"
        "QListWidget::item:hover{background:#161b22;}"
        "QListWidget::item:selected{background:#1f6feb;color:#ffffff;}");
    connect(m_fileList, &QListWidget::itemClicked,
            this, &SoftAnalyzeTab::onFileItemClicked);
    listLay->addWidget(m_fileList, 1);

    m_stack->addWidget(listPage);

    // ---------- 第 2 页：分析结果 ----------
    auto *resultPage = new QWidget();
    auto *resultLay = new QVBoxLayout(resultPage);
    resultLay->setContentsMargins(8, 8, 8, 8);

    // 返回列表按钮
    auto *backBar = new QHBoxLayout();
    auto *btnBack = new QPushButton("← 返回文件列表");
    btnBack->setStyleSheet(
        "QPushButton{background:#21262d;color:#c9d1d9;border:1px solid #30363d;"
        "border-radius:6px;padding:4px 12px;}"
        "QPushButton:hover{background:#30363d;}");
    connect(btnBack, &QPushButton::clicked, this, [this] {
        if (m_fileList->count() > 0)
            m_stack->setCurrentIndex(1);
        else
            m_stack->setCurrentIndex(0);
    });
    backBar->addWidget(btnBack);
    backBar->addStretch();
    resultLay->addLayout(backBar);

    m_exportBar = new QWidget();
    auto *expBar = new QHBoxLayout(m_exportBar);
    expBar->setContentsMargins(0, 0, 0, 0);
    auto *expCur = new QPushButton("导出当前函数流程");
    auto *expAll = new QPushButton("集体导出全部函数");
    auto *expInfo = new QLabel();
    expBar->addWidget(expCur);
    expBar->addWidget(expAll);
    expBar->addStretch();
    expBar->addWidget(expInfo);
    resultLay->addWidget(m_exportBar);
    connect(expCur, &QPushButton::clicked, this, [this, expInfo] {
        if (m_cfg->functionCount() <= 0) { expInfo->setText("尚未加载可执行文件"); return; }
        QString def = m_cfg->currentFunctionDesc();
        if (def.isEmpty()) def = "flow";
        QString path = QFileDialog::getSaveFileName(this, "导出当前函数流程", def + ".flow",
                                                    "流程文件 (*.flow);;文本文件 (*.txt);;所有文件 (*)");
        if (path.isEmpty()) return;
        if (m_cfg->exportCurrentFlow(path))
            expInfo->setText("已导出: " + path);
        else
            expInfo->setText("导出失败（未选择函数或没有反汇编结果）");
    });
    connect(expAll, &QPushButton::clicked, this, [this, expInfo] {
        if (m_cfg->functionCount() <= 0) { expInfo->setText("尚未加载可执行文件"); return; }
        QString dir = QFileDialog::getExistingDirectory(this, "选择导出目录（每个函数生成一个 .flow 文件）");
        if (dir.isEmpty()) return;
        QString err;
        int n = m_cfg->exportAllFlows(dir, &err);
        if (!err.isEmpty()) { expInfo->setText(err); return; }
        expInfo->setText(QString("已导出 %1 / %2 个函数到 %3")
                             .arg(n).arg(m_cfg->functionCount()).arg(dir));
    });

    m_output = new QTextEdit();
    m_output->setReadOnly(true);
    m_output->setAcceptDrops(false);
    m_output->setStyleSheet(
        "QTextEdit{background:#1e1e1e;color:#e0e0e0;"
        "font-family:'Consolas','Courier New';font-size:13px;}");

    m_cfg = new ControlFlowWidget();
    m_tabs = new QTabWidget();
    m_tabs->addTab(m_output, "文本分析");
    m_tabs->addTab(m_cfg, "控制流图");
    resultLay->addWidget(m_tabs, 1);

    m_progress = new QProgressBar();
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->setFormat("%p%  %v");
    m_progress->setVisible(false);
    resultLay->addWidget(m_progress);
    connect(m_cfg, &ControlFlowWidget::progress,
            this, [this](int p, const QString &/*stage*/) {
        m_progress->setValue(p);
        m_progress->setVisible(true);
        QApplication::processEvents();
        if (p >= 100) m_progress->setVisible(false);
    });

    m_stack->addWidget(resultPage);
    m_stack->setCurrentIndex(0);

    auto *rootLay = new QVBoxLayout(this);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->addWidget(m_stack);
}

SoftAnalyzeTab::~SoftAnalyzeTab()
{
}

void SoftAnalyzeTab::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void SoftAnalyzeTab::dropEvent(QDropEvent *event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.isEmpty())
        return;

    const QString path = urls.first().toLocalFile();
    if (path.isEmpty())
        return;

    const QFileInfo fi(path);
    if (fi.isDir()) {
        scanFolder(path);
        showFileListPage();
    } else {
        analyzeFile(path);
    }
    event->acceptProposedAction();
}

void SoftAnalyzeTab::analyzeFile(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.exists()) {
        m_output->setPlainText("文件不存在: " + path);
        showResultPage(false);
        return;
    }

    QString out;
    out += "文件名: " + fi.fileName() + "\n";
    out += "路径: " + fi.absoluteFilePath() + "\n";
    out += "大小: " + QString::number(fi.size()) + " 字节 (" +
            QString::number(fi.size() / 1024.0, 'f', 2) + " KB)\n";
    out += "修改时间: " + fi.lastModified().toString("yyyy-MM-dd HH:mm:ss") + "\n";
    out += "================================================\n";

    // 读头部判断类型
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        out += "无法打开文件。\n";
        file.close();
        m_output->setPlainText(out);
        showResultPage(false);
        return;
    }
    const QByteArray head = file.read(2048);
    file.close();

    // 判断是否 PE 可执行文件（含 DLL/驱动器/控制台应用）
    bool isPE = head.size() >= 64 && head.startsWith("MZ");
    if (isPE) {
        // e_lfanew 在 0x3C
        quint32 peOff = 0;
        const unsigned char *b = reinterpret_cast<const unsigned char *>(head.constData());
        peOff = b[0x3C] | (b[0x3D] << 8) | (b[0x3E] << 16) | (quint32(b[0x3F]) << 24);
        // 用 memcmp 精确比对 4 字节字符串 "PE\0\0"，避免 QByteArray 与含\0的 const char* 比较语义导致误判
        bool peSig = (peOff <= static_cast<quint32>(head.size()) - 4)
                     && ::memcmp(head.constData() + peOff, "PE\0\0", 4) == 0;
        if (peSig)
            out += "类型: 可执行文件 (PE/PE32/PE32+)\n";
        else
            isPE = false;
    }

    if (isPE)
        out += analyzePE(path);
    else
        out += analyzeGeneric(path, head);

    // PE 则渲染控制流图，非 PE 清空图形视图
    if (isPE)
        m_cfg->setFile(path);
    else
        m_cfg->clear();

    m_output->setPlainText(out);
    showResultPage(isPE);
}

// 切到结果页，并按文件类型决定显示哪些模块：
// - 可执行文件：显示导出工具条 + 文本分析 + 控制流图
// - 资源文件  ：隐藏导出工具条与控制流图，仅显示文本分析（文件架构）
void SoftAnalyzeTab::showResultPage(bool isPE)
{
    m_exportBar->setVisible(isPE);
    const int cfgIdx = m_tabs->indexOf(m_cfg);
    if (isPE) {
        if (cfgIdx < 0)
            m_tabs->addTab(m_cfg, "控制流图");
    } else {
        if (cfgIdx >= 0)
            m_tabs->removeTab(cfgIdx);
        m_tabs->setCurrentIndex(0);
    }
    m_stack->setCurrentIndex(1);
}

QString SoftAnalyzeTab::analyzeGeneric(const QString &path, const QByteArray &head)
{
    QString s;
    const QFileInfo fi(path);
    const QString ext = fi.suffix().toLower();

    s += "==================== 资源文件架构 (非可执行) ====================\n";

    // 常用文件魔数识别
    QString typeName;
    if (head.startsWith("\x89PNG\r\n\x1a\n"))
        typeName = "PNG 图片";
    else if (head.startsWith("\xff\xd8\xff"))
        typeName = "JPEG 图片";
    else if (head.startsWith("GIF8"))
        typeName = "GIF 图片";
    else if (head.startsWith("BM"))
        typeName = "BMP 图片";
    else if (head.size() >= 12 && head.startsWith("RIFF") && head.mid(8, 4) == "WEBP")
        typeName = "WebP 图片";
    else if (head.startsWith("%PDF"))
        typeName = "PDF 文档";
    else if (head.startsWith("PK\x03\x04"))
        typeName = "ZIP 压缩包 (可能为 apk/jar/docx/安装包)";
    else if (head.startsWith("Rar!")
            || head.startsWith("Rar\x1a\x07\x00"))
        typeName = "RAR 压缩包";
    else if (head.startsWith("7z\xbc\xaf\x27\x1c"))
        typeName = "7z 压缩包";
    else if (head.startsWith("MSCF"))
        typeName = "CAB 压缩包";
    else if (head.startsWith("<?xml"))
        typeName = "XML 文本";
    else {
        // 文本判断
        int count = 0;
        for (int i = 0; i < head.size() && i < 512; ++i) {
            unsigned char c = static_cast<unsigned char>(head.at(i));
            if ((c >= 0x20 && c < 0x7f) || c == '\n' || c == '\t' || c == '\r')
                ++count;
        }
        typeName = (count > 16) ? "文本/源码文件" : "二进制文件 (无法按魔数识别)";
    }
    s += "类型: " + typeName + "\n";
    s += "扩展名: " + (ext.isEmpty() ? QString("(无)") : ext) + "\n";

    // 图片尺寸（常见格式）
    const QSize img = imageSize(head);
    if (img.isValid())
        s += QString("图像尺寸: %1 x %2 像素\n").arg(img.width()).arg(img.height());

    // 十六进制预览
    s += "----------------------------------------\n";
    s += "文件头 (前 32 字节, 十六进制):\n";
    QString hex;
    for (int i = 0; i < head.size() && i < 32; ++i) {
        hex += QString("%1 ").arg(static_cast<unsigned char>(head.at(i)), 2, 16,
                                  QLatin1Char('0'));
    }
    s += hex.trimmed() + "\n";

    s += "----------------------------------------\n";
    s += "该文件为静态资源文件，无函数控制流图。\n";
    return s;
}

QString SoftAnalyzeTab::analyzePE(const QString &path)
{
    QString s;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        s += "无法打开文件。\n";
        return s;
    }

    // 读取足够数据：小于 128MB 全读入，否则截断前 128MB（头+导入/导出表通常足够）
    qint64 fileSize = file.size();
    qint64 toRead = qMin<qint64>(fileSize, PE_READ_LIMIT);
    QByteArray data = file.read(toRead);
    file.close();

    if (data.size() < 0x40) {
        s += "PE 头部数据不足。\n";
        return s;
    }
    const unsigned char *base = reinterpret_cast<const unsigned char *>(data.constData());
    Q_UNUSED(base);

    // ---------- DOS 头 ----------
    quint16 e_magic = dl16(data, 0);
    quint32 peOff = dl32(data, 0x3C);
    quint16 e_cblp = dl16(data, 0x02);
    quint16 e_cp = dl16(data, 0x04);
    quint16 e_crlc = dl16(data, 0x06);
    quint16 e_cparhdr = dl16(data, 0x08);
    quint16 e_minalloc = dl16(data, 0x0A);
    quint16 e_maxalloc = dl16(data, 0x0C);
    quint16 e_ss = dl16(data, 0x0E);
    quint16 e_sp = dl16(data, 0x10);

    s += "==================== DOS 头 (IMAGE_DOS_HEADER) ====================\n";
    s += QString("e_magic: 0x%1 (MZ)").arg(e_magic, 4, 16, QLatin1Char('0')).toUpper()
         + (e_magic == 0x5A4D ? "  ✓" : "  ✗") + "\n";
    s += QString("页内字节数 e_cblp: 0x%1 (%2)").arg(e_cblp, 4, 16, QLatin1Char('0')).arg(e_cblp)
         + QString("   页数 e_cp: %1").arg(e_cp) + "\n";
    s += QString("重定位项 e_crlc: %1  头大小 e_cparhdr: %2 节").arg(e_crlc).arg(e_cparhdr) + "\n";
    s += QString("最小分配 e_minalloc: 0x%1  最大分配 e_maxalloc: 0x%2")
             .arg(e_minalloc, 4, 16, QLatin1Char('0'))
             .arg(e_maxalloc, 4, 16, QLatin1Char('0')) + "\n";
    s += QString("初始 SS: 0x%1  SP: 0x%2   检查 MS-DOS 存根:")
             .arg(e_ss, 4, 16, QLatin1Char('0'))
             .arg(e_sp, 4, 16, QLatin1Char('0'));
    // 检查 DOS 存根是否常见字符串（腾讯/微软等，或标准"This program")
    QByteArray dosStub = data.mid(0x40, 64);
    bool hasStdStub = dosStub.contains("This program");
    s += QString(hasStdStub ? " 标准存根" : " 自定义存根") + "\n";
    s += QString("e_lfanew: 0x%1 (PE 头偏移)").arg(peOff, 8, 16, QLatin1Char('0')).toUpper() + "\n";

    // ---------- PE 签名 + COFF 头 ----------
    if (peOff + 0x18 + 0x70 > static_cast<quint32>(data.size())
        || peOff + 4 > static_cast<quint32>(data.size())
        || ::memcmp(data.constData() + peOff, "PE\0\0", 4) != 0) {
        s += "PE 签名无效或头超范围，中止详细分析。\n";
        return s;
    }
    quint16 machine = dl16(data, peOff + 4);
    quint16 nSections = dl16(data, peOff + 6);
    quint32 timeDate = dl32(data, peOff + 8);
    quint32 ptrSymbols = dl32(data, peOff + 12);
    quint32 numSymbols = dl32(data, peOff + 16);
    quint16 optSize = dl16(data, peOff + 20);
    quint16 characteristics = dl16(data, peOff + 22);

    s += "==================== 文件头 (IMAGE_FILE_HEADER) ====================\n";
    s += "机器: " + machineName(machine) + "\n";
    QDateTime dt = QDateTime::fromSecsSinceEpoch(qint64(timeDate));
    s += "时间戳(编译时间): " + dt.toString("yyyy-MM-dd HH:mm:ss") + " UTC\n";
    s += "符号表指针: 0x" + QString::number(ptrSymbols, 16) + "   符号数: " + QString::number(numSymbols) + "\n";
    s += "可选头大小: " + QString::number(optSize) + " 字节\n";
    s += "节区数: " + QString::number(nSections) + "\n";
    s += "特征值: 0x" + QString("%1").arg(characteristics, 4, 16, QLatin1Char('0')).toUpper()
           + " " + fileCharNames(characteristics).join(", ") + "\n";
    s += (characteristics & 0x2000) ? "性质: DLL\n" : "性质: EXE\n";

    // ---------- 可选头 ----------
    const int optOff = peOff + 0x18;
    quint16 magic = dl16(data, optOff);
    const bool pe32 = (magic == 0x10b);
    const bool pe32plus = (magic == 0x20b);
    if (!pe32 && !pe32plus) {
        s += "可选头魔数无效: 0x" + QString::number(magic, 16) + "\n";
        return s;
    }
    s += QString("==================== 可选头 (IMAGE_OPTIONAL_HEADER %1) ====================\n")
             .arg(pe32plus ? "PE32+" : "PE32");

    // 通用字段（PE32 与 PE32+ 前段布局一致）
    quint32 baseOfCode = dl32(data, optOff + 20);
    quint64 imageBase;
    quint32 baseOfData = 0;
    if (pe32plus) {
        imageBase = dl32(data, optOff + 24) | (quint64(dl32(data, optOff + 28)) << 32);
    } else {
        imageBase = dl32(data, optOff + 28);
        baseOfData = dl32(data, optOff + 24);
    }
    quint32 sectionAlign = dl32(data, optOff + 32);
    quint32 fileAlign = dl32(data, optOff + 36);
    quint16 osMajor = dl16(data, optOff + 40), osMinor = dl16(data, optOff + 42);
    quint16 imgMajor = dl16(data, optOff + 44), imgMinor = dl16(data, optOff + 46);
    quint16 subMajor = dl16(data, optOff + 48), subMinor = dl16(data, optOff + 50);
    quint32 sizeOfImage = dl32(data, optOff + 56);
    quint32 sizeOfHeaders = dl32(data, optOff + 60);
    quint32 checkSum = dl32(data, optOff + 64);
    quint16 subsystem = dl16(data, optOff + 68);
    quint16 dllChars = dl16(data, optOff + 70);
    int nDirs;
    if (pe32plus) {
        nDirs = dl32(data, optOff + 108);
    } else {
        nDirs = dl32(data, optOff + 92);
    }
    if (nDirs < 0 || nDirs > 40)
        nDirs = 16;

    s += QString("入口点 RVA (AddressOfEntryPoint): 0x%1")
             .arg(dl32(data, optOff + 16), 8, 16, QLatin1Char('0')).toUpper() + "\n";
    s += "代码段起始 RVA (BaseOfCode): 0x" + QString::number(baseOfCode, 16).toUpper() + "\n";
    if (pe32)
        s += "数据段起始 RVA (BaseOfData): 0x" + QString::number(baseOfData, 16).toUpper() + "\n";
    s += QString("镜像基址 (ImageBase): 0x%1").arg(imageBase, pe32plus ? 16 : 8, 16, QLatin1Char('0')).toUpper() + "\n";
    s += QString("节对齐: 0x%1   文件对齐: 0x%2").arg(sectionAlign, 8, 16, QLatin1Char('0'))
             .arg(fileAlign, 8, 16, QLatin1Char('0')).toUpper() + "\n";
    s += QString("系统版本: %1.%2   镜像版本: %3.%4   子系统版本: %5.%6")
             .arg(osMajor).arg(osMinor).arg(imgMajor).arg(imgMinor).arg(subMajor).arg(subMinor) + "\n";
    s += QString("镜像大小: 0x%1   头大小: 0x%2   Checksum: 0x%3")
             .arg(sizeOfImage, 8, 16, QLatin1Char('0'))
             .arg(sizeOfHeaders, 8, 16, QLatin1Char('0'))
             .arg(checkSum, 8, 16, QLatin1Char('0')) + "\n";
    s += "子系统: " + subsystemName(subsystem) + "\n";
    s += "DLL 特征: 0x" + QString("%1").arg(dllChars, 4, 16, QLatin1Char('0')).toUpper()
           + " " + dllCharNames(dllChars).join(", ") + "\n";
    s += "数据目录数量: " + QString::number(nDirs) + "\n";

    // ---------- 数据目录 ----------
    // 数据目录起始偏移：PE32 为 optOff+96，PE32+ 为 optOff+112
    const int ddOff = optOff + (pe32plus ? 112 : 96);
    s += "--------------------- 数据目录 (Data Directories) ---------------------\n";
    static const char *ddNames[] = {
        "导出表", "导入表", "资源", "异常", "证书", "重定位", "调试",
        "架构保留", "全局指针", "TLS", "加载配置", "绑定导入", "IAT",
        "延迟导入", "CLR(托管)"
    };
    for (int i = 0; i < nDirs; ++i) {
        quint32 rva = dl32(data, ddOff + i * 8);
        quint32 sz = dl32(data, ddOff + i * 8 + 4);
        if (rva == 0 && sz == 0)
            continue;
        QString nm = (i < 15) ? ddNames[i] : QString("#%1").arg(i);
        s += QString("  [%1] %2  RVA=0x%3  大小=0x%4")
                 .arg(i, 2, 10, QLatin1Char('0'))
                 .arg(nm, -10)
                 .arg(rva, 8, 16, QLatin1Char('0'))
                 .arg(sz, 8, 16, QLatin1Char('0')) + "\n";
    }

    // ---------- 节区表 ----------
    const int secTab = peOff + 0x18 + optSize;
    s += "--------------------- 节区表 (Section Headers) ---------------------\n";
    // 记录每个节区 {name, virtAddr, vsize, rawPos, rawSize}
    struct Sec { QString name; quint32 va = 0; quint32 vsz = 0; quint32 rawoff = 0; quint32 rawsz = 0; quint32 flags = 0; };
    QVector<Sec> secs;
    for (quint16 i = 0; i < nSections; ++i) {
        int off = secTab + i * 40;
        if (off + 40 > data.size())
            break;
        QByteArray nm(8, 0);
        for (int k = 0; k < 8; ++k)
            nm[k] = data.at(off + k);
        Sec sc;
        sc.name = QString::fromUtf8(nm).trimmed();
        sc.vsz  = dl32(data, off + 8);   // VirtualSize
        sc.va   = dl32(data, off + 12);  // VirtualAddress
        sc.rawsz = dl32(data, off + 16); // SizeOfRawData
        sc.rawoff = dl32(data, off + 20);// PointerToRawData
        sc.flags = dl32(data, off + 36); // Characteristics
        secs.append(sc);

        QStringList fl;
        if (sc.flags & 0x20000000) fl << "EXEC";
        if (sc.flags & 0x40000000) fl << "READ";
        if (sc.flags & 0x80000000) fl << "WRITE";
        if (sc.flags & 0x00000020) fl << "CODE";
        if (sc.flags & 0x00000040) fl << "IDATA";
        if (sc.flags & 0x00000080) fl << "UDATA";
        if (sc.flags & 0x10000000) fl << "SHARED";
        if (sc.flags & 0x02000000) fl << "DISCARDABLE";
        if (sc.flags & 0x04000000) fl << "NOT_CACHED";
        s += QString("  [%1] %2  VA=0x%3  虚拟大小=0x%4  原始偏移=0x%5  原始大小=0x%6  特征=%7")
                 .arg(i, 2, 10, QLatin1Char('0'))
                 .arg(sc.name, -10)
                 .arg(sc.va, 8, 16, QLatin1Char('0'))
                 .arg(sc.vsz, 8, 16, QLatin1Char('0'))
                 .arg(sc.rawoff, 8, 16, QLatin1Char('0'))
                 .arg(sc.rawsz, 8, 16, QLatin1Char('0'))
                 .arg(fl.join("+")) + "\n";
    }

    // RVA 转文件偏移
    auto rvaToOff = [&](quint32 rva) -> qint64 {
        for (const Sec &sc : secs) {
            if (rva >= sc.va && rva < sc.va + qMax<quint32>(sc.vsz, sc.rawsz))
                return qint64(sc.rawoff) + (rva - sc.va);
        }
        return -1;
    };

    // ---------- 导入表 (数据目录[1]) ----------
    quint32 impRva = dl32(data, ddOff + 8);
    quint32 impSize = dl32(data, ddOff + 12);
    s += "--------------------- 导入表 (Imports) ---------------------\n";
    if (impRva && impSize) {
        qint64 impOff = rvaToOff(impRva);
        if (impOff >= 0) {
            int idx = 0;
            for (; idx < 200; ++idx) {
                qint64 e = impOff + idx * 20;
                if (e + 20 > data.size()) break;
                quint32 oft = dl32(data, int(e));           // OriginalFirstThunk / ILT
                quint32 nameRva = dl32(data, int(e) + 12);  // Name
                quint32 ft = dl32(data, int(e) + 16);       // FirstThunk / IAT
                if (oft == 0 && nameRva == 0 && ft == 0)
                    break;
                qint64 nmOff = rvaToOff(nameRva);
                if (nmOff < 0)
                    continue;
                int n = int(nmOff);
                QByteArray nm;
                while (n < data.size() && data.at(n) != '\0' && nm.size() < 256)
                    nm.append(data.at(n++));
                s += QString("  ↓ %1").arg(QString::fromUtf8(nm)) + "\n";

                quint32 thunk = oft ? oft : ft;
                qint64 toe = rvaToOff(thunk);
                const int thunkStep = pe32plus ? 8 : 4;
                QVector<QString> fnames;
                quint64 hiBit = pe32plus ? quint64(0x8000000000000000ULL) : quint64(0x80000000ULL);
                int funcs = 0;
                while (funcs < 1000) {
                    qint64 to = toe + funcs * thunkStep;
                    if (to + thunkStep > data.size()) break;
                    quint64 val;
                    if (pe32plus)
                        val = quint64(dl32(data, int(to))) | (quint64(dl32(data, int(to) + 4)) << 32);
                    else
                        val = dl32(data, int(to));
                    if (val == 0) break;
                    if (val & hiBit) {
                        fnames << QString("Ordinal_%1").arg(val & 0xFFFF);
                    } else {
                        qint64 bo = rvaToOff(quint32(val));
                        if (bo >= 0 && bo + 2 < data.size()) {
                            int pn = int(bo) + 2;
                            QByteArray fn;
                            while (pn < data.size() && data.at(pn) != '\0' && fn.size() < 256)
                                fn.append(data.at(pn++));
                            if (!fn.isEmpty())
                                fnames << QString::fromUtf8(fn);
                        }
                    }
                    ++funcs;
                }
                if (!fnames.isEmpty()) {
                    for (int k = 0; k < qMin<int>(fnames.size(), 40); ++k)
                        s += "      · " + fnames.at(k) + "\n";
                    if (fnames.size() > 40)
                        s += QString("      … 共 %1 个函数").arg(fnames.size()) + "\n";
                } else {
                    s += "      (无法枚举函数名)\n";
                }
            }
            if (idx == 0)
                s += "  (无)\n";
        } else {
            s += "  导入表 RVA 无法映射到文件偏移\n";
        }
    } else {
        s += "  (无导入表)\n";
    }

    // ---------- 导出表 (数据目录[0]) ----------
    quint32 expRva = dl32(data, ddOff + 0);
    quint32 expSize = dl32(data, ddOff + 4);
    s += "--------------------- 导出表 (Exports) ---------------------\n";
    if (expRva && expSize) {
        qint64 expOff = rvaToOff(expRva);
        if (expOff >= 0 && expOff + 40 <= data.size()) {
            quint32 numFuncs = dl32(data, int(expOff) + 20);
            quint32 numNames = dl32(data, int(expOff) + 24);
            quint32 nameRva = dl32(data, int(expOff) + 32);    // AddressOfNames
            quint32 ordRva = dl32(data, int(expOff) + 36);     // AddressOfNameOrdinals
            quint32 baseOrd = dl32(data, int(expOff) + 16);    // Base
            s += QString("  导出函数总数: %1   名称数: %2   起始序号 Base: %3\n")
                     .arg(numFuncs).arg(numNames).arg(baseOrd);

            // 枚举名称 → 序号 → 函数地址
            qint64 nmArr = rvaToOff(nameRva);
            qint64 ordArr = rvaToOff(ordRva);
            quint32 shown = 0;
            if (nmArr >= 0 && ordArr >= 0) {
                int maxNames = qMin<quint32>(numNames, 4000);
                for (int i = 0; i < maxNames; ++i) {
                    qint64 pn = nmArr + i * 4;
                    qint64 po = ordArr + i * 2;
                    if (pn + 4 > data.size() || po + 2 > data.size()) break;
                    quint32 namePtr = dl32(data, int(pn));
                    quint16 ord = dl16(data, int(po));
                    qint64 no = rvaToOff(namePtr);
                    if (no < 0) continue;
                    int k = int(no);
                    QByteArray fn;
                    while (k < data.size() && data.at(k) != '\0' && fn.size() < 300)
                        fn.append(data.at(k++));
                    if (!fn.isEmpty()) {
                        if (shown < 60)
                            s += QString("      · [%1] %2").arg(baseOrd + ord).arg(QString::fromUtf8(fn)) + "\n";
                        ++shown;
                    }
                }
                if (shown > 60)
                    s += QString("      … 共显示 %1/%2 个命名导出").arg(60).arg(shown) + "\n";
                if (shown == 0)
                    s += "      (无法枚举导出名称)\n";
            } else {
                s += "      (导出名称表无法映射到文件偏移)\n";
            }
        } else {
            s += "  导出表 RVA 无法映射到文件偏移\n";
        }
    } else {
        s += "  (无导出表，通常为 EXE)\n";
    }

    // ---------- 壳 / 保护 / 托管检测 ----------
    s += "--------------------- 壳 / 加壳 / 托管检测 ---------------------\n";
    QStringList secNamesLower;
    for (const Sec &sc : secs)
        secNamesLower << sc.name.toLower();
    QString joinedSecs = secNamesLower.join("|");

    bool isManaged = dl32(data, ddOff + 14 * 8) != 0; // CLR 数据目录[14]
    QString packing;
    QStringList packers;
    struct PackerRule { const char *key; const char *label; };
    static const PackerRule rules[] = {
        {"upx", "UPX"}, {".vmp", "VMProtect"}, {"vmp0", "VMProtect"}, {"vmp1", "VMProtect"}, {"vmp2", "VMProtect"},
        {".themida", "Themida"}, {"winlicense", "Themida/WinLicense"},
        {".aspack", "ASPack"}, {".pedit", "PECompact"},
        {".nsp", "NSPack"}, {"aspack", "ASPack"},
        {".petite", "Petite"}, {".enigma", "Enigma Protector"},
        {".rlpack", "RLPack"}, {".rlc", "RLPack"},
        {".morphine", "Morphine"},
        {".mpress", "MPRESS"}, {".sfx", "Nullsoft SFX"},
        {".pespin", "PESpin"}, {".mew", "MEW"}, {".winshell", "WinShell"},
        {".y0da", "Y0da Cryptor"}, {".taz", "Tazzer"}, {".sdmp", "SDProtector"},
        {".ete", "ExeShield"}, {".fsg", "FSG"}, {".kkrunchy", "kkrunchy"},
        {".upx0", "UPX"}, {".upx1", "UPX"},
    };
    for (const PackerRule &r : rules) {
        if (joinedSecs.contains(QString::fromLatin1(r.key))) {
            packers << QString::fromLatin1(r.label);
        }
    }
    if (!packers.isEmpty()) {
        QSet<QString> uniq;
        QStringList dedup;
        for (const QString &p : packers)
            if (!uniq.contains(p)) { uniq.insert(p); dedup << p; }
        packing = "检测到壳: " + dedup.join(", ");
    }

    // 启发式辅助
    int execWriteSecs = 0;   // 可读可写可执行（RWX）可疑
    int abnormalCount = 0;
    bool hasCodeSec = false;
    for (const Sec &sc : secs) {
        bool r = sc.flags & 0x40000000, w = sc.flags & 0x80000000, x = sc.flags & 0x20000000;
        if (r && w && x) ++execWriteSecs;
        if (x) hasCodeSec = true;
        if (sc.vsz > sc.rawsz + 100000) ++abnormalCount; // 虚拟远大于原始
    }
    if (packing.isEmpty()) {
        QStringList hints;
        if (isManaged)
            hints << "托管程序(.NET), 非壳";
        if (execWriteSecs >= 2)
            hints << QString("有 %1 个 RVWX 节区(可疑)").arg(execWriteSecs);
        if (abnormalCount >= 2)
            hints << "多个节区虚拟大小远超原始数据(典型加壳膨胀)";
        if (secs.size() == 2 && hasCodeSec)
            hints << "节区过少(可能被壳合并)";
        packing = hints.isEmpty() ? "未检测到明显壳标记" : "弱启发式: " + hints.join("; ");
    } else {
        // 附加辅助信息
        if (execWriteSecs)
            packing += QString("；另有 %1 个 RWX 节").arg(execWriteSecs);
    }
    s += "  · " + packing + "\n";
    s += "  · " + QString(isManaged ? "带 CLR 头 → .NET 托管程序，大概率无壳"
                                  : "非托管，通常为目标码保护") + "\n";
    if (!secs.isEmpty()) {
        int wx = 0;
        for (const Sec &sc : secs)
            if ((sc.flags & 0x20000000) && (sc.flags & 0x80000000))
                ++wx;
        s += "  · " + QString("WX 节数: %1").arg(wx) + "\n";
    }

    return s;
}

SoftAnalyzeTab::Category SoftAnalyzeTab::classifyFile(const QString &path)
{
    static const QSet<QString> srcExts = {
        "c","cpp","cc","cxx","h","hpp","hxx","cs","java","kt","go","rs",
        "py","js","ts","tsx","jsx","rb","php","swift","m","mm","scala",
        "sh","bash","zsh","ps1","bat","cmd","asm","s","S","sql","html",
        "htm","css","scss","less","vue","jsx","tsx"
    };
    static const QSet<QString> binExts = {
        "exe","dll","sys","so","dylib","bin","ocx","scr","com"
    };

    const QFileInfo fi(path);
    const QString ext = fi.suffix().toLower();

    if (srcExts.contains(ext))
        return CatSource;
    if (binExts.contains(ext))
        return CatBinary;

    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray head = f.read(64);
        f.close();
        if (head.startsWith("MZ"))
            return CatBinary;
    }

    if (ext.isEmpty())
        return CatResource;
    return CatResource;
}

void SoftAnalyzeTab::scanFolder(const QString &root)
{
    m_allFiles.clear();
    QDir dir(root);
    if (!dir.exists()) return;

    QQueue<QString> queue;
    queue.enqueue(root);
    const int maxDepth = 8;
    QHash<QString, int> depthMap;
    depthMap[root] = 0;

    while (!queue.isEmpty()) {
        QString current = queue.dequeue();
        QDir d(current);
        int depth = depthMap.value(current, 0);
        if (depth > maxDepth) continue;

        QFileInfoList infos = d.entryInfoList(
            QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
        for (const QFileInfo &info : infos) {
            if (info.isDir()) {
                queue.enqueue(info.absoluteFilePath());
                depthMap[info.absoluteFilePath()] = depth + 1;
            } else if (info.isFile() && info.size() > 0) {
                m_allFiles << info.absoluteFilePath();
            }
        }
        QApplication::processEvents();
    }

    m_allFiles.sort(Qt::CaseInsensitive);
}

void SoftAnalyzeTab::showFileListPage()
{
    m_fileList->clear();

    QStringList sources, binaries, resources;
    for (const QString &p : m_allFiles) {
        switch (classifyFile(p)) {
        case CatSource:   sources   << p; break;
        case CatBinary:   binaries   << p; break;
        case CatResource: resources << p; break;
        }
    }

    auto makeHeader = [](const QString &title, int count, const QString &color) {
        auto *item = new QListWidgetItem(QString("── %1 (%2) ──").arg(title).arg(count));
        item->setFlags(item->flags() & ~Qt::ItemIsSelectable);
        item->setForeground(QBrush(QColor(color)));
        item->setBackground(QBrush(QColor("#161b22")));
        QFont f = item->font();
        f.setBold(true);
        item->setFont(f);
        return item;
    };

    m_fileList->addItem(makeHeader("静态分析 · 源码文件", sources.size(), "#d2a8ff"));
    for (const QString &p : sources) {
        auto *item = new QListWidgetItem("  " + p);
        item->setData(Qt::UserRole, p);
        item->setForeground(QBrush(QColor("#a5d6ff")));
        m_fileList->addItem(item);
    }

    m_fileList->addItem(makeHeader("动态分析 · 可执行文件", binaries.size(), "#ffa657"));
    for (const QString &p : binaries) {
        auto *item = new QListWidgetItem("  " + p);
        item->setData(Qt::UserRole, p);
        item->setForeground(QBrush(QColor("#ffa657")));
        m_fileList->addItem(item);
    }

    m_fileList->addItem(makeHeader("资源文件", resources.size(), "#8b949e"));
    for (const QString &p : resources) {
        auto *item = new QListWidgetItem("  " + p);
        item->setData(Qt::UserRole, p);
        item->setForeground(QBrush(QColor("#8b949e")));
        m_fileList->addItem(item);
    }

    m_stack->setCurrentIndex(1);
}

void SoftAnalyzeTab::onFileItemClicked(QListWidgetItem *item)
{
    if (!item) return;
    const QString path = item->data(Qt::UserRole).toString();
    if (path.isEmpty()) return;
    analyzeFile(path);
}