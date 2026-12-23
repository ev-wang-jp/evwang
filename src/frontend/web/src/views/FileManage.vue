<template>
  <div class="file-manage">
    <!-- 工具栏 -->
    <div class="toolbar">
      <el-breadcrumb separator="/" class="crumbs">
        <el-breadcrumb-item v-if="homeCrum" @click="goHome">{{ homeCrum }}</el-breadcrumb-item>
        <template v-for="(seg, i) in segments" :key="i">
          <el-breadcrumb-item @click="jumpTo(i)">{{ seg }}</el-breadcrumb-item>
        </template>
      </el-breadcrumb>
      <div class="tools">
        <el-button type="primary" plain :disabled="!segments.length" @click="up">上级</el-button>
        <el-button type="primary" plain @click="reload">刷新</el-button>
        <el-button type="primary" plain @click="openMkdir">新建文件夹</el-button>
        <el-upload :auto-upload="false" :show-file-list="false" multiple :on-change="onFile">
          <el-button type="primary">上传文件</el-button>
        </el-upload>
        <div v-if="uploading.length" class="uploading-panel">
          <div v-for="item in uploading" :key="item.uid" class="upload-row">
            <span class="u-name">{{ item.name }}</span>
            <el-progress class="u-bar" :percentage="item.percent" :stroke-width="8" />
          </div>
        </div>
      </div>
    </div>

    <!-- 文件列表 -->
    <el-table :data="entries" v-loading="loading" height="calc(100vh - 240px)" row-key="name"
              @row-dblclick="onDbl" empty-text="此目录为空">
      <el-table-column label="名称" min-width="280">
        <template #default="{ row }">
          <span class="fname" @click="open(row)">
            <el-icon v-if="row.dir" class="f-ico dir"><Folder /></el-icon>
            <el-icon v-else class="f-ico"><Document /></el-icon>
            <span>{{ row.name }}</span>
          </span>
        </template>
      </el-table-column>
      <el-table-column label="大小" width="120">
        <template #default="{ row }">{{ row.dir ? '—' : human(row.size) }}</template>
      </el-table-column>
      <el-table-column label="修改时间" width="200">
        <template #default="{ row }">{{ fmtTime(row.mtime) }}</template>
      </el-table-column>
      <el-table-column label="操作" width="220" align="right">
        <template #default="{ row }">
          <el-button link type="primary" @click="open(row)">打开</el-button>
          <el-button v-if="!row.dir" link type="primary" :loading="row._dl" @click="download(row)">下载</el-button>
          <el-button link type="warning" @click="openRename(row)">重命名</el-button>
          <el-button link type="danger" @click="remove(row)">删除</el-button>
        </template>
      </el-table-column>
    </el-table>

    <!-- 新建文件夹 -->
    <el-dialog v-model="mkdirOpen" title="新建文件夹" width="380px">
      <el-input v-model="mkdirName" placeholder="文件夹名称" @keyup.enter="doMkdir" />
      <template #footer>
        <el-button @click="mkdirOpen = false">取消</el-button>
        <el-button type="primary" :loading="busy" @click="doMkdir">创建</el-button>
      </template>
    </el-dialog>

    <!-- 重命名 -->
    <el-dialog v-model="renameOpen" title="重命名" width="380px">
      <el-input v-model="renameName" placeholder="新名称" @keyup.enter="doRename" />
      <template #footer>
        <el-button @click="renameOpen = false">取消</el-button>
        <el-button type="primary" :loading="busy" @click="doRename">确定</el-button>
      </template>
    </el-dialog>
  </div>
</template>

<script>
import { ElMessage, ElMessageBox } from 'element-plus'
import { Folder, Document } from '@element-plus/icons-vue'
import { useAuthStore } from '../store/auth'
import { fsTree, fsMkdir, fsUpload, fsDownload, fsDelete, fsRename } from '../api'

function human(n) {
  n = n || 0
  if (n < 1024) return n + ' B'
  const units = ['KB', 'MB', 'GB', 'TB']
  let v = n
  let i = -1
  do { v /= 1024; i++ } while (v >= 1024 && i < units.length - 1)
  return v.toFixed(1) + ' ' + units[i]
}
const pad = (x) => String(x).padStart(2, '0')

export default {
  name: 'FileManage',
  components: { Folder, Document },
  data() {
    return {
      segments: [],
      isAdmin: false,
      account: '',
      entries: [],
      loading: false,
      busy: false,
      uploading: [],
      mkdirOpen: false,
      mkdirName: '',
      renameOpen: false,
      renameName: '',
      renameRow: null
    }
  },
  computed: {
    curPath() { return '/' + this.segments.join('/') },
    homeCrum() { return this.isAdmin ? '' : (this.account ? 'u/' + this.account : '') }
  },
  created() {
    const auth = useAuthStore()
    const u = auth.user || {}
    this.account = u.account || ''
    this.isAdmin = u.global_role === 'super_admin'
    // 普通用户从个人区进入；超管默认根目录
    if (!this.isAdmin && this.account) this.segments = ['u', this.account]
    this.load()
  },
  methods: {
    human,
    fmtTime(ms) {
      if (!ms) return '—'
      const d = new Date(ms)
      return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())} ` +
             `${pad(d.getHours())}:${pad(d.getMinutes())}`
    },
    async load() {
      this.loading = true
      try {
        const data = await fsTree(this.curPath)
        this.entries = data.entries || []
        if (data.admin != null) this.isAdmin = !!data.admin
      } catch (e) { /* 拦截器已提示 */ } finally { this.loading = false }
    },
    reload() { this.load() },
    goHome() {
      this.segments = this.isAdmin ? [] : (this.account ? ['u', this.account] : [])
      this.load()
    },
    jumpTo(i) { this.segments = this.segments.slice(0, i + 1); this.load() },
    up() { if (this.segments.length) { this.segments.pop(); this.load() } },
    open(row) {
      if (!row.dir) return
      this.segments.push(row.name)
      this.load()
    },
    onDbl(row) { this.open(row) },
    onFile(f) {
      const item = { uid: f.uid, name: f.name, raw: f.raw, percent: 0 }
      this.uploading.push(item)
      this.pushFile(item)
    },
    async pushFile(item) {
      try {
        await fsUpload(this.curPath, item.name, item.raw, (e) => {
          if (e.total) item.percent = Math.round((e.loaded / e.total) * 100)
        })
        item.percent = 100
        ElMessage.success(`已上传 ${item.name}`)
      } catch (e) { /* 拦截器已提示 */ }
      finally {
        this.uploading = this.uploading.filter((x) => x !== item)
        this.reload()
      }
    },
    async download(row) {
      row._dl = true
      try {
        const resp = await fsDownload(this.curPath + (this.curPath === '/' ? '' : '/') + row.name)
        const url = URL.createObjectURL(resp.data)
        const a = document.createElement('a')
        a.href = url
        a.download = row.name
        a.click()
        URL.revokeObjectURL(url)
      } catch (e) { /* 拦截器已提示 */ } finally { row._dl = false }
    },
    openMkdir() { this.mkdirName = ''; this.mkdirOpen = true },
    async doMkdir() {
      const name = (this.mkdirName || '').trim()
      if (!name) return ElMessage.warning('请输入文件夹名称')
      this.busy = true
      try {
        await fsMkdir(this.curPath, name)
        ElMessage.success('已创建')
        this.mkdirOpen = false
        // 自动进入新目录，便于确认创建结果
        this.segments.push(name)
        this.load()
      } catch (e) { /* 已提示 */ } finally { this.busy = false }
    },
    openRename(row) { this.renameRow = row; this.renameName = row.name; this.renameOpen = true },
    async doRename() {
      const name = (this.renameName || '').trim()
      if (!name || !this.renameRow) return
      this.busy = true
      try {
        const base = this.curPath === '/' ? '' : this.curPath + '/'
        await fsRename(base + this.renameRow.name, name)
        ElMessage.success('已重命名')
        this.renameOpen = false
        this.reload()
      } catch (e) { /* 已提示 */ } finally { this.busy = false }
    },
    async remove(row) {
      await ElMessageBox.confirm(`确认删除「${row.name}」？${row.dir ? '（目录将连同内容一并删除）' : ''}`,
        '删除确认', { type: 'warning' })
      try {
        const base = this.curPath === '/' ? '' : this.curPath + '/'
        await fsDelete(base + row.name)
        ElMessage.success('已删除')
        this.reload()
      } catch (e) { /* 已提示 */ }
    }
  }
}
</script>

<style scoped>
.file-manage { padding: 4px; }
.toolbar { display: flex; justify-content: space-between; align-items: center; margin-bottom: 10px; flex-wrap: wrap; gap: 8px; }
.tools { display: flex; align-items: center; gap: 8px; }
.crumbs { font-size: 14px; }
.crumbs :deep(.el-breadcrumb__inner) { cursor: pointer; }
.fname { display: inline-flex; align-items: center; cursor: pointer; }
.fname:hover span { color: #38bdf8; }
.f-ico { margin-right: 6px; }
.f-ico.dir { color: #e6a23c; }
.f-ico:not(.dir) { color: #909399; }

.uploading-panel {
  display: flex; flex-direction: column; gap: 6px;
  background: rgba(56,189,248,.08); border: 1px solid var(--tech-border);
  border-radius: 8px; padding: 8px 12px; min-width: 260px;
}
.upload-row { display: flex; align-items: center; gap: 10px; }
.u-name { font-size: 13px; color: var(--tech-text); max-width: 180px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.u-bar { flex: 1; min-width: 140px; }
</style>