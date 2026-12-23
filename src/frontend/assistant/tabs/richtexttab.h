#ifndef RICHTEXTTAB_H
#define RICHTEXTTAB_H

#include <QWidget>
#include <QTextEdit>
#include <QLabel>

class QComboBox;

class RichTextTab : public QWidget
{
    Q_OBJECT

public:
    explicit RichTextTab(QWidget *parent = nullptr);

private:
    void mergeFormat(const QTextCharFormat &fmt);
    void alignText(Qt::Alignment a);
    void updateWidgets();

    QTextEdit *m_editor = nullptr;
    QComboBox *m_fontBox = nullptr;
    QComboBox *m_sizeBox = nullptr;
    QComboBox *m_colorBox = nullptr;
    QLabel *m_status = nullptr;
};

#endif // RICHTEXTTAB_H