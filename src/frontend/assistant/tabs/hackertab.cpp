#include "hackertab.h"
#include "networktab.h"
#include "packettab.h"
#include "../platform/platforminfo.h"

#include <QTabWidget>
#include <QVBoxLayout>
#include <QLabel>

HackerTab::HackerTab(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    auto *title = new QLabel("黑客");
    QFont tf = title->font();
    tf.setPointSize(17);
    tf.setBold(true);
    title->setFont(tf);
    title->setStyleSheet("color:#e8eef5;");
    root->addWidget(title);

    auto *tabHost = new QTabWidget();
    tabHost->setDocumentMode(true);
    m_platform = createPlatformInfo();
    tabHost->addTab(new NetworkTab(m_platform), "网络测试");
    tabHost->addTab(new PacketTab(), "抓包");
    root->addWidget(tabHost, 1);
}

HackerTab::~HackerTab()
{
    delete m_platform;
}