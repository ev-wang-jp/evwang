#ifndef MDRENDER_H
#define MDRENDER_H

#include <QString>

// 轻量 Markdown -> HTML，供编辑器预览与 AI 聊天渲染共用
namespace MdRender {
// 返回整页 HTML 骨架（含样式）
QString pageHtml(const QString &body);
// 将 markdown 源文本转为 HTML 片段
QString render(const QString &md);
}

#endif // MDRENDER_H