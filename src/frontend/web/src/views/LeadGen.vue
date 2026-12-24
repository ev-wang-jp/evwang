<template>
  <div class="leadgen-page">
    <div class="container">
      <!-- 额度面板 -->
      <el-card class="quota-card" shadow="never">
        <div class="quota-row">
          <div class="quota-item">
            <span class="q-label">已用额度</span>
            <span class="q-value">{{ quota.used_count || 0 }}</span>
          </div>
          <div class="quota-item">
            <span class="q-label">总额度</span>
            <span class="q-value">{{ quota.quota_limit || 0 }}</span>
          </div>
          <div class="quota-item">
            <span class="q-label">剩余</span>
            <span class="q-value" :class="{ 'q-warn': (quota.remaining || 0) === 0 }">{{ quota.remaining || 0 }}</span>
          </div>
          <div class="quota-item">
            <span class="q-label">首次免费</span>
            <el-tag v-if="quota.first_free_remaining" type="success" size="small">可使用</el-tag>
            <el-tag v-else type="info" size="small">已使用</el-tag>
          </div>
          <el-button text size="small" @click="loadQuota">刷新</el-button>
        </div>
      </el-card>

      <div class="main-row">
        <!-- 左侧：控制面板 -->
        <el-card class="control-card" shadow="never">
          <template #header><span class="card-title">抓取配置</span></template>
          <el-form label-position="top" size="default">
            <el-form-item label="关键词">
              <el-input v-model="form.keyword" placeholder="如：装修、奶茶加盟、软件定制" clearable />
            </el-form-item>
            <el-form-item label="命中词（每行一个）">
              <el-input
                v-model="hitText"
                type="textarea"
                :rows="4"
                placeholder="多少钱&#10;怎么联系&#10;价格"
              />
            </el-form-item>
            <el-form-item label="抓取平台">
              <el-checkbox-group v-model="form.platforms">
                <el-checkbox-button value="douyin">抖音</el-checkbox-button>
                <el-checkbox-button value="kuaishou">快手</el-checkbox-button>
                <el-checkbox-button value="bilibili">B站</el-checkbox-button>
                <el-checkbox-button value="xiaohongshu">小红书</el-checkbox-button>
              </el-checkbox-group>
            </el-form-item>
            <el-form-item label="每视频评论数">
              <el-input-number v-model="form.max_comments" :min="10" :max="500" />
            </el-form-item>
            <el-button
              type="primary"
              size="large"
              class="start-btn"
              :loading="consuming"
              @click="startCrawl"
            >
              🚀 开始抓取
            </el-button>
          </el-form>
        </el-card>

        <!-- 右侧：日志 + 线索表格 -->
        <div class="right-col">
          <el-card class="log-card" shadow="never">
            <template #header><span class="card-title">运行日志</span></template>
            <div ref="logBox" class="log-box">
              <div v-for="(line, i) in logs" :key="i" class="log-line">{{ line }}</div>
            </div>
          </el-card>

          <el-card class="table-card" shadow="never">
            <template #header>
              <div class="table-header">
                <span class="card-title">线索表格（AI 提取）</span>
                <el-button text size="small" @click="exportCsv">导出 CSV</el-button>
              </div>
            </template>
            <el-table :data="leads" size="small" stripe empty-text="暂无线索，请先在前端上位机 App 执行抓取">
              <el-table-column prop="user" label="用户" width="140" />
              <el-table-column prop="contact" label="联系方式" width="180" />
              <el-table-column prop="content" label="内容" min-width="320" show-overflow-tooltip />
            </el-table>
          </el-card>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, reactive, onMounted } from 'vue'
import { ElMessage } from 'element-plus'
import { leadQuota, leadConsume } from '../api'

const quota = ref({})
const logs = ref([])
const leads = ref([])
const consuming = ref(false)

const form = reactive({
  keyword: '',
  platforms: ['bilibili'],
  max_comments: 50
})
const hitText = ref('多少钱\n怎么联系\n价格')

function pushLog(msg) {
  logs.value.push(msg)
  if (logs.value.length > 200) logs.value.shift()
}

async function loadQuota() {
  try {
    quota.value = (await leadQuota()) || {}
  } catch (e) { /* 拦截器已提示 */ }
}

async function startCrawl() {
  const keyword = form.keyword.trim()
  if (!keyword) { ElMessage.warning('请输入关键词'); return }
  if (!form.platforms.length) { ElMessage.warning('请至少选择一个平台'); return }

  const hitKeywords = hitText.value.split('\n').map((s) => s.trim()).filter(Boolean)
  if (!hitKeywords.length) pushLog('⚠ 未填写命中词，使用默认：多少钱/怎么联系/价格')

  consuming.value = true
  pushLog(`开始扣减额度：${keyword} | 平台：${form.platforms.join(',')}`)
  try {
    const res = await leadConsume({
      keyword,
      platforms: form.platforms,
      hit_keywords: hitKeywords,
      max_comments_per_video: form.max_comments
    })
    quota.value = res || {}
    pushLog(`✓ ${res?.message || '额度已扣减'}`)
    pushLog(`剩余额度：${res?.remaining ?? quota.value.remaining ?? 0}`)
    pushLog('─── Web 端不支持本地抓取，请在「前端上位机 App」中执行实际抓取 ───')
    pushLog('抓取完成后，DeepSeek 将自动提取线索（用户/联系方式/内容）')
  } catch (e) {
    pushLog(`✗ ${e?.response?.data?.message || '额度扣减失败'}`)
  } finally {
    consuming.value = false
  }
}

function exportCsv() {
  if (!leads.value.length) { ElMessage.info('暂无数据可导出'); return }
  const rows = [['user', 'contact', 'content']]
  for (const r of leads.value) rows.push([r.user || '', r.contact || '', r.content || ''])
  const csv = rows.map((r) => r.map((c) => `"${String(c).replace(/"/g, '""')}"`).join(',')).join('\n')
  const blob = new Blob(['\ufeff' + csv], { type: 'text/csv;charset=utf-8' })
  const a = document.createElement('a')
  a.href = URL.createObjectURL(blob)
  a.download = 'leads.csv'
  a.click()
  URL.revokeObjectURL(a.href)
}

onMounted(() => {
  loadQuota()
  pushLog('获客查询 Agent 已就绪')
  pushLog('输入关键词并选择平台，点击「开始抓取」扣减额度')
})
</script>

<style scoped>
.leadgen-page { min-height: 100vh; background: var(--tech-bg, #f5f7fa); padding: 24px 0; }
.container { max-width: 1200px; margin: 0 auto; padding: 0 20px; }

.quota-card { margin-bottom: 16px; }
.quota-row { display: flex; align-items: center; gap: 32px; }
.quota-item { display: flex; flex-direction: column; gap: 2px; }
.q-label { font-size: 12px; color: #909399; }
.q-value { font-size: 22px; font-weight: 700; color: #303133; }
.q-warn { color: #f56c6c; }

.main-row { display: grid; grid-template-columns: 340px 1fr; gap: 16px; }
.control-card { align-self: start; }
.card-title { font-weight: 600; font-size: 14px; }
.start-btn { width: 100%; margin-top: 4px; }

.right-col { display: flex; flex-direction: column; gap: 16px; }
.log-card { flex-shrink: 0; }
.log-box {
  height: 180px; overflow-y: auto;
  background: #1e1e2e; border-radius: 8px; padding: 12px;
  font-family: 'Consolas', 'Monaco', monospace; font-size: 12px; line-height: 1.7;
}
.log-line { color: #cdd6f4; white-space: pre-wrap; word-break: break-all; }

.table-header { display: flex; justify-content: space-between; align-items: center; }
</style>