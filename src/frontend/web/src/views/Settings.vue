<template>
  <div class="settings-wrap">
    <el-card class="panel profile">
      <header class="card-title"><el-icon><UserFilled /></el-icon>个人设置</header>

      <div class="profile-hero">
        <div class="avatar-wrap" @click="chooseAvatar">
          <el-avatar :size="84" :src="avatarImg" class="big-avatar">{{ avatar }}</el-avatar>
          <span class="avatar-mask"><el-icon><Camera /></el-icon></span>
        </div>
        <div class="profile-head">
          <div class="p-name">{{ displayName }}</div>
          <div class="p-sub">
            <el-tag size="small" :type="affilType">{{ affiliation }}</el-tag>
            <el-tag size="small" :type="levelType">{{ levelLabel }}</el-tag>
          </div>
        </div>
      </div>
      <input
        ref="fileInput"
        type="file"
        accept="image/png,image/jpeg,image/gif,image/webp"
        style="display: none"
        @change="onAvatarChange"
      />

      <el-form label-position="top" class="edit-form">
        <el-form-item label="名字（系统内唯一）">
          <el-input v-model="editDisplay" placeholder="显示名称" size="large" />
        </el-form-item>
        <el-form-item label="ID（系统内唯一，即邮箱账号）">
          <el-input v-model="editAccount" placeholder="登录 ID" size="large" />
        </el-form-item>
        <div class="form-row">
          <el-form-item label="手机号">
            <el-input v-model="editPhone" placeholder="手机号" />
          </el-form-item>
          <el-form-item label="邮箱">
            <el-input :model-value="emailAccount" disabled placeholder="由 ID 自动生成" />
          </el-form-item>
        </div>
        <div class="readonly-rows">
          <div class="i-row"><span class="i-k">点数</span><span class="i-v">{{ points }} 点</span></div>
        </div>
      </el-form>

      <el-button type="primary" size="large" :loading="saving" class="save-btn" @click="saveProfile">
        <el-icon><Check /></el-icon>保存
      </el-button>
    </el-card>
  </div>
</template>

<script>
import { UserFilled, Check, Camera } from '@element-plus/icons-vue'
import { updateProfile, uploadAvatar, avatarUrl } from '../api'
import { ElMessage } from 'element-plus'
import { useAuthStore } from '../store/auth'

const LEVEL_LABEL = { 0: '外部', 1: '实习', 2: '员工', 3: '组长', 4: '经理', 5: '管理者', 6: '顶级管理者' }
const LEVEL_TYPE = { 0: 'info', 1: 'info', 2: 'primary', 3: 'success', 4: 'warning', 5: 'danger', 6: 'danger' }

export default {
  name: 'Settings',
  components: { UserFilled, Check, Camera },
  data() {
    return {
      auth: null,
      saving: false,
      editDisplay: '',
      editAccount: '',
      editPhone: '',
      uploading: false,
      avatarVersion: 0
    }
  },
  computed: {
    user() { return this.auth ? this.auth.user : null },
    account() { return (this.user && this.user.account) || '' },
    displayName() { return this.user ? (this.user.display_name || this.user.account) : '' },
    phone() { return (this.user && this.user.phone) || '' },
    // 邮箱即 ID 本身（不加 @ 前缀）
    emailAccount() { return this.editAccount || this.account || '—' },
    points() { return (this.user && (this.user.points | 0)) || 0 },
    levelLabel() {
      const lv = this.user ? this.user.main_level : undefined
      return LEVEL_LABEL[lv] || '—'
    },
    levelType() {
      const lv = this.user ? this.user.main_level : undefined
      return LEVEL_TYPE[lv] || 'info'
    },
    affiliation() { return this.user && this.user.affiliation === 'internal' ? '内部在职' : '外部访客' },
    affilType() { return this.user && this.user.affiliation === 'internal' ? 'success' : 'info' },
    avatar() {
      const n = (this.user && (this.user.display_name || this.user.account)) || '?'
      return n.charAt(0).toUpperCase()
    },
    avatarImg() {
      const uid = this.user && this.user.id
      if (!uid || !(this.user && this.user.avatar)) return ''
      return avatarUrl(uid) + '&v=' + this.avatarVersion
    }
  },
  created() {
    this.auth = useAuthStore()
    this.editDisplay = this.displayName
    this.editAccount = this.account
    this.editPhone = this.phone
  },
  methods: {
    async saveProfile() {
      const display = (this.editDisplay || '').trim()
      const account = (this.editAccount || '').trim()
      const phone = (this.editPhone || '').trim()
      if (!display) { ElMessage.warning('名字不能为空'); return }
      if (!account) { ElMessage.warning('ID 不能为空'); return }
      this.saving = true
      try {
        await updateProfile({ display_name: display, account, phone })
        await this.auth.fetchMe()
        ElMessage.success('已保存')
      } catch (e) {} finally { this.saving = false }
    },
    chooseAvatar() {
      this.$refs.fileInput && this.$refs.fileInput.click()
    },
    async onAvatarChange(e) {
      const file = e.target.files && e.target.files[0]
      e.target.value = ''
      if (!file) return
      if (file.size > 2 * 1024 * 1024) {
        ElMessage.warning('头像不能超过 2MB')
        return
      }
      this.uploading = true
      try {
        await uploadAvatar(file, file.name)
        await this.auth.fetchMe()
        this.avatarVersion++
        ElMessage.success('头像已更新')
      } catch (err) {} finally { this.uploading = false }
    }
  }
}
</script>

<style scoped>
.settings-wrap { display: flex; flex-direction: column; gap: 18px; max-width: 680px; }
.panel {
  background: var(--tech-panel);
  border: 1px solid var(--tech-border);
  border-radius: 14px;
}
.card-title {
  display: flex; align-items: center; gap: 8px;
  font-weight: 700; color: var(--tech-text); margin-bottom: 20px;
}
.card-title :deep(.el-icon) { color: var(--tech-accent); }

.profile-hero {
  display: flex; align-items: center; gap: 20px;
  padding: 20px; margin-bottom: 20px;
  background: linear-gradient(135deg, rgba(96,165,250,.08), rgba(34,211,238,.05));
  border: 1px solid var(--tech-border); border-radius: 12px;
}
.avatar-wrap { position: relative; cursor: pointer; flex-shrink: 0; }
.big-avatar { background: linear-gradient(135deg, #60a5fa, #22d3ee); font-weight: 700; }
.avatar-mask {
  position: absolute; inset: 0; border-radius: 50%;
  display: flex; align-items: center; justify-content: center;
  color: #fff; font-size: 20px; opacity: 0; transition: opacity .2s;
  background: rgba(0,0,0,.45);
}
.avatar-wrap:hover .avatar-mask { opacity: 1; }
.profile-head .p-name { font-size: 22px; font-weight: 800; color: var(--tech-text); }
.profile-head .p-sub { display: flex; gap: 8px; margin-top: 8px; }

.edit-form { margin-bottom: 10px; }
.form-row { display: grid; grid-template-columns: 1fr 1fr; gap: 14px; }
.readonly-rows { display: flex; flex-direction: column; gap: 10px; margin: 6px 0 18px; }
.i-row {
  display: flex; align-items: center; justify-content: space-between;
  padding: 10px 14px; border-radius: 8px;
  background: rgba(255,255,255,.03); border: 1px solid var(--tech-border);
}
.i-k { color: var(--tech-muted); font-size: 13px; }
.i-v { color: var(--tech-text); font-weight: 700; }
.save-btn { width: 100%; }
</style>