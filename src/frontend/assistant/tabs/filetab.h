#ifndef FILETAB_H
#define FILETAB_H

#include <QWidget>

// 文件 Tab（独立顶层 tab）：集中处理 md / 图片 / 音频 / 十六进制 / 富文本 / 文件对比
class FileTab : public QWidget
{
    Q_OBJECT
public:
    explicit FileTab(QWidget *parent = nullptr);
};

#endif // FILETAB_H