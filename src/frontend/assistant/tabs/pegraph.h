#ifndef PEGRAPH_H
#define PEGRAPH_H

#include <QWidget>
#include <QGraphicsView>
#include <QHash>
#include <QVector>
#include <QStringList>
#include <functional>

class QGraphicsScene;
class QComboBox;
class QLabel;

// 最小 x86/x64 解码结论
enum InsKind { INS_OTHER, INS_JMP, INS_JCC, INS_CALL, INS_RET, INS_HLT };

struct Dec {
    int len = 0;           // 指令长度
    InsKind kind = INS_OTHER;
    bool hasTarget = false;
    long long rel = 0;     // 相对目标（jmp/jcc/call）
    QString mnemo;
};

// 控制流图节点 = 基本块
struct Block {
    qint64 start = 0;
    QVector<QString> lines;
    QVector<qint64> succ;     // 后继块起始(文件偏移)
};

// 控制流图（反汇编流程图）
class ControlFlowWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ControlFlowWidget(QWidget *parent = nullptr);

    void setFile(const QString &path);
    void clear();

    // 导出控制流流程为文本描述文件
    bool exportCurrentFlow(const QString &path) const;
    // 导出全部已识别函数，每个生成 <dir>/func_<n>_<名称>.flow，返回导出数量
    int exportAllFlows(const QString &dir, QString *errOut = nullptr) const;
    // 当前已识别函数数量
    int functionCount() const { return m_functionStarts.size(); }
    // 当前选中函数名
    QString currentFunctionDesc() const;

signals:
    // 分析/绘图进度: 0-100, 附带阶段说明
    void progress(int percent, const QString &stage);

private:
    bool parsePE(const QByteArray &data);
    bool parseImports(const QByteArray &data, bool pe32plus);
    QString importNameForSlot(quint32 slotRva) const;
    QString symbolName(qint64 fileOff) const;
    qint64 rva2off(quint32 rva) const;
    quint32 rvaOf(qint64 fileOff) const;
    void buildGraph();
    void renderFunction(qint64 fnStart);
    QString annotatedLine(qint64 pc, int ln, const Dec &d) const;
    void drawEdge(const QPointF &fromBottom, const QPointF &toTop, const QColor &color, qreal arrowW);
    bool eventFilter(QObject *obj, QEvent *ev) override;

    // 导出辅助：构建某函数的流程文本
    QString buildFlowText(qint64 fnStart) const;
    QString fnDisplayName(qint64 fnStart) const;

    QString m_path;
    QByteArray m_data;

    quint32 m_entryRva = 0;
    bool m_pe32plus = false;
    struct Sec { QString name; quint32 va; quint32 vsz; quint32 rawoff; quint32 rawsz; };
    QVector<Sec> m_secs;
    QVector<quint32> m_exports;

    // 导入: IAT 槽 RVA -> 导出函数名(dll!func)；导出: RVA -> 导出名
    QHash<quint32, QString> m_iatNames;
    QHash<quint32, QString> m_exportNames;
    // 函数显示名: 文件偏移 -> 符号名
    QHash<qint64, QString> m_fnNames;

    QVector<qint64> m_functionStarts;
    int m_curFn = -1;

    QGraphicsScene *m_scene = nullptr;
    QGraphicsView *m_view = nullptr;
    QComboBox *m_fnBox = nullptr;
    QLabel *m_info = nullptr;
};

#endif // PEGRAPH_H