#include "pdfparser.h"

#include <QFile>
#include <QByteArray>
#include <QRegularExpression>
#include <QStringConverter>
#include <QStringDecoder>
#include <QHash>
#include <QList>

#include <cctype>
#include <cstring>
#include <functional>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace PdfParser {

static QByteArray readAll(const QString &path, QString *err)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (err)
            *err = QStringLiteral("无法打开文件: ") + path;
        return {};
    }
    return f.readAll();
}

// 括号字符串中的转义序列还原为原始字节（尚未做字符集解码）
static QByteArray unescapeLiteral(const QByteArray &inner)
{
    QByteArray out;
    out.reserve(inner.size());
    const char *p = inner.constData();
    const char *end = p + inner.size();
    while (p < end) {
        char c = *p++;
        if (c != '\\') {
            out += c;
            continue;
        }
        if (p >= end)
            break;
        char e = *p++;
        switch (e) {
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case '(': out += '('; break;
        case ')': out += ')'; break;
        case '\\': out += '\\'; break;
        case '\r': if (p < end && *p == '\n') ++p; break;   // 行续接
        case '\n': break;                                    // 行续接
        default:
            if (e >= '0' && e <= '7') {                      // 八进制转义 \ddd
                int val = e - '0';
                int n = 1;
                while (n < 3 && p < end && *p >= '0' && *p <= '7') {
                    val = val * 8 + (*p - '0');
                    ++p;
                    ++n;
                }
                out += char((uchar)val);
            } else {
                out += e;
            }
        }
    }
    return out;
}

// 字节流 -> Unicode 文本：依次探测 BOM / UTF-8 / GB18030(兼容 GBK、GB2312)，最后回退 Latin-1。
// 解决中文 PDF 采用 UTF-8、GBK 或 GB2312 编码时出现乱码的问题。
static QString decodeBytesToText(const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return {};

    // UTF-16 BOM
    if (bytes.size() >= 2) {
        const uchar b0 = (uchar)bytes.at(0);
        const uchar b1 = (uchar)bytes.at(1);
        if (b0 == 0xFE && b1 == 0xFF) {          // UTF-16 BE
            QString s;
            s.reserve(bytes.size() / 2);
            for (int i = 2; i + 1 < bytes.size(); i += 2)
                s += QChar(ushort(((uchar)bytes.at(i) << 8) | (uchar)bytes.at(i + 1)));
            return s;
        }
        if (b0 == 0xFF && b1 == 0xFE) {          // UTF-16 LE
            QString s;
            s.reserve(bytes.size() / 2);
            for (int i = 2; i + 1 < bytes.size(); i += 2)
                s += QChar(ushort(((uchar)bytes.at(i + 1) << 8) | (uchar)bytes.at(i)));
            return s;
        }
    }

    // UTF-8 严格校验（含非法序列即判定失败）
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString u = utf8.decode(bytes);
    if (!utf8.hasError())
        return u;

    // 中文常见编码：GB18030 为 GBK/GB2312 的超集，优先尝试
    if (auto gbEnc = QStringConverter::encodingForName("GB18030")) {
        QStringDecoder gb(*gbEnc);
        QString g = gb.decode(bytes);
        if (!gb.hasError())
            return g;
    }

    // 无 ICU 时 QStringDecoder 不支持 GBK，退回 Windows 原生 GBK(936) 严格解码
#ifdef Q_OS_WIN
    {
        const int wlen = MultiByteToWideChar(936, MB_ERR_INVALID_CHARS,
                                             bytes.constData(), int(bytes.size()), nullptr, 0);
        if (wlen > 0) {
            QString gb(wlen, QChar(0));
            const int n = MultiByteToWideChar(936, MB_ERR_INVALID_CHARS,
                                              bytes.constData(), int(bytes.size()),
                                              reinterpret_cast<wchar_t *>(gb.data()), wlen);
            if (n > 0) {
                gb.truncate(n);
                return gb;
            }
        }
    }
#endif

    // 兜底：按单字节 Latin-1 保真还原
    return QString::fromLatin1(bytes);
}

// 解析括号字符串中的转义（原始字节 -> Unicode 文本）
static QString decodeLiteral(const QByteArray &inner)
{
    return decodeBytesToText(unescapeLiteral(inner));
}

// 从 p 指向 '(' 处解析一个括号字符串，返回内部原始字节并推进 p 到 ')' 之后
static QByteArray scanLiteral(const char *&p, const char *end)
{
    if (p >= end || *p != '(')
        return {};
    ++p;
    QByteArray inner;
    int depth = 1;
    while (p < end && depth > 0) {
        char c = *p++;
        if (c == '\\') {
            inner += c;
            if (p < end)
                inner += *p++;
            continue;
        }
        if (c == '(') {
            ++depth;
            inner += c;
        } else if (c == ')') {
            --depth;
            if (depth > 0)
                inner += c;
        } else {
            inner += c;
        }
    }
    return inner;
}

// 从 p 指向 '<' 处解析一个十六进制字符串，返回字节并推进 p 到 '>' 之后
static QByteArray scanHex(const char *&p, const char *end)
{
    if (p >= end || *p != '<')
        return {};
    ++p;
    auto hexVal = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
    };
    QByteArray bytes;
    while (p < end && *p != '>') {
        char c = *p++;
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
            continue;
        int hi = hexVal(c);
        if (hi < 0)
            continue;
        if (p < end) {
            int lo = hexVal(*p);
            if (lo >= 0) {
                ++p;
                bytes += char((hi << 4) | lo);
            } else {
                bytes += char(hi << 4);
            }
        } else {
            bytes += char(hi << 4);
        }
    }
    if (p < end && *p == '>')
        ++p;
    return bytes;
}

// 十六进制文本：优先按 2 字节 CID 查 /ToUnicode 表，其次 UTF-16BE，最后走多编码探测
static QString decodeHexText(const QByteArray &bytes, const QHash<ushort, ushort> &cmap)
{
    if (bytes.isEmpty())
        return {};

    // 存在 /ToUnicode 表时，按 2 字节 CID 查表（Identity-H 中文字体）
    if (!cmap.isEmpty() && bytes.size() % 2 == 0) {
        QString s;
        s.reserve(bytes.size() / 2);
        bool allMapped = true;
        for (int i = 0; i + 1 < bytes.size(); i += 2) {
            const ushort cid = ushort(((uchar)bytes.at(i) << 8) | (uchar)bytes.at(i + 1));
            const auto it = cmap.constFind(cid);
            if (it == cmap.constEnd()) {
                allMapped = false;
                break;
            }
            s += QChar(it.value());
        }
        if (allMapped)
            return s;
    }

    bool utf16 = (bytes.size() >= 2 && bytes.size() % 2 == 0);
    if (utf16) {
        for (int i = 0; i < bytes.size(); i += 2) {
            if (bytes.at(i) != 0) {   // 偶数下标是高位字节
                utf16 = false;
                break;
            }
        }
    }
    if (utf16) {
        QString s;
        s.reserve(bytes.size() / 2);
        for (int i = 0; i + 1 < bytes.size(); i += 2)
            s += QChar(ushort(((uchar)bytes.at(i) << 8) | (uchar)bytes.at(i + 1)));
        return s;
    }
    return decodeBytesToText(bytes);
}

// 解压 FlateDecode（zlib 格式）流；失败返回空
static QByteArray inflateStream(const QByteArray &zlibData)
{
    // qUncompress 期望 [4 字节大端未压缩长度][zlib 数据]；长度错误时会自动扩容，
    // 这里补 4 个零字节占位即可解压标准 zlib 流。
    QByteArray wrapped;
    wrapped.reserve(zlibData.size() + 4);
    wrapped.append('\0');
    wrapped.append('\0');
    wrapped.append('\0');
    wrapped.append('\0');
    wrapped.append(zlibData);
    return qUncompress(wrapped);
}

// ---------- /ToUnicode CMap 解析 ----------
// 解析 <hex> 令牌，返回整数值并推进 p 到 '>' 之后；失败返回 -1
static int parseHexToken(const char *&p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
        ++p;
    if (p >= end || *p != '<')
        return -1;
    ++p;
    int v = 0;
    while (p < end && *p != '>') {
        char c = *p++;
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else continue;
        v = (v << 4) | d;
    }
    if (p < end && *p == '>')
        ++p;
    return v;
}

// bfchar 区：<src> <dst>
static void parseBfchar(const char *p, const char *end, QHash<ushort, ushort> &map)
{
    while (p < end) {
        int src = parseHexToken(p, end);
        if (src < 0) { ++p; continue; }
        int dst = parseHexToken(p, end);
        if (dst < 0)
            break;
        if (src <= 0xFFFF && dst <= 0xFFFF)
            map.insert(ushort(src), ushort(dst));
    }
}

// bfrange 区：<srcStart> <srcEnd> <dstStart> 或 [<d1> <d2> ...]
static void parseBfrange(const char *p, const char *end, QHash<ushort, ushort> &map)
{
    while (p < end) {
        int s1 = parseHexToken(p, end);
        if (s1 < 0) { ++p; continue; }
        int s2 = parseHexToken(p, end);
        if (s2 < 0)
            break;
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
            ++p;
        if (p < end && *p == '[') {
            ++p;
            QList<int> dsts;
            while (p < end && *p != ']') {
                int d = parseHexToken(p, end);
                if (d < 0) { ++p; continue; }
                dsts.append(d);
            }
            if (p < end) ++p;   // 跳过 ']'
            const int cnt = qMin(int(dsts.size()), s2 - s1 + 1);
            for (int i = 0; i < cnt; ++i)
                if (s1 + i <= 0xFFFF && dsts.at(i) <= 0xFFFF)
                    map.insert(ushort(s1 + i), ushort(dsts.at(i)));
        } else {
            int d1 = parseHexToken(p, end);
            if (d1 < 0)
                break;
            const int cnt = s2 - s1 + 1;
            for (int i = 0; i < cnt; ++i)
                if (s1 + i <= 0xFFFF && d1 + i <= 0xFFFF)
                    map.insert(ushort(s1 + i), ushort(d1 + i));
        }
    }
}

// 遍历每个 stream 对象，回调 (字典片段, 解压后的数据)；返回 false 提前停止
static void forEachStream(const QByteArray &raw,
                          const std::function<bool(const QByteArray &, const QByteArray &)> &fn)
{
    int pos = 0;
    while (true) {
        int s = -1;
        for (int k = pos; k + 6 < raw.size(); ++k) {
            if (raw.mid(k, 6) != "stream")
                continue;
            const char c = raw[k + 6];
            if (c != '\r' && c != '\n' && c != ' ')
                continue;
            if (k > 0 && std::isalpha((uchar)raw[k - 1]))
                continue;
            s = k;
            break;
        }
        if (s < 0)
            break;
        int dataStart = s + 6;
        if (dataStart < raw.size() && raw[dataStart] == '\r')
            ++dataStart;
        if (dataStart < raw.size() && raw[dataStart] == '\n')
            ++dataStart;
        const int e = raw.indexOf("endstream", dataStart);
        if (e < 0)
            break;

        const int dictStart = qMax(0, s - 512);
        const QByteArray dict = raw.mid(dictStart, s - dictStart);

        // 跳过图像 / 内嵌字体程序等非文本流，避免无谓解压与误提取
        if (dict.contains("/Image") || dict.contains("/FontFile")) {
            pos = e + 9;
            continue;
        }

        QByteArray data = raw.mid(dataStart, e - dataStart);
        if (dict.contains("FlateDecode")) {
            const QByteArray dec = inflateStream(data);
            if (!dec.isEmpty())
                data = dec;
        }
        if (!fn(dict, data))
            break;
        pos = e + 9;
    }
}

// 合并所有 /ToUnicode CMap 的 bfchar/bfrange 映射为全局 CID->Unicode 表
static QHash<ushort, ushort> collectToUnicodeMap(const QByteArray &raw)
{
    QHash<ushort, ushort> map;
    forEachStream(raw, [&map](const QByteArray &, const QByteArray &data) {
        if (data.contains("begincmap") || data.contains("beginbfchar") ||
            data.contains("beginbfrange")) {
            int p = 0;
            while ((p = data.indexOf("beginbfchar", p)) >= 0) {
                const int e = data.indexOf("endbfchar", p);
                if (e < 0) break;
                parseBfchar(data.constData() + p + 11, data.constData() + e, map);
                p = e + 9;
            }
            p = 0;
            while ((p = data.indexOf("beginbfrange", p)) >= 0) {
                const int e = data.indexOf("endbfrange", p);
                if (e < 0) break;
                parseBfrange(data.constData() + p + 12, data.constData() + e, map);
                p = e + 11;
            }
        }
        return true;
    });
    return map;
}

// 从内容流中提取 BT ... ET 区间内的文本字符串
static QString extractContentText(const QByteArray &content, const QHash<ushort, ushort> &cmap)
{
    QString out;
    int pos = 0;
    while (true) {
        int bt = content.indexOf("BT", pos);
        if (bt < 0)
            break;
        int et = content.indexOf("ET", bt + 2);
        if (et < 0)
            break;
        const char *p = content.constData() + bt;
        const char *end = content.constData() + et;
        while (p < end) {
            if (*p == '(') {
                QByteArray inner = scanLiteral(p, end);
                out += decodeLiteral(inner);
            } else if (*p == '<' && (p + 1 < end && p[1] != '<')) {
                QByteArray bytes = scanHex(p, end);
                out += decodeHexText(bytes, cmap);
            } else {
                ++p;
            }
        }
        out += QLatin1Char('\n');
        pos = et + 2;
    }
    return out;
}

// 查找形如 /Key (... ) 或 /Key <hex> 的元信息字符串
static QString metaString(const QByteArray &raw, const char *key)
{
    int i = raw.indexOf(key);
    const int keyLen = int(std::strlen(key));
    while (i >= 0) {
        int j = i + keyLen;
        while (j < raw.size() &&
               (raw[j] == ' ' || raw[j] == '\t' || raw[j] == '\r' || raw[j] == '\n'))
            ++j;
        if (j < raw.size() && raw[j] == '(') {
            const char *p = raw.constData() + j;
            return decodeLiteral(scanLiteral(p, raw.constData() + raw.size()));
        }
        if (j + 1 < raw.size() && raw[j] == '<' && raw[j + 1] != '<') {
            const char *p = raw.constData() + j;
            return decodeHexText(scanHex(p, raw.constData() + raw.size()), {});
        }
        i = raw.indexOf(key, i + 1);
    }
    return {};
}

static int pageCount(const QByteArray &raw)
{
    int count = 0;
    // 统计 "/Type /Page"（排除 "/Pages"）
    int i = 0;
    while ((i = raw.indexOf("/Type", i)) >= 0) {
        int j = i + 5;
        while (j < raw.size() && std::isspace((uchar)raw[j]))
            ++j;
        if (raw.mid(j, 5) == "/Page" &&
            !(j + 5 < raw.size() && raw[j + 5] == 's')) {
            ++count;
        }
        i += 5;
    }
    // 也读取 /Count 的最大值（Page 树根节点的 /Count 为总页数）
    QRegularExpression re("/Count\\s+(\\d+)");
    auto it = re.globalMatch(QString::fromLatin1(raw));
    int maxCount = 0;
    while (it.hasNext()) {
        auto m = it.next();
        maxCount = qMax(maxCount, m.captured(1).toInt());
    }
    return qMax(count, maxCount);
}

bool parse(const QString &path, Info *info, QString *err)
{
    const QByteArray raw = readAll(path, err);
    if (raw.isEmpty()) {
        if (err && err->isEmpty())
            *err = QStringLiteral("文件为空");
        return false;
    }
    if (!raw.startsWith("%PDF")) {
        if (err)
            *err = QStringLiteral("不是有效的 PDF 文件（缺少 %PDF 头）");
        return false;
    }
    if (info) {
        info->encrypted = raw.contains("/Encrypt");
        info->title = metaString(raw, "/Title");
        info->author = metaString(raw, "/Author");
        info->creator = metaString(raw, "/Creator");
        info->producer = metaString(raw, "/Producer");
        info->creationDate = metaString(raw, "/CreationDate");
        info->pageCount = pageCount(raw);
    }
    return true;
}

QString extractText(const QString &path, QString *err)
{
    const QByteArray raw = readAll(path, err);
    if (!raw.startsWith("%PDF")) {
        if (err && err->isEmpty())
            *err = QStringLiteral("不是有效的 PDF 文件");
        return {};
    }

    // 第一遍：收集 /ToUnicode CMap，供 Identity-H 中文字体按 CID 还原 Unicode
    const QHash<ushort, ushort> cmap = collectToUnicodeMap(raw);

    // 第二遍：逐流提取文本
    QString out;
    forEachStream(raw, [&out, &cmap](const QByteArray &, const QByteArray &data) {
        out += extractContentText(data, cmap);
        return true;
    });
    return out.trimmed();
}

} // namespace PdfParser