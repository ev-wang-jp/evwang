#ifndef LANGUAGETAB_H
#define LANGUAGETAB_H

#include <QWidget>
#include <QVector>
#include <QStringList>
#include <QDialog>

class QComboBox;
class QLineEdit;
class QLabel;
class QTableWidget;
class QPushButton;
class QMediaPlayer;
class QAudioOutput;
class QTabWidget;
class QFrame;

// 单个词条：word=词语 / kana=读音(日语假名或英语音标) / meaning=中文 / category=类别 / example=例句
struct VocabEntry {
    QString word;
    QString kana;
    QString meaning;
    QString category;
    QString example;
    int seq = 0;           // 词库内从 0 开始的连续编号
    bool learned = false;  // 是否已掌握
};

// 一套可加载的词库（语言 + 级别 + 读音列名）
struct VocabSet {
    QString language;   // 语言名，如「日语」「英语」
    QString level;      // 级别，如「N5」「IELTS」
    QString readLabel;  // 「读音」列的表头：日语=假名，英语=音标
};

// 点击「播放发音」「标记已学/未学」的详情对话框
class VocabDetailDialog : public QDialog
{
    Q_OBJECT

public:
    explicit VocabDetailDialog(const VocabEntry &entry,
                               const QString &langCode,
                               bool learned,
                               QWidget *parent = nullptr);
    ~VocabDetailDialog() override { releasePlayer(); }
    bool learned() const { return m_learned; }

private slots:
    void playSound();
    void toggleLearned();

private:
    void ensurePlayer(QPushButton *playBtn); // 延迟创建多媒体对象
    void releasePlayer();                     // 析构前的安全清理

private:
    VocabEntry m_entry;
    QString m_langCode;
    bool m_learned;
    QLabel *m_statusLabel = nullptr;
    QPushButton *m_learnBtn = nullptr;
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audioOut = nullptr;
    int m_retryLeft = 1;
};

// 语言学习 tab：支持日语（JLPT N5-N1）、英语（雅思 IELTS）、西语、德语词库
class LanguageTab : public QWidget
{
    Q_OBJECT

public:
    explicit LanguageTab(QWidget *parent = nullptr);
    // 从后端 /api/v1/language/sets 拉取并合并词库到本地 SQLite（learned 状态保留）。
    // 成功返回新增条数；失败返回 -1 并通过 errMsg 带回原因供调用方提示。
    static int syncVocabFromBackend(QString *errMsg = nullptr);

private slots:
    void rebuild();
    void onItemDoubleClicked(int row, int column);
    void loadMore();               // 「加载更多」：滚动加载下一批词条
    // 「训练」闪卡
    void onTrainReveal();          // 显示释义
    void onTrainNext();            // 下一张闪卡
    void onTrainMark(bool learned); // 标记已学/未学并进入下一张
    // 「测试」选择
    void onQuizAnswer(int which);  // 选择第 which 个选项

private:
    const VocabSet &currentSet() const;
    void buildVocabSets();                       // 从 SQLite 扫描登记所有词库
    void rebuildSetCombo();                      // 重新填充词库下拉并触发刷新
    QString langCodeFor(int setIndex) const;     // 取词库对应的 TTS 语言码
    bool isLearned(const VocabEntry &e) const;   // 查库判断某个词是否已掌握
    void setLearned(const VocabEntry &e, bool on); // 写库更新掌握状态
    void loadPage(bool reset);                   // 从库分批读取当前筛选条件下的一页词条
    void buildCategories();                      // 用 DISTINCT 重建类别下拉
    void updateMastered();                       // 刷新「已掌握 n / 共 m 条」统计
    void appendRows(const QVector<VocabEntry> &items);    // 追加表格行
    void styleRow(int row, const VocabEntry &e);          // 单行配色/样式
    void openDetail(int row);                    // 双击行打开详情对话框
    // 训练/测试数据源（取当前词库的前 limit 条）
    QVector<VocabEntry> poolForSet(const VocabSet &set, int limit) const;
    void loadTrain();                            // 载入训练闪卡组
    void loadQuiz();                             // 载入测试题组（随机抽 4 选项）
    void showTrainCard();                        // 渲染当前闪卡
    void showQuizQuestion();                     // 渲染当前测试题
    void onVocabTabChanged(int idx);             // 切换子页时懒加载
    void refreshRanking();                       // 刷新「排名」（异步拉取全用户积分排名）
    void fetchRanking();                         // 向后端请求全用户排名
    void reportProgress(const VocabEntry &e, bool learned); // 上报掌握状态（积分）
    void reportQuizAnswer(bool correct);         // 上报单次答题结果（积分）

    QComboBox *m_langSel = nullptr;
    QComboBox *m_catSel = nullptr;
    QLabel *m_countLabel = nullptr;
    QLabel *m_masteredLabel = nullptr;
    QPushButton *m_moreBtn = nullptr;
    QTableWidget *m_table = nullptr;

    QTabWidget *m_tabs = nullptr;                // 词库 / 训练 / 测试 / 排名 四块
    QTableWidget *m_rankTable = nullptr;         // 「排名」表格

    // 「训练」闪卡状态
    QLabel *m_trainWord = nullptr;
    QLabel *m_trainKana = nullptr;
    QLabel *m_trainMeaning = nullptr;
    QLabel *m_trainExample = nullptr;
    QPushButton *m_trainReveal = nullptr;
    QPushButton *m_trainNext = nullptr;
    QVector<VocabEntry> m_trainPool;   // 当前训练组
    int m_trainIdx = 0;
    bool m_trainRevealed = false;
    QString m_trainBack;               // 当前闪卡背面文本

    // 「测试」状态
    QLabel *m_quizWord = nullptr;
    QLabel *m_quizScore = nullptr;
    QLabel *m_quizFeedback = nullptr;
    QPushButton *m_quizOpt[10] = {nullptr, nullptr, nullptr, nullptr, nullptr,
                                  nullptr, nullptr, nullptr, nullptr, nullptr};
    QVector<VocabEntry> m_quizPool;    // 测试题池
    VocabEntry m_quizAns;              // 当前题的正确答案
    QStringList m_quizChoices;         // 当前题 10 个选项
    int m_quizCorrect = 0;
    int m_quizTotal = 0;

    static constexpr int m_pageSize = 400;       // 每批加载条数，防止一次性渲染卡顿
    QVector<VocabSet> m_vocabSets;   // 可切换的词库集合
    QVector<VocabEntry> m_displayed; // 当前表格已展示的词条（分批累计 + 过滤后）
    int m_totalCount = 0;            // 当前筛选条件下的总条数
    int m_loadedCount = 0;           // 当前已加载的条数
};

#endif // LANGUAGETAB_H