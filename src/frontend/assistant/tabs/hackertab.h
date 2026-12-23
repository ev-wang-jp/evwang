#ifndef HACKERTAB_H
#define HACKERTAB_H

#include <QWidget>

class PlatformInfo;

// 黑客 Tab：网络测试（端口扫描/DNS/路由/IP/集成分析）与抓包
class HackerTab : public QWidget
{
    Q_OBJECT
public:
    explicit HackerTab(QWidget *parent = nullptr);
    ~HackerTab() override;

private:
    PlatformInfo *m_platform = nullptr;
};

#endif // HACKERTAB_H