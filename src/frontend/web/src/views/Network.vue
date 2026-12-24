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
        <div class="fw-toolbar">
          <span class="fw-backend" v-if="fwBackend">防火墙后端：{{ fwBackend }}</span>
          <el-button :loading="fwLoading" @click="loadFw">刷新状态</el-button>
          <el-button type="primary" @click="openFwCreate">+ 放行端口</el-button>
        </div>

        <div class="fw-block">
          <div class="fw-block-title">系统当前放行端口</div>
          <div v-if="openPorts.length" class="fw-tags">
            <el-tag v-for="p in openPorts" :key="p" type="success" class="fw-tag">{{ p }}</el-tag>
          </div>
          <div v-else class="fw-none">未检测到放行端口</div>
        </div>

        <div class="fw-block">
          <div class="fw-block-title">端口通信状态（仅列出有监听/通信的端口）</div>
          <div v-if="activePorts.length" class="port-grid">
            <div v-for="p in activePorts" :key="p.port" class="port-cell">
              <span class="port-num">{{ p.port }}</span>
              <span class="port-colon">:</span>
              <el-tag :type="portOpen(p.port) ? 'success' : 'warning'" size="small" effect="plain">
                {{ portOpen(p.port) ? '已放行' : '未放行' }}
              </el-tag>
            </div>
          </div>
          <div v-else class="fw-none">未检测到任何监听端口</div>
        </div>

        <div class="fw-block-title">放行规则</div>

        <el-table :data="fwList" stripe>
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

export default {
  name: 'Network',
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
      fwLoading: false
    }
  },
  created() {
    this.load()
    this.loadFw()
  },
  computed: {
    // 监听端口按端口号去重（同一端口可能同时出现在 IPv4 和 IPv6），
    // 过滤掉 127.0.0.1/127.0.0.53 等纯本地回环端口（无对外通信意义）
    activePorts() {
      const map = new Map()
      for (const item of this.listening || []) {
        const p = Number(item.port)
        if (!p) continue
        const local = item.local || ''
        // 跳过纯回环地址（127.0.0.x / [::1]），这些不对外通信
        if (local.startsWith('127.') || local.startsWith('[::1]')) continue
        if (!map.has(p)) map.set(p, { port: p, process: item.process || '' })
      }
      return Array.from(map.values()).sort((a, b) => a.port - b.port)
    },
    // 可放行端口选项：来自当前监听端口，已加入规则的置灰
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
      return this.openPorts.some((entry) => {
        const base = String(entry).split('/')[0]
        const m = base.match(/^(\d+)-(\d+)$/)
        if (m) return p >= Number(m[1]) && p <= Number(m[2])
        return Number(base) === p
      })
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
.fw-block { margin-bottom: 16px; }
.fw-block-title {
  font-weight: 600; font-size: 13px;
  color: var(--tech-accent); margin-bottom: 8px;
}
.fw-tags { display: flex; flex-wrap: wrap; gap: 8px; }
.fw-tag { font-family: 'SFMono-Regular', Consolas, Menlo, monospace; }
.fw-none { color: var(--tech-muted); font-size: 13px; }

.port-grid {
  display: flex; flex-wrap: wrap; gap: 10px;
}
.port-cell {
  display: inline-flex; align-items: center; gap: 6px;
  padding: 5px 12px; border-radius: 8px;
  background: rgba(255,255,255,.03);
  border: 1px solid var(--tech-border);
}
.port-cell .port-num {
  font-family: 'SFMono-Regular', Consolas, Menlo, monospace;
  font-weight: 700; color: var(--tech-accent); font-size: 14px;
}
.port-colon { color: var(--tech-muted); }
</style>