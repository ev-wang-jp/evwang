<template>
  <div class="leadgen-page">
    <div class="container">
      <!-- 创建任务 -->
      <el-card class="form-card" shadow="never">
        <template #header>
          <span class="card-title">获客查询 Agent</span>
        </template>
        <el-form :model="form" label-width="110px" size="default">
          <el-form-item label="关键词">
            <el-input
              v-model="form.keyword"
              placeholder="输入关键词，如：装修、奶茶加盟、软件定制"
              clearable
              @keyup.enter="createTask"
            />
          </el-form-item>
          <el-form-item label="目标平台">
            <el-select v-model="form.platforms" multiple placeholder="选择平台" style="width: 100%">
              <el-option label="抖音" value="douyin" />
              <el-option label="快手" value="kuaishou" />
              <el-option label="B站" value="bilibili" />
              <el-option label="小红书" value="xiaohongshu" />
            </el-select>
          </el-form-item>
          <el-form-item label="视频发布时间窗">
            <el-input-number v-model="form.video_age_days" :min="1" :max="365" />
            <span class="suffix">天内发布的视频</span>
          </el-form-item>
          <el-form-item label="评论时间窗">
            <el-input-number v-model="form.comment_window_hours" :min="1" :max="720" />
            <span class="suffix">小时内的评论</span>
          </el-form-item>
          <el-form-item label="单帖评论上限">
            <el-input-number v-model="form.max_comments_per_video" :min="10" :max="500" />
            <span class="suffix">条 / 视频</span>
          </el-form-item>
          <el-form-item label="命中意向词">
            <el-select v-model="form.hit_keywords" multiple filterable allow-create placeholder="默认为：多少钱 / 怎么联系 / 价格" style="width: 100%">
              <el-option label="多少钱" value="多少钱" />
              <el-option label="怎么联系" value="怎么联系" />
              <el-option label="价格" value="价格" />
              <el-option label="求联系方式" value="求联系方式" />
              <el-option label="已私信" value="已私信" />
            </el-select>
          </el-form-item>
          <el-form-item>
            <el-button type="primary" :loading="creating" @click="createTask">
              开始获客查询
            </el-button>
            <span class="hint">输入关键词即自动搜索，命中意向评论自动收录</span>
          </el-form-item>
        </el-form>
      </el-card>

      <!-- 任务列表 -->
      <el-card class="task-card" shadow="never">
        <template #header>
          <div class="task-header">
            <span class="card-title">任务记录</span>
            <el-button text size="small" @click="loadTasks">刷新</el-button>
          </div>
        </template>
        <el-table :data="tasks" v-loading="loading" stripe>
          <el-table-column prop="id" label="ID" width="70" />
          <el-table-column prop="keyword" label="关键词" min-width="120" />
          <el-table-column label="平台" width="160">
            <template #default="{ row }">
              <el-tag
                v-for="p in row.platforms"
                :key="p"
                size="small"
                class="platform-tag"
                :type="platformTagType(p)"
              >
                {{ platformLabel(p) }}
              </el-tag>
            </template>
          </el-table-column>
          <el-table-column label="进度" width="180">
            <template #default="{ row }">
              <el-progress
                :percentage="taskProgress(row)"
                :status="row.status === 'done' ? 'success' : undefined"
                :stroke-width="10"
              />
              <span class="progress-text">
                扫描 {{ row.progress?.scanned_videos || 0 }} 帖 · 命中 {{ row.progress?.hit_comments || 0 }}
              </span>
            </template>
          </el-table-column>
          <el-table-column label="状态" width="90">
            <template #default="{ row }">
              <el-tag :type="statusType(row.status)" size="small">
                {{ statusLabel(row.status) }}
              </el-tag>
            </template>
          </el-table-column>
          <el-table-column prop="created_at" label="创建时间" width="170" />
          <el-table-column label="操作" width="150" fixed="right">
            <template #default="{ row }">
              <el-button text size="small" type="primary" @click="openDetail(row)">详情</el-button>
              <el-button text size="small" type="danger" @click="removeTask(row)">删除</el-button>
            </template>
          </el-table-column>
        </el-table>
      </el-card>

      <!-- 任务详情弹窗 -->
      <el-dialog v-model="detailVisible" :title="`任务 #${currentTask?.id} - ${currentTask?.keyword}`" width="80%" top="5vh">
        <div v-if="currentTask" class="detail-meta">
          <el-descriptions :column="3" border size="small">
            <el-descriptions-item label="平台">{{ platformList(currentTask.platforms) }}</el-descriptions-item>
            <el-descriptions-item label="视频时间窗">{{ currentTask.video_age_days }} 天</el-descriptions-item>
            <el-descriptions-item label="评论时间窗">{{ currentTask.comment_window_hours }} 小时</el-descriptions-item>
            <el-descriptions-item label="单帖上限">{{ currentTask.max_comments_per_video }} 条</el-descriptions-item>
            <el-descriptions-item label="命中意向词">{{ (currentTask.hit_keywords || []).join('、') }}</el-descriptions-item>
            <el-descriptions-item label="状态">{{ statusLabel(currentTask.status) }}</el-descriptions-item>
          </el-descriptions>
        </div>
        <el-table :data="currentTask.results" size="small" max-height="50vh" stripe class="result-table">
          <el-table-column label="平台" width="90">
            <template #default="{ row }">
              <el-tag size="small" :type="platformTagType(row.platform)">
                {{ platformLabel(row.platform) }}
              </el-tag>
            </template>
          </el-table-column>
          <el-table-column label="意向评论" min-width="260">
            <template #default="{ row }">
              <div class="comment-text">{{ row.comment_text }}</div>
              <div class="comment-meta">
                <span class="match-kw">命中「{{ row.matched_keyword }}」</span>
                · {{ row.comment_user }} · {{ row.comment_time }}
              </div>
            </template>
          </el-table-column>
          <el-table-column label="来源视频" min-width="220">
            <template #default="{ row }">
              <div class="video-title">{{ row.video_title }}</div>
              <div class="comment-meta">{{ row.video_author }}</div>
            </template>
          </el-table-column>
          <el-table-column label="链接" width="80">
            <template #default="{ row }">
              <el-link :href="row.video_url" target="_blank" type="primary" size="small">查看</el-link>
            </template>
          </el-table-column>
        </el-table>
      </el-dialog>
    </div>
  </div>
</template>

<script setup>
import { ref, reactive, onMounted, onUnmounted } from 'vue'
import { ElMessage, ElMessageBox } from 'element-plus'
import {
  leadCreateTask, leadListTasks, leadTaskDetail, leadDeleteTask
} from '../api'

const form = reactive({
  keyword: '',
  platforms: ['douyin', 'kuaishou', 'bilibili', 'xiaohongshu'],
  video_age_days: 30,
  comment_window_hours: 72,
  max_comments_per_video: 50,
  hit_keywords: ['多少钱', '怎么联系', '价格']
})

const creating = ref(false)
const loading = ref(false)
const tasks = ref([])
const detailVisible = ref(false)
const currentTask = ref(null)
let pollTimer = null

const platformLabel = (p) => ({
  douyin: '抖音', kuaishou: '快手', bilibili: 'B站', xiaohongshu: '小红书'
}[p] || p)

const platformTagType = (p) => ({
  douyin: 'danger', kuaishou: 'warning', bilibili: 'primary', xiaohongshu: 'success'
}[p] || 'info')

const platformList = (arr) => (arr || []).map(platformLabel).join('、')

const statusLabel = (s) => ({
  pending: '排队中', running: '运行中', done: '已完成', failed: '失败'
}[s] || s)

const statusType = (s) => ({
  pending: 'info', running: 'warning', done: 'success', failed: 'danger'
}[s] || 'info')

const taskProgress = (row) => {
  const total = (row.progress?.scanned_videos || 0) * 4
  const hit = row.progress?.hit_comments || 0
  if (row.status === 'done') return 100
  if (total === 0) return 5
  return Math.min(95, Math.round((hit / Math.max(total, 1)) * 100))
}

async function createTask() {
  if (!form.keyword.trim()) {
    ElMessage.warning('请输入关键词')
    return
  }
  if (!form.platforms.length) {
    ElMessage.warning('请至少选择一个平台')
    return
  }
  creating.value = true
  try {
    await leadCreateTask({ ...form, keyword: form.keyword.trim() })
    ElMessage.success('获客任务已创建，正在后台执行')
    form.keyword = ''
    loadTasks()
  } catch (e) {
    ElMessage.error(e?.response?.data?.message || '创建失败')
  } finally {
    creating.value = false
  }
}

async function loadTasks() {
  loading.value = true
  try {
    tasks.value = await leadListTasks() || []
  } catch (e) {
    // 静默
  } finally {
    loading.value = false
  }
}

async function openDetail(row) {
  try {
    currentTask.value = await leadTaskDetail(row.id)
    detailVisible.value = true
  } catch (e) {
    ElMessage.error('加载详情失败')
  }
}

async function removeTask(row) {
  try {
    await ElMessageBox.confirm(`确定删除任务 #${row.id}（${row.keyword}）？`, '提示', { type: 'warning' })
    await leadDeleteTask(row.id)
    ElMessage.success('已删除')
    loadTasks()
  } catch (e) {
    // 取消
  }
}

onMounted(() => {
  loadTasks()
  pollTimer = setInterval(() => {
    if (!detailVisible.value) loadTasks()
  }, 5000)
})

onUnmounted(() => {
  if (pollTimer) clearInterval(pollTimer)
})
</script>

<style scoped>
.leadgen-page {
  min-height: 100vh;
  background: #f5f7fa;
  padding: 24px 0;
}
.container {
  max-width: 1100px;
  margin: 0 auto;
  padding: 0 20px;
}
.form-card, .task-card {
  margin-bottom: 20px;
}
.card-title {
  font-weight: 600;
  font-size: 15px;
}
.suffix {
  margin-left: 10px;
  color: #909399;
  font-size: 13px;
}
.hint {
  margin-left: 12px;
  color: #909399;
  font-size: 12px;
}
.task-header {
  display: flex;
  justify-content: space-between;
  align-items: center;
}
.platform-tag {
  margin-right: 4px;
}
.progress-text {
  font-size: 12px;
  color: #909399;
}
.detail-meta {
  margin-bottom: 16px;
}
.result-table {
  margin-top: 12px;
}
.comment-text {
  font-size: 13px;
  line-height: 1.5;
}
.comment-meta {
  font-size: 12px;
  color: #909399;
  margin-top: 2px;
}
.match-kw {
  color: #e6a23c;
  font-weight: 600;
}
.video-title {
  font-size: 13px;
}
</style>