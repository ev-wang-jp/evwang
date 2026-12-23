#pragma once

// LOL 模块 - 数据面板（P1 接入层）
// 将 P0 移植过来的 LcuClient / LolServices 真正接到 UI，取代“只能看大图”的旧页数据源。
// 仅表达“要排位 / 对局 / 近期战绩”，拉到 JSON 后按源工程语义渲染，无第三方依赖。

#include <QScrollArea>

class QLabel;
class QPushButton;
class LcuClient;

namespace lol {
class LolServices;
class Overlay;
}

class LolPanel : public QScrollArea
{
    Q_OBJECT
public:
    explicit LolPanel(QWidget *parent = nullptr);

private slots:
    void refresh();

private:
    QLabel *m_status = nullptr;
    QLabel *m_ranked = nullptr;
    QLabel *m_live = nullptr;
    QLabel *m_history = nullptr;
    QLabel *m_review = nullptr;
    QLabel *m_ai = nullptr;
    QPushButton *m_overlayBtn = nullptr;
    QPushButton *m_refresh = nullptr;

    void appendStatus(const QString &s);
    void renderRanked();
    void renderLive();
    void renderHistory();
    void renderReview();
    void renderAdvice();
    QString adviceText() const;
    void refreshAll();

    ::lol::LolServices *m_services = nullptr;
    LcuClient *m_client = nullptr;
    ::lol::Overlay *m_overlay = nullptr;
};