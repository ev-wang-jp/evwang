<template>
  <div class="settings-wrap">
    <el-card class="panel profile">
      <header class="card-title"><el-icon><UserFilled /></el-icon>个人设置</header>

      <div class="profile-avatar">
        <el-avatar :size="72" :src="avatarImg">{{ avatar }}</el-avatar>
        <div class="profile-id">
          <div class="p-name">{{ displayName || '—' }}</div>
          <div class="p-account">@{{ account }}</div>
          <el-button size="small" :loading="uploading" @click="chooseAvatar">更换头像</el-button>
        </div>
        <input
          ref="fileInput"
          type="file"
          accept="image/png,image/jpeg,image/gif,image/webp"
          style="display: none"
          @change="onAvatarChange"
        />
      </div>

      <el-form label-position="top" class="edit-form">
        <div class="form-row">
          <el-form-item label="名字（唯一）">
            <el-input v-model="editDisplay" placeholder="显示名称，系统内唯一" />
          </el-form-item>
          <el-form-item label="手机号">
            <el-input v-model="editPhone" placeholder="手机号" />
          </el-form-item>
        </div>
        <div class="readonly-rows">
          <div class="i-row"><span class="i-k">所属</span><el-tag size="small" :type="affilType">{{ affiliation }}</el-tag></div>
          <div class="i-row"><span class="i-k">职级</span><el-tag size="small" :type="levelType">{{ levelLabel }}</el-tag></div>
          <div class="i-row"><span class="i-k">邮箱</span><span class="i-v">{{ email || '—' }}</span></div>
          <div class="i-row"><span class="i-k">点数</span><span class="i-v">{{ points }} 点</span></div>
        </div>
      </el-form>

      <el-button type="primary" :loading="saving" @click="saveProfile">
        <el-icon><Check /></el-icon>保存
      </el-button>
    </el-card>
  </div>
</template>

<script>
import {
  UserFilled, Check
} from '@element-plus/icons-vue'
import { updateProfile, uploadAvatar, avatarUrl } from '../api'
import { ElMessage } from 'element-plus'
import { useAuthStore } from '../store/auth'

const LEVEL_LABEL = { 0: '外部', 1: '实习', 2: '员工', 3: '组长', 4: '经理', 5: '管理者', 6: '顶级管理者' }
const LEVEL_TYPE = { 0: 'info', 1: 'info', 2: 'primary', 3: 'success', 4: 'warning', 5: 'danger', 6: 'danger' }

export default {
  name: 'Settings',
  components: {
    UserFilled, Check
  },
  data() {
    return {
      auth: null,
      saving: false,
      editDisplay: '',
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
    email() { return (this.user && this.user.email) || '' },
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
    this.editPhone = this.phone
  },
  methods: {
    async saveProfile() {
      const display = (this.editDisplay || '').trim()
      const phone = (this.editPhone || '').trim()
      if (!display) { ElMessage.warning('名字不能为空'); return }
      this.saving = true
      try {
        await updateProfile({ display_name: display, phone })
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
.settings-wrap { display: flex; flex-direction: column; gap: 18px; }
.panel {
  background: var(--tech-panel);
  border: 1px solid var(--tech-border);
  border-radius: 12px;
}
.card-title {
  display: flex; align-items: center; gap: 8px;
  font-weight: 700; color: var(--tech-text);
}
.card-title :deep(.el-icon) { color: var(--tech-accent); }

.profile-avatar { display: flex; align-items: center; gap: 16px; margin-bottom: 18px; }
.profile-id .p-name { font-size: 18px; font-weight: 700; color: var(--tech-text); }
.profile-id .p-account { font-size: 13px; color: var(--tech-muted); margin-bottom: 6px; }

.edit-form { margin-bottom: 8px; }
.form-row { display: grid; grid-template-columns: 1fr 1fr; gap: 14px; }
.readonly-rows { display: flex; flex-direction: column; gap: 10px; margin-bottom: 18px; }
.i-row {
  display: flex; align-items: center; justify-content: space-between;
  padding: 10px 12px; border-radius: 8px;
  background: rgba(255,255,255,.03); border: 1px solid var(--tech-border);
}
.i-k { color: var(--tech-muted); font-size: 13px; }
.i-v { color: var(--tech-text); font-weight: 600; }
</style>