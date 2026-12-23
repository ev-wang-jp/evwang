<template>
  <div>
    <div class="title-row">
      <h2>{{ $t('dept.title') }}</h2>
      <div class="title-actions">
        <el-button-group class="view-switch">
          <el-button :type="view === 'table' ? 'primary' : 'default'" @click="view = 'table'">
            <el-icon><List /></el-icon>表格
          </el-button>
          <el-button :type="view === 'chart' ? 'primary' : 'default'" @click="view = 'chart'">
            <el-icon><Share /></el-icon>图形
          </el-button>
        </el-button-group>
        <el-button type="primary" @click="openCreate">{{ $t('dept.create') }}</el-button>
      </div>
    </div>

    <!-- 图形化组织架构视图 -->
    <div v-if="view === 'chart'" class="org-chart" v-loading="loading">
      <div class="board-node">
        <el-icon><OfficeBuilding /></el-icon>
        <span>{{ $t('dept.board') }}</span>
      </div>
      <div class="org-trunk"></div>
      <div class="org-roots">
        <DeptNode v-for="n in roots" :key="n.id" :node="n" @manage="openManage" />
        <el-empty v-if="!loading && roots.length === 0" description="暂无部门" :image-size="80" />
      </div>
    </div>

    <el-table v-else :data="depts" stripe v-loading="loading">
      <el-table-column prop="name" :label="$t('dept.name')" min-width="200">
        <template #default="{ row }">
          <span class="dept-name" :style="{ paddingLeft: depthOf(row) * 18 + 'px' }">{{ row.name }}</span>
        </template>
      </el-table-column>
      <el-table-column :label="$t('dept.parent')" min-width="140">
        <template #default="{ row }">{{ parentName(row.parent_id) }}</template>
      </el-table-column>
      <el-table-column prop="description" :label="$t('dept.description')" min-width="220">
        <template #default="{ row }">{{ row.description || '—' }}</template>
      </el-table-column>
      <el-table-column prop="member_count" :label="$t('dept.memberCount')" width="110" align="center">
        <template #default="{ row }">
          <span class="member-badge">{{ row.member_count || 0 }}</span>
        </template>
      </el-table-column>
      <el-table-column prop="created_at" :label="$t('dept.createdAt')" width="170">
        <template #default="{ row }">{{ formatTime(row.created_at) }}</template>
      </el-table-column>
      <el-table-column :label="$t('common.actions')" width="260" align="center">
        <template #default="{ row }">
          <el-button link type="primary" @click="openManage(row)">{{ $t('dept.manage') }}</el-button>
          <el-button link type="warning" @click="openEdit(row)">{{ $t('common.edit') }}</el-button>
          <el-button link type="danger" @click="doDel(row)">{{ $t('common.delete') }}</el-button>
        </template>
      </el-table-column>
    </el-table>

    <!-- 创建 / 编辑 -->
    <el-dialog v-model="editVisible" :title="editForm.id ? $t('dept.edit') : $t('dept.create')" width="460">
      <el-form label-width="90px">
        <el-form-item :label="$t('dept.name')" required>
          <el-input v-model="editForm.name" :placeholder="$t('dept.namePh')" />
        </el-form-item>
        <el-form-item :label="$t('dept.parent')">
          <el-select v-model="editForm.parent_id" style="width:100%" clearable :placeholder="$t('dept.parentPh')">
            <el-option v-for="d in parentOptions" :key="d.id" :label="d.name" :value="d.id" />
          </el-select>
        </el-form-item>
        <el-form-item :label="$t('dept.description')">
          <el-input v-model="editForm.description" type="textarea" :rows="3" :placeholder="$t('dept.descPh')" />
        </el-form-item>
      </el-form>
      <template #footer>
        <el-button @click="editVisible = false">{{ $t('common.cancel') }}</el-button>
        <el-button type="primary" :loading="saving" @click="saveDept">{{ $t('common.save') }}</el-button>
      </template>
    </el-dialog>

    <!-- 部门管理（架构信息 + 通过人员表指派成员） -->
    <el-drawer v-model="manageVisible" size="480px" :title="manageDept ? manageDept.name : ''">
      <template v-if="manageDept">
        <div v-if="manageDept.description" class="dept-arch">{{ manageDept.description }}</div>

        <h3 class="sec-title"><el-icon><UserFilled /></el-icon>{{ $t('dept.managers') }}
          <span class="level-ctl">
            <el-button-group>
              <el-button size="small" :disabled="mgrCount >= 3" @click="addLevel" title="+1">＋</el-button>
              <el-button size="small" :disabled="mgrCount <= 1" @click="removeLevel" title="-1">－</el-button>
            </el-button-group>
            <span class="level-num">{{ mgrCount }} {{ $t('dept.levelUnit') }}</span>
          </span>
        </h3>
        <div v-for="lvl in mgrCountRange" :key="lvl" class="mgr-row">
          <span class="mgr-label">{{ mgrLabel(lvl) }}</span>
          <el-select
            v-model="mgrSelections[lvl]"
            filterable
            clearable
            class="mgr-select"
            :loading="usersLoading"
            :placeholder="$t('dept.selectUsers')"
          >
            <el-option v-for="u in users" :key="u.account" :value="u.account"
                       :label="`${u.display_name || u.account}${u.display_name && u.display_name !== u.account ? '（' + u.account + '）' : ''}`" />
          </el-select>
        </div>
        <el-button type="primary" class="save-members" :loading="savingManagers" @click="saveManagers">
          <el-icon><Check /></el-icon>{{ $t('dept.saveManagers') }}
        </el-button>

        <h3 class="sec-title"><el-icon><User /></el-icon>{{ $t('dept.members') }}</h3>
        <el-select
          v-model="selected"
          multiple
          filterable
          clearable
          collapse-tags
          class="member-select"
          :placeholder="$t('dept.selectUsers')"
          :loading="usersLoading"
        >
          <el-option v-for="u in users" :key="u.account" :value="u.account"
                     :label="`${u.display_name || u.account}${u.display_name && u.display_name !== u.account ? '（' + u.account + '）' : ''}`" />
        </el-select>

        <div class="member-list">
          <el-tag v-for="acc in selected" :key="acc" closable size="default" class="member-tag"
                  @close="selected = selected.filter((x) => x !== acc)">
            {{ userLabel(acc) }}
          </el-tag>
          <div v-if="!selected.length" class="none">{{ $t('dept.noMember') }}</div>
        </div>

        <el-button type="primary" class="save-members" :loading="savingMembers"
                   :disabled="!selected.length && !curAccounts.length" @click="saveMembers">
          <el-icon><Check /></el-icon>{{ $t('dept.saveMembers') }}
        </el-button>
      </template>
    </el-drawer>
  </div>
</template>

<script>
import { User, UserFilled, Check, List, Share, OfficeBuilding } from '@element-plus/icons-vue'
import {
  listDepartments, createDepartment, updateDepartment, deleteDepartment,
  addDeptMember, removeDeptMember, departmentDetail, setDeptManager
} from '../api'
import { listUsers } from '../api'
import { ElMessage, ElMessageBox } from 'element-plus'
import DeptNode from '../components/DeptNode.vue'
export default {
  name: 'Departments',
  components: { User, UserFilled, Check, List, Share, OfficeBuilding, DeptNode },
  data() {
    return {
      view: 'table',
      loading: false,
      depts: [],
      editVisible: false,
      editForm: { id: 0, name: '', description: '', parent_id: 0 },
      saving: false,
      manageVisible: false,
      manageDept: null,
      users: [],
      usersLoading: false,
      selected: [],
      savingMembers: false,
      savingManagers: false,
      mgrSelections: { 1: '', 2: '', 3: '' },
      mgrCount: 1,
      curAccounts: []
    }
  },
  computed: {
    mgrCountRange() { return Array.from({ length: this.mgrCount }, (_, i) => i + 1) },
    roots() {
      const byParent = {}
      for (const d of this.depts) {
        const pid = d.parent_id || 0
        if (!byParent[pid]) byParent[pid] = []
        byParent[pid].push(d)
      }
      const build = (pid) => (byParent[pid] || []).map((d) => ({ ...d, children: build(d.id) }))
      return build(0)
    },
    parentOptions() {
      if (!this.editForm.id) return this.depts
      const exclude = new Set()
      const stack = [this.editForm.id]
      while (stack.length) {
        const cur = stack.pop()
        exclude.add(cur)
        for (const d of this.depts) if ((d.parent_id || 0) === cur) stack.push(d.id)
      }
      return this.depts.filter((d) => !exclude.has(d.id))
    }
  },
  created() { this.load(); this.loadUsers() },
  methods: {
    async load() {
      this.loading = true
      try { this.depts = await listDepartments() } catch (e) {}
      finally { this.loading = false }
    },
    async loadUsers() {
      this.usersLoading = true
      try { this.users = await listUsers('') } catch (e) { this.users = [] }
      finally { this.usersLoading = false }
    },
    openCreate() {
      this.editForm = { id: 0, name: '', description: '', parent_id: 0 }
      this.editVisible = true
    },
    openEdit(row) {
      this.editForm = { id: row.id, name: row.name, description: row.description || '', parent_id: row.parent_id || 0 }
      this.editVisible = true
    },
    parentName(pid) {
      if (!pid) return '—'
      const d = this.depts.find((x) => x.id === pid)
      return d ? d.name : '—'
    },
    depthOf(row) {
      let depth = 0
      let cur = row.parent_id || 0
      const seen = new Set()
      while (cur && !seen.has(cur)) {
        seen.add(cur)
        depth++
        const d = this.depts.find((x) => x.id === cur)
        cur = d ? (d.parent_id || 0) : 0
      }
      return depth
    },
    async saveDept() {
      if (!this.editForm.name.trim()) { ElMessage.warning(this.$t('dept.msgName')); return }
      this.saving = true
      try {
        const payload = {
          name: this.editForm.name,
          description: this.editForm.description,
          parent_id: this.editForm.parent_id || 0
        }
        if (this.editForm.id) {
          await updateDepartment(this.editForm.id, payload)
        } else {
          await createDepartment(payload)
        }
        ElMessage.success(this.$t('dept.msgSaved'))
        this.editVisible = false
        await this.load()
      } catch (e) {} finally { this.saving = false }
    },
    async doDel(row) {
      try {
        await ElMessageBox.confirm(this.$t('dept.confirmDel', { name: row.name }), this.$t('common.warning'), { type: 'warning' })
        await deleteDepartment(row.id)
        ElMessage.success(this.$t('dept.msgDeleted'))
        await this.load()
      } catch (e) {}
    },
    async openManage(row) {
      this.manageDept = row
      this.manageVisible = true
      this.selected = []
      this.curAccounts = []
      this.mgrSelections = { 1: '', 2: '', 3: '' }
      this.mgrCount = 1
      await this.loadDetailManage()
    },
    async loadDetailManage() {
      try {
        const d = await departmentDetail(this.manageDept.id)
        this.curAccounts = (d.members || []).map((m) => m.account)
        this.selected = [...this.curAccounts]
        let max = 1
        for (const mg of d.managers || []) {
          if (mg.level >= 1 && mg.level <= 3 && mg.account) {
            this.mgrSelections[mg.level] = mg.account
            if (mg.level > max) max = mg.level
          }
        }
        this.mgrCount = max
        if (this.manageDept) this.manageDept = { ...this.manageDept, description: d.description }
      } catch (e) {}
    },
    // diff 出增删成员并同步到人员表
    async saveMembers() {
      const sel = new Set(this.selected)
      const toAdd = this.selected.filter((a) => !this.curAccounts.includes(a))
      const toDel = this.curAccounts.filter((a) => !sel.has(a))
      this.savingMembers = true
      try {
        for (const a of toAdd) await addDeptMember(this.manageDept.id, a)
        for (const a of toDel) await removeDeptMember(this.manageDept.id, a)
        ElMessage.success(this.$t('dept.msgMembersSaved'))
        this.curAccounts = [...this.selected]
        await this.load()
      } catch (e) {} finally { this.savingMembers = false }
    },
    userLabel(acc) {
      const u = this.users.find((x) => x.account === acc)
      return u && u.display_name ? `${u.display_name}（${acc}）` : acc
    },
    mgrLabel(lvl) {
      if (lvl === 1) return this.$t('dept.level1')
      if (lvl === 2) return this.$t('dept.level2')
      return this.$t('dept.level3')
    },
    addLevel() { if (this.mgrCount < 3) this.mgrCount++ },
    removeLevel() {
      if (this.mgrCount <= 1) return
      this.mgrSelections[this.mgrCount] = ''
      this.mgrCount--
    },
    async saveManagers() {
      this.savingManagers = true
      try {
        for (const lvl of [1, 2, 3]) {
          if (lvl > this.mgrCount) {
            await setDeptManager(this.manageDept.id, { user_account: '', level: lvl })
            continue
          }
          await setDeptManager(this.manageDept.id, { user_account: this.mgrSelections[lvl] || '', level: lvl })
        }
        ElMessage.success(this.$t('dept.msgManagerSaved'))
      } catch (e) {} finally { this.savingManagers = false }
    },
    formatTime(t) { return t ? String(t).slice(0, 19).replace('T', ' ') : '—' }
  }
}
</script>

<style scoped>
.title-row { display: flex; align-items: center; justify-content: space-between; margin-bottom: 14px; }
.title-row h2 { margin: 0; }
.title-actions { display: flex; align-items: center; gap: 12px; }
.view-switch :deep(.el-button) { min-width: 88px; }

/* 图形化组织架构视图 */
.org-chart {
  display: flex; flex-direction: column; align-items: center;
  padding: 24px 16px 40px;
  min-height: 360px;
}
.board-node {
  display: inline-flex; align-items: center; gap: 10px;
  padding: 16px 30px; border-radius: 16px;
  background: linear-gradient(135deg, rgba(59,130,246,.22), rgba(34,211,238,.14));
  border: 1px solid var(--tech-accent);
  color: #fff; font-weight: 700; font-size: 17px; letter-spacing: 1px;
  box-shadow: 0 8px 30px rgba(59,130,246,.35);
}
.board-node .el-icon { font-size: 22px; color: #7df1ff; }
.org-trunk {
  width: 2px; height: 30px;
  background: linear-gradient(180deg, var(--tech-accent), rgba(56,189,248,.15));
}
.org-roots {
  position: relative;
  display: flex; flex-wrap: wrap; justify-content: center; gap: 20px;
  max-width: 1040px; width: 100%;
}
.org-roots::before {
  content: ''; position: absolute; top: 0; left: 8%; right: 8%; height: 2px;
  background: linear-gradient(90deg, transparent, var(--tech-accent), transparent);
}
.dept-name { font-weight: 600; color: var(--tech-text); }
.member-badge {
  display: inline-block; min-width: 26px; padding: 1px 8px; border-radius: 12px;
  background: linear-gradient(90deg, rgba(56,189,248,.18), rgba(129,140,248,.14));
  border: 1px solid var(--tech-accent);
  color: var(--tech-accent); font-weight: 700; font-size: 12px;
}
.sec-title {
  display: flex; align-items: center; gap: 8px;
  margin: 10px 0 14px; font-weight: 700; color: var(--tech-text);
  font-size: 15px;
}
.level-ctl { margin-left: auto; display: flex; align-items: center; gap: 10px; }
.level-num { color: var(--tech-accent); font-size: 13px; font-weight: 600; }
.sec-title .el-icon {
  width: 22px; height: 22px; border-radius: 6px;
  display: flex; align-items: center; justify-content: center;
  color: var(--tech-accent);
  background: rgba(56,189,248,.12); border: 1px solid rgba(96,165,250,.3);
}
.dept-arch {
  padding: 12px 14px 12px 16px; margin-bottom: 16px; border-radius: 10px;
  color: var(--tech-muted); font-size: 13px; line-height: 1.6;
  background: linear-gradient(135deg, rgba(59,130,246,.10), rgba(34,211,238,.06));
  border: 1px solid var(--tech-border);
  border-left: 2px solid var(--tech-accent);
}
.member-select { width: 100%; }
.mgr-row { display: flex; align-items: center; gap: 10px; margin-bottom: 10px; }
.mgr-label {
  flex-shrink: 0; min-width: 64px; text-align: right;
  color: var(--tech-text); font-weight: 600; font-size: 13px;
}
.mgr-select { flex: 1; }
:deep(.member-select .el-select__wrapper),
:deep(.mgr-select .el-select__wrapper) {
  padding: 4px 8px; min-height: 36px;
  background: rgba(255,255,255,.04);
  box-shadow: 0 0 0 1px var(--tech-border) inset;
}
.member-list {
  margin-top: 16px; min-height: 30px;
  display: flex; flex-wrap: wrap; gap: 8px;
}
.member-tag {
  margin: 0;
  height: 28px; line-height: 26px; padding: 0 12px;
  border-radius: 14px;
  background: linear-gradient(135deg, rgba(59,130,246,.16), rgba(34,211,238,.12));
  border: 1px solid rgba(96,165,250,.35);
  color: #7df1ff;
  font-weight: 600;
}
.member-tag :deep(.el-tag__close) { color: #7df1ff; }
.member-tag :deep(.el-tag__close:hover) { background: rgba(34,211,238,.2); color: #fff; }
.none { color: var(--tech-muted); font-size: 13px; text-align: center; padding: 20px 0; }
.save-members { width: 100%; margin-top: 20px; }
</style>