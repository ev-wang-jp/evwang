#ifndef ANSIPARSER_H
#define ANSIPARSER_H

#include <QObject>
#include <QByteArray>
#include <QString>
#include <QVector>

class ANSIParser : public QObject
{
    Q_OBJECT

public:
    explicit ANSIParser(QObject *parent = nullptr);
    ~ANSIParser() override = default;

    void setSize(int cols, int rows);
    void reset();
    void feed(const QByteArray &data);
    QString renderHtml() const;
    int cursorX() const { return m_cx; }
    int cursorY() const { return m_cy; }
    int cols() const { return m_cols; }
    int rows() const { return m_rows; }

    struct CellView {
        char ch;
        quint8 fg;
        quint8 bg;
        bool bold;
        bool italic;
        bool underline;
    };
    CellView cell(int y, int x) const {
        const Cell &c = m_screen.value(y).value(x);
        return {c.ch, c.fg, c.bg, c.bold, c.italic, c.underline};
    }

signals:
    void repaint();

private:
    struct Cell {
        char ch = ' ';
        quint8 fg = 7;
        quint8 bg = 0;
        bool bold = false;
        bool italic = false;
        bool underline = false;
    };

    QVector<QVector<Cell>> m_screen;
    int m_cols = 80;
    int m_rows = 24;
    int m_cx = 0;
    int m_cy = 0;
    Cell m_attr;
    Cell m_savedAttr;
    int m_savedCx = 0;
    int m_savedCy = 0;

    enum State {
        Ground,
        Escape,
        CSI,
        OSC,
        DCS,
        CsiParam,
        CsiIntermediate
    };
    State m_state = Ground;
    QByteArray m_paramBuf;
    bool m_oscEnd = false;

    void ensureScreen(int cols, int rows, bool clear = true);
    void putChar(char c);
    void scrollUp(int lines);
    void scrollDown(int lines);
    void eraseInDisplay(int mode);
    void eraseInLine(int mode);
    void cursorUp(int n);
    void cursorDown(int n);
    void cursorForward(int n);
    void cursorBackward(int n);
    void cursorPosition(int row, int col);
    void setAttributes(const QVector<int> &codes);
    QVector<int> parseParams() const;
    void executeCsi(char finalByte);
    void executeOsc();
    void executeDcs();
    void handleControlChar(char c);
    void processByte(unsigned char b);

    static quint8 sgrColorToWebHex(quint8 n);
    static QString cellCss(const Cell &cell);
};

#endif // ANSIPARSER_H