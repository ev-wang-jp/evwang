<template>
  <div>
    <div class="title-row">
      <h2>服务一览</h2>
      <el-button type="primary" :disabled="!canUpload" @click="openUpload">
        + 上传服务
      </el-button>
    </div>

    <el-tabs v-model="tab">
      <!-- 已上传服务（平台自建） -->
      <el-tab-pane label="已上传服务" name="mine">
        <el-table :data="services" stripe>
          <el-table-column label="进程ID" width="90">
            <template #default="{ row }">{{ row.run_pid || row.id }}</template>
          </el-table-column>
          <el-table-column prop="name" label="服务名" min-width="140" show-overflow-tooltip />
          <el-table-column prop="description" label="说明" min-width="160" show-overflow-tooltip>
            <template #default="{ row }">{{ row.description || '—' }}</template>
          </el-table-column>
          <el-table-column prop="file_name" label="执行文件" min-width="120" show-overflow-tooltip />
          <el-table-column label="状态" width="110">
            <template #default="{ row }">
              <el-tag :type="statusType(row.status)" size="small">{{ statusText(row.status) }}</el-tag>
            </template>
          </el-table-column>
          <el-table-column label="上传人" width="120">
            <template #default="{ row }">{{ uploaderName(row.uploader_account) }}</template>
          </el-table-column>
          <el-table-column label="上传时间" width="160">
            <template #default="{ row }">{{ row.created_at || '—' }}</template>
          </el-table-column>
          <el-table-column label="操作" width="340">
            <template #default="{ row }">
              <el-button v-if="canApprove(row)" link type="success" size="small"
                :loading="row._op === 'approve'" @click="approve(row)">批准</el-button>
              <el-button v-if="canStart(row)" link type="primary" size="small"
                :loading="row._op === 'start'" @click="start(row)">启动</el-button>
              <el-button v-if="canStop(row)" link type="warning" size="small"
                :loading="row._op === 'stop'" @click="stop(row)">停止</el-button>
              <el-button v-if="canReplace(row)" link type="info" size="small"
                :loading="row._op === 'replace'" @click="openReplace(row)">替换</el-button>
              <el-button v-if="canDelete(row)" link type="danger" size="small"
                :loading="row._op === 'delete'" @click="remove(row)">卸载</el-button>
            </template>
          </el-table-column>
        </el-table>
        <el-empty v-if="services.length === 0" description="尚未上传服务" :image-size="80" />
      </el-tab-pane>

      <!-- 系统服务（Linux systemd） -->
      <el-tab-pane label="系统服务" name="sys">
        <div class="sys-bar">
          <el-input v-model="sysKw" clearable placeholder="筛选单元 / 描述"
            class="sys-search" :prefix-icon="Search" @input="sysCurrent = 1" />
          <span class="sys-count">共 {{ filteredSys.length }} 个服务</span>
          <el-select v-model="sysState" clearable placeholder="状态筛选" class="sys-filter">
            <el-option label="运行中" value="active" />
            <el-option label="已停止" value="inactive" />
            <el-option label="启动失败" value="failed" />
          </el-select>
        </div>
        <el-table :data="filteredSys" stripe>
          <el-table-column prop="unit" label="单元" min-width="240" show-overflow-tooltip />
          <el-table-column label="状态" width="120">
            <template #default="{ row }">
              <span class="sys-dot" :class="sysDot(row)"></span>
              <el-tag :type="sysActiveType(row.active)" size="small"
                :title="`活动状态：${row.sub}`">{{ statusLabel(row) }}</el-tag>
            </template>
          </el-table-column>
          <el-table-column prop="load" label="加载" width="90" />
          <el-table-column label="进程 / 子状态" width="140">
            <template #default="{ row }">{{ row.sub || '—' }}</template>
          </el-table-column>
          <el-table-column label="加载状态" width="110">
            <template #default="{ row }">
              <el-tag :type="row.load === 'loaded' ? 'success' : 'warning'" size="small"
                effect="plain">{{ row.load }}</el-tag>
            </template>
          </el-table-column>
          <el-table-column prop="description" label="描述" min-width="200" show-overflow-tooltip />
        </el-table>
        <div class="pager">
          <el-pagination v-model:current-page="sysCurrent" :page-size="50"
            :total="sysTotal" layout="prev, pager, next, total" background />
        </div>
        <el-empty v-if="filteredSys.length === 0" description="无匹配的系统服务" :image-size="80" />
      </el-tab-pane>
    </el-tabs>

    <!-- 上传对话框 -->
    <el-dialog v-model="uploadOpen" title="上传服务" width="520px">
      <el-form :model="form" label-width="90px">
        <el-form-item label="说明">
          <el-input v-model="form.description" type="textarea" :rows="2" placeholder="服务用途说明" />
        </el-form-item>
        <el-form-item label="启动命令">
          <el-input v-model="form.cmd" placeholder="留空：默认执行上传文件" />
        </el-form-item>
        <el-form-item label="文件" required>
          <el-upload :auto-upload="false" :limit="1" :on-change="onFile" :on-remove="onFileRemove">
            <el-button>选择可执行文件 / 脚本</el-button>
          </el-upload>
          <div class="upload-hint">服务名自动取文件名（去掉扩展名），保证唯一</div>
        </el-form-item>
      </el-form>
      <template #footer>
        <el-button @click="uploadOpen = false">取消</el-button>
        <el-button type="primary" :loading="uploading" @click="submit">上传</el-button>
      </template>
    </el-dialog>

    <!-- 替换对话框 -->
    <el-dialog v-model="replaceOpen" :title="`替换服务：${replaceTarget?.name || ''}`" width="480px">
      <el-alert type="warning" :closable="false" style="margin-bottom: 16px">
        替换将停止当前进程，写入新文件后自动重启守护。
      </el-alert>
      <el-form label-width="90px">
        <el-form-item label="新文件" required>
          <el-upload :auto-upload="false" :limit="1" :on-change="onReplaceFile" :on-remove="onReplaceFileRemove">
            <el-button>选择新版本文件</el-button>
          </el-upload>
        </el-form-item>
      </el-form>
      <template #footer>
        <el-button @click="replaceOpen = false">取消</el-button>
        <el-button type="primary" :loading="replacing" @click="submitReplace">替换并重启</el-button>
      </template>
    </el-dialog>
  </div>
</template>

<script>
import { listServices, listSystemServices, uploadService, approveService, startService, stopService, deleteService, replaceService, listUsers } from '../api'
import { ElMessage, ElMessageBox } from 'element-plus'
import { useAuthStore } from '../store/auth'
import { Search } from '@element-plus/icons-vue'

export default {
  name: 'Services',
  data() {
    return {
      tab: 'mine',
      services: [], sysServices: [], users: [], loading: false,
      sysKw: '', sysState: '', sysCurrent: 1,
      uploadOpen: false, uploading: false,
      form: { name: '', description: '', cmd: '' },
      file: null,
      replaceOpen: false, replacing: false,
      replaceTarget: null, replaceFile: null
    }
  },
  computed: {
    user() { return this.auth ? this.auth.user : null },
    isSuper() { const u = this.user; return !!(u && u.global_role === 'super_admin') },
    level() { const u = this.user; return (u && u.main_level) || 0 },
    canUpload() { return this.isSuper || this.level >= 4 },
    sysTotal() {
      let list = this.sysServices || []
      const q = (this.sysKw || '').toLowerCase()
      if (q) {
        list = list.filter((r) =>
          (r.unit || '').toLowerCase().includes(q) ||
          (r.description || '').toLowerCase().includes(q))
      }
      if (this.sysState) list = list.filter((r) => r.active === this.sysState)
      return list.length
    },
    filteredSys() {
      let list = this.sysServices || []
      const q = (this.sysKw || '').toLowerCase()
      if (q) {
        list = list.filter((r) =>
          (r.unit || '').toLowerCase().includes(q) ||
          (r.description || '').toLowerCase().includes(q))
      }
      if (this.sysState) list = list.filter((r) => r.active === this.sysState)
      const from = (this.sysCurrent - 1) * 50
      return list.slice(from, from + 50)
    }
  },
  mounted() {
    this.load()
    this.loadSys()
    this.loadUsers()
    this.timer = setInterval(() => { this.load(); this.loadSys(); }, 2000)
  },
  beforeUnmount() { if (this.timer) clearInterval(this.timer) },
  methods: {
    openUpload() { this.uploadOpen = true },
    uploaderName(account) {
      if (!account) return '—'
      const found = (this.users || []).find((u) => u.account === account)
      return found ? (found.display_name || found.account) : account
    },
    async loadUsers() {
      try { this.users = (await listUsers()) || [] } catch (e) {}
    },
    async load() {
      try {
        const list = (await listServices()) || []
        // 保留正在进行的操作状态（_op），避免 2s 轮询把按钮 loading 清掉
        const ops = new Map((this.services || []).filter(r => r._op).map(r => [r.id, r._op]))
        this.services = list.map(r => (ops.has(r.id) ? Object.assign({}, r, { _op: ops.get(r.id) }) : r))
      } catch (e) {}
    },
    async loadSys() {
      try { this.sysServices = (await listSystemServices()) || [] } catch (e) {}
    },
    onFile(f) { this.file = f.raw },
    onFileRemove() { this.file = null },
    onReplaceFile(f) { this.replaceFile = f.raw },
    onReplaceFileRemove() { this.replaceFile = null },
    async submit() {
      if (!this.file) return ElMessage.warning('请选择文件')
      this.uploading = true
      try {
        const r = await uploadService({
          description: this.form.description,
          filename: this.file.name, cmd: this.form.cmd
        }, this.file)
        ElMessage.success(r && r.status === 'running' ? '上传成功，已自动守护' : '上传成功，待批准')
        this.uploadOpen = false
        this.form = { name: '', description: '', cmd: '' }
        this.file = null
        this.load()
      } catch (e) {} finally { this.uploading = false }
    },
    canReplace(row) {
      if (!this.isSuper && this.level < 5) return false
      return ['approved', 'running', 'stopped', 'error'].includes(row.status)
    },
    openReplace(row) {
      this.replaceTarget = row
      this.replaceFile = null
      this.replaceOpen = true
    },
    async submitReplace() {
      if (!this.replaceFile) return ElMessage.warning('请选择新版本文件')
      this.replacing = true
      try {
        await replaceService(this.replaceTarget.id, this.replaceFile)
        ElMessage.success('已替换并重启')
        this.replaceOpen = false
        this.replaceTarget = null
        this.replaceFile = null
        this.load()
      } catch (e) {} finally { this.replacing = false }
    },
    canApprove(row) {
      if (!this.isSuper && this.level < 5) return false
      if (row.uploader_id === this.user.uid) return false   // 不能批准自己
      return row.status === 'pending'
    },
    canStart(row) {
      if (['approved', 'stopped', 'error'].includes(row.status)) {
        return this.isSuper || this.level >= 5 || row.uploader_id === this.user.uid
      }
      return false
    },
    canStop(row) {
      if (row.status === 'running') {
        return this.isSuper || this.level >= 5 || row.uploader_id === this.user.uid
      }
      return false
    },
    canDelete(row) {
      return this.isSuper || this.level >= 5 || row.uploader_id === this.user.uid
    },
    async approve(row) {
      try {
        await approveService(row.id)
        ElMessage.success('已批准')
        this.load()
      } catch (e) {}
    },
    async start(row) {
      row._op = 'start'
      try { await startService(row.id); ElMessage.success('已启动'); this.load() } catch (e) {}
      finally { row._op = '' }
    },
    async stop(row) {
      row._op = 'stop'
      try { await stopService(row.id); ElMessage.success('已停止'); this.load() } catch (e) {}
      finally { row._op = '' }
    },
    async remove(row) {
      try {
        await ElMessageBox.confirm(
          `确定卸载服务「${row.name}」？将停止进程并删除文件，不可恢复。`,
          '卸载服务',
          { type: 'warning', confirmButtonText: '卸载', cancelButtonText: '取消' }
        )
      } catch (e) { return }
      row._op = 'delete'
      try { await deleteService(row.id); ElMessage.success('已卸载'); this.load() } catch (e) {}
      finally { row._op = '' }
    },
    statusText(s) {
      return { pending: '待批准', approved: '已批准', rejected: '已驳回',
        running: '运行中', stopped: '已停止', error: '启动失败' }[s] || s
    },
    statusType(s) {
      return { pending: 'warning', approved: 'success', rejected: 'danger',
        running: 'primary', stopped: 'info', error: 'danger' }[s] || 'info'
    },
    sysActiveType(a) {
      return a === 'active' ? 'success' : a === 'failed' ? 'danger' : 'info'
    },
    statusLabel(row) {
      if (row.active === 'active') return row.sub === 'running' ? '运行中' : row.sub || '已激活'
      if (row.active === 'failed') return '启动失败'
      if (row.active === 'inactive') return '已停止'
      return row.active || '—'
    },
    sysDot(row) {
      if (row.active === 'active') return 'ok'
      if (row.active === 'failed') return 'bad'
      return ''
    }
  },
  setup() { return { auth: useAuthStore() } }
}
</script>

<style scoped>
.title-row {
  display: flex; align-items: center; justify-content: space-between;
  margin-bottom: 16px;
}
.sys-bar {
  display: flex; align-items: center; gap: 12px; flex-wrap: wrap;
  margin-bottom: 12px;
}
.sys-search { width: 260px; }
.sys-filter { width: 150px; }
.sys-count { margin-left: auto; color: var(--tech-muted); font-size: 12.5px; }
.sys-dot {
  display: inline-block; width: 7px; height: 7px; border-radius: 50%;
  background: rgba(148,163,184,.5); margin-right: 7px; vertical-align: middle;
}
.sys-dot.ok { background: #34d399; box-shadow: 0 0 6px #34d399; }
.sys-dot.bad { background: #f87171; box-shadow: 0 0 6px #f87171; }
.pager { display: flex; justify-content: flex-end; margin-top: 12px; }
.upload-hint { font-size: 12px; color: var(--tech-muted); margin-top: 6px; }
</style>