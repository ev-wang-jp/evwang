<template>
  <div>
    <div class="title-row">
      <h2>{{ $t('menu.projects') }}</h2>
      <el-button v-if="canManage" type="primary" @click="openAdd">+ {{ $t('projects.add') }}</el-button>
    </div>

    <div v-loading="loading" class="proj-grid">
      <el-empty v-if="!loading && projects.length === 0" description="暂无项目" :image-size="90" />
      <div v-for="p in projects" :key="p.id" class="proj-card" @click="openDetail(p)">
        <div class="proj-head">
          <div class="proj-title">
            <div class="proj-name">{{ p.name }}</div>
            <el-tag size="small" :type="importanceType(p.importance)" effect="plain" class="proj-imp">
              {{ importanceLabel(p.importance) }}
            </el-tag>
          </div>
        </div>
        <div class="proj-desc">{{ p.desc || '—' }}</div>
        <div class="proj-meta">
          <span v-if="p.version" class="proj-ver">{{ $t('projects.version') }}：{{ p.version }}</span>
          <span class="proj-creator">{{ p.creator || '—' }} · {{ fmtTime(p.created_at) }}</span>
        </div>
        <div class="proj-foot">
          <span class="member-count"><el-icon><User /></el-icon>{{ (p.members || []).length }} 人</span>
          <div class="proj-actions">
            <template v-if="canManage">
              <el-button link type="primary" @click.stop="openMembers(p)">{{ $t('projects.manageMembers') }}</el-button>
              <el-button link type="primary" @click.stop="openEdit(p)">{{ $t('projects.edit') }}</el-button>
              <el-button link type="danger" @click.stop="removeProject(p)">{{ $t('projects.delete') }}</el-button>
            </template>
          </div>
        </div>
      </div>
    </div>

    <!-- 创建 / 编辑 -->
    <el-dialog v-model="dialog" :title="form.id ? $t('projects.editTitle') : $t('projects.addTitle')" width="520px">
      <el-form :model="form" label-width="90px">
        <el-form-item :label="$t('projects.name')" required>
          <el-input v-model="form.name" :placeholder="$t('projects.namePh')" />
        </el-form-item>
        <el-form-item :label="$t('projects.importance')">
          <el-select v-model="form.importance" style="width:100%">
            <el-option :label="$t('projects.importanceHigh')" :value="3" />
            <el-option :label="$t('projects.importanceMid')" :value="2" />
            <el-option :label="$t('projects.importanceLow')" :value="1" />
          </el-select>
        </el-form-item>
        <el-form-item :label="$t('projects.version')">
          <el-input v-model="form.version" :placeholder="$t('projects.versionPh')" />
        </el-form-item>
        <el-form-item :label="$t('projects.desc')">
          <el-input v-model="form.desc" type="textarea" :rows="3" :placeholder="$t('projects.descPh')" />
        </el-form-item>
        <el-form-item v-if="!form.id" :label="$t('projects.members')">
          <el-select v-model="createMembers" multiple filterable clearable collapse-tags
                     style="width:100%" :placeholder="$t('projects.selectUser')" :loading="usersLoading">
            <el-option v-for="u in users" :key="u.account" :value="u.account"
                       :label="userLabel(u.account)" />
          </el-select>
        </el-form-item>
      </el-form>
      <template #footer>
        <el-button @click="dialog = false">{{ $t('projects.cancel') }}</el-button>
        <el-button type="primary" :loading="saving" @click="submit">{{ $t('projects.save') }}</el-button>
      </template>
    </el-dialog>

    <!-- 成员管理 -->
    <el-dialog v-model="memberDialog" :title="$t('projects.manageMembers')" width="480px">
      <template v-if="curProject">
        <div class="member-head">{{ curProject.name }}</div>
        <div class="member-list">
          <el-tag v-for="acc in curProject.members" :key="acc" closable class="member-tag"
                  @close="removeMember(acc)">{{ userLabel(acc) }}</el-tag>
          <div v-if="!curProject.members.length" class="none">{{ $t('projects.noMember') }}</div>
        </div>
        <div class="member-add">
          <el-select v-model="addAccounts" multiple filterable clearable collapse-tags
                     style="width:100%" :placeholder="$t('projects.selectUser')" :loading="usersLoading">
            <el-option v-for="u in availableUsers" :key="u.account" :value="u.account"
                       :label="userLabel(u.account)" />
          </el-select>
          <el-button type="primary" class="add-btn" :loading="adding" @click="addMembers">
            {{ $t('projects.addMember') }}
          </el-button>
        </div>
      </template>
    </el-dialog>
    <!-- 项目详情：主页 MD 文档 + 安装包 -->
    <el-dialog v-model="detailDialog" :title="curDetail ? curDetail.name : '项目详情'" width="720px" top="6vh">
      <template v-if="curDetail">
        <div class="detail-meta">
          <el-tag size="small" :type="importanceType(curDetail.importance)" effect="plain">
            {{ importanceLabel(curDetail.importance) }}
          </el-tag>
          <span v-if="curDetail.version" class="proj-ver">v{{ curDetail.version }}</span>
          <span class="detail-time">更新于 {{ fmtTime(curDetail.updated_at || curDetail.created_at) }}</span>
        </div>
        <div class="detail-desc">{{ curDetail.desc || '暂无介绍' }}</div>

        <el-divider>主页文档（Markdown）</el-divider>
        <div class="upload-row">
          <el-button size="small" type="primary" plain :loading="docUploading" @click="pickDoc">
            {{ docText ? '重新上传文档' : '上传 MD 文档' }}
          </el-button>
          <span class="upload-tip">该文档将展示在「自营项目」详情页</span>
          <input ref="docInput" type="file" accept=".md,.markdown,.txt" style="display:none" @change="onDocPicked" />
        </div>
        <div v-if="docLoading" class="doc-preview">加载中…</div>
        <div v-else-if="docText" class="doc-preview"><pre>{{ docText }}</pre></div>
        <div v-else class="doc-preview doc-empty">尚未上传文档</div>

        <el-divider>安装包</el-divider>
        <div class="upload-row">
          <el-button size="small" type="primary" plain :loading="pkgUploading" @click="pickPkg">
            {{ curDetail.pkg_path ? '重新上传安装包' : '上传安装包' }}
          </el-button>
          <el-button v-if="curDetail.pkg_path" size="small" @click="downloadFile(curDetail.pkg_path)">
            下载
          </el-button>
          <span v-if="curDetail.pkg_path" class="upload-tip">{{ curDetail.pkg_path.split('/').pop() }}</span>
          <span v-else class="upload-tip">先在「编辑」中填写版本号，再上传 .tar.gz</span>
          <input ref="pkgInput" type="file" accept=".tar.gz,.tgz,.zip" style="display:none" @change="onPkgPicked" />
        </div>
      </template>
    </el-dialog>
  </div>
</template>

<script>
import { listProjects, createProject, updateProject, deleteProject, addProjectMember, removeProjectMember, listUsers, uploadProjectDoc, uploadProjectPkg } from '../api'
import { ElMessage, ElMessageBox } from 'element-plus'
import { User } from '@element-plus/icons-vue'
import { useAuthStore } from '../store/auth'

export default {
  name: 'Projects',
  components: { User },
  data() {
    return {
      projects: [],
      loading: false,
      dialog: false,
      saving: false,
      memberDialog: false,
      curProject: null,
      addAccounts: [],
      adding: false,
      createMembers: [],
      users: [],
      usersLoading: false,
      form: { id: 0, name: '', importance: 2, version: '', desc: '' },
      detailDialog: false,
      curDetail: null,
      docText: '',
      docLoading: false,
      docUploading: false,
      pkgUploading: false
    }
  },
  computed: {
    user() { return useAuthStore().user },
    isSuperAdmin() { return this.user && this.user.global_role === 'super_admin' },
    canManage() { return this.isSuperAdmin || (this.user && (this.user.main_level || 0) >= 4) },
    availableUsers() {
      const cur = this.curProject ? new Set(this.curProject.members || []) : new Set()
      return this.users.filter((u) => !cur.has(u.account))
    }
  },
  mounted() { this.load(); this.loadUsers() },
  methods: {
    async load() {
      this.loading = true
      try { this.projects = (await listProjects()) || [] }
      finally { this.loading = false }
    },
    async loadUsers() {
      this.usersLoading = true
      try { this.users = await listUsers('') } catch (e) { this.users = [] }
      finally { this.usersLoading = false }
    },
    userLabel(acc) {
      const u = this.users.find((x) => x.account === acc)
      return u && u.display_name ? `${u.display_name}（${acc}）` : acc
    },
    importanceLabel(v) {
      if (v === 3) return this.$t('projects.importanceHigh')
      if (v === 1) return this.$t('projects.importanceLow')
      return this.$t('projects.importanceMid')
    },
    importanceType(v) {
      if (v === 3) return 'danger'
      if (v === 1) return 'info'
      return 'warning'
    },
    fmtTime(t) { return t ? String(t).slice(0, 10) : '—' },
    resetForm() {
      this.form = { id: 0, name: '', importance: 2, version: '', desc: '' }
      this.createMembers = []
    },
    openAdd() {
      this.resetForm()
      this.dialog = true
    },
    openEdit(row) {
      this.form = {
        id: row.id,
        name: row.name,
        importance: row.importance || 2,
        version: row.version || '',
        desc: row.desc || ''
      }
      this.dialog = true
    },
    async submit() {
      if (!this.form.name.trim()) {
        ElMessage.warning(this.$t('projects.msgNeedName'))
        return
      }
      this.saving = true
      try {
        const payload = {
          name: this.form.name.trim(),
          importance: this.form.importance,
          version: this.form.version.trim(),
          desc: this.form.desc
        }
        if (this.form.id) await updateProject(this.form.id, payload)
        else {
          payload.members = this.createMembers || []
          await createProject(payload)
        }
        ElMessage.success(this.$t('projects.saved'))
        this.dialog = false
        this.load()
      } finally { this.saving = false }
    },
    async removeProject(row) {
      try {
        await ElMessageBox.confirm(this.$t('projects.confirmDel', { name: row.name }), this.$t('common.confirm'), { type: 'warning' })
        await deleteProject(row.id)
        ElMessage.success(this.$t('projects.deleted'))
        this.load()
      } catch (e) {}
    },
    openMembers(row) {
      this.curProject = row
      this.addAccounts = []
      this.memberDialog = true
    },
    async addMembers() {
      if (!this.addAccounts.length) return
      this.adding = true
      try {
        for (const acc of this.addAccounts) await addProjectMember(this.curProject.id, acc)
        ElMessage.success(this.$t('projects.msgMemberAdded'))
        this.addAccounts = []
        this.load()
      } finally { this.adding = false }
    },
    async removeMember(acc) {
      try {
        await removeProjectMember(this.curProject.id, acc)
        ElMessage.success(this.$t('projects.msgMemberRemoved'))
        this.load()
      } catch (e) {}
    },
    async openDetail(row) {
      this.curDetail = row
      this.docText = ''
      this.docLoading = !!row.doc_path
      this.detailDialog = true
      if (row.doc_path) {
        try {
          const resp = await fetch(row.doc_path)
          this.docText = resp.ok ? await resp.text() : ''
        } catch (e) { this.docText = '' }
        this.docLoading = false
      }
    },
    pickDoc() { this.$refs.docInput && this.$refs.docInput.click() },
    async onDocPicked(e) {
      const f = e.target.files && e.target.files[0]
      e.target.value = ''
      if (!f || !this.curDetail) return
      this.docUploading = true
      try {
        await uploadProjectDoc(this.curDetail.id, f)
        ElMessage.success('文档已上传')
        await this.load()
        const fresh = this.projects.find((x) => x.id === this.curDetail.id)
        if (fresh) this.curDetail = fresh
        this.docLoading = true
        const resp = await fetch(this.curDetail.doc_path)
        this.docText = resp.ok ? await resp.text() : ''
        this.docLoading = false
      } catch (err) {
        ElMessage.error('上传失败')
      } finally { this.docUploading = false }
    },
    pickPkg() { this.$refs.pkgInput && this.$refs.pkgInput.click() },
    async onPkgPicked(e) {
      const f = e.target.files && e.target.files[0]
      e.target.value = ''
      if (!f || !this.curDetail) return
      this.pkgUploading = true
      try {
        await uploadProjectPkg(this.curDetail.id, f)
        ElMessage.success('安装包已上传')
        await this.load()
        const fresh = this.projects.find((x) => x.id === this.curDetail.id)
        if (fresh) this.curDetail = fresh
      } catch (err) {
        ElMessage.error('上传失败，请确认已填写版本号')
      } finally { this.pkgUploading = false }
    },
    downloadFile(path) {
      const a = document.createElement('a')
      a.href = path
      a.download = path.split('/').pop() || path
      a.click()
    }
  }
}
</script>

<style scoped>
.title-row { display: flex; align-items: center; justify-content: space-between; margin-bottom: 16px; }
.title-row h2 { margin: 0; }

.proj-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(320px, 1fr));
  gap: 16px;
  min-height: 160px;
}
.proj-card {
  background: rgba(255,255,255,.03);
  border: 1px solid var(--tech-border);
  border-radius: 14px;
  padding: 18px;
  display: flex;
  flex-direction: column;
  gap: 12px;
  transition: all .22s;
}
.proj-card:hover {
  border-color: var(--tech-accent);
  box-shadow: 0 10px 28px rgba(56,189,248,.22);
  transform: translateY(-3px);
}
.proj-head { display: flex; align-items: center; gap: 12px; }
.proj-title { min-width: 0; display: flex; align-items: center; gap: 10px; flex-wrap: wrap; }
.proj-name { font-size: 16px; font-weight: 700; color: var(--tech-text); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.proj-imp { flex-shrink: 0; }
.proj-desc {
  font-size: 13px; color: var(--tech-muted); line-height: 1.6; min-height: 40px;
  display: -webkit-box; -webkit-line-clamp: 2; -webkit-box-orient: vertical; overflow: hidden;
}
.proj-meta { display: flex; align-items: center; gap: 12px; flex-wrap: wrap; }
.proj-ver {
  display: inline-flex; align-items: center;
  font-size: 12px; font-weight: 600; color: #7df1ff;
  padding: 2px 12px; border-radius: 12px;
  background: rgba(34,211,238,.1); border: 1px solid rgba(34,211,238,.3);
  font-family: Consolas, 'Courier New', monospace;
}
.proj-creator { font-size: 12px; color: var(--tech-muted); }
.proj-foot { display: flex; align-items: center; justify-content: space-between; margin-top: auto; }
.member-count { display: inline-flex; align-items: center; gap: 4px; font-size: 12px; color: var(--tech-muted); }
.member-count .el-icon { font-size: 14px; }
.proj-actions { display: flex; align-items: center; gap: 4px; flex-wrap: wrap; justify-content: flex-end; }

.member-head { font-size: 15px; font-weight: 700; color: var(--tech-text); margin-bottom: 14px; }
.member-list { display: flex; flex-wrap: wrap; gap: 8px; min-height: 34px; margin-bottom: 16px; }
.member-tag {
  margin: 0; height: 28px; line-height: 26px; padding: 0 12px; border-radius: 14px;
  background: linear-gradient(135deg, rgba(59,130,246,.16), rgba(34,211,238,.12));
  border: 1px solid rgba(96,165,250,.35); color: #7df1ff; font-weight: 600;
}
.member-add { display: flex; gap: 8px; align-items: center; }
.add-btn { flex-shrink: 0; }
.none { color: var(--tech-muted); font-size: 13px; padding: 8px 0; }

.detail-meta { display: flex; align-items: center; gap: 10px; flex-wrap: wrap; margin-bottom: 10px; }
.detail-time { font-size: 12px; color: var(--tech-muted); }
.detail-desc { font-size: 13.5px; color: var(--tech-muted); line-height: 1.7; }
.upload-row { display: flex; align-items: center; gap: 10px; flex-wrap: wrap; margin: 4px 0 8px; }
.upload-tip { font-size: 12px; color: var(--tech-muted); }
.doc-preview {
  background: rgba(0,0,0,.3); border: 1px solid var(--tech-border); border-radius: 10px;
  padding: 14px; max-height: 300px; overflow: auto; font-size: 13px; line-height: 1.7;
}
.doc-preview pre { margin: 0; white-space: pre-wrap; word-break: break-word; font-family: Consolas, 'Courier New', monospace; color: #c9d6f0; }
.doc-empty { color: var(--tech-muted); font-size: 13px; text-align: center; padding: 26px 0; }
</style>