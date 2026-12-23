#ifndef PDFPARSER_H
#define PDFPARSER_H

#include <QString>

// 独立的 PDF 解析模块：从 PDF 字节流中提取元信息与正文文本。
// 不依赖 QtPdf，纯 C++/QtCore 实现，便于单独复用与测试。
namespace PdfParser {

struct Info {
    QString title;
    QString author;
    QString creator;
    QString producer;
    QString creationDate;
    int pageCount = 0;
    bool encrypted = false;
};

// 解析 PDF 文件，成功返回 true；失败把原因写入 *err（可为空）。
bool parse(const QString &path, Info *info, QString *err = nullptr);

// 仅提取正文纯文本，失败返回空串并把原因写入 *err（可为空）。
QString extractText(const QString &path, QString *err = nullptr);

} // namespace PdfParser

#endif // PDFPARSER_H