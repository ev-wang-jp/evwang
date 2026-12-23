#pragma once

#include <QWidget>

class QLabel;

namespace lol {

/// 游戏原生覆盖层：无边框、置顶、无鼠标穿透问题的最小浮层。
/// 用于把“AI 建议 / 自动配”实时压到游戏画面上方。
class Overlay : public QWidget
{
    Q_OBJECT
public:
    explicit Overlay(QWidget *parent = nullptr);

    /// 重新填充内容并显示（若已显示则原地更新文本）。
    void showAdvice(const QString &text);

public slots:
    /// 切换显示/隐藏；隐藏时清空内容。
    void toggle();
    void hideOverlay();

protected:
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private:
    void place();
    QLabel *m_label = nullptr;
    bool m_visible = false;
};

} // namespace lol