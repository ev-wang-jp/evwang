#include "languagetab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QTextStream>
#include <QIODevice>
#include <QTableWidget>
#include <QHeaderView>
#include <QTabWidget>
#include <QFrame>
#include <QRandomGenerator>
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QIcon>
#include <QFont>
#include <QColor>
#include <QUrl>
#include <QMediaPlayer>
#include <QAudioOutput>
#include "../common/appnetwork.h"
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QNetworkAccessManager>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QEventLoop>
#include "../common/authservice.h"
#include "../common/authmanager.h"

// ============ SQLite 词库访问 ============
// 词库与学习状态统一存于 SQLite（与 exe 同级的 language.db），不再依赖任何文本资源。
// 此后全部改从数据库读写，避免直接解析文本文件。

static const QString kLangDbConn = QStringLiteral("lang_db_conn");

static QString vocabDbPath()
{
    // 数据库与可执行文件放同级目录，避免写入 AppData 等其它路径
    QString dir = QCoreApplication::applicationDirPath();
    if (dir.isEmpty())
        dir = QStringLiteral(".");
    return QDir(dir).filePath(QStringLiteral("language.db"));
}

// 获取（首次时打开并建表）词库数据库连接，库文件位于 exe 同级目录
static QSqlDatabase vocabDb()
{
    if (QSqlDatabase::contains(kLangDbConn))
        return QSqlDatabase::database(kLangDbConn);

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), kLangDbConn);
    db.setDatabaseName(vocabDbPath());
    db.open();

    QSqlQuery q(db);
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS vocab("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "language TEXT NOT NULL,"
        "level TEXT NOT NULL,"
        "word TEXT NOT NULL,"
        "kana TEXT,"
        "meaning TEXT,"
        "category TEXT,"
        "example TEXT,"
        "read_label TEXT,"
        "seq INTEGER NOT NULL DEFAULT 0,"
        "learned INTEGER NOT NULL DEFAULT 0,"
        "UNIQUE(language, level, word));"));
    q.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_vocab_set ON vocab(language, level);"));

    // 迁移：老版本库没有 seq 序号列，补充该列并首次回填（按插入顺序从 0 编号）
    bool hasSeq = false;
    QSqlQuery p(db);
    if (p.exec(QStringLiteral("PRAGMA table_info(vocab);"))) {
        while (p.next()) {
            if (p.value(1).toString() == QStringLiteral("seq")) {
                hasSeq = true;
                break;
            }
        }
    }
    if (!hasSeq) {
        q.exec(QStringLiteral("ALTER TABLE vocab ADD COLUMN seq INTEGER;"));
        q.exec(QStringLiteral(
            "UPDATE vocab SET seq = (SELECT COUNT(*) FROM vocab v2 "
            "WHERE v2.language = vocab.language AND v2.level = vocab.level "
            "AND v2.id < vocab.id);"));
    }
    return db;
}

static int setRowCount(const QString &language, const QString &level)
{
    QSqlQuery q(vocabDb());
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM vocab WHERE language=? AND level=?;"));
    q.addBindValue(language);
    q.addBindValue(level);
    if (q.exec() && q.next())
        return q.value(0).toInt();
    return 0;
}

// 兼容 Tab 与「 | 」两种分隔方式拆分词库行（导入时用）
static QStringList splitVocabLine(const QString &line)
{
    if (line.contains(QLatin1Char('\t')))
        return line.split(QLatin1Char('\t'));
    if (line.contains(QLatin1Char('|'))) {
        QStringList cols = line.split(QLatin1Char('|'));
        for (auto &c : cols)
            c = c.trimmed();
        return cols;
    }
    return line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

// 从表头第 1、2 列判断「读音」列名（如「假名」「音标」）
static QString readLabelFromHeader(const QString &header)
{
    QStringList cols = splitVocabLine(header.trimmed());
    for (auto &c : cols)
        c = c.trimmed();
    return (cols.size() >= 2 && !cols.at(1).isEmpty()) ? cols.at(1) : QStringLiteral("读音");
}

// 「同步后端词库」：词库统一由后端下发并合并到本地 SQLite（learned 状态保留）。
// 客户端不再提供本地文本导入，词库来源完全依赖后端 /api/v1/language/sets。
// 供本页与「设置 → 语言」共用。
int LanguageTab::syncVocabFromBackend(QString *errMsg)
{
    auto fail = [errMsg](const QString &m) -> int {
        if (errMsg) *errMsg = m;
        return -1;
    };

    const QString base = AuthService::baseUrl();
    const QString token = AuthManager::instance()->token();
    if (base.isEmpty())
        return fail(QStringLiteral("未配置后端服务地址（auth/server/baseUrl）。"));
    if (token.isEmpty())
        return fail(QStringLiteral("请先登录后同步后端词库。"));

    auto *nam = new QNetworkAccessManager();
    QNetworkRequest req(QUrl(base + QStringLiteral("/api/v1/language/sets")));
    req.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
    QNetworkReply *reply = nam->get(req);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    QNetworkReply::NetworkError replyErr = reply->error();
    const QString replyErrStr = reply->errorString();
    const QByteArray payload = reply->readAll();
    // 同步调用，结果已取完，立即直接销毁这两个无父级对象。若改用 deleteLater，
    // 其 DeferredDelete 要等外层事件循环下一轮才处理，用户在 sync 与退出之间
    // 关闭程序时该 QNetworkAccessManager 会拖到进程静态析构阶段（QApplication 已
    // 销毁）才释放 -> 退出异常(exit code 3)。立即删除彻底消除该窗口期。
    delete reply;
    delete nam;
    reply = nullptr;
    nam = nullptr;

    if (replyErr != QNetworkReply::NoError)
        return fail(QStringLiteral("拉取词库失败：%1").arg(replyErrStr));
    QJsonDocument doc = QJsonDocument::fromJson(payload);
    if (!doc.isObject())
        return fail(QStringLiteral("后端返回数据格式不正确。"));
    const QJsonArray sets = doc.object().value("sets").toArray();
    if (sets.isEmpty())
        return fail(QStringLiteral("后端暂未提供词库课程。"));

    QSqlDatabase db = vocabDb();
    db.transaction();
    QSqlQuery ins(db);
    ins.prepare(QStringLiteral(
        "INSERT OR IGNORE INTO vocab(language,level,word,kana,meaning,category,example,read_label,seq,learned)"
        " VALUES(?,?,?,?,?,?,?,?,?,0);"));
    int added = 0;
    for (const QJsonValue &sv : sets) {
        QJsonObject s = sv.toObject();
        const QString lang = s.value("language").toString();
        const QString level = s.value("level").toString();
        const QString readLabel = s.value("read_label").toString(QStringLiteral("读音"));
        int seqBase = 0;
        {
            QSqlQuery q(vocabDb());
            q.prepare(QStringLiteral(
                "SELECT COALESCE(MAX(seq)+1,0) FROM vocab WHERE language=? AND level=?;"));
            q.addBindValue(lang);
            q.addBindValue(level);
            if (q.exec() && q.next())
                seqBase = q.value(0).toInt();
        }
        int seq = seqBase;
        const QJsonArray words = s.value("words").toArray();
        for (const QJsonValue &wv : words) {
            QJsonObject w = wv.toObject();
            ins.addBindValue(lang);
            ins.addBindValue(level);
            ins.addBindValue(w.value("word").toString());
            ins.addBindValue(w.value("kana").toString());
            ins.addBindValue(w.value("meaning").toString());
            ins.addBindValue(w.value("category").toString());
            ins.addBindValue(w.value("example").toString());
            ins.addBindValue(readLabel);
            ins.addBindValue(seq++);
            if (ins.exec())
                ++added;
        }
    }
    db.commit();

    return added;
}

// 语言学习 Tab：顶部「词库」选择三块共用，下方分「训练 / 测试 / 词库」三个子页
LanguageTab::LanguageTab(QWidget *parent)
    : QWidget(parent)
{
    // 从 exe 同级的 sqlite 里扫描登记所有词库
    buildVocabSets();

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    // 「词库」下拉不再显示在顶部，仅作为内部当前词库索引（词库内容由后端下发，
    // 在设置 → 语言 → 更新词库 中维护）。必须 hide()，否则以默认 geometry 渲染在
    // 页面 (0,0) 叠在子 tab 栏旁，形成“看不见但能点击”的幽灵控件。
    m_langSel = new QComboBox(this);
    m_langSel->hide();
    rebuildSetCombo();

    // 三块：训练 / 测试 / 词库
    m_tabs = new QTabWidget();

    // ============ 词库页 ============
    {
        auto *vocabPage = new QWidget();
        auto *vLay = new QVBoxLayout(vocabPage);
        vLay->setContentsMargins(0, 4, 0, 0);
        vLay->setSpacing(6);

        auto *tool = new QHBoxLayout();
        tool->addWidget(new QLabel("类别:"));
        m_catSel = new QComboBox();
        m_catSel->addItem("全部");
        tool->addWidget(m_catSel);
        tool->addSpacing(12);
        m_countLabel = new QLabel();
        m_countLabel->setStyleSheet("color:#8a93a0;");
        tool->addWidget(m_countLabel);
        vLay->addLayout(tool);

        // 词库表格（列头随词库读音列名变化，初始占位）
        m_table = new QTableWidget(0, 6);
        m_table->setHorizontalHeaderLabels({"序号", "词语", "读音", "中文", "类别", "例句"});
        m_table->horizontalHeader()->setStretchLastSection(true);
        m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        m_table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_table->verticalHeader()->setVisible(false);
        connect(m_table, &QTableWidget::cellDoubleClicked,
                this, &LanguageTab::onItemDoubleClicked);
        vLay->addWidget(m_table, 1);

        auto *footer = new QHBoxLayout();
        m_moreBtn = new QPushButton("加载更多 ↓");
        m_moreBtn->setCursor(Qt::PointingHandCursor);
        m_moreBtn->hide();
        connect(m_moreBtn, &QPushButton::clicked, this, &LanguageTab::loadMore);
        footer->addWidget(m_moreBtn);
        footer->addStretch();
        m_masteredLabel = new QLabel();
        m_masteredLabel->setStyleSheet("color:#3182ce;font-weight:bold;");
        footer->addWidget(m_masteredLabel);
        vLay->addLayout(footer);

        m_tabs->addTab(vocabPage, "词库");
    }

    // ============ 训练页：闪卡背单词 ============
    {
        auto *trainPage = new QWidget();
        auto *tLay = new QVBoxLayout(trainPage);
        tLay->setContentsMargins(16, 16, 16, 16);
        tLay->setSpacing(12);
        tLay->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);

        auto *card = new QFrame();
        card->setObjectName("trainCard");
        card->setStyleSheet(
            "QFrame#trainCard{background:#1a2027;border:1px solid #2a333d;"
            "border-radius:10px;}");
        auto *cLay = new QVBoxLayout(card);
        cLay->setContentsMargins(28, 24, 28, 24);
        cLay->setSpacing(10);
        cLay->setAlignment(Qt::AlignHCenter);

        m_trainWord = new QLabel();
        QFont wf = m_trainWord->font();
        wf.setPointSize(28);
        wf.setBold(true);
        m_trainWord->setFont(wf);
        m_trainWord->setStyleSheet("color:#ffffff;");
        m_trainWord->setAlignment(Qt::AlignCenter);
        m_trainWord->setWordWrap(true);
        cLay->addWidget(m_trainWord);

        m_trainKana = new QLabel();
        m_trainKana->setStyleSheet("color:#7fd0a0;font-size:16px;");
        m_trainKana->setAlignment(Qt::AlignCenter);
        m_trainKana->setWordWrap(true);
        cLay->addWidget(m_trainKana);

        cLay->addSpacing(6);
        auto *sep = new QLabel("—— 释义 ——");
        sep->setStyleSheet("color:#a0aec0;");
        sep->setAlignment(Qt::AlignCenter);
        cLay->addWidget(sep);

        m_trainMeaning = new QLabel();
        m_trainMeaning->setStyleSheet("color:#e8eef5;font-size:18px;");
        m_trainMeaning->setAlignment(Qt::AlignCenter);
        m_trainMeaning->setWordWrap(true);
        cLay->addWidget(m_trainMeaning);

        m_trainExample = new QLabel();
        m_trainExample->setStyleSheet("color:#718096;font-size:14px;");
        m_trainExample->setAlignment(Qt::AlignCenter);
        m_trainExample->setWordWrap(true);
        cLay->addWidget(m_trainExample);

        tLay->addWidget(card);

        auto *btnRow = new QHBoxLayout();
        btnRow->setSpacing(8);
        btnRow->setAlignment(Qt::AlignCenter);
        m_trainReveal = new QPushButton("显示释义");
        m_trainReveal->setCursor(Qt::PointingHandCursor);
        btnRow->addWidget(m_trainReveal);
        auto *markN = new QPushButton("标记未学习");
        markN->setCursor(Qt::PointingHandCursor);
        btnRow->addWidget(markN);
        auto *markY = new QPushButton("标记已学习");
        markY->setCursor(Qt::PointingHandCursor);
        markY->setStyleSheet("QPushButton{background:#1e5c3a;border:1px solid #2e9e4f;"
                             "border-radius:6px;padding:6px 14px;color:#fff;}");
        btnRow->addWidget(markY);
        m_trainNext = new QPushButton("下一张 →");
        m_trainNext->setCursor(Qt::PointingHandCursor);
        btnRow->addWidget(m_trainNext);
        tLay->addLayout(btnRow);

        connect(m_trainReveal, &QPushButton::clicked, this, &LanguageTab::onTrainReveal);
        connect(m_trainNext, &QPushButton::clicked, this, &LanguageTab::onTrainNext);
        connect(markN, &QPushButton::clicked, this, [this]() { onTrainMark(false); });
        connect(markY, &QPushButton::clicked, this, [this]() { onTrainMark(true); });

        m_tabs->addTab(trainPage, "训练");
    }

    // ============ 测试页：四选一测验 ============
    {
        auto *testPage = new QWidget();
        auto *qLay = new QVBoxLayout(testPage);
        qLay->setContentsMargins(16, 16, 16, 16);
        qLay->setSpacing(14);
        qLay->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);

        auto *top = new QHBoxLayout();
        top->addWidget(new QLabel("测试：选出下列词语的正确释义"));
        top->addStretch();
        m_quizScore = new QLabel();
        m_quizScore->setStyleSheet("color:#4a9eff;font-weight:bold;");
        top->addWidget(m_quizScore);
        qLay->addLayout(top);

        m_quizWord = new QLabel();
        QFont qf = m_quizWord->font();
        qf.setPointSize(24);
        qf.setBold(true);
        m_quizWord->setFont(qf);
        m_quizWord->setStyleSheet("color:#ffffff;");
        m_quizWord->setAlignment(Qt::AlignCenter);
        m_quizWord->setWordWrap(true);
        qLay->addWidget(m_quizWord);

        auto *grid = new QGridLayout();
        grid->setSpacing(10);
        const char *optStyle =
            "QPushButton{background:#242a31;border:1px solid #2a333d;color:#cfd6df;"
            "border-radius:6px;padding:12px 8px;font-size:15px;text-align:left;}"
            "QPushButton:hover{background:#2f3946;}";
        for (int i = 0; i < 10; ++i) {
            m_quizOpt[i] = new QPushButton();
            m_quizOpt[i]->setStyleSheet(optStyle);
            m_quizOpt[i]->setCursor(Qt::PointingHandCursor);
            m_quizOpt[i]->setMinimumHeight(40);
            grid->addWidget(m_quizOpt[i], i / 2, i % 2);
            connect(m_quizOpt[i], &QPushButton::clicked, this,
                    [this, i]() { onQuizAnswer(i); });
        }
        qLay->addLayout(grid);

        m_quizFeedback = new QLabel();
        m_quizFeedback->setAlignment(Qt::AlignCenter);
        m_quizFeedback->setStyleSheet("color:#2e9e4f;font-weight:bold;font-size:15px;");
        qLay->addWidget(m_quizFeedback);

        auto *nextRow = new QHBoxLayout();
        nextRow->setAlignment(Qt::AlignCenter);
        auto *quizNext = new QPushButton("下一题 →");
        quizNext->setCursor(Qt::PointingHandCursor);
        connect(quizNext, &QPushButton::clicked, this, [this]() { showQuizQuestion(); });
        nextRow->addWidget(quizNext);
        qLay->addLayout(nextRow);

        m_tabs->addTab(testPage, "测试");
    }

    // ============ 排名页：各词库掌握进度排行榜 ============
    {
        auto *rankPage = new QWidget();
        auto *rLay = new QVBoxLayout(rankPage);
        rLay->setContentsMargins(8, 8, 8, 8);
        rLay->setSpacing(6);

        auto *rh = new QHBoxLayout();
        auto *tip = new QLabel("全用户积分排名：标记已学 / 测试答对均可加分，未参与用户默认 0 分");
        tip->setStyleSheet("color:#8a93a0;");
        rh->addWidget(tip);
        rh->addStretch();
        auto *maxLbl = new QLabel("🏆 积分最高者为本周词库达人");
        maxLbl->setStyleSheet("color:#b8860b;font-weight:bold;");
        rh->addWidget(maxLbl);
        rLay->addLayout(rh);

        m_rankTable = new QTableWidget(0, 3);
        m_rankTable->setHorizontalHeaderLabels({"名次", "用户", "积分"});
        m_rankTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        m_rankTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        m_rankTable->verticalHeader()->setVisible(false);
        m_rankTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_rankTable->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_rankTable->setAlternatingRowColors(true);
        rLay->addWidget(m_rankTable, 1);

        m_tabs->addTab(rankPage, "排名");
    }

    root->addWidget(m_tabs, 1);

    // 词库切换：更新读音列头、重建类别、分批载入、刷新统计，并重载训练/测试
    connect(m_catSel, &QComboBox::currentIndexChanged, this, &LanguageTab::rebuild);
    connect(m_langSel, &QComboBox::currentIndexChanged, this, [this](int) {
        const VocabSet &set = currentSet();
        QTableWidgetItem *h = m_table->horizontalHeaderItem(2);
        if (h && !set.readLabel.isEmpty())
            h->setText(set.readLabel);
        buildCategories();
        loadPage(true);
        updateMastered();
        loadTrain();
        loadQuiz();
    });
    connect(m_tabs, &QTabWidget::currentChanged, this, &LanguageTab::onVocabTabChanged);

    buildCategories();
    m_langSel->setCurrentIndex(0);
}

// 取当前词库前 limit 条词条，作为训练/测试数据源
QVector<VocabEntry> LanguageTab::poolForSet(const VocabSet &set, int limit) const
{
    QVector<VocabEntry> pool;
    QSqlQuery q(vocabDb());
    q.prepare(QStringLiteral(
        "SELECT word,kana,meaning,category,example,seq,learned FROM vocab "
        "WHERE language=? AND level=? ORDER BY seq ASC, id ASC LIMIT ?;"));
    q.addBindValue(set.language);
    q.addBindValue(set.level);
    q.addBindValue(limit);
    if (q.exec()) {
        while (q.next()) {
            VocabEntry e;
            e.word     = q.value(0).toString();
            e.kana     = q.value(1).toString();
            e.meaning  = q.value(2).toString();
            e.category = q.value(3).toString();
            e.example  = q.value(4).toString();
            e.seq      = q.value(5).toInt();
            e.learned  = q.value(6).toInt() != 0;
            pool.append(e);
        }
    }
    return pool;
}

// 载入训练闪卡组（取前 30 条，可扩展为未掌握优先）
void LanguageTab::loadTrain()
{
    const VocabSet &set = currentSet();
    m_trainPool = poolForSet(set, 30);
    m_trainIdx = 0;
    if (!m_trainPool.isEmpty())
        showTrainCard();
}

// 渲染当前闪卡（未翻面只显示正面）
void LanguageTab::showTrainCard()
{
    if (m_trainIdx < 0 || m_trainIdx >= m_trainPool.size()) {
        m_trainWord->setText("本词库没有词条，请先导入");
        m_trainKana->clear();
        m_trainMeaning->clear();
        m_trainExample->clear();
        m_trainRevealed = true;
        m_trainReveal->setEnabled(false);
        m_trainNext->setEnabled(false);
        return;
    }
    const VocabEntry &e = m_trainPool.at(m_trainIdx);
    m_trainWord->setText(e.word);
    m_trainKana->setText(e.kana);
    m_trainRevealed = false;
    m_trainReveal->setEnabled(true);
    m_trainReveal->setText("显示释义");
    m_trainMeaning->setText("？");
    m_trainExample->clear();
    // 已掌握的自动翻面提示
    if (e.learned)
        onTrainReveal();
}

// 显示释义 + 例句
void LanguageTab::onTrainReveal()
{
    if (m_trainIdx < 0 || m_trainIdx >= m_trainPool.size())
        return;
    const VocabEntry &e = m_trainPool.at(m_trainIdx);
    m_trainRevealed = true;
    m_trainReveal->setText("已显示释义");
    m_trainMeaning->setText(e.meaning);
    m_trainExample->setText(e.example);
}

// 下一张闪卡
void LanguageTab::onTrainNext()
{
    if (m_trainPool.isEmpty())
        return;
    m_trainIdx = (m_trainIdx + 1) % m_trainPool.size();
    showTrainCard();
}

// 标记已学/未学并进入下一张
void LanguageTab::onTrainMark(bool learned)
{
    if (m_trainIdx < 0 || m_trainIdx >= m_trainPool.size())
        return;
    VocabEntry &e = m_trainPool[m_trainIdx];
    setLearned(e, learned);
    e.learned = learned;
    onTrainNext();
}

// 载入测试题池（抽前 40 条作为选项来源）
void LanguageTab::loadQuiz()
{
    const VocabSet &set = currentSet();
    m_quizPool = poolForSet(set, 40);
    m_quizCorrect = 0;
    m_quizTotal = 0;
    if (!m_quizPool.isEmpty())
        showQuizQuestion();
    else {
        m_quizWord->setText("本词库没有词条，请先导入");
        m_quizScore->setText("");
        m_quizFeedback->clear();
        for (auto *b : m_quizOpt)
            b->setText("");
    }
}

// 渲染当前测试题（答案 + 9 个干扰项，共 10 个选项，随机打乱）
void LanguageTab::showQuizQuestion()
{
    if (m_quizPool.size() < 10) {
        m_quizFeedback->setText("词条不足 10 个，无法组 10 选项测试");
        m_quizFeedback->setStyleSheet("color:#c62828;font-weight:bold;");
        return;
    }
    // 随机选一题作答案并刷新颜色
    m_quizAns = m_quizPool.at(QRandomGenerator::global()->bounded(m_quizPool.size()));

    // 收集不重复的干扰项（词不同即可，释义可重复用不同词）
    QStringList distractors;
    QSet<QString> used{m_quizAns.word};
    int guard = 0;
    while (distractors.size() < 9 && guard < 500) {
        ++guard;
        const VocabEntry &c = m_quizPool.at(
            QRandomGenerator::global()->bounded(m_quizPool.size()));
        if (used.contains(c.word))
            continue;
        used.insert(c.word);
        distractors << c.meaning;
    }
    while (distractors.size() < 9)
        distractors << "—";

    // 拼 10 个选项并打乱
    m_quizChoices = QStringList{distractors}
                     << QStringLiteral("%1（%2）").arg(m_quizAns.meaning, m_quizAns.word);
    m_quizChoices = QStringList(m_quizChoices.begin(), m_quizChoices.end());
    // 打乱下标
    QVector<int> order{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    for (int i = order.size() - 1; i > 0; --i)
        order.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));

    m_quizWord->setText(QStringLiteral("%1  的释义是？").arg(m_quizAns.word));
    m_quizFeedback->clear();
    for (int i = 0; i < 10; ++i) {
        m_quizOpt[i]->setText(m_quizChoices.at(order.at(i)));
        m_quizOpt[i]->setEnabled(true);
        m_quizOpt[i]->setStyleSheet(
            "QPushButton{background:#242a31;border:1px solid #2a333d;color:#cfd6df;"
            "border-radius:6px;padding:8px 6px;font-size:14px;text-align:left;}"
            "QPushButton:hover{background:#2f3946;}");
    }
    m_quizScore->setText(QStringLiteral("对 %1 / %2").arg(m_quizCorrect).arg(m_quizTotal));
    ++m_quizTotal;
}

// 作答：正确→绿，错误→红并标出正确答案
void LanguageTab::onQuizAnswer(int which)
{
    if (which < 0 || which >= 10)
        return;
    // 找出本题正确答案所在按钮
    const QString correctText = QStringLiteral("%1（%2）").arg(m_quizAns.meaning, m_quizAns.word);
    for (int i = 0; i < 10; ++i)
        m_quizOpt[i]->setEnabled(false);

    if (m_quizOpt[which]->text() == correctText) {
        ++m_quizCorrect;
        m_quizFeedback->setText("✔ 回答正确！");
        m_quizFeedback->setStyleSheet("color:#2e9e4f;font-weight:bold;font-size:15px;");
        m_quizOpt[which]->setStyleSheet(
            "QPushButton{background:#1e5c3a;border:1px solid #2e9e4f;color:#fff;"
            "border-radius:6px;padding:8px 6px;text-align:left;}");
        reportQuizAnswer(true);
    } else {
        reportQuizAnswer(false);
        m_quizFeedback->setText(QStringLiteral("✘ 回答错误，正确答案：%1").arg(m_quizAns.meaning));
        m_quizFeedback->setStyleSheet("color:#c62828;font-weight:bold;font-size:15px;");
        m_quizOpt[which]->setStyleSheet(
            "QPushButton{background:#5a2a2a;border:1px solid #d0342c;color:#fff;"
            "border-radius:6px;padding:8px 6px;text-align:left;}");
        for (int i = 0; i < 10; ++i) {
            if (m_quizOpt[i]->text() == correctText) {
                m_quizOpt[i]->setStyleSheet(
                    "QPushButton{background:#1e5c3a;border:1px solid #2e9e4f;color:#fff;"
                    "border-radius:6px;padding:8px 6px;text-align:left;}");
            }
        }
    }
    m_quizScore->setText(QStringLiteral("对 %1 / %2").arg(m_quizCorrect).arg(m_quizTotal - 1));
}

// 切换子页：进入训练/测试时懒加载一次
void LanguageTab::onVocabTabChanged(int idx)
{
    if (idx == 0) {          // 词库
        return;
    } else if (idx == 1) {   // 训练
        loadTrain();
    } else if (idx == 2) {   // 测试
        loadQuiz();
    } else if (idx == 3) {   // 排名
        refreshRanking();
    }
}

// 刷新「排名」：从后端拉取全用户积分排名（未参与用户默认 0 分也上榜）
void LanguageTab::refreshRanking()
{
    if (!m_rankTable)
        return;
    m_rankTable->setRowCount(0);
    m_rankTable->setRowCount(1);
    const int ncols = m_rankTable->columnCount();
    auto *it = new QTableWidgetItem(QStringLiteral("加载排名中…"));
    it->setForeground(QBrush(QColor("#8a93a0")));
    m_rankTable->setItem(0, 0, it);
    for (int c = 1; c < ncols; ++c)
        m_rankTable->setItem(0, c, new QTableWidgetItem());

    fetchRanking();
}

// 向后端请求全用户积分排名，异步渲染
void LanguageTab::fetchRanking()
{
    const QString base = AuthService::baseUrl();
    const QString token = AuthManager::instance()->token();
    if (base.isEmpty() || token.isEmpty()) {
        m_rankTable->setRowCount(1);
        auto *it = new QTableWidgetItem(QStringLiteral("未登录或未配置服务地址，无法获取排名"));
        it->setForeground(QBrush(QColor("#8a93a0")));
        m_rankTable->setItem(0, 0, it);
        for (int c = 1; c < m_rankTable->columnCount(); ++c)
            m_rankTable->setItem(0, c, new QTableWidgetItem());
        return;
    }

    QNetworkAccessManager *nam = AppNetwork::instance();
    if (!nam) return;
    QNetworkRequest req(QUrl(base + QStringLiteral("/api/v1/language/ranking")));
    req.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
    QNetworkReply *reply = nam->get(req);
    QObject::connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray payload = reply->readAll();
        const QNetworkReply::NetworkError err = reply->error();
        reply->deleteLater();

        if (err != QNetworkReply::NoError) {
            m_rankTable->setRowCount(1);
            auto *it = new QTableWidgetItem(QStringLiteral("拉取排名失败：%1").arg(reply->errorString()));
            it->setForeground(QBrush(QColor("#c62828")));
            m_rankTable->setItem(0, 0, it);
            for (int c = 1; c < m_rankTable->columnCount(); ++c)
                m_rankTable->setItem(0, c, new QTableWidgetItem());
            return;
        }
        QJsonDocument doc = QJsonDocument::fromJson(payload);
        const QJsonArray rows = doc.object().value("data").toObject().value("rows").toArray();
        m_rankTable->setRowCount(0);
        if (rows.isEmpty()) {
            m_rankTable->setRowCount(1);
            auto *it = new QTableWidgetItem(QStringLiteral("暂无排名数据"));
            it->setForeground(QBrush(QColor("#8a93a0")));
            m_rankTable->setItem(0, 0, it);
            for (int c = 1; c < m_rankTable->columnCount(); ++c)
                m_rankTable->setItem(0, c, new QTableWidgetItem());
            return;
        }
        m_rankTable->setRowCount(rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            const QJsonObject r = rows.at(i).toObject();
            const int rank = r.value("rank").toInt(i + 1);
            const QString name = r.value("display_name").toString();
            const qint64 points = r.value("points").toInteger();

            QColor bg = (i % 2) ? QColor(0x1A, 0x1F, 0x26) : QColor(0x18, 0x1C, 0x22);
            auto makeItem = [&](const QString &txt, const QColor &fg) {
                auto *item = new QTableWidgetItem(txt);
                item->setBackground(QBrush(bg));
                item->setForeground(QBrush(fg));
                item->setTextAlignment(Qt::AlignCenter);
                return item;
            };
            QColor rankFg = (rank == 1) ? QColor(0xFF, 0xD7, 0x00)
                        : (rank == 2) ? QColor(0xC0, 0xC0, 0xC0)
                        : (rank == 3) ? QColor(0xCD, 0x7F, 0x32)
                        : QColor(0xCF, 0xD6, 0xDF);
            QString rankText = (rank <= 3) ? QStringLiteral("🏆 %1").arg(rank)
                                           : QString::number(rank);
            m_rankTable->setItem(i, 0, makeItem(rankText, rankFg));
            m_rankTable->setItem(i, 1, makeItem(name, QColor(0xE6, 0xED, 0xF5)));
            m_rankTable->setItem(i, 2, makeItem(QString::number(points), QColor(0x4A, 0x9E, 0xFF)));
        }
    });
}

// 上报单词掌握状态到后端（首次标记已学 +1 积分），fire-and-forget
void LanguageTab::reportProgress(const VocabEntry &e, bool learned)
{
    const QString base = AuthService::baseUrl();
    const QString token = AuthManager::instance()->token();
    if (base.isEmpty() || token.isEmpty()) return;
    QNetworkAccessManager *nam = AppNetwork::instance();
    if (!nam) return;

    const VocabSet &set = currentSet();
    QJsonObject obj;
    obj["language"] = set.language;
    obj["level"] = set.level;
    obj["word"] = e.word;
    obj["learned"] = learned;
    QNetworkRequest req(QUrl(base + QStringLiteral("/api/v1/language/progress")));
    req.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = nam->post(req, QJsonDocument(obj).toJson(QJsonDocument::Compact));
    QObject::connect(reply, &QNetworkReply::finished, reply, &QNetworkReply::deleteLater);
}

// 上报单次答题结果到后端（答对 +1 积分），fire-and-forget
void LanguageTab::reportQuizAnswer(bool correct)
{
    const QString base = AuthService::baseUrl();
    const QString token = AuthManager::instance()->token();
    if (base.isEmpty() || token.isEmpty()) return;
    QNetworkAccessManager *nam = AppNetwork::instance();
    if (!nam) return;

    const VocabSet &set = currentSet();
    QJsonObject obj;
    obj["language"] = set.language;
    obj["level"] = set.level;
    obj["correct"] = correct ? 1 : 0;
    obj["total"] = 1;
    QNetworkRequest req(QUrl(base + QStringLiteral("/api/v1/language/quiz")));
    req.setRawHeader("Authorization", ("Bearer " + token).toUtf8());
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = nam->post(req, QJsonDocument(obj).toJson(QJsonDocument::Compact));
    QObject::connect(reply, &QNetworkReply::finished, reply, &QNetworkReply::deleteLater);
}

// 从 sqlite 扫描登记所有词库（每一对“语言+级别”即一套词库），完全脱离文本文件。
void LanguageTab::buildVocabSets()
{
    m_vocabSets.clear();

    QSqlQuery q(vocabDb());
    // 按语言/级别去重，read_label 取该套词库第一条非空值
    if (!q.exec(QStringLiteral(
            "SELECT language, level, MIN(CASE WHEN read_label IS NULL OR read_label='' "
            "THEN NULL ELSE read_label END) "
            "FROM vocab GROUP BY language, level "
            "ORDER BY MIN(seq), language, level;")))
        return;

    while (q.next()) {
        VocabSet s;
        s.language  = q.value(0).toString();
        s.level     = q.value(1).toString();
        s.readLabel = q.value(2).isNull() ? QStringLiteral("读音") : q.value(2).toString();
        m_vocabSets.append(s);
    }
}

// 用当前词库集合刷新下拉框（首次构造 + 导入后重建均调用）
void LanguageTab::rebuildSetCombo()
{
    m_langSel->blockSignals(true);
    m_langSel->clear();
    for (const auto &s : qAsConst(m_vocabSets))
        m_langSel->addItem(QString("%1 · %2").arg(s.language, s.level));
    m_langSel->blockSignals(false);
    if (m_langSel->count() > 0)
        m_langSel->setCurrentIndex(0);
}

// 返回当前下拉框选中的词库
const VocabSet &LanguageTab::currentSet() const
{
    static const VocabSet kEmpty;
    const int idx = m_langSel ? m_langSel->currentIndex() : -1;
    if (idx < 0 || idx >= m_vocabSets.size())
        return kEmpty;
    return m_vocabSets.at(idx);
}

// 根据类别 / 关键词重新填充表格
// 类别 / 搜索变化 → 回到第一页重新分批加载
void LanguageTab::rebuild()
{
    loadPage(true);
}

// 「加载更多」→ 继续加载下一批
void LanguageTab::loadMore()
{
    loadPage(false);
}

// 从 SQLite 分批读取当前筛选条件下的一页词条。
// reset=true：清空并载入第一页；reset=false：在当前已加载基础上追加下一批。
void LanguageTab::loadPage(bool reset)
{
    const VocabSet &set = currentSet();
    if (m_langSel->count() == 0) {
        m_table->setRowCount(0);
        updateMastered();
        return;
    }

    // 构造 WHERE（语言/级别 + 类别 + 关键词）
    QStringList conds{QStringLiteral("language=? AND level=?")};
    QVariantList binds;
    binds << set.language << set.level;

    const QString cat = m_catSel->currentText();
    if (cat != QStringLiteral("全部")) {
        conds << QStringLiteral("category=?");
        binds << cat;
    }
    const QString where = conds.join(QStringLiteral(" AND "));

    // 总数（用于显示进度 + 「加载更多」显隐）
    QSqlQuery tq(vocabDb());
    tq.prepare(QStringLiteral("SELECT COUNT(*) FROM vocab WHERE %1;").arg(where));
    for (const auto &b : binds)
        tq.addBindValue(b);
    m_totalCount = (tq.exec() && tq.next()) ? tq.value(0).toInt() : 0;

    if (reset) {
        m_displayed.clear();
        m_loadedCount = 0;
        m_table->setRowCount(0);
    }

    // 只取本批固定数量，避免一次性渲染大量词条卡顿
    QSqlQuery q(vocabDb());
    q.prepare(QStringLiteral(
        "SELECT word,kana,meaning,category,example,seq,learned FROM vocab "
        "WHERE %1 ORDER BY seq ASC, id ASC LIMIT %2 OFFSET %3;")
        .arg(where).arg(m_pageSize).arg(m_loadedCount));
    for (const auto &b : binds)
        q.addBindValue(b);

    QVector<VocabEntry> page;
    if (q.exec()) {
        while (q.next()) {
            VocabEntry e;
            e.word     = q.value(0).toString();
            e.kana     = q.value(1).toString();
            e.meaning  = q.value(2).toString();
            e.category = q.value(3).toString();
            e.example  = q.value(4).toString();
            e.seq      = q.value(5).toInt();
            e.learned  = q.value(6).toInt() != 0;
            page.append(e);
            m_displayed.append(e);
        }
    }
    m_loadedCount = m_displayed.size();
    appendRows(page);

    m_countLabel->setText(QStringLiteral("已加载 %1 / 共 %2 条")
                          .arg(m_loadedCount).arg(m_totalCount));
    m_moreBtn->setVisible(m_loadedCount < m_totalCount);
    updateMastered();
}

// 重建类别下拉（DISTINCT 直查，避免加载全部词条）
void LanguageTab::buildCategories()
{
    m_catSel->blockSignals(true);
    m_catSel->clear();
    m_catSel->addItem("全部");
    if (m_langSel->count() > 0) {
        const VocabSet &set = currentSet();
        QSqlQuery q(vocabDb());
        q.prepare(QStringLiteral("SELECT DISTINCT category FROM vocab "
                                 "WHERE language=? AND level=? AND category<>'' "
                                 "ORDER BY category;"));
        q.addBindValue(set.language);
        q.addBindValue(set.level);
        if (q.exec()) {
            while (q.next())
                m_catSel->addItem(q.value(0).toString());
        }
    }
    m_catSel->setCurrentIndex(0);
    m_catSel->blockSignals(false);
}

// 刷新「已掌握 n / 共 m 条」统计（按当前词库整体统计，不随筛选变化）
void LanguageTab::updateMastered()
{
    if (!m_masteredLabel)
        return;
    if (!m_langSel || m_langSel->count() == 0) {
        m_masteredLabel->clear();
        return;
    }
    const VocabSet &set = currentSet();
    QSqlQuery q(vocabDb());
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM vocab "
                             "WHERE language=? AND level=? AND learned=1;"));
    q.addBindValue(set.language);
    q.addBindValue(set.level);
    const int mastered = (q.exec() && q.next()) ? q.value(0).toInt() : 0;
    const int total = setRowCount(set.language, set.level);
    m_masteredLabel->setText(QStringLiteral("已掌握 %1 / 共 %2 条")
                             .arg(mastered).arg(total));
}

// 把一批新词条追加到表格末尾
void LanguageTab::appendRows(const QVector<VocabEntry> &page)
{
    const int start = m_table->rowCount();
    m_table->setRowCount(start + page.size());
    for (int i = 0; i < page.size(); ++i)
        styleRow(start + i, page.at(i));
}

// 渲染单行：序号、词语(带●/○)、读音、中文、类别、例句，按已学/未学配色
void LanguageTab::styleRow(int row, const VocabEntry &e)
{
    QColor bg, fg, dot;
    if (e.learned) { bg = QColor(0x1E,0x3D,0x2A); fg = QColor(0xC5,0xE8,0xC8); dot = QColor(0x2E,0x9E,0x4F); }
    else           { bg = QColor(0x47,0x28,0x2A); fg = QColor(0xF0,0xCB,0xC7); dot = QColor(0xD0,0x34,0x2C); }

    auto makeItem = [&](const QString &txt, const QColor &color) {
        auto *it = new QTableWidgetItem(txt);
        it->setBackground(QBrush(bg));
        it->setForeground(QBrush(color));
        return it;
    };

    m_table->setItem(row, 0, makeItem(QString::number(e.seq), fg));
    m_table->setItem(row, 1, makeItem((e.learned ? "● " : "○ ") + e.word, dot));
    m_table->setItem(row, 2, makeItem(e.kana, fg));
    m_table->setItem(row, 3, makeItem(e.meaning, fg));
    m_table->setItem(row, 4, makeItem(e.category, fg));
    m_table->setItem(row, 5, makeItem(e.example, fg));
}

bool LanguageTab::isLearned(const VocabEntry &e) const
{
    const VocabSet &set = currentSet();
    QSqlQuery q(vocabDb());
    q.prepare(QStringLiteral("SELECT learned FROM vocab WHERE language=? AND level=? AND word=?;"));
    q.addBindValue(set.language);
    q.addBindValue(set.level);
    q.addBindValue(e.word);
    if (q.exec() && q.next())
        return q.value(0).toInt() != 0;
    return false;
}

void LanguageTab::setLearned(const VocabEntry &e, bool on)
{
    const VocabSet &set = currentSet();
    QSqlQuery q(vocabDb());
    q.prepare(QStringLiteral("UPDATE vocab SET learned=? WHERE language=? AND level=? AND word=?;"));
    q.addBindValue(on ? 1 : 0);
    q.addBindValue(set.language);
    q.addBindValue(set.level);
    q.addBindValue(e.word);
    q.exec();
    // 同步上报到语言服务（首次标记已学 +1 积分，计入全用户排名）
    reportProgress(e, on);
}

QString LanguageTab::langCodeFor(int setIndex) const
{
    if (setIndex < 0 || setIndex >= m_vocabSets.size())
        return QStringLiteral("en");
    // 按“语言显示名”取语言码（新增语言时在此登记）
    static const QHash<QString, QString> codeMap = {
        {"英语", "en"},
        {"日语", "ja"},
        {"西班牙语", "es"},
        {"德语", "de"},
    };
    return codeMap.value(m_vocabSets.at(setIndex).language, QStringLiteral("en"));
}

void LanguageTab::openDetail(int row)
{
    if (row < 0 || row >= m_displayed.size())
        return;
    // 值拷贝，避免期间隐式共享 data detach 导致引用悬垂闪退
    const VocabEntry e = m_displayed.at(row);
    const int idx = m_langSel->currentIndex();
    VocabDetailDialog dlg(e, langCodeFor(idx), isLearned(e), this);
    dlg.exec();
    // 对话框关闭后，同步掌握状态到数据库并刷新该行与统计
    setLearned(e, dlg.learned());
    m_displayed[row].learned = isLearned(e);
    styleRow(row, m_displayed.at(row));
    updateMastered();
}

void LanguageTab::onItemDoubleClicked(int row, int)
{
    openDetail(row);
}

// 构建一个词条详情对话框：展示词/读音/释义/类别/例句，支持在线发音与已学切换
VocabDetailDialog::VocabDetailDialog(const VocabEntry &entry,
                                     const QString &langCode,
                                     bool learned,
                                     QWidget *parent)
    : QDialog(parent)
    , m_entry(entry)
    , m_langCode(langCode)
    , m_learned(learned)
{
    setWindowTitle(QStringLiteral("词条详情"));
    setMinimumWidth(420);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);

    auto *wordRow = new QHBoxLayout();
    auto *wordLabel = new QLabel(m_entry.word);
    QFont wf = wordLabel->font();
    wf.setPointSize(20);
    wf.setBold(true);
    wordLabel->setFont(wf);
    wordLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    wordRow->addWidget(wordLabel, 1);
    auto *copyBtn = new QPushButton("📋 复制");
    copyBtn->setCursor(Qt::PointingHandCursor);
    wordRow->addWidget(copyBtn);
    auto *playBtn = new QPushButton("🔊 播放发音");
    wordRow->addWidget(playBtn);
    root->addLayout(wordRow);

    auto *kanaLabel = new QLabel(QStringLiteral("%1:  %2")
                                 .arg(QStringLiteral("读音"), m_entry.kana));
    kanaLabel->setStyleSheet("color:#4a5568;font-size:14px;");
    kanaLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(kanaLabel);

    if (!m_entry.category.isEmpty()) {
        auto *catLabel = new QLabel(QStringLiteral("类别:  %1").arg(m_entry.category));
        catLabel->setStyleSheet("color:#718096;");
        catLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        root->addWidget(catLabel);
    }

    auto *sep = new QLabel(QStringLiteral("—— 释义 ——"));
    sep->setStyleSheet("color:#a0aec0;");
    root->addWidget(sep);
    auto *meaningLabel = new QLabel(m_entry.meaning);
    meaningLabel->setWordWrap(true);
    meaningLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    meaningLabel->setStyleSheet("font-size:16px;");
    root->addWidget(meaningLabel);

    if (!m_entry.example.isEmpty()) {
        auto *sep2 = new QLabel(QStringLiteral("—— 例句 ——"));
        sep2->setStyleSheet("color:#a0aec0; margin-top:8px;");
        root->addWidget(sep2);
        auto *exampleLabel = new QLabel(m_entry.example);
        exampleLabel->setWordWrap(true);
        exampleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        exampleLabel->setStyleSheet("color:#2d3748;");
        root->addWidget(exampleLabel);
    }

    auto *btnRow = new QHBoxLayout();
    m_statusLabel = new QLabel(m_learned ? "● 已学习" : "○ 未学习");
    m_statusLabel->setStyleSheet(m_learned
        ? "color:#2e7d32;font-weight:bold;"
        : "color:#c62828;font-weight:bold;");
    btnRow->addWidget(m_statusLabel);
    btnRow->addStretch();
    m_learnBtn = new QPushButton(m_learned ? "标记为未学习" : "标记为已学习");
    btnRow->addWidget(m_learnBtn);
    root->addLayout(btnRow);

    auto *closeBtn = new QPushButton("关闭");
    closeBtn->setDefault(true);
    root->addWidget(closeBtn, 0, Qt::AlignRight);

    // 复制全部字段（词语/读音/类别/释义/例句）到剪贴板
    connect(copyBtn, &QPushButton::clicked, this, [this]() {
        QString text = m_entry.word;
        if (!m_entry.kana.isEmpty())
            text += QStringLiteral("  [%1]").arg(m_entry.kana);
        if (!m_entry.category.isEmpty())
            text += QStringLiteral("  (%1)").arg(m_entry.category);
        text += QStringLiteral("\n释义: %1").arg(m_entry.meaning);
        if (!m_entry.example.isEmpty())
            text += QStringLiteral("\n例句: %1").arg(m_entry.example);
        QApplication::clipboard()->setText(text);
    });

    // 多媒体对象延迟创建：真正播放时才 new，避免无音频后端环境一开/一关对话框即崩溃
    connect(playBtn, &QPushButton::clicked, this, [playBtn, this]() {
        ensurePlayer(playBtn);
        playSound();
    });
    connect(m_learnBtn, &QPushButton::clicked, this, &VocabDetailDialog::toggleLearned);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
}

void VocabDetailDialog::toggleLearned()
{
    m_learned = !m_learned;
    m_statusLabel->setText(m_learned ? "● 已学习" : "○ 未学习");
    m_statusLabel->setStyleSheet(m_learned
        ? "color:#2e7d32;font-weight:bold;"
        : "color:#c62828;font-weight:bold;");
    m_learnBtn->setText(m_learned ? "标记为未学习" : "标记为已学习");
}

void VocabDetailDialog::ensurePlayer(QPushButton *playBtn)
{
    if (m_player)
        return;
    m_audioOut = new QAudioOutput(this);
    m_player = new QMediaPlayer(this);
    m_player->setAudioOutput(m_audioOut);
    connect(m_player, &QMediaPlayer::playbackStateChanged, this,
            [playBtn](QMediaPlayer::PlaybackState st) {
                if (playBtn)
                    playBtn->setEnabled(st != QMediaPlayer::PlayingState);
            });
}

void VocabDetailDialog::releasePlayer()
{
    if (m_player)
        m_player->stop();
    delete m_player;
    m_player = nullptr;
    delete m_audioOut;
    m_audioOut = nullptr;
}

void VocabDetailDialog::playSound()
{
    if (!m_player || !m_audioOut)
        return;
    // 在线发音：Google TTS，按语言返回对应 mp3
    const QUrl ttsUrl(QStringLiteral(
        "https://translate.google.com/translate_tts?ie=UTF-8&client=tw-ob"
        "&tl=%1&q=%2")
        .arg(m_langCode, QUrl::toPercentEncoding(m_entry.word)));
    QNetworkRequest req(ttsUrl);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("Mozilla/5.0 (Windows NT 10.0; Win64; x64)"));
    QNetworkReply *rep = AppNetwork::instance()->get(req);
    connect(rep, &QNetworkReply::finished, this, [this, rep, ttsUrl]() {
        rep->deleteLater();
        if (rep->error() != QNetworkReply::NoError) {
            if (m_retryLeft > 0) {   // 偶尔被限流时重试一次
                --m_retryLeft;
                m_player->setSource(QUrl());
                playSound();
            }
            return;
        }
        const QByteArray data = rep->readAll();
        if (data.isEmpty())
            return;
        // 写入临时文件后播放（QMediaPlayer 对本地文件最稳定）
        static quint64 seq = 0;
        ++seq;
        const QString tmp = QDir::temp().filePath(
            QStringLiteral("vocab_tts_%1_%2.mp3")
                .arg(QString::number(reinterpret_cast<quintptr>(this), 16))
                .arg(seq));
        QFile f(tmp);
        if (!f.open(QIODevice::WriteOnly))
            return;
        f.write(data);
        f.close();
        m_player->setSource(QUrl::fromLocalFile(tmp));
        m_player->play();
        Q_UNUSED(ttsUrl)
    });
}