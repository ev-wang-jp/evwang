#include "convtab.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QComboBox>
#include <QLineEdit>
#include <QLabel>
#include <QDoubleValidator>
#include <QVector>
#include <QPair>

namespace {
// factor: 该单位 -> 基准单位
const QList<QPair<QString,double>> unitsLen = {
    {"毫米 mm", 0.001}, {"厘米 cm", 0.01}, {"米 m", 1.0}, {"千米 km", 1000.0},
    {"英寸 in", 0.0254}, {"英尺 ft", 0.3048}, {"码 yd", 0.9144}, {"英里 mi", 1609.344} };
const QList<QPair<QString,double>> unitsStore = {
    {"字节 B", 1.0}, {"KB", 1024.0}, {"MB", 1048576.0}, {"GB", 1073741824.0},
    {"TB", 1099511627776.0}, {"KiB", 1024.0}, {"MiB", 1048576.0},
    {"GiB", 1073741824.0}, {"TiB", 1099511627776.0} };
const QList<QPair<QString,double>> unitsBandwidth = {
    {"Kbps", 1000.0}, {"Mbps", 1e6}, {"Gbps", 1e9},
    {"KB/s", 8000.0}, {"MB/s", 8e6}, {"GB/s", 8e9} }; // 以 bit/s 为基准
const QList<QPair<QString,double>> unitsTime = {
    {"毫秒", 0.001}, {"秒", 1.0}, {"分钟", 60.0}, {"小时", 3600.0},
    {"天", 86400.0}, {"周", 604800.0} };
}

ConvTab::ConvTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);

    auto *form = new QFormLayout();
    m_cat = new QComboBox();
    m_cat->addItems({"长度", "存储", "带宽", "时间", "温度"});
    form->addRow("类别:", m_cat);

    m_value = new QLineEdit("1");
    m_value->setValidator(new QDoubleValidator(this));
    form->addRow("数值:", m_value);

    m_from = new QComboBox();
    m_to = new QComboBox();
    form->addRow("从:", m_from);
    form->addRow("到:", m_to);
    root->addLayout(form);

    m_result = new QLabel("-");
    m_result->setStyleSheet("font-size:20px;font-weight:bold;color:#2aa198;");
    root->addWidget(m_result);

    rebuildUnits(0);
    connect(m_cat, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int i) { rebuildUnits(i); convert(); });
    connect(m_from, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &ConvTab::convert);
    connect(m_to, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &ConvTab::convert);
    connect(m_value, &QLineEdit::textChanged, this, &ConvTab::convert);
}

void ConvTab::rebuildUnits(int cat)
{
    m_from->clear(); m_to->clear();
    const QList<QPair<QString,double>> *units = &unitsLen;
    if (cat == 1) units = &unitsStore;
    else if (cat == 2) units = &unitsBandwidth;
    else if (cat == 3) units = &unitsTime;
    else if (cat == 4) { m_from->addItems({"摄氏度 °C", "华氏度 °F", "开尔文 K"}); m_to->addItems({"摄氏度 °C", "华氏度 °F", "开尔文 K"}); return; }
    for (auto &u : *units) {
        m_from->addItem(u.first);
        m_to->addItem(u.first);
    }
    if (m_from->count() > 1) m_from->setCurrentIndex(1); // 默认从基准上一级
}

void ConvTab::convert()
{
    // 类别切换时 rebuildUnits() 会 clear() 两个单位下拉框，期间其 currentIndex 为 -1，
    // 而 clear() 会立即触发 currentIndexChanged(-1) 进入这里，绝不能用 -1 去索引单位表。
    if (m_from->currentIndex() < 0 || m_to->currentIndex() < 0)
        return;
    bool ok = false;
    double v = m_value->text().toDouble(&ok);
    if (!ok) { m_result->setText("请输入有效数值"); return; }
    int cat = m_cat->currentIndex();
    if (cat == 4) {
        double c = toCelsius(v, m_from->currentIndex());
        m_result->setText(QString("%1").arg(fromCelsius(c, m_to->currentIndex()), 0, 'g', 6));
        return;
    }
    const QList<QPair<QString,double>> *units = &unitsLen;
    if (cat == 1) units = &unitsStore;
    else if (cat == 2) units = &unitsBandwidth;
    else if (cat == 3) units = &unitsTime;
    double base = v * units->at(m_from->currentIndex()).second;
    double out = base / units->at(m_to->currentIndex()).second;
    m_result->setText(QString("%1    %2").arg(out, 0, 'g', 8).arg(m_to->currentText().split(' ').first()));
}

double ConvTab::toCelsius(double v, int idx)
{
    if (idx == 0) return v;        // °C
    if (idx == 1) return (v - 32) * 5 / 9; // °F
    return v - 273.15;              // K
}

double ConvTab::fromCelsius(double c, int idx)
{
    if (idx == 0) return c;
    if (idx == 1) return c * 9 / 5 + 32;
    return c + 273.15;
}