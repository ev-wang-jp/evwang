#ifndef MDTOOLTAB_H
#define MDTOOLTAB_H

#include <QWidget>

class QPlainTextEdit;
class QTextBrowser;

// Markdown 编辑器 + 实时预览
class MdToolTab : public QWidget
{
    Q_OBJECT
public:
    explicit MdToolTab(QWidget *parent = nullptr);
private slots:
    void updatePreview();
private:
    QPlainTextEdit *m_edit = nullptr;
    QTextBrowser *m_view = nullptr;
};

#endif