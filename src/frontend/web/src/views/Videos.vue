<template>
  <div class="videos-page">
    <div class="videos-header">
      <div class="header-left">
        <h2>视频点播</h2>
        <p class="subtitle">每个视频需消耗对应点数，支持在线播放与离线下载。</p>
      </div>
      <div class="header-points" v-if="remainingPoints !== null">
        <span class="points-label">当前余额</span>
        <span class="points-value">{{ remainingPoints }} 点</span>
      </div>
    </div>

    <div class="videos-grid" v-if="videos.length > 0">
      <div
        v-for="v in videos"
        :key="v.id"
        class="video-card"
        @click="playVideo(v)"
      >
        <div class="video-thumb">
          <el-icon class="play-icon"><VideoPlay /></el-icon>
          <span class="video-duration">{{ formatSize(v.size) }}</span>
        </div>
        <div class="video-info">
          <h3>{{ v.name }}</h3>
          <div class="video-meta">
            <span class="cost-badge">{{ v.points_cost }} 点/次</span>
          </div>
        </div>
        <div class="video-actions" @click.stop>
          <button class="action-btn play" @click="playVideo(v)">
            <el-icon><VideoPlay /></el-icon> 播放
          </button>
          <button class="action-btn dl" @click="downloadVideo(v)">
            <el-icon><Download /></el-icon> 下载
          </button>
        </div>
      </div>
    </div>

    <div class="empty-state" v-else>
      <el-icon class="empty-icon"><Film /></el-icon>
      <p>暂无视频文件</p>
      <p class="hint">请将 mp4 文件上传到 files/videos 目录</p>
    </div>

    <el-dialog
      v-model="playerVisible"
      :title="currentVideo?.name"
      width="860px"
      destroy-on-close
      @close="onClosePlayer"
      class="player-dialog"
    >
      <video
        v-if="streamUrl"
        ref="videoPlayer"
        :src="streamUrl"
        controls
        autoplay
        class="video-player"
      ></video>
      <div class="player-info" v-if="currentVideo">
        <div class="info-row">
          <span class="info-tag">本次消耗</span>
          <span class="info-value">{{ currentVideo.points_cost }} 点</span>
        </div>
        <div class="info-row" v-if="remainingPoints !== null">
          <span class="info-tag">剩余点数</span>
          <span class="info-value highlight">{{ remainingPoints }} 点</span>
        </div>
      </div>
    </el-dialog>
  </div>
</template>

<script setup>
import { ref, onMounted } from 'vue'
import { ElMessage, ElMessageBox } from 'element-plus'
import { VideoPlay, Film, Download } from '@element-plus/icons-vue'
import { api } from '../api'

const videos = ref([])
const playerVisible = ref(false)
const currentVideo = ref(null)
const streamUrl = ref('')
const remainingPoints = ref(null)
const videoPlayer = ref(null)

async function loadVideos() {
  try {
    const res = await api.get('/videos')
    videos.value = res.videos || []
  } catch (e) {
    ElMessage.error('加载视频列表失败')
  }
}

async function acquirePlayToken(v) {
  await ElMessageBox.confirm(
    `观看「${v.name}」将消耗 ${v.points_cost} 点，是否继续？`,
    '确认观看',
    { confirmButtonText: '确定', cancelButtonText: '取消', type: 'info' }
  )
  const res = await api.post('/videos/play', { filename: v.id })
  currentVideo.value = v
  streamUrl.value = res.stream_url
  remainingPoints.value = res.remaining_points
  return res
}

async function playVideo(v) {
  try {
    await acquirePlayToken(v)
    playerVisible.value = true
  } catch (e) {
    ElMessage.error(e.response?.data?.message || '观看失败，点数不足？')
  }
}

async function downloadVideo(v) {
  try {
    await ElMessageBox.confirm(
      `下载「${v.name}」将消耗 ${v.points_cost} 点，是否继续？`,
      '确认下载',
      { confirmButtonText: '确定下载', cancelButtonText: '取消', type: 'info' }
    )
    const res = await api.post('/videos/play', { filename: v.id })
    remainingPoints.value = res.remaining_points
    const a = document.createElement('a')
    a.href = res.stream_url + '&download=1'
    a.download = v.name + '.mp4'
    a.target = '_blank'
    document.body.appendChild(a)
    a.click()
    a.remove()
    ElMessage.success('已开始下载')
  } catch (e) {
    if (e === 'cancel') return
    ElMessage.error(e.response?.data?.message || '下载失败，点数不足？')
  }
}

function onClosePlayer() {
  streamUrl.value = ''
  currentVideo.value = null
}

function formatSize(bytes) {
  if (bytes < 1024 * 1024) return (bytes / 1024).toFixed(1) + ' KB'
  return (bytes / (1024 * 1024)).toFixed(1) + ' MB'
}

onMounted(() => {
  loadVideos()
})
</script>

<style scoped>
.videos-page {
  max-width: 1100px;
  margin: 0 auto;
  padding: 24px;
}

.videos-header {
  display: flex;
  justify-content: space-between;
  align-items: flex-start;
  margin-bottom: 28px;
}

.videos-header h2 {
  margin: 0 0 8px;
  font-size: 24px;
  font-weight: 700;
  background: linear-gradient(90deg, #38bdf8, #a78bfa);
  -webkit-background-clip: text;
  -webkit-text-fill-color: transparent;
  background-clip: text;
}

.subtitle {
  color: #8a93a6;
  margin: 0;
  font-size: 13px;
}

.header-points {
  display: flex;
  flex-direction: column;
  align-items: flex-end;
  padding: 10px 16px;
  background: rgba(56, 189, 248, 0.08);
  border: 1px solid rgba(56, 189, 248, 0.25);
  border-radius: 10px;
}

.points-label {
  font-size: 11px;
  color: #8a93a6;
}

.points-value {
  font-size: 18px;
  font-weight: 700;
  color: #38bdf8;
}

.videos-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(260px, 1fr));
  gap: 20px;
}

.video-card {
  background: rgba(15, 23, 42, 0.6);
  backdrop-filter: blur(10px);
  border: 1px solid rgba(56, 189, 248, 0.15);
  border-radius: 14px;
  overflow: hidden;
  cursor: pointer;
  transition: transform 0.25s, box-shadow 0.25s, border-color 0.25s;
}

.video-card:hover {
  transform: translateY(-4px);
  border-color: rgba(56, 189, 248, 0.45);
  box-shadow: 0 12px 32px rgba(56, 189, 248, 0.18);
}

.video-thumb {
  height: 150px;
  background: linear-gradient(135deg, #1e3a5f, #4c2a85);
  display: flex;
  align-items: center;
  justify-content: center;
  position: relative;
}

.play-icon {
  font-size: 52px;
  color: rgba(255, 255, 255, 0.85);
  transition: transform 0.25s;
}

.video-card:hover .play-icon {
  transform: scale(1.15);
}

.video-duration {
  position: absolute;
  bottom: 10px;
  right: 10px;
  padding: 2px 8px;
  background: rgba(0, 0, 0, 0.6);
  color: #e2e8f0;
  font-size: 11px;
  border-radius: 4px;
}

.video-info {
  padding: 14px 16px 8px;
}

.video-info h3 {
  margin: 0 0 8px;
  font-size: 14px;
  color: #e2e8f0;
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}

.video-meta {
  display: flex;
  align-items: center;
}

.cost-badge {
  padding: 2px 10px;
  background: rgba(167, 139, 250, 0.15);
  color: #a78bfa;
  font-size: 11px;
  border-radius: 10px;
}

.video-actions {
  display: flex;
  gap: 8px;
  padding: 12px 16px;
  border-top: 1px solid rgba(255, 255, 255, 0.06);
}

.action-btn {
  flex: 1;
  display: flex;
  align-items: center;
  justify-content: center;
  gap: 4px;
  padding: 7px 0;
  font-size: 12px;
  border: none;
  border-radius: 8px;
  cursor: pointer;
  transition: opacity 0.2s;
}

.action-btn:hover {
  opacity: 0.85;
}

.action-btn.play {
  background: rgba(56, 189, 248, 0.18);
  color: #38bdf8;
}

.action-btn.dl {
  background: rgba(16, 185, 129, 0.15);
  color: #10b981;
}

.empty-state {
  text-align: center;
  padding: 80px 20px;
  color: #8a93a6;
}

.empty-icon {
  font-size: 64px;
  margin-bottom: 16px;
}

.hint {
  font-size: 13px;
  margin-top: 8px;
  color: #64748b;
}

.video-player {
  width: 100%;
  max-height: 480px;
  background: #000;
  border-radius: 10px;
}

.player-info {
  margin-top: 14px;
  padding: 14px 16px;
  background: rgba(15, 23, 42, 0.5);
  border-radius: 10px;
}

.info-row {
  display: flex;
  justify-content: space-between;
  padding: 4px 0;
}

.info-tag {
  color: #8a93a6;
  font-size: 13px;
}

.info-value {
  color: #e2e8f0;
  font-size: 13px;
  font-weight: 600;
}

.info-value.highlight {
  color: #38bdf8;
}
</style>