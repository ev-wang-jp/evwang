#ifndef HEXEDITORTAB_H
#define HEXEDITORTAB_H

#include <QWidget>
#include <QByteArray>
#include <QAbstractScrollArea>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

class QPaintEvent;
class QMouseEvent;
class QResizeEvent;
class QEvent;
class QKeyEvent;
class QComboBox;

// 虚拟化十六进制视图：只绘制当前可见区域，可流畅浏览大文件
class HexWidget : public QAbstractScrollArea
{
    Q_OBJECT

public:
    explicit HexWidget(QWidget *parent = nullptr);

    void setData(const QByteArray &data);
    QByteArray data() const { return m_data; }
    void editByte(qint64 idx, unsigned char value);
    void setSelected(qint64 idx);

    // 选区
    void setSelection(qint64 start, qint64 end);
    QByteArray selectionBytes() const;
    bool hasSelection() const { return m_selStart >= 0 && m_selEnd > m_selStart; }
    qint64 selStart() const { return m_selStart; }
    qint64 selEnd() const { return m_selEnd; }

    // 定位 / 显示配置
    void gotoAddress(qint64 idx);
    void setBytesPerLine(int n);
    QString addressOf(qint64 idx) const { return QString::asprintf("%08llX", (unsigned long long)idx); }

signals:
    void byteClicked(qint64 idx);
    void byteEdited(qint64 idx, QChar ch);
    void selectionChanged(qint64 start, qint64 end);
    void cursorMoved(qint64 idx, qint64 selStart, qint64 selEnd);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool viewportEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    int lineHeight() const { return m_lineH; }
    int lineCount() const;
    void updateScrollBars();
    qint64 byteIndexAtX(const QPoint &pos, int *zone) const;
    void moveCursor(qint64 idx, bool extend);
    void ensureVisible(qint64 idx);
    void clearInternalSel();

    QByteArray m_data;
    int m_bytesPerLine = 16;
    int m_lineH = 16;

    qint64 m_sel = -1;
    qint64 m_selStart = -1;
    qint64 m_selEnd = -1;
    qint64 m_anchor = -1;
    int m_editHexNibbles = 0;
    bool m_dragging = false;
};

class HexEditorTab : public QWidget
{
    Q_OBJECT

public:
    explicit HexEditorTab(QWidget *parent = nullptr);

private:
    void openFile();
    void saveFile();
    void newFile();
    void applyEdit();
    void gotoEdit();
    void findNext();
    void findPrev();
    void copySelectedHex();
    void copySelectedCArray();
    void copySelectedBinary();
    void copySelectedAscii();
    void render();
    void updateInfo();
    int lineOf() const;
    QString asciiByte(uchar c) const;

    QString m_path;
    QByteArray m_backup;
    QByteArray m_data;
    bool m_modified = false;
    HexWidget *m_hex = nullptr;
    QLabel *m_info = nullptr;
    QLabel *m_readout = nullptr;

    QLineEdit *m_addrEdit = nullptr;   // 写入地址(HI)
    QLineEdit *m_valEdit = nullptr;    // 写入值(HEX)
    QLineEdit *m_goEdit = nullptr;     // 跳转地址(HEX)
    QLineEdit *m_findEdit = nullptr;   // 查找内容
    QComboBox *m_findType = nullptr;   // 查找类型: hex/ascii
    QString m_lastFind;
    QByteArray m_lastFindBytes;
    bool m_findHex = false;
    qint64 m_findPos = -1;
};

#endif // HEXEDITORTAB_H