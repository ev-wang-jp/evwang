<template>
  <div class="settings-wrap">
    <div class="grid">
      <!-- 个人资料 -->
      <el-card class="panel profile">
        <header class="card-title"><el-icon><UserFilled /></el-icon>个人资料</header>
        <div class="profile-avatar">
          <el-avatar :size="64" :src="avatarImg">{{ avatar }}</el-avatar>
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
        <div class="info-rows">
          <div class="i-row"><span class="i-k">手机号</span><span class="i-v">{{ phone || '—' }}</span></div>
          <div class="i-row"><span class="i-k">所属</span><el-tag size="small" :type="affilType">{{ affiliation }}</el-tag></div>
          <div class="i-row"><span class="i-k">职级</span><el-tag size="small" :type="levelType">{{ levelLabel }}</el-tag></div>
        </div>
      </el-card>

      <!-- 修改资料 -->
      <el-card class="panel pass">
        <header class="card-title"><el-icon><Edit /></el-icon>修改资料</header>
        <el-form label-position="top" size="default">
          <el-form-item label="账号（登录标识）">
            <el-input v-model="editAccount" placeholder="修改登录账号" />
          </el-form-item>
          <el-form-item label="显示名称">
            <el-input v-model="editDisplay" placeholder="修改显示名称" />
          </el-form-item>
        </el-form>
        <el-button type="primary" :loading="saving" @click="saveProfile"><el-icon><Check /></el-icon>保存资料</el-button>
      </el-card>

      <!-- 我的点数 -->
      <el-card class="panel recharge">
        <header class="card-title"><el-icon><Wallet /></el-icon>我的点数</header>
        <div class="balance-row">
          <span class="balance-num">{{ points }}</span><span class="balance-unit">点可用余额</span>
        </div>
      </el-card>
    </div>
  </div>
</template>

<script>
import {
  UserFilled, Edit, Check, Wallet
} from '@element-plus/icons-vue'
import { updateProfile, uploadAvatar, avatarUrl } from '../api'
import { ElMessage } from 'element-plus'
import { useAuthStore } from '../store/auth'

const LEVEL_LABEL = { 0: '外部', 1: '实习', 2: '员工', 3: '组长', 4: '经理', 5: 'CEO', 6: '董事长' }
const LEVEL_TYPE = { 0: 'info', 1: 'info', 2: 'primary', 3: 'success', 4: 'warning', 5: 'danger', 6: 'danger' }

export default {
  name: 'Settings',
  components: {
    UserFilled, Edit, Check, Wallet
  },
  data() {
    return {
      auth: null,
      saving: false,
      editAccount: '',
      editDisplay: '',
      uploading: false,
      avatarVersion: 0
    }
  },
  computed: {
    user() { return this.auth ? this.auth.user : null },
    account() { return (this.user && this.user.account) || '' },
    displayName() { return this.user ? (this.user.display_name || this.user.account) : '' },
    phone() { return (this.user && this.user.phone) || '' },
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
    this.editAccount = this.account
    this.editDisplay = this.displayName
  },
  methods: {
    async saveProfile() {
      const account = (this.editAccount || '').trim()
      const display = (this.editDisplay || '').trim()
      if (!account) { ElMessage.warning('账号不能为空'); return }
      if (!display) { ElMessage.warning('显示名称不能为空'); return }
      this.saving = true
      try {
        await updateProfile({ account, display_name: display })
        await this.auth.fetchMe()
        ElMessage.success('已保存')
        this.editAccount = this.account
        this.editDisplay = this.displayName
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
.grid {
  display: grid; grid-template-columns: repeat(auto-fit, minmax(300px, 1fr));
  gap: 18px;
}
.panel {
  background: var(--tech-panel);
  border: 1px solid var(--tech-border);
  border-radius: 12px;
}
.panel :deep(.el-card__header) { border-bottom: 1px solid var(--tech-border); }
.card-title {
  display: flex; align-items: center; gap: 8px;
  font-weight: 700; color: var(--tech-text);
}
.card-title :deep(.el-icon) { color: var(--tech-accent); }
.card-head { display: inline-flex; align-items: center; gap: 8px; }

.profile-avatar { display: flex; align-items: center; gap: 16px; margin-bottom: 18px; }
.profile-id .p-name { font-size: 18px; font-weight: 700; color: var(--tech-text); }
.profile-id .p-account { font-size: 13px; color: var(--tech-muted); }
.info-rows { display: flex; flex-direction: column; gap: 10px; }
.i-row {
  display: flex; align-items: center; justify-content: space-between;
  padding: 10px 12px; border-radius: 8px;
  background: rgba(255,255,255,.03); border: 1px solid var(--tech-border);
}
.i-k { color: var(--tech-muted); font-size: 13px; }
.i-v { color: var(--tech-text); font-weight: 600; }

.balance-row { display: flex; align-items: baseline; gap: 10px; margin: 6px 0 16px; }
.balance-num {
  font-size: 34px; font-weight: 800;
  background: linear-gradient(90deg, var(--tech-accent), var(--tech-accent2));
  -webkit-background-clip: text; background-clip: text;
  -webkit-text-fill-color: transparent;
}
.balance-unit { color: var(--tech-muted); font-size: 13px; }
.amounts { display: flex; flex-wrap: wrap; gap: 8px; margin-bottom: 16px; }
.pay-btn { width: 100%; }
</style>