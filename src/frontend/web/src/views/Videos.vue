<template>
  <div class="videos-page">
    <div class="videos-header">
      <h2>视频点播</h2>
      <p class="subtitle">每个视频需消耗对应点数，观看前请确认余额充足。</p>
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
        </div>
        <div class="video-info">
          <h3>{{ v.name }}</h3>
          <p class="video-meta">{{ formatSize(v.size) }} · {{ v.points_cost }} 点/次</p>
        </div>
      </div>
    </div>

    <div class="empty-state" v-else>
      <el-icon class="empty-icon"><Film /></el-icon>
      <p>暂无视频文件</p>
      <p class="hint">请将 mp4 文件上传到 files/videos 目录</p>
    </div>

    <!-- 播放器弹窗 -->
    <el-dialog
      v-model="playerVisible"
      :title="currentVideo?.name"
      width="800px"
      destroy-on-close
      @close="onClosePlayer"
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
        <p>本次消耗：{{ currentVideo.points_cost }} 点</p>
        <p v-if="remainingPoints !== null">剩余点数：{{ remainingPoints }} 点</p>
      </div>
    </el-dialog>
  </div>
</template>

<script setup>
import { ref, onMounted } from 'vue'
import { ElMessage, ElMessageBox } from 'element-plus'
import { VideoPlay, Film } from '@element-plus/icons-vue'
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

async function playVideo(v) {
  try {
    await ElMessageBox.confirm(
      `观看「${v.name}」将消耗 ${v.points_cost} 点，是否继续？`,
      '确认观看',
      { confirmButtonText: '确定', cancelButtonText: '取消', type: 'info' }
    )
  } catch {
    return
  }

  try {
    const res = await api.post('/videos/play', { filename: v.id })
    currentVideo.value = v
    streamUrl.value = res.stream_url
    remainingPoints.value = res.remaining_points
    playerVisible.value = true
  } catch (e) {
    ElMessage.error(e.response?.data?.message || '观看失败，点数不足？')
  }
}

function onClosePlayer() {
  streamUrl.value = ''
  currentVideo.value = null
  remainingPoints.value = null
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
  max-width: 1000px;
  margin: 0 auto;
  padding: 24px;
}

.videos-header {
  margin-bottom: 24px;
}

.videos-header h2 {
  margin: 0 0 8px;
  color: #1a1a2e;
}

.subtitle {
  color: #8a8a96;
  margin: 0;
}

.videos-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(240px, 1fr));
  gap: 20px;
}

.video-card {
  background: #fff;
  border-radius: 12px;
  overflow: hidden;
  cursor: pointer;
  transition: transform 0.2s, box-shadow 0.2s;
  box-shadow: 0 2px 8px rgba(0,0,0,0.08);
}

.video-card:hover {
  transform: translateY(-4px);
  box-shadow: 0 8px 24px rgba(0,0,0,0.15);
}

.video-thumb {
  height: 140px;
  background: linear-gradient(135deg, #667eea, #764ba2);
  display: flex;
  align-items: center;
  justify-content: center;
}

.play-icon {
  font-size: 48px;
  color: rgba(255,255,255,0.9);
}

.video-info {
  padding: 16px;
}

.video-info h3 {
  margin: 0 0 8px;
  font-size: 14px;
  color: #1a1a2e;
}

.video-meta {
  margin: 0;
  font-size: 12px;
  color: #8a8a96;
}

.empty-state {
  text-align: center;
  padding: 80px 20px;
  color: #8a8a96;
}

.empty-icon {
  font-size: 64px;
  margin-bottom: 16px;
}

.hint {
  font-size: 13px;
  margin-top: 8px;
}

.video-player {
  width: 100%;
  max-height: 450px;
  background: #000;
  border-radius: 8px;
}

.player-info {
  margin-top: 12px;
  padding: 12px;
  background: #f9f9fb;
  border-radius: 8px;
  font-size: 13px;
  color: #555;
}

.player-info p {
  margin: 4px 0;
}
</style>