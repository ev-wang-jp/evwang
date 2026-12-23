#include "audiotab.h"

#include <QMediaPlayer>
#include <QAudioOutput>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QFileDialog>
#include <QFileInfo>
#include <QUrl>
#include <QTime>

AudioTab::AudioTab(QWidget *parent)
    : QWidget(parent)
{
    m_player = new QMediaPlayer(this);
    m_output = new QAudioOutput(this);
    m_output->setVolume(0.8);
    m_player->setAudioOutput(m_output);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    auto *title = new QLabel(QStringLiteral("音频文件处理"));
    QFont tf = title->font();
    tf.setPointSizeF(14);
    tf.setBold(true);
    title->setFont(tf);
    root->addWidget(title);

    auto *bar = new QHBoxLayout;
    auto *openBtn = new QPushButton(QStringLiteral("打开音频"));
    openBtn->setStyleSheet(
        "QPushButton{background:#26466e;color:#fff;border:none;border-radius:6px;padding:7px 14px;}"
        "QPushButton:hover{background:#2f5685;}");
    openBtn->setCursor(Qt::PointingHandCursor);
    bar->addWidget(openBtn);
    bar->addStretch(1);

    m_playBtn = new QPushButton(QStringLiteral("▶ 播放"));
    m_stopBtn = new QPushButton(QStringLiteral("■ 停止"));
    for (auto *b : {m_playBtn, m_stopBtn}) {
        b->setStyleSheet(
            "QPushButton{background:#2f3946;color:#dfe6ee;border:none;border-radius:6px;padding:7px 14px;}"
            "QPushButton:hover{background:#3a4652;}");
        b->setCursor(Qt::PointingHandCursor);
    }
    m_playBtn->setEnabled(false);
    m_stopBtn->setEnabled(false);
    bar->addWidget(m_playBtn);
    bar->addWidget(m_stopBtn);
    root->addLayout(bar);

    m_title = new QLabel(QStringLiteral("未选择文件"));
    m_title->setStyleSheet(
        "background:#171d24;border:1px solid #2a323b;border-radius:6px;color:#dfe6ee;padding:8px;");
    m_title->setWordWrap(true);
    root->addWidget(m_title);

    m_meta = new QLabel(QStringLiteral("—"));
    m_meta->setStyleSheet("color:#8b95a1;");
    m_meta->setWordWrap(true);
    root->addWidget(m_meta);

    auto *timeRow = new QHBoxLayout;
    m_time = new QLabel(QStringLiteral("00:00 / 00:00"));
    m_time->setStyleSheet("color:#8b95a1;font-family:Consolas,monospace;");
    m_slider = new QSlider(Qt::Horizontal);
    m_slider->setRange(0, 0);
    m_slider->setEnabled(false);
    m_slider->setStyleSheet(
        "QSlider::groove:horizontal{height:6px;background:#2a323b;border-radius:3px;}"
        "QSlider::handle:horizontal{width:14px;background:#4a9eff;border-radius:7px;margin:-4px 0;}");
    timeRow->addWidget(m_slider, 1);
    timeRow->addWidget(m_time);
    root->addLayout(timeRow);
    root->addStretch(1);

    connect(openBtn, &QPushButton::clicked, this, &AudioTab::openFile);
    connect(m_playBtn, &QPushButton::clicked, this, &AudioTab::playPause);
    connect(m_stopBtn, &QPushButton::clicked, this, &AudioTab::stopPlay);
    connect(m_player, &QMediaPlayer::positionChanged, this, &AudioTab::updatePosition);
    connect(m_player, &QMediaPlayer::durationChanged, this, &AudioTab::updateDuration);
    connect(m_player, &QMediaPlayer::playbackStateChanged, this, &AudioTab::onPlayerStateChanged);
    connect(m_slider, &QSlider::sliderPressed, this, &AudioTab::onSliderPressed);
    connect(m_slider, &QSlider::sliderReleased, this, &AudioTab::onSliderReleased);
}

AudioTab::~AudioTab()
{
    m_player->stop();
}

void AudioTab::openFile()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择音频文件"), QDir::homePath(),
        QStringLiteral("音频文件 (*.mp3 *.wav *.ogg *.flac *.aac *.m4a *.wma);;所有文件 (*)"));
    if (path.isEmpty())
        return;
    m_player->stop();
    m_player->setSource(QUrl::fromLocalFile(path));
    m_playBtn->setEnabled(true);
    m_stopBtn->setEnabled(true);
    m_slider->setEnabled(true);
    updateInfo(path);
}

void AudioTab::updateInfo(const QString &path)
{
    const QFileInfo fi(path);
    m_title->setText(fi.fileName());
    const qint64 sizeKb = fi.size() / 1024;
    m_meta->setText(QStringLiteral("路径：%1\n大小：%2 KB · 类型：%3")
                        .arg(QDir::toNativeSeparators(path))
                        .arg(sizeKb)
                        .arg(fi.suffix().toUpper()));
}

void AudioTab::playPause()
{
    if (!m_player->source().isValid())
        return;
    if (m_player->playbackState() == QMediaPlayer::PlayingState) {
        m_player->pause();
        m_playBtn->setText(QStringLiteral("▶ 播放"));
    } else {
        m_player->play();
        m_playBtn->setText(QStringLiteral("⏸ 暂停"));
    }
}

void AudioTab::stopPlay()
{
    m_player->stop();
    m_playBtn->setText(QStringLiteral("▶ 播放"));
}

void AudioTab::updatePosition(qint64 pos)
{
    if (!m_seeking)
        m_slider->setValue(static_cast<int>(pos));
    const QString cur = QTime::fromMSecsSinceStartOfDay(static_cast<int>(pos)).toString("mm:ss");
    const QString full = QTime::fromMSecsSinceStartOfDay(
                             static_cast<int>(m_player->duration())).toString("mm:ss");
    m_time->setText(cur + QStringLiteral(" / ") + full);
}

void AudioTab::updateDuration(qint64 dur)
{
    m_slider->setRange(0, static_cast<int>(dur));
}

void AudioTab::onSliderPressed()
{
    m_seeking = true;
}

void AudioTab::onSliderReleased()
{
    m_seeking = false;
    m_player->setPosition(m_slider->value());
}

void AudioTab::onPlayerStateChanged()
{
    if (m_player->playbackState() == QMediaPlayer::PlayingState)
        m_playBtn->setText(QStringLiteral("⏸ 暂停"));
    else if (m_player->playbackState() == QMediaPlayer::StoppedState)
        m_playBtn->setText(QStringLiteral("▶ 播放"));
}