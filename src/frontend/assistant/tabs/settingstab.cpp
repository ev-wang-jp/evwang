#include "settingstab.h"
#include "../common/appsettings.h"
#include "languagetab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QCheckBox>
#include <QGroupBox>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QMessageBox>
#include <QTabWidget>
#include <QSpinBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QFormLayout>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QInputDialog>
#include <QMessageBox>
#include <QSettings>
#include <QDialog>
#include <QDialogButtonBox>

namespace {
// 认证方式列使用下拉编辑（密码 / 密钥），提交时以文本写入单元格，由表格统一持久化
class AuthModeDelegate : public QStyledItemDelegate
{
public:
    explicit AuthModeDelegate(QObject *parent = nullptr) : QStyledItemDelegate(parent) {}
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &,
                          const QModelIndex &) const override
    {
        auto *cb = new QComboBox(parent);
        cb->addItems({"密码", "密钥"});
        return cb;
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override
    {
        if (auto *cb = qobject_cast<QComboBox *>(editor))
            cb->setCurrentText(index.data().toString());
    }
    void setModelData(QWidget *editor, QAbstractItemModel *model,
                      const QModelIndex &index) const override
    {
        if (auto *cb = qobject_cast<QComboBox *>(editor))
            model->setData(index, cb->currentText());
    }
};
}

SettingsTab::SettingsTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    auto *title = new QLabel("运行设置");
    title->setStyleSheet("font-size:17px;font-weight:bold;color:#e6e6e6;");
    root->addWidget(title);

    auto *tabs = new QTabWidget();
    tabs->setStyleSheet(
        "QTabWidget::pane{border:1px solid #30363d;background:#0d1117;}"
        "QTabBar::tab{background:#161b22;color:#8b95a1;padding:8px 16px;margin-right:2px;}"
        "QTabBar::tab:selected{background:#0d1117;color:#e6e6e6;border-bottom:2px solid #58a6ff;}");

    // ── 用户 ──
    auto *userTab = new QWidget;
    {
        auto *ul = new QVBoxLayout(userTab);
        ul->setContentsMargins(12, 12, 12, 12);
        ul->setSpacing(12);
        auto *grp = new QGroupBox("账号");
        grp->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                           "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *gl = new QVBoxLayout(grp);
        auto *tip = new QLabel("账号登录 / 激活请在「用户」主页操作，此处暂无独立配置项。");
        tip->setWordWrap(true);
        tip->setStyleSheet("color:#8b95a1;");
        gl->addWidget(tip);
        ul->addWidget(grp);
        ul->addStretch(1);
    }
    tabs->addTab(userTab, "用户");

    // ── 系统 ──
    auto *sysTab = new QWidget;
    {
        auto *sl = new QVBoxLayout(sysTab);
        sl->setContentsMargins(12, 12, 12, 12);
        sl->setSpacing(12);
        auto *box = new QGroupBox("自动刷新");
        box->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                           "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *gl = new QVBoxLayout(box);
        addBoolRowDefaultOff(AppSettings::keyProcess(), "进程 CPU 占用自动刷新", gl);
        sl->addWidget(box);
        sl->addStretch(1);
    }
    tabs->addTab(sysTab, "系统");

    // ── 远程 ──
    auto *remoteTab = new QWidget;
    {
        auto *rl = new QVBoxLayout(remoteTab);
        rl->setContentsMargins(12, 12, 12, 12);
        rl->setSpacing(12);

        buildRemoteConfigManager(rl);
        rl->addStretch(1);
    }
    tabs->addTab(remoteTab, "远程");

    // ── 分析 ──
    auto *analysisTab = new QWidget;
    {
        auto *al = new QVBoxLayout(analysisTab);
        al->setContentsMargins(12, 12, 12, 12);
        al->setSpacing(12);
        auto *box = new QGroupBox("代码分析");
        box->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                           "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *gl = new QVBoxLayout(box);
        addBoolRowDefaultOff(AppSettings::keyAnalysisAutoScan(), "拖入文件夹后自动扫描分类", gl);
        al->addWidget(box);
        al->addStretch(1);
    }
    tabs->addTab(analysisTab, "分析");

    // ── 文件 ──
    auto *fileTab = new QWidget;
    {
        auto *fl = new QVBoxLayout(fileTab);
        fl->setContentsMargins(12, 12, 12, 12);
        fl->setSpacing(12);

        auto *box1 = new QGroupBox("浏览行为");
        box1->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                            "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *gl1 = new QVBoxLayout(box1);
        addBoolRowDefaultOff(AppSettings::keyFileSaveHistory(), "保存浏览历史", gl1);
        addBoolRowDefaultOff(AppSettings::keyFileShowHidden(), "显示隐藏文件", gl1);
        fl->addWidget(box1);

        auto *box2 = new QGroupBox("日志");
        box2->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                            "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *gl2 = new QVBoxLayout(box2);
        addBoolRowDefaultOff(AppSettings::keyLogTail(), "日志自动尾随(tail -f)", gl2);
        fl->addWidget(box2);
        fl->addStretch(1);
    }
    tabs->addTab(fileTab, "文件");

    // ── 黑客 ──
    auto *hackerTab = new QWidget;
    {
        auto *hl = new QVBoxLayout(hackerTab);
        hl->setContentsMargins(12, 12, 12, 12);
        hl->setSpacing(12);
        auto *grp = new QGroupBox("安全测试");
        grp->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                           "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *gl = new QVBoxLayout(grp);
        auto *tip = new QLabel("黑客工具的端口扫描、漏洞检测等参数请在各工具页面直接配置。\n"
                               "所有操作需确保已获得目标系统的合法授权。");
        tip->setWordWrap(true);
        tip->setStyleSheet("color:#8b95a1;");
        gl->addWidget(tip);
        hl->addWidget(grp);
        hl->addStretch(1);
    }
    tabs->addTab(hackerTab, "黑客");

    // ── 沟通 ──
    auto *commTab = new QWidget;
    {
        auto *cl = new QVBoxLayout(commTab);
        cl->setContentsMargins(12, 12, 12, 12);
        cl->setSpacing(12);
        auto *msg = new QGroupBox("消息");
        msg->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                           "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *ml = new QVBoxLayout(msg);
        addBoolRowDefaultOff(AppSettings::keyChatAutoScroll(), "新消息自动滚动到底部", ml);
        cl->addWidget(msg);

        auto *vid = new QGroupBox("直播/会议");
        vid->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                           "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *vl = new QVBoxLayout(vid);
        addBoolRowDefaultOff(AppSettings::keyVideoAutoCam(), "进入直播自动开启摄像头", vl);
        addBoolRowDefaultOff(AppSettings::keyVideoAutoMic(), "进入直播自动开启麦克风", vl);
        cl->addWidget(vid);
        cl->addStretch(1);
    }
    tabs->addTab(commTab, "沟通");

    // ── 工具 ──
    auto *toolTab = new QWidget;
    {
        auto *tl = new QVBoxLayout(toolTab);
        tl->setContentsMargins(12, 12, 12, 12);
        tl->setSpacing(12);
        auto *box = new QGroupBox("自动刷新");
        box->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                           "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *gl = new QVBoxLayout(box);
        addBoolRowDefaultOff(AppSettings::keySerial(), "串口端口自动刷新", gl);
        addBoolRowDefaultOff(AppSettings::keyColorPicker(), "屏幕取色实时抓屏", gl);
        tl->addWidget(box);
        tl->addStretch(1);
    }
    tabs->addTab(toolTab, "工具");

    // ── 娱乐 ──
    auto *funTab = new QWidget;
    {
        auto *fl = new QVBoxLayout(funTab);
        fl->setContentsMargins(12, 12, 12, 12);
        fl->setSpacing(12);

        auto *stock = new QGroupBox("股市");
        stock->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                             "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *sgl = new QVBoxLayout(stock);
        addBoolRowDefaultOff(AppSettings::keyStock(), "行情自动刷新", sgl);
        addStringRow(AppSettings::keyStockServer(), "行情服务器", sgl);
        fl->addWidget(stock);

        auto *lang = new QGroupBox("语言");
        lang->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                            "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *lgl = new QVBoxLayout(lang);
        auto *row = new QHBoxLayout();
        auto *syncBtn = new QPushButton("更新词库");
        syncBtn->setCursor(Qt::PointingHandCursor);
        syncBtn->setStyleSheet("padding:7px 22px;background:#2b6cb0;color:#fff;border-radius:6px;");
        connect(syncBtn, &QPushButton::clicked, this, [this]() {
            QString err;
            const int added = LanguageTab::syncVocabFromBackend(&err);
            if (added < 0) {
                QMessageBox::warning(this, QStringLiteral("更新词库"), err);
                return;
            }
            QMessageBox::information(this, QStringLiteral("更新词库"),
                QStringLiteral("已从后端同步 %1 条词条。").arg(added));
        });
        row->addWidget(syncBtn);
        row->addStretch();
        lgl->addLayout(row);
        fl->addWidget(lang);

        auto *game = new QGroupBox("游戏 · 英雄联盟");
        game->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                            "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
        auto *ggl = new QVBoxLayout(game);
        addStringRow(AppSettings::keyLeagueDir(), "客户端目录", ggl);
        addBoolRowDefaultOff(AppSettings::keyLeagueAutoStart(), "启动时自动拉起客户端", ggl);
        fl->addWidget(game);

        fl->addStretch(1);
    }
    tabs->addTab(funTab, "娱乐");

    // ── 智能体（放最后）──
    auto *aiTab = new QWidget;
    {
        auto *al = new QVBoxLayout(aiTab);
        al->setContentsMargins(12, 12, 12, 12);
        al->setSpacing(12);
        addAiSection(al);
        al->addStretch(1);
    }
    tabs->addTab(aiTab, "智能体");

    root->addWidget(tabs, 1);
}

void SettingsTab::addBoolRow(const QString &key, const QString &label, QVBoxLayout *target)
{
    auto *cfg = AppSettings::instance();
    auto *cb = new QCheckBox(label);
    cb->setStyleSheet("QCheckBox{color:#c9d1d9;}");
    cb->setChecked(cfg->boolValue(key));
    connect(cb, &QCheckBox::toggled, this, [cfg, key](bool on) {
        cfg->setBoolValue(key, on);
    });
    target->addWidget(cb);
}

void SettingsTab::addBoolRowDefaultOff(const QString &key, const QString &label, QVBoxLayout *target)
{
    auto *cfg = AppSettings::instance();
    auto *cb = new QCheckBox(label);
    cb->setStyleSheet("QCheckBox{color:#c9d1d9;}");
    cb->setChecked(cfg->boolValue(key, false));
    connect(cb, &QCheckBox::toggled, this, [cfg, key](bool on) {
        cfg->setBoolValue(key, on);
    });
    target->addWidget(cb);
}

void SettingsTab::addStringRow(const QString &key, const QString &label, QVBoxLayout *target)
{
    auto *cfg = AppSettings::instance();
    auto *row = new QHBoxLayout();
    auto *lbl = new QLabel(label + ":");
    lbl->setStyleSheet("color:#8b95a1;");
    row->addWidget(lbl);
    auto *edit = new QLineEdit(cfg->stringValue(key));
    edit->setClearButtonEnabled(true);
    edit->setStyleSheet("QLineEdit{background:#0d1117;color:#e6edf5;border:1px solid #30363d;"
                        "border-radius:6px;padding:6px 10px;}");
    row->addWidget(edit, 1);
    connect(edit, &QLineEdit::editingFinished, this, [cfg, key, edit]() {
        cfg->setStringValue(key, edit->text().trimmed());
    });
    target->addLayout(row);
}

void SettingsTab::addPortRow(const QString &key, const QString &label, QVBoxLayout *target)
{
    auto *cfg = AppSettings::instance();
    auto *row = new QHBoxLayout();
    auto *lbl = new QLabel(label + ":");
    lbl->setStyleSheet("color:#8b95a1;");
    row->addWidget(lbl);
    auto *spin = new QSpinBox();
    spin->setRange(1, 65535);
    spin->setValue(cfg->stringValue(key, "22").toInt());
    spin->setStyleSheet("QSpinBox{background:#0d1117;color:#e6edf5;border:1px solid #30363d;"
                        "border-radius:6px;padding:4px 8px;}");
    row->addWidget(spin, 1);
    connect(spin, &QSpinBox::editingFinished, this, [cfg, key, spin]() {
        cfg->setStringValue(key, QString::number(spin->value()));
    });
    target->addLayout(row);
}

void SettingsTab::addAiSection(QVBoxLayout *mainLayout)
{
    auto *cfg = AppSettings::instance();

    // ── 模型配置区 ──
    auto *group = new QGroupBox("AI 接口配置");
    group->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                         "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
    auto *gl = new QVBoxLayout(group);
    gl->setSpacing(10);

    // 模型选择
    auto *modelRow = new QHBoxLayout();
    auto *lblModel = new QLabel("默认模型:");
    lblModel->setStyleSheet("color:#8b95a1;");
    modelRow->addWidget(lblModel);
    m_model = new QComboBox();
    m_model->setStyleSheet("QComboBox{background:#0d1117;color:#e6edf5;border:1px solid #30363d;"
                           "border-radius:6px;padding:6px 10px;min-width:200px;}");
    const auto presets = cfg->aiPresets();
    for (const auto &p : presets)
        m_model->addItem(p.name);
    const QString saved = cfg->aiModel();
    const int idx = m_model->findText(saved);
    m_model->setCurrentIndex(idx < 0 ? 0 : idx);
    modelRow->addWidget(m_model, 1);
    gl->addLayout(modelRow);

    // API Key
    auto *keyRow = new QHBoxLayout();
    auto *lblKey = new QLabel("API Key:");
    lblKey->setStyleSheet("color:#8b95a1;");
    keyRow->addWidget(lblKey);
    m_apiKey = new QLineEdit();
    m_apiKey->setEchoMode(QLineEdit::Password);
    m_apiKey->setPlaceholderText("输入 API Key，点击保存后生效");
    m_apiKey->setText(cfg->aiApiKey());
    m_apiKey->setStyleSheet("QLineEdit{background:#0d1117;color:#e6edf5;border:1px solid #30363d;"
                            "border-radius:6px;padding:6px 10px;}");
    keyRow->addWidget(m_apiKey, 1);
    gl->addLayout(keyRow);

    // 显示/隐藏 Key 按钮
    auto *toggleBtn = new QPushButton("显示");
    toggleBtn->setCheckable(true);
    toggleBtn->setStyleSheet("QPushButton{background:#21262d;color:#8b95a1;border:1px solid #30363d;"
                            "border-radius:6px;padding:6px 12px;}"
                            "QPushButton:checked{background:#30363d;color:#e6e6e6;}");
    connect(toggleBtn, &QPushButton::toggled, this, [this, toggleBtn](bool show) {
        m_apiKey->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
        toggleBtn->setText(show ? "隐藏" : "显示");
    });
    keyRow->addWidget(toggleBtn);

    // 保存按钮
    auto *saveRow = new QHBoxLayout();
    saveRow->addStretch(1);
    auto *saveBtn = new QPushButton("💾 保存配置");
    saveBtn->setCursor(Qt::PointingHandCursor);
    saveBtn->setStyleSheet("QPushButton{background:#238636;color:#fff;border:none;border-radius:6px;"
                           "padding:8px 24px;font-size:13px;font-weight:bold;}"
                           "QPushButton:hover{background:#2ea043;}");
    auto *saveTip = new QLabel("");
    saveTip->setStyleSheet("color:#3fb950;font-size:12px;");
    connect(saveBtn, &QPushButton::clicked, this, [this, cfg, saveTip]() {
        cfg->setAiModel(m_model->currentText());
        cfg->setAiApiKey(m_apiKey->text().trimmed());
        saveTip->setText("✓ 已保存，立即生效");
        QTimer::singleShot(3000, saveTip, [saveTip]() { saveTip->setText(""); });
    });
    saveRow->addWidget(saveTip);
    saveRow->addWidget(saveBtn);
    gl->addLayout(saveRow);

    mainLayout->addWidget(group);

    // ── 模型策略表 ──
    auto *tableGroup = new QGroupBox("当前模型策略（模型 → 供应商映射）");
    tableGroup->setStyleSheet("QGroupBox{color:#e6e6e6;border:1px solid #30363d;border-radius:6px;margin-top:8px;}"
                             "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}");
    auto *tgl = new QVBoxLayout(tableGroup);

    auto *table = new QTableWidget(AppSettings::aiPresets().size(), 3);
    table->setStyleSheet(
        "QTableWidget{background:#0d1117;color:#c9d1d9;border:1px solid #30363d;gridline-color:#21262d;}"
        "QHeaderView::section{background:#161b22;color:#8b95a1;border:none;padding:6px;"
        "border-right:1px solid #21262d;border-bottom:1px solid #30363d;}");
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->setHorizontalHeaderLabels({"模型名称", "供应商", "状态"});
    table->verticalHeader()->setVisible(false);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);

    const QString currentModel = cfg->aiModel();
    int row = 0;
    for (const auto &p : AppSettings::aiPresets()) {
        auto *nameItem = new QTableWidgetItem(p.name);
        auto *providerItem = new QTableWidgetItem(p.provider);
        auto *statusItem = new QTableWidgetItem(p.name == currentModel ? "● 当前使用" : "○ 可用");
        if (p.name == currentModel) {
            nameItem->setForeground(QBrush(QColor("#58a6ff")));
            statusItem->setForeground(QBrush(QColor("#3fb950")));
        }
        table->setItem(row, 0, nameItem);
        table->setItem(row, 1, providerItem);
        table->setItem(row, 2, statusItem);
        row++;
    }
    table->resizeRowsToContents();
    tgl->addWidget(table);

    auto *hint = new QLabel("💡 说明：API Key 是全局共用的，后端会根据所选模型自动路由到对应供应商。\n"
                            "如果某个模型报 401 错误，请检查该供应商的 Key 是否有效。");
    hint->setWordWrap(true);
    hint->setStyleSheet("color:#8b95a1;font-size:12px;padding:4px 0;");
    tgl->addWidget(hint);

    mainLayout->addWidget(tableGroup);
}

void SettingsTab::buildRemoteConfigManager(QVBoxLayout *target)
{
    m_remoteTable = new QTableWidget(0, 5);
    m_remoteTable->setStyleSheet(
        "QTableWidget{background:#0d1117;color:#c9d1d9;border:1px solid #30363d;gridline-color:#21262d;}"
        "QHeaderView::section{background:#161b22;color:#8b95a1;border:none;padding:8px;"
        "border-right:1px solid #21262d;border-bottom:1px solid #30363d;}"
        "QTableWidget::item{padding:6px;}"
        "QTableWidget::item:selected{background:#26466e;color:#fff;}");
    m_remoteTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_remoteTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_remoteTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_remoteTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_remoteTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_remoteTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_remoteTable->setHorizontalHeaderLabels({"主机 IP", "用户名", "端口", "认证方式", "备注"});
    m_remoteTable->verticalHeader()->setVisible(false);
    m_remoteTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    // 可编辑：双击单元格即可修改；认证方式列以下拉选择；修改后自动回写配置
    m_remoteTable->setEditTriggers(QAbstractItemView::DoubleClicked
                                   | QAbstractItemView::EditKeyPressed);
    m_remoteTable->setItemDelegateForColumn(3, new AuthModeDelegate(m_remoteTable));
    connect(m_remoteTable, &QTableWidget::cellChanged, this,
            [this](int, int) { commitRemoteTableEdits(); });
    m_remoteTable->setMinimumHeight(200);
    m_remoteTable->setAlternatingRowColors(true);
    m_remoteTable->setStyleSheet(m_remoteTable->styleSheet() +
        "QTableWidget{alternate-background-color:#11161d;}");
    target->addWidget(m_remoteTable, 1);

    auto *btnRow = new QHBoxLayout();
    btnRow->setSpacing(10);
    m_remoteAddBtn = new QPushButton("＋ 新建连接");
    m_remoteAddBtn->setCursor(Qt::PointingHandCursor);
    m_remoteAddBtn->setFixedHeight(34);
    m_remoteAddBtn->setStyleSheet(
        "QPushButton{background:#238636;color:#fff;border:none;border-radius:6px;padding:0 20px;font-size:13px;}"
        "QPushButton:hover{background:#2ea043;}");
    m_remoteDelBtn = new QPushButton("🗑 删除");
    m_remoteDelBtn->setCursor(Qt::PointingHandCursor);
    m_remoteDelBtn->setFixedHeight(34);
    m_remoteDelBtn->setStyleSheet(
        "QPushButton{background:transparent;color:#c9d1d9;border:1px solid #30363d;border-radius:6px;padding:0 20px;font-size:13px;}"
        "QPushButton:hover{background:#21262d;color:#e5484d;border-color:#e5484d;}");
    btnRow->addWidget(m_remoteAddBtn);
    btnRow->addWidget(m_remoteDelBtn);
    btnRow->addStretch(1);
    target->addLayout(btnRow);

    connect(m_remoteAddBtn, &QPushButton::clicked, this, [this]() {
        QDialog dlg(this);
        dlg.setWindowTitle("新建远程连接");
        dlg.setFixedWidth(420);
        dlg.setStyleSheet(
            "QDialog{background:#1a2027;}"
            "QLabel{color:#9aa7b5;font-size:13px;}"
            "QLineEdit,QSpinBox{background:#14191f;color:#e6edf5;border:1px solid #2a333d;"
            "border-radius:6px;padding:0 10px;font-size:14px;min-height:34px;}"
            "QLineEdit:focus,QSpinBox:focus{border-color:#4a9eff;}"
            "QPushButton{border-radius:6px;padding:8px 24px;font-size:13px;}"
            "QPushButton#okBtn{background:#238636;color:#fff;}"
            "QPushButton#okBtn:hover{background:#2ea043;}"
            "QPushButton#cancelBtn{background:transparent;color:#c9d1d9;border:1px solid #30363d;}"
            "QPushButton#cancelBtn:hover{background:#21262d;}");

        auto *lay = new QVBoxLayout(&dlg);
        lay->setContentsMargins(24, 20, 24, 20);
        lay->setSpacing(14);

        auto *title = new QLabel("新建远程连接");
        QFont tf = title->font(); tf.setPointSize(16); tf.setBold(true);
        title->setFont(tf);
        title->setStyleSheet("color:#e8eef5;");
        lay->addWidget(title);

        auto *form = new QFormLayout();
        form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        form->setHorizontalSpacing(14);
        form->setVerticalSpacing(12);

        auto *hostEdit = new QLineEdit();
        hostEdit->setPlaceholderText("如 192.168.1.100");
        form->addRow("主机 IP:", hostEdit);

        auto *userEdit = new QLineEdit("root");
        form->addRow("用户名:", userEdit);

        auto *portBox = new QSpinBox();
        portBox->setRange(1, 65535);
        portBox->setValue(22);
        form->addRow("端口:", portBox);

        auto *authBox = new QComboBox();
        authBox->addItems({"密码", "密钥"});
        authBox->setStyleSheet("QComboBox{background:#14191f;color:#e6edf5;border:1px solid #2a333d;"
            "border-radius:6px;padding:0 10px;font-size:14px;min-height:34px;}"
            "QComboBox:focus{border-color:#4a9eff;}"
            "QComboBox QAbstractItemView{background:#14191f;color:#e6edf5;"
            "border:1px solid #2a333d;selection-background-color:#26466e;}");
        form->addRow("认证方式:", authBox);

        // 认证方式与凭证输入区域联动：密码认证只显示密码框，密钥认证只显示私钥路径框
        auto *credStack = new QStackedWidget();
        auto *pwdPage = new QWidget();
        pwdPage->setStyleSheet("background:transparent;");
        auto *pwdLay = new QVBoxLayout(pwdPage);
        pwdLay->setContentsMargins(0, 0, 0, 0);
        pwdLay->setSpacing(6);
        auto *passEdit = new QLineEdit();
        passEdit->setEchoMode(QLineEdit::Password);
        passEdit->setPlaceholderText("输入目标主机的登录密码");
        auto *pwdHint = new QLabel("密码认证：使用账号 + 密码登录");
        pwdHint->setStyleSheet("color:#8b95a1;font-size:11px;");
        pwdLay->addWidget(passEdit);
        pwdLay->addWidget(pwdHint);

        auto *keyPage = new QWidget();
        keyPage->setStyleSheet("background:transparent;");
        auto *keyLay = new QVBoxLayout(keyPage);
        keyLay->setContentsMargins(0, 0, 0, 0);
        keyLay->setSpacing(6);
        auto *keyEdit = new QLineEdit();
        keyEdit->setPlaceholderText("私钥文件路径，如 C:\\Users\\xx\\.ssh\\id_rsa");
        auto *keyHint = new QLabel("密钥认证：选择 OpenSSH 私钥文件");
        keyHint->setStyleSheet("color:#8b95a1;font-size:11px;");
        keyLay->addWidget(keyEdit);
        keyLay->addWidget(keyHint);

        credStack->addWidget(pwdPage);
        credStack->addWidget(keyPage);
        form->addRow(credStack);
        connect(authBox, &QComboBox::currentIndexChanged, credStack,
                &QStackedWidget::setCurrentIndex);

        auto *noteEdit = new QLineEdit();
        noteEdit->setPlaceholderText("可选，方便识别（如：办公室文件服务器）");
        form->addRow("备注:", noteEdit);

        lay->addLayout(form);

        auto *btnRow = new QHBoxLayout();
        btnRow->addStretch(1);
        auto *cancelBtn = new QPushButton("取消");
        cancelBtn->setObjectName("cancelBtn");
        cancelBtn->setCursor(Qt::PointingHandCursor);
        auto *okBtn = new QPushButton("保存");
        okBtn->setObjectName("okBtn");
        okBtn->setCursor(Qt::PointingHandCursor);
        btnRow->addWidget(cancelBtn);
        btnRow->addWidget(okBtn);
        lay->addLayout(btnRow);

        connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
        connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
        hostEdit->setFocus();

        if (dlg.exec() != QDialog::Accepted) return;
        const QString host = hostEdit->text().trimmed();
        if (host.isEmpty()) return;
        const QString user = userEdit->text().trimmed();
        const int port = portBox->value();

        QSettings s;
        QList<QStringList> rows;
        const int n = s.value("remote/history/count", 0).toInt();
        for (int i = 0; i < n; ++i) {
            const QString h = s.value(QString("remote/history/%1/host").arg(i)).toString();
            const QString u = s.value(QString("remote/history/%1/user").arg(i)).toString();
            const int p = s.value(QString("remote/history/%1/port").arg(i), 22).toInt();
            if (h == host && u == user) continue;
            rows.append({h, u, QString::number(p),
                         s.value(QString("remote/history/%1/pass").arg(i)).toString(),
                         s.value(QString("remote/history/%1/mode").arg(i)).toString(),
                         s.value(QString("remote/history/%1/key").arg(i)).toString(),
                         s.value(QString("remote/history/%1/note").arg(i)).toString()});
        }
        const bool useKey = authBox->currentIndex() == 1;
        const QString pass = useKey ? QString() : passEdit->text();
        const QString key  = useKey ? keyEdit->text().trimmed() : QString();
        rows.prepend({host, user, QString::number(port), pass,
                      useKey ? "1" : "0", key, noteEdit->text().trimmed()});
        s.setValue("remote/history/count", rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            const QStringList &r = rows.at(i);
            s.setValue(QString("remote/history/%1/host").arg(i), r.at(0));
            s.setValue(QString("remote/history/%1/user").arg(i), r.at(1));
            s.setValue(QString("remote/history/%1/port").arg(i), r.at(2).toInt());
            s.setValue(QString("remote/history/%1/pass").arg(i), r.at(3));
            s.setValue(QString("remote/history/%1/mode").arg(i), r.at(4));
            s.setValue(QString("remote/history/%1/key").arg(i), r.at(5));
            s.setValue(QString("remote/history/%1/note").arg(i), r.size() > 6 ? r.at(6) : QString());
        }
        s.sync();
        refreshRemoteConfigTable();
    });

    connect(m_remoteDelBtn, &QPushButton::clicked, this, [this]() {
        const int row = m_remoteTable->currentRow();
        if (row < 0) {
            QMessageBox::information(this, "删除", "请先在列表中选中要删除的连接。");
            return;
        }
        QSettings s;
        QList<QStringList> rows;
        const int n = s.value("remote/history/count", 0).toInt();
        for (int i = 0; i < n; ++i) {
            if (i == row) continue;
            rows.append({s.value(QString("remote/history/%1/host").arg(i)).toString(),
                         s.value(QString("remote/history/%1/user").arg(i)).toString(),
                         s.value(QString("remote/history/%1/port").arg(i)).toString(),
                         s.value(QString("remote/history/%1/pass").arg(i)).toString(),
                         s.value(QString("remote/history/%1/mode").arg(i)).toString(),
                         s.value(QString("remote/history/%1/key").arg(i)).toString(),
                         s.value(QString("remote/history/%1/note").arg(i)).toString()});
        }
        s.setValue("remote/history/count", rows.size());
        for (int i = 0; i < rows.size(); ++i) {
            const QStringList &r = rows.at(i);
            s.setValue(QString("remote/history/%1/host").arg(i), r.at(0));
            s.setValue(QString("remote/history/%1/user").arg(i), r.at(1));
            s.setValue(QString("remote/history/%1/port").arg(i), r.at(2).toInt());
            s.setValue(QString("remote/history/%1/pass").arg(i), r.at(3));
            s.setValue(QString("remote/history/%1/mode").arg(i), r.at(4));
            s.setValue(QString("remote/history/%1/key").arg(i), r.at(5));
            s.setValue(QString("remote/history/%1/note").arg(i), r.size() > 6 ? r.at(6) : QString());
        }
        s.sync();
        refreshRemoteConfigTable();
    });

    refreshRemoteConfigTable();
}

void SettingsTab::refreshRemoteConfigTable()
{
    if (!m_remoteTable) return;
    m_remoteBuildingTable = true;
    m_remoteTable->setRowCount(0);
    QSettings s;
    const int n = s.value("remote/history/count", 0).toInt();
    if (n > 0 && n <= 100) {
        for (int i = 0; i < n; ++i) {
            const QString host = s.value(QString("remote/history/%1/host").arg(i)).toString();
            if (host.isEmpty()) continue;
            const QString user = s.value(QString("remote/history/%1/user").arg(i)).toString();
            const QString port = s.value(QString("remote/history/%1/port").arg(i), 22).toString();
            const QString mode = s.value(QString("remote/history/%1/mode").arg(i), "0").toString();
            const QString note = s.value(QString("remote/history/%1/note").arg(i)).toString();
            const QString auth = (mode == "1") ? "密钥" : "密码";
            const QString noteText = note.isEmpty()
                ? QString("%1@%2:%3").arg(user, host, port)
                : note;

            const int row = m_remoteTable->rowCount();
            m_remoteTable->insertRow(row);
            m_remoteTable->setItem(row, 0, new QTableWidgetItem(host));
            m_remoteTable->setItem(row, 1, new QTableWidgetItem(user));
            m_remoteTable->setItem(row, 2, new QTableWidgetItem(port));
            m_remoteTable->setItem(row, 3, new QTableWidgetItem(auth));
            auto *noteItem = new QTableWidgetItem(noteText);
            noteItem->setFlags(noteItem->flags() & ~Qt::ItemIsEditable);
            m_remoteTable->setItem(row, 4, noteItem);
        }
    }
    m_remoteBuildingTable = false;
    m_remoteTable->resizeRowsToContents();
}

// 表格内直接编辑后回写配置：仅读表头可见列；密码/私钥等敏感字段原索引保留
void SettingsTab::commitRemoteTableEdits()
{
    if (!m_remoteTable || m_remoteBuildingTable)
        return;
    m_remoteBuildingTable = true;
    QSettings s;
    const int rows = m_remoteTable->rowCount();
    QList<QStringList> out;
    for (int i = 0; i < rows; ++i) {
        const auto *itemHost = m_remoteTable->item(i, 0);
        if (!itemHost) continue;
        const QString host = itemHost->text().trimmed();
        if (host.isEmpty()) continue;
        const QString user = m_remoteTable->item(i, 1) ? m_remoteTable->item(i, 1)->text().trimmed() : QString();
        int port = m_remoteTable->item(i, 2) ? m_remoteTable->item(i, 2)->text().toInt() : 22;
        if (port < 1 || port > 65535) port = 22;
        const QString authTxt = m_remoteTable->item(i, 3) ? m_remoteTable->item(i, 3)->text().trimmed() : QString();
        const QString mode = (authTxt == "密钥") ? "1" : "0";
        const QString pass = s.value(QString("remote/history/%1/pass").arg(i)).toString();
        const QString key = s.value(QString("remote/history/%1/key").arg(i)).toString();
        const QString storedNote = s.value(QString("remote/history/%1/note").arg(i)).toString();
        const QString derivedNote = user.isEmpty() ? host : QString("%1@%2:%3").arg(user, host).arg(port);
        // 备注未填写过则跟随主机/用户名/端口派生，避免改完主机后备注还是旧地址
        const QString note = storedNote.isEmpty() ? derivedNote
                                                  : s.value(QString("remote/history/%1/note").arg(i)).toString();
        out.append({host, user, QString::number(port), pass, mode, key, note});
    }
    m_remoteBuildingTable = false;
    s.setValue("remote/history/count", out.size());
    for (int i = 0; i < out.size(); ++i) {
        const QStringList &r = out.at(i);
        s.setValue(QString("remote/history/%1/host").arg(i), r.at(0));
        s.setValue(QString("remote/history/%1/user").arg(i), r.at(1));
        s.setValue(QString("remote/history/%1/port").arg(i), r.at(2).toInt());
        s.setValue(QString("remote/history/%1/pass").arg(i), r.at(3));
        s.setValue(QString("remote/history/%1/mode").arg(i), r.at(4));
        s.setValue(QString("remote/history/%1/key").arg(i), r.at(5));
        s.setValue(QString("remote/history/%1/note").arg(i), r.at(6));
    }
    s.sync();
    refreshRemoteConfigTable();
}