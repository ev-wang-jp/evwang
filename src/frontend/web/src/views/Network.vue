<template>
  <div>
    <div class="title-row">
      <h2>网络网关</h2>
    </div>

    <el-tabs v-model="tab" class="net-tabs">
      <!-- 监听站点 -->
      <el-tab-pane label="监听站点" name="sites">
        <div class="title-row sub">
          <el-button type="primary" @click="openCreate">+ 新增站点</el-button>
        </div>

        <el-table :data="sites" stripe>
          <el-table-column prop="name" label="站点名" width="120" />
          <el-table-column label="类型" width="110">
            <template #default="{ row }">
              <el-tag :type="typeTag(row.type)" size="small">{{ typeText(row.type) }}</el-tag>
            </template>
          </el-table-column>
          <el-table-column label="监听" width="160">
            <template #default="{ row }">{{ row.bind }}:{{ row.port }}</template>
          </el-table-column>
          <el-table-column prop="root_path" label="静态根目录" min-width="180" show-overflow-tooltip>
            <template #default="{ row }">{{ row.root_path || '—' }}</template>
          </el-table-column>
          <el-table-column label="SPA" width="70">
            <template #default="{ row }">{{ row.spa ? '是' : '否' }}</template>
          </el-table-column>
          <el-table-column prop="target" label="反代目标" min-width="200" show-overflow-tooltip>
            <template #default="{ row }">{{ row.target || '—' }}</template>
          </el-table-column>
          <el-table-column label="启用" width="90">
            <template #default="{ row }">
              <el-switch :model-value="!!row.enabled" @change="(v) => toggleSite(row, v)" />
            </template>
          </el-table-column>
          <el-table-column label="操作" width="160">
            <template #default="{ row }">
              <el-button v-if="row.name !== 'main'" link type="primary" size="small"
                @click="openEdit(row)">编辑</el-button>
              <el-button v-if="row.name !== 'main'" link type="danger" size="small"
                :loading="row._del" @click="del(row)">删除</el-button>
              <span v-else class="muted">主站点</span>
            </template>
          </el-table-column>
        </el-table>
        <el-empty v-if="sites.length === 0" description="暂无站点配置" :image-size="80" />
      </el-tab-pane>

      <!-- 防火墙端口 -->
      <el-tab-pane label="防火墙端口" name="firewall">
        <!-- 顶部统计面板 -->
        <div class="fw-dash">
          <div class="dash-card">
            <div class="dash-num">{{ statsOpen }}</div>
            <div class="dash-lbl">已放行</div>
          </div>
          <div class="dash-card">
            <div class="dash-num blue">{{ statsListening }}</div>
            <div class="dash-lbl">正在监听</div>
          </div>
          <div class="dash-card">
            <div class="dash-num gray">{{ statsClosed }}</div>
            <div class="dash-lbl">未放行</div>
          </div>
          <div class="dash-actions">
            <el-input v-model="portFilter" placeholder="筛选端口号..." clearable
                      style="width:200px;margin-bottom:8px">
              <template #prefix><el-icon><Search /></el-icon></template>
            </el-input>
            <div style="display:flex;gap:8px">
              <el-button size="small" :loading="fwLoading" @click="loadFw">刷新</el-button>
              <el-button size="small" type="primary" @click="openFwCreate">+ 放行端口</el-button>
            </div>
          </div>
        </div>

        <!-- 端口范围分组 -->
        <div v-for="section in portSections" :key="section.title" class="fw-section">
          <div class="fw-section-head">
            <span class="fw-section-title">{{ section.title }}</span>
            <span class="fw-section-range">{{ section.start }} - {{ section.end }}</span>
          </div>
          <div class="port-grid">
            <div v-for="p in section.ports" :key="p" class="port-cell-v2"
                 :class="{ open: portOpen(p), listening: portListening(p) }"
                 @click="onPortClick(p)"
                 :title="'端口 ' + p + (portOpen(p) ? '（已放行）' : portListening(p) ? '（正在监听）' : '（未放行）')">
              <span class="pc-num">{{ p }}</span>
              <span class="pc-dot" v-if="portOpen(p)"></span>
            </div>
          </div>
        </div>

        <div class="fw-pager">
          <el-pagination
            :current-page="page + 1"
            :page-count="totalPages"
            :page-size="pageSize"
            layout="prev, pager, next, jumper"
            @current-change="(c) => { page = c - 1; loadFw() }"
          />
        </div>

        <div class="fw-block-title">放行规则</div>

        <el-table :data="filteredFwList" stripe>
          <el-table-column label="端口" width="120">
            <template #default="{ row }">
              <span class="port-num">{{ row.port }}</span>
            </template>
          </el-table-column>
          <el-table-column prop="name" label="名称" min-width="140">
            <template #default="{ row }">{{ row.name || '—' }}</template>
          </el-table-column>
          <el-table-column prop="description" label="说明" min-width="200" show-overflow-tooltip>
            <template #default="{ row }">{{ row.description || '—' }}</template>
          </el-table-column>
          <el-table-column label="状态" width="160">
            <template #default="{ row }">
              <el-switch :model-value="!!row.enabled" @change="(v) => toggleFw(row, v)" />
              <span class="state-text" :class="{ on: row.enabled }">{{ row.enabled ? '放行中' : '已关闭' }}</span>
            </template>
          </el-table-column>
          <el-table-column label="操作" width="100">
            <template #default="{ row }">
              <el-button link type="danger" size="small" :loading="row._del" @click="delFw(row)">删除</el-button>
            </template>
          </el-table-column>
        </el-table>
        <el-empty v-if="fwList.length === 0" description="暂无放行端口" :image-size="80" />
      </el-tab-pane>
    </el-tabs>

    <!-- 站点编辑对话框 -->
    <el-dialog v-model="dlgOpen" :title="editing ? '编辑站点' : '新增站点'" width="560px">
      <el-form :model="form" label-width="110px">
        <el-form-item label="站点名" required>
          <el-input v-model="form.name" :disabled="editing" placeholder="如 second-web / office-proxy" />
        </el-form-item>
        <el-form-item label="类型" required>
          <el-select v-model="form.type" style="width:100%">
            <el-option label="本后端 (API+前端入口)" value="api" />
            <el-option label="静态站点 (纯前端托管)" value="static" />
            <el-option label="反向代理 (转发到目标)" value="proxy" />
          </el-select>
        </el-form-item>
        <el-form-item label="监听地址">
          <el-input v-model="form.bind" placeholder="0.0.0.0" />
        </el-form-item>
        <el-form-item label="监听端口" required>
          <el-input-number v-model="form.port" :min="1" :max="65535" style="width:100%" />
        </el-form-item>
        <el-form-item v-if="form.type !== 'proxy'" label="静态根目录">
          <el-input v-model="form.root_path" placeholder="/home/user/data/web" />
        </el-form-item>
        <el-form-item v-if="form.type === 'static'" label="SPA 路由">
          <el-switch v-model="form.spa" />
          <span class="muted" style="margin-left:8px">history 路由回退 index.html</span>
        </el-form-item>
        <el-form-item v-if="form.type === 'proxy'" label="反代目标">
          <el-input v-model="form.target" placeholder="http://127.0.0.1:3000" />
        </el-form-item>
        <el-form-item label="启用">
          <el-switch v-model="form.enabled" />
        </el-form-item>
      </el-form>
      <template #footer>
        <el-button @click="dlgOpen = false">取消</el-button>
        <el-button type="primary" :loading="saving" @click="save">保存</el-button>
      </template>
    </el-dialog>

    <!-- 防火墙端口新增对话框 -->
    <el-dialog v-model="fwDlg" title="放行端口" width="460px">
      <el-form :model="fwForm" label-width="70px">
        <el-form-item label="端口" required>
          <el-select v-model="fwForm.port" filterable placeholder="选择要放行的监听端口" style="width:100%">
            <el-option
              v-for="p in fwPortOptions"
              :key="p.port"
              :label="p.label"
              :value="p.port"
              :disabled="p.already"
            />
            <template #empty>
              <div style="padding:12px;color:var(--tech-muted);font-size:13px;text-align:center">
                未检测到监听端口，请先在「监听站点」中配置
              </div>
            </template>
          </el-select>
        </el-form-item>
        <el-form-item label="名称">
          <el-input v-model="fwForm.name" placeholder="如 餐品服务 / 语言服务" />
        </el-form-item>
        <el-form-item label="说明">
          <el-input v-model="fwForm.description" type="textarea" :rows="2" placeholder="用途说明（可选）" />
        </el-form-item>
      </el-form>
      <template #footer>
        <el-button @click="fwDlg = false">取消</el-button>
        <el-button type="primary" :loading="fwSaving" @click="saveFw">放行</el-button>
      </template>
    </el-dialog>
  </div>
</template>

<script>
import {
  netSites, netCreateSite, netUpdateSite, netDeleteSite, netReload,
  fwPorts, fwOpenPort, fwTogglePort, fwRemovePort
} from '../api'
import { ElMessage, ElMessageBox } from 'element-plus'
import { Search } from '@element-plus/icons-vue'

export default {
  name: 'Network',
  components: { Search },
  data() {
    return {
      tab: 'sites',
      sites: [],
      dlgOpen: false,
      editing: false,
      saving: false,
      form: {},
      fwBackend: '',
      fwList: [],
      fwDlg: false,
      fwSaving: false,
      fwForm: { port: null, name: '', description: '' },
      openPorts: [],
      listening: [],
      fwLoading: false,
      page: 0,
      pageSize: 256,
      portFilter: ''
    }
  },
  created() {
    this.load()
    this.loadFw()
  },
  computed: {
    activePorts() {
      const map = new Map()
      for (const item of this.listening || []) {
        const p = Number(item.port)
        if (!p) continue
        const local = item.local || ''
        if (local.startsWith('127.') || local.startsWith('[::1]')) continue
        if (!map.has(p)) map.set(p, { port: p, process: item.process || '' })
      }
      return Array.from(map.values()).sort((a, b) => a.port - b.port)
    },
    fwPortOptions() {
      const added = new Set((this.fwList || []).map((r) => Number(r.port)))
      return this.activePorts.map((p) => {
        const already = added.has(p.port)
        return {
          port: p.port,
          already,
          label: `${p.port}${p.process ? '  ·  ' + p.process : ''}${already ? '（已在规则中）' : ''}`
        }
      })
    },
    totalPages() { return Math.ceil(65536 / this.pageSize) },
    pageStart() { return this.page * this.pageSize },
    pageEnd() { return Math.min((this.page + 1) * this.pageSize - 1, 65535) },
    portPage() {
      const arr = []
      for (let p = this.pageStart; p <= this.pageEnd; p++) arr.push(p)
      return arr
    },
    listeningSet() {
      const s = new Set()
      for (const item of this.listening || []) {
        const p = Number(item.port)
        if (p) s.add(p)
      }
      return s
    },
    // 统计：在当前页范围内统计
    statsOpen() {
      return this.portPage.filter(p => this.portOpen(p)).length
    },
    statsListening() {
      return this.portPage.filter(p => this.portListening(p)).length
    },
    statsClosed() {
      return this.portPage.length - this.statsOpen - this.statsListening
    },
    // 将当前页端口按知名端口范围分组展示
    portSections() {
      const filter = this.portFilter ? Number(this.portFilter) : null
      const ports = filter !== null && !isNaN(filter)
        ? this.portPage.filter(p => String(p).includes(this.portFilter))
        : this.portPage

      const groups = [
        { title: '知名端口', start: 0, end: 1023, ports: [] },
        { title: '注册端口', start: 1024, end: 49151, ports: [] },
        { title: '动态/私有端口', start: 49152, end: 65535, ports: [] }
      ]
      for (const p of ports) {
        if (p <= 1023) groups[0].ports.push(p)
        else if (p <= 49151) groups[1].ports.push(p)
        else groups[2].ports.push(p)
      }
      return groups.filter(g => g.ports.length > 0)
    },
    filteredFwList() {
      if (!this.portFilter) return this.fwList
      const f = this.portFilter.trim()
      if (!f) return this.fwList
      return this.fwList.filter(r =>
        String(r.port).includes(f) ||
        (r.name || '').includes(f) ||
        (r.description || '').includes(f)
      )
    }
  },
  methods: {
    async load() {
      try {
        this.sites = await netSites()
        this.sites.forEach((s) => (s._del = false))
      } catch (e) { /* 已统一提示 */ }
    },
    async loadFw() {
      try {
        this.fwLoading = true
        const d = await fwPorts()
        this.fwBackend = d.backend || ''
        this.fwList = (d.ports || []).map((p) => ({ ...p, _del: false }))
        this.openPorts = d.open_ports || []
        this.listening = d.listening || []
      } catch (e) { /* 已统一提示 */ } finally {
        this.fwLoading = false
      }
    },
    typeText(t) {
      return { api: '本后端', static: '静态', proxy: '反代' }[t] || t
    },
    typeTag(t) {
      return { api: 'primary', static: 'success', proxy: 'warning' }[t] || 'info'
    },
    portOpen(port) {
      const p = Number(port)
      if (!p) return false
      // Web 端口是服务器自身对外提供服务的端口，必然放行（用户能访问网站即证明）
      if (p === 80 || p === 443) return true
      return this.openPorts.some((entry) => {
        const base = String(entry).split('/')[0]
        const m = base.match(/^(\d+)-(\d+)$/)
        if (m) return p >= Number(m[1]) && p <= Number(m[2])
        return Number(base) === p
      })
    },
    portListening(port) {
      return this.listeningSet.has(Number(port))
    },
    onPortClick(port) {
      this.portFilter = String(port)
    },
    resetForm() {
      this.form = {
        name: '',
        type: 'api',
        bind: '0.0.0.0',
        port: 80,
        root_path: '',
        spa: 0,
        target: '',
        enabled: 1
      }
    },
    openCreate() {
      this.editing = false
      this.resetForm()
      this.dlgOpen = true
    },
    openEdit(row) {
      this.editing = true
      this.form = { ...row, spa: row.spa ? 1 : 0 }
      this.dlgOpen = true
    },
    async save() {
      this.saving = true
      try {
        const payload = {
          ...this.form,
          spa: this.form.spa ? 1 : 0,
          enabled: this.form.enabled ? 1 : 0
        }
        if (this.editing) await netUpdateSite(payload)
        else await netCreateSite(payload)
        ElMessage.success('已保存，请重启主服务使新监听生效')
        this.dlgOpen = false
        await this.load()
        await netReload().catch(() => {})
      } catch (e) { /* 已统一提示 */ } finally {
        this.saving = false
      }
    },
    async toggleSite(row, v) {
      try {
        await netUpdateSite({ ...row, id: row.id, enabled: v ? 1 : 0 })
        row.enabled = v ? 1 : 0
        ElMessage.success('已保存，请重启主服务使新监听生效')
        await netReload().catch(() => {})
      } catch (e) { row.enabled = v ? 0 : 1 }
    },
    async del(row) {
      try {
        await ElMessageBox.confirm(`删除站点「${row.name}」（${row.bind}:${row.port}）？`,
          '确认删除', { type: 'warning' })
        row._del = true
        await netDeleteSite(row.id)
        ElMessage.success('已删除')
        await this.load()
        await netReload().catch(() => {})
      } catch (e) { row._del = false; /* cancel 或失败 */ }
    },
    openFwCreate() {
      this.fwForm = { port: null, name: '', description: '' }
      this.fwDlg = true
    },
    async saveFw() {
      const port = this.fwForm.port
      if (!port || port < 1 || port > 65535) {
        ElMessage.warning('请先选择要放行的端口'); return
      }
      this.fwSaving = true
      try {
        const d = await fwOpenPort({
          port,
          name: this.fwForm.name || '',
          description: this.fwForm.description || ''
        })
        if (d && d.firewall_ok === false) {
          ElMessage.warning('已记录端口，但系统防火墙命令执行失败，请检查服务是否具备防火墙管理权限')
        } else {
          ElMessage.success(`端口 ${port} 已放行`)
        }
        this.fwDlg = false
        await this.loadFw()
      } catch (e) { /* 已统一提示 */ } finally {
        this.fwSaving = false
      }
    },
    async toggleFw(row, v) {
      try {
        const d = await fwTogglePort({ id: row.id, enabled: v ? 1 : 0 })
        row.enabled = v ? 1 : 0
        if (d && d.firewall_ok === false) {
          ElMessage.warning('状态已保存，但系统防火墙命令执行失败')
        } else {
          ElMessage.success(v ? '端口已放行' : '端口已关闭')
        }
      } catch (e) { row.enabled = v ? 0 : 1 }
    },
    async delFw(row) {
      try {
        await ElMessageBox.confirm(`删除端口 ${row.port}（${row.name || '未命名'}）并关闭其放行？`,
          '确认删除', { type: 'warning' })
        row._del = true
        const d = await fwRemovePort(row.id)
        if (d && d.firewall_ok === false) {
          ElMessage.warning('已删除记录，但关闭防火墙命令执行失败')
        } else {
          ElMessage.success('已删除并关闭端口')
        }
        await this.loadFw()
      } catch (e) { row._del = false; /* cancel 或失败 */ }
    }
  }
}
</script>

<style scoped>
.title-row { display: flex; align-items: center; justify-content: space-between; margin-bottom: 12px; }
.title-row.sub { margin-bottom: 10px; justify-content: flex-end; }
.muted { color: #999; }
.net-tabs :deep(.el-tabs__item) { color: var(--tech-muted); }
.net-tabs :deep(.el-tabs__item.is-active) { color: var(--tech-accent); }
.fw-toolbar {
  display: flex; justify-content: flex-end;
  margin-bottom: 14px;
}
.port-num {
  font-family: 'SFMono-Regular', Consolas, Menlo, monospace;
  font-weight: 700; color: var(--tech-accent);
}
.state-text { margin-left: 8px; font-size: 12px; color: var(--tech-muted); }
.state-text.on { color: #22c55e; }

.fw-backend { margin-right: auto; font-size: 13px; color: var(--tech-muted); }
.fw-block-title {
  font-weight: 600; font-size: 13px;
  color: var(--tech-accent); margin-bottom: 8px; margin-top: 20px;
}
.fw-none { color: var(--tech-muted); font-size: 13px; }

/* 顶部统计面板 */
.fw-dash {
  display: flex; align-items: center; gap: 16px; margin-bottom: 20px;
  padding: 16px 20px; border-radius: 12px;
  background: rgba(15,23,42,.4); border: 1px solid var(--tech-border);
}
.dash-card {
  text-align: center; padding: 8px 20px;
  border-radius: 10px; background: rgba(34,197,94,.08);
  border: 1px solid rgba(34,197,94,.2);
}
.dash-num { font-size: 28px; font-weight: 800; color: #22c55e; font-family: 'SFMono-Regular',Consolas,monospace; }
.dash-num.blue { color: #38b6f8; }
.dash-num.gray { color: rgba(148,163,184,.6); }
.dash-lbl { font-size: 11px; color: var(--tech-muted); margin-top: 2px; }
.dash-actions { margin-left: auto; display: flex; flex-direction: column; align-items: flex-end; }

/* 端口分组 */
.fw-section { margin-bottom: 18px; }
.fw-section-head {
  display: flex; align-items: baseline; gap: 10px; margin-bottom: 8px;
}
.fw-section-title { font-size: 13px; font-weight: 700; color: var(--tech-accent); }
.fw-section-range { font-size: 11px; color: var(--tech-muted); font-family: 'SFMono-Regular',Consolas,monospace; }

.port-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(68px, 1fr));
  gap: 6px;
}
.port-cell-v2 {
  display: flex; align-items: center; justify-content: center;
  height: 32px; border-radius: 8px; cursor: pointer; position: relative;
  background: rgba(148,163,184,.08);
  border: 1px solid rgba(148,163,184,.12);
  transition: all .15s ease;
}
.port-cell-v2:hover {
  transform: translateY(-1px);
  border-color: rgba(56,182,248,.5);
  background: rgba(56,182,248,.1);
}
.port-cell-v2.open {
  background: rgba(34,197,94,.15);
  border-color: rgba(34,197,94,.4);
}
.port-cell-v2.open .pc-num { color: #22c55e; font-weight: 700; }
.port-cell-v2.listening {
  background: rgba(56,182,248,.12);
  border-color: rgba(56,182,248,.35);
}
.port-cell-v2.listening .pc-num { color: #38b6f8; }
.port-cell-v2.open.listening {
  background: rgba(34,197,94,.25);
  border-color: #22c55e;
}
.pc-num { font-size: 12px; font-family: 'SFMono-Regular',Consolas,monospace; color: rgba(148,163,184,.6); }
.pc-dot {
  position: absolute; top: 4px; right: 4px;
  width: 6px; height: 6px; border-radius: 50%; background: #22c55e;
}

.fw-pager {
  display: flex; align-items: center; justify-content: center;
  margin: 16px 0;
}
</style>