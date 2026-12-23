#ifndef AUDIOTAB_H
#define AUDIOTAB_H

#include <QWidget>

class QMediaPlayer;
class QAudioOutput;
class QSlider;
class QLabel;
class QPushButton;

// 音频文件处理：可打开音频并播放/暂停/停止，显示时长与进度
class AudioTab : public QWidget
{
    Q_OBJECT
public:
    explicit AudioTab(QWidget *parent = nullptr);
    ~AudioTab() override;

private slots:
    void openFile();
    void playPause();
    void stopPlay();
    void updatePosition(qint64 pos);
    void updateDuration(qint64 dur);
    void onSliderPressed();
    void onSliderReleased();
    void onPlayerStateChanged();

private:
    void updateInfo(const QString &path);

private:
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_output = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_meta = nullptr;
    QLabel *m_time = nullptr;
    QSlider *m_slider = nullptr;
    QPushButton *m_playBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    bool m_seeking = false;
};

#endif // AUDIOTAB_H