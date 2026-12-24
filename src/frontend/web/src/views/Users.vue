<template>
  <div>
    <div class="page-head">
      <div>
        <h2>人员管理</h2>
        <div class="sub">管理成员账号、职级与部门归属</div>
      </div>
      <div class="head-right">
        <el-input v-model="q" placeholder="搜索账号/姓名/邮箱" style="width: 240px" clearable @change="load">
          <template #prefix><el-icon><Search /></el-icon></template>
        </el-input>
        <el-button type="primary" @click="openCreate">+ 任命用户</el-button>
      </div>
    </div>

    <el-table :data="users" stripe v-loading="loading" class="user-table">
      <el-table-column label="成员" min-width="190">
        <template #default="{ row }">
          <div class="user-cell">
            <div class="avatar" :class="'lv' + clampLevel(row.main_level)">
              {{ initials(row.display_name || row.account) }}
            </div>
            <div class="who">
              <div class="name">{{ row.display_name || row.account }}</div>
              <div class="sub">@{{ row.account }}</div>
            </div>
          </div>
        </template>
      </el-table-column>
      <el-table-column prop="email" label="邮箱" min-width="170">
        <template #default="{ row }">{{ row.email || '—' }}</template>
      </el-table-column>
      <el-table-column prop="phone" label="手机号" min-width="130">
        <template #default="{ row }">{{ row.phone || '—' }}</template>
      </el-table-column>
      <el-table-column label="部门归属" min-width="170">
        <template #default="{ row }">
          <template v-if="row.departments && row.departments.length">
            <el-tag v-for="d in row.departments" :key="d.id" size="small" class="dept-tag" effect="plain">
              {{ d.name }}
            </el-tag>
          </template>
          <span v-else class="muted">未分配</span>
        </template>
      </el-table-column>
      <el-table-column label="职级" width="150">
        <template #default="{ row }">
          <el-tag size="small" :type="levelType(row.main_level)">
            {{ levelLabel(row.main_level) }}<template v-if="row.main_level >= 1 && row.main_level <= 4"> · {{ row.sub_rank }}</template>
          </el-tag>
        </template>
      </el-table-column>
      <el-table-column label="归属" width="100">
        <template #default="{ row }">
          <el-tag size="small" :type="row.affiliation === 'internal' ? 'primary' : 'warning'" effect="plain">
            {{ row.affiliation === 'internal' ? '内部' : '外部' }}
          </el-tag>
        </template>
      </el-table-column>
      <el-table-column label="状态" width="100">
        <template #default="{ row }">
          <el-tag size="small" :type="row.status === 'enabled' ? 'success' : (row.status === 'pending' ? 'warning' : 'danger')" effect="plain">
            {{ row.status === 'enabled' ? '已启用' : (row.status === 'pending' ? '待审核' : '已停用') }}
          </el-tag>
        </template>
      </el-table-column>
      <el-table-column label="点数" width="90">
        <template #default="{ row }">{{ row.points || 0 }}</template>
      </el-table-column>
      <el-table-column label="操作" width="460">
        <template #default="{ row }">
          <template v-if="row.status === 'pending'">
            <el-button link type="success" @click="doApprove(row, true)">通过</el-button>
            <el-button link type="danger" @click="doApprove(row, false)">驳回</el-button>
          </template>
          <el-button link type="warning" :disabled="row.status==='pending'" @click="openLevel(row)">职级</el-button>
          <el-button v-if="isSuper" link type="success" :disabled="row.status==='pending'" @click="openDept(row)">部门</el-button>
          <el-button v-if="isL6" link type="warning" :disabled="row.status==='pending'" @click="openPoints(row)">加点</el-button>
          <el-button link type="danger" @click="doDelete(row)">删除</el-button>
        </template>
      </el-table-column>
    </el-table>

    <!-- 调整职级 -->
    <el-dialog v-model="showLevel" title="调整职级" width="460px">
      <el-form label-width="80px">
        <el-form-item label="账号">{{ cur && cur.account }}</el-form-item>
        <el-form-item label="归属">
          <el-radio-group v-model="lvlAff" @change="onAffChange">
            <el-radio value="internal">内部</el-radio>
            <el-radio value="external">外部</el-radio>
          </el-radio-group>
        </el-form-item>
        <el-form-item label="职级">
          <el-select v-model="lvl" :disabled="lvlAff === 'external'" style="width:160px">
            <el-option :value="6" label="6 顶级管理者"></el-option>
            <el-option :value="5" label="5 管理者"></el-option>
            <el-option :value="4" label="4 部门经理"></el-option>
            <el-option :value="3" label="3 组长"></el-option>
            <el-option :value="2" label="2 员工"></el-option>
            <el-option :value="1" label="1 实习生"></el-option>
            <el-option :value="0" label="0 外部人员"></el-option>
          </el-select>
          <el-select v-if="lvlAff === 'internal' && lvl >= 1 && lvl <= 4" v-model="sub" style="width:90px; margin-left:8px">
            <el-option :value="1" label="-1"></el-option>
            <el-option :value="2" label="-2"></el-option>
            <el-option :value="3" label="-3"></el-option>
          </el-select>
        </el-form-item>
      </el-form>
      <template #footer>
        <el-button @click="showLevel = false">取消</el-button>
        <el-button type="primary" @click="doLevel">保存</el-button>
      </template>
    </el-dialog>

    <!-- 任命用户 -->
    <el-dialog v-model="showCreate" title="任命用户" width="460px">
      <el-form label-width="90px">
        <el-form-item label="账号"><el-input v-model="nc.account" /></el-form-item>
        <el-form-item label="姓名"><el-input v-model="nc.display_name" /></el-form-item>
        <el-form-item label="初始密码"><el-input v-model="nc.password" show-password /></el-form-item>
        <el-form-item label="归属">
          <el-radio-group v-model="nc.affiliation">
            <el-radio value="internal">内部</el-radio>
            <el-radio value="external">外部</el-radio>
          </el-radio-group>
          <div style="font-size:12px;color:#909399;margin-left:8px">内部账号创建后需上级审核通过方可登录</div>
        </el-form-item>
        <el-form-item label="手机号"><el-input v-model="nc.phone" placeholder="必填" /></el-form-item>
        <el-form-item label="邮箱"><el-input v-model="nc.email" placeholder="选填" /></el-form-item>
        <el-form-item label="职级">
          <el-select v-model="nc.main_level" :disabled="nc.affiliation === 'external'" style="width:130px">
            <el-option :value="6" label="6 顶级管理者"></el-option>
            <el-option :value="5" label="5 管理者"></el-option>
            <el-option :value="4" label="4 部门经理"></el-option>
            <el-option :value="3" label="3 组长"></el-option>
            <el-option :value="2" label="2 员工"></el-option>
            <el-option :value="1" label="1 实习生"></el-option>
          </el-select>
          <el-select v-if="nc.affiliation === 'internal' && nc.main_level >= 1 && nc.main_level <= 4" v-model="nc.sub_rank" style="width:90px; margin-left:8px">
            <el-option :value="1" label="-1"></el-option>
            <el-option :value="2" label="-2"></el-option>
            <el-option :value="3" label="-3"></el-option>
          </el-select>
        </el-form-item>
      </el-form>
      <template #footer>
        <el-button @click="showCreate = false">取消</el-button>
        <el-button type="primary" @click="doCreate">任命</el-button>
      </template>
    </el-dialog>

    <!-- 设置部门 -->
    <el-dialog v-model="showDept" :title="`设置部门 — ${cur ? (cur.display_name || cur.account) : ''}`" width="460px">
      <el-checkbox-group v-model="selDeptIds" class="dept-checks">
        <el-checkbox v-for="d in depts" :key="d.id" :value="d.id" style="display:block">
          {{ d.name }}<span class="muted" v-if="d.member_count">（{{ d.member_count }} 人）</span>
        </el-checkbox>
      </el-checkbox-group>
      <div v-if="!depts.length" class="muted dept-empty">暂未创建部门，请先到「部门管理」创建。</div>
      <template #footer>
        <el-button @click="showDept = false">取消</el-button>
        <el-button type="primary" :loading="deptSaving" @click="doDept">保存</el-button>
      </template>
    </el-dialog>

    <!-- 加点数 -->
    <el-dialog v-model="showPoints" title="调整点数" width="460px">
      <el-form label-width="100px">
        <el-form-item label="账号">{{ gp.account }}</el-form-item>
        <el-form-item label="当前点数">{{ cur ? (cur.points || 0) : 0 }}</el-form-item>
        <el-form-item label="变动点数">
          <el-input-number v-model="gp.delta" :step="100" :min="-999999999" :max="999999999" controls-position="right" style="width: 220px" />
        </el-form-item>
        <el-form-item label="备注">
          <el-input v-model="gp.reason" placeholder="如：充值 100 元 / 月度补贴" />
        </el-form-item>
        <div class="rmb-tip">1 元 = 100 点数，当前变动约合 <b>¥{{ (Math.abs(Number(gp.delta)||0) / 100).toFixed(2) }}</b></div>
      </el-form>
      <template #footer>
        <el-button @click="showPoints = false">取消</el-button>
        <el-button type="primary" :loading="gpSaving" @click="doGrantPoints">确定</el-button>
      </template>
    </el-dialog>
  </div>
</template>

<script>
import { ElMessage, ElMessageBox } from 'element-plus'
import { Search } from '@element-plus/icons-vue'
import { listUsers, createUser, updateUser, deleteUser, approveUser, grantPoints, listDepartments, addDeptMember, removeDeptMember } from '../api'
import { useAuthStore } from '../store/auth'
export default {
  name: 'Users',
  components: { Search },
  data() {
    return {
      users: [], loading: false, q: '', cur: null,
      showLevel: false, lvl: 2, sub: 1, lvlAff: 'internal',
      showCreate: false, nc: {},
      isSuper: false, isL6: false,
      depts: [], showDept: false, selDeptIds: [], deptSaving: false,
      showPoints: false, gp: { account: '', delta: 0, reason: '' }, gpSaving: false
    }
  },
  created() {
    const auth = useAuthStore()
    this.isSuper = !!auth.user && auth.user.global_role === 'super_admin'
    this.isL6 = this.isSuper && !!(auth.user && (auth.user.main_level | 0) >= 6)
    if (this.isSuper) listDepartments().then((d) => (this.depts = d)).catch(() => {})
  },
  mounted() { this.load() },
  methods: {
    initials(name) {
      if (!name) return '?'
      const s = String(name).trim()
      return s.length > 1 ? s.slice(0, 2).toUpperCase() : s.toUpperCase()
    },
    clampLevel(l) { return Math.max(0, Math.min(6, l || 0)) },
    levelLabel(l) {
      return { 0: '外部人员', 1: '实习生', 2: '员工', 3: '组长', 4: '部门经理', 5: '管理者', 6: '顶级管理者' }[l] || '未知'
    },
    levelType(l) {
      if (l >= 6) return 'danger'
      if (l >= 4) return 'warning'
      if (l >= 1) return 'primary'
      return 'info'
    },
    appointerName(id) {
      if (!id) return '—'
      const uid = Number(id)
      const found = this.users.find((u) => Number(u.id) === uid)
      if (found) return found.display_name || found.account
      return '#' + uid
    },
    formatTime(t) {
      if (!t) return '—'
      const s = String(t).replace('T', ' ').replace(/\.[\d]+Z?$/, '')
      return s.length >= 19 ? s.slice(0, 19) : (s || '—')
    },
    load() {
      this.loading = true
      listUsers(this.q).then((d) => (this.users = d)).finally(() => (this.loading = false))
    },
    openLevel(row) {
      this.cur = row
      this.lvl = row.main_level
      this.sub = row.sub_rank || 1
      this.lvlAff = row.affiliation === 'external' ? 'external' : 'internal'
      if (this.lvlAff === 'external') this.lvl = 0
      this.showLevel = true
    },
    onAffChange(v) {
      if (v === 'external') this.lvl = 0
      else if (this.lvl < 1 || this.lvl > 6) this.lvl = 2
    },
    async doLevel() {
      await updateUser(this.cur.id, {
        main_level: this.lvl,
        sub_rank: this.sub,
        affiliation: this.lvlAff === 'external' ? 'external' : 'internal',
        global_role: this.lvl >= 6 ? 'super_admin' : 'normal'
      })
      ElMessage.success('已调整'); this.showLevel = false; this.load()
    },
    openCreate() {
      this.nc = { affiliation: 'internal', main_level: 2, sub_rank: 1, phone: '', email: '' }
      this.showCreate = true
    },
    async doCreate() {
      if (!this.nc.account || !this.nc.password || !this.nc.phone) {
        ElMessage.warning('账号、密码和手机号均为必填')
        return
      }
      await createUser({
        ...this.nc,
        global_role: this.nc.main_level >= 6 ? 'super_admin' : 'normal'
      })
      ElMessage.success('已任命' + (this.nc.affiliation === 'internal' ? '（待上级审核）' : ''))
      this.showCreate = false; this.load()
    },
    async doApprove(row, pass) {
      const t = pass ? '通过' : '驳回'
      await ElMessageBox.confirm(`确认${t}账号「${row.account}」的审核吗？`, '审核', {
        type: pass ? 'warning' : 'error'
      })
      await approveUser(row.id, pass)
      ElMessage.success(`已${t}`); this.load()
    },
    openPoints(row) {
      this.cur = row
      this.gp = { account: row.account, delta: 0, reason: '' }
      this.showPoints = true
    },
    async doGrantPoints() {
      const d = Number(this.gp.delta)
      if (!this.gp.account) { ElMessage.warning('缺少账号'); return }
      if (!Number.isInteger(d) || d === 0) { ElMessage.warning('请输入非零整数点数'); return }
      this.gpSaving = true
      try {
        await grantPoints({ account: this.gp.account, delta: d, reason: this.gp.reason || '' })
        ElMessage.success(`已为「${this.gp.account}」调整${d}点`)
        this.showPoints = false
        this.load()
      } finally { this.gpSaving = false }
    },
    async doDelete(row) {
      await ElMessageBox.confirm(`确认删除账号「${row.account}」吗？`, '提示', { type: 'warning' })
      await deleteUser(row.id)
      ElMessage.success('已删除'); this.load()
    },
    openDept(row) {
      this.cur = row
      this.selDeptIds = (row.departments || []).map((d) => d.id)
      if (this.isSuper && !this.depts.length) listDepartments().then((d) => (this.depts = d)).catch(() => {})
      this.showDept = true
    },
    async doDept() {
      const account = this.cur.account
      const curIds = (this.cur.departments || []).map((d) => d.id)
      const newSet = new Set(this.selDeptIds)
      const toAdd = this.selDeptIds.filter((id) => !curIds.includes(id))
      const toRemove = curIds.filter((id) => !newSet.has(id))
      if (!toAdd.length && !toRemove.length) { ElMessage.info('未作改动'); this.showDept = false; return }
      this.deptSaving = true
      try {
        for (const id of toAdd) await addDeptMember(id, account)
        for (const id of toRemove) await removeDeptMember(id, account)
        ElMessage.success('部门已更新')
        this.showDept = false
        this.load()
      } catch (e) { /* 拦截器已提示 */ } finally { this.deptSaving = false }
    }
  }
}
</script>

<style scoped>
.page-head {
  display: flex; align-items: center; justify-content: space-between; margin-bottom: 18px; flex-wrap: wrap; gap: 12px;
}
.page-head h2 { margin: 0 0 4px; }
.page-head .sub { color: var(--tech-muted); font-size: 13px; }
.head-right { display: flex; gap: 10px; align-items: center; }

.user-table { --el-table-header-bg-color: rgba(56,189,248,.05); }

.user-cell { display: flex; align-items: center; gap: 10px; }
.avatar {
  width: 34px; height: 34px; border-radius: 9px; flex: none;
  display: flex; align-items: center; justify-content: center;
  color: #fff; font-weight: 600; font-size: 13px; background: linear-gradient(135deg,#38b6f8,#6f7cf3);
}
.avatar.lv6 { background: linear-gradient(135deg,#f0415b,#ff8a3d); }
.avatar.lv5 { background: linear-gradient(135deg,#7b5cff,#38bdf8); }
.avatar.lv4 { background: linear-gradient(135deg,#ff9f43,#f66d8b); }
.avatar.lv3 { background: linear-gradient(135deg,#38b6f8,#2dd4bf); }
.avatar.lv0 { background: linear-gradient(135deg,#8a8a96,#b3b3bd); }
.who .name { font-weight: 600; line-height: 1.3; }
.who .sub { color: var(--tech-muted); font-size: 12px; }

.dept-tag { margin: 2px 4px 2px 0; }
.muted { color: var(--tech-muted); font-size: 13px; }

.dept-tip { color: var(--tech-muted); font-size: 13px; margin: 0 0 12px; }
.dept-checks .el-checkbox { margin-bottom: 10px; }
.dept-empty { padding: 20px 0; text-align: center; }

.rmb-tip { color: var(--tech-muted); font-size: 13px; padding-left: 100px; }
.rmb-tip b { color: #38b6f8; }
</style>