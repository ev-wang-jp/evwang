#ifndef PDFTAB_H
#define PDFTAB_H

#include <QWidget>

class QLineEdit;
class QLabel;
class QTextEdit;

// PDF 文件解析：打开 PDF，调用独立的 PdfParser 模块提取元信息与正文文本。
class PdfTab : public QWidget
{
    Q_OBJECT
public:
    explicit PdfTab(QWidget *parent = nullptr);

private slots:
    void openFile();

private:
    QLineEdit *m_path = nullptr;
    QLabel *m_meta = nullptr;
    QTextEdit *m_text = nullptr;
};

#endif // PDFTAB_H