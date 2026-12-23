<template>
  <div class="login-page">
    <el-card class="login-card">
      <template #header>
        <div class="login-brand">
          <div class="brand-title">{{ $t('login.title') }}</div>
        </div>
      </template>
      <el-form @submit.prevent="doLogin" :model="form" label-position="top">
        <el-form-item>
          <el-input
            v-model="form.phone"
            :placeholder="$t('login.phonePhSms')"
            :prefix-icon="Iphone"
            maxlength="11"
            @keyup.enter="doLogin"
          />
        </el-form-item>
        <el-form-item>
          <div class="captcha-row">
            <el-input v-model="form.sms_code" :placeholder="$t('login.captchaPh')" maxlength="6" @keyup.enter="doLogin" />
            <el-button class="send-btn" :disabled="countdown > 0" :loading="sending" @click="sendLoginCode">
              {{ countdown > 0 ? $t('login.resendAfter', { count: countdown }) : $t('login.getSmsCode') }}
            </el-button>
          </div>
        </el-form-item>
        <el-form-item>
          <el-button class="login-btn" :loading="loading" @click="doLogin">
            {{ $t('login.doLogin') }}
          </el-button>
        </el-form-item>
        <div style="text-align: center; margin-top: 10px">
          <lang-switch />
        </div>
        <div style="text-align: center; margin-top: 14px">
          <el-button text @click="$router.push('/')">
            <el-icon style="margin-right: 4px"><Back /></el-icon>{{ $t('login.backHome') }}
          </el-button>
        </div>
      </el-form>
    </el-card>
  </div>
</template>

<script>
import { Back, Iphone } from '@element-plus/icons-vue'
import { ElMessage } from 'element-plus'
import { useAuthStore } from '../store/auth'
import { sendSms } from '../api'
import { useRouter } from 'vue-router'

export default {
  name: 'Login',
  components: {},
  setup() {
    const auth = useAuthStore()
    const router = useRouter()
    return { auth, router }
  },
  data() {
    return {
      form: { phone: '', sms_code: '' },
      loading: false,
      sending: false,
      countdown: 0,
      timer: null
    }
  },
  beforeUnmount() {
    if (this.timer) clearInterval(this.timer)
  },
  methods: {
    // 发送验证码：不自动填充，不弹提示
    handleSmsSent(phone, scenario) {
      return sendSms({ phone, scene: scenario })
    },
    sendLoginCode() {
      if (!/^1\d{10}$/.test(this.form.phone)) {
        ElMessage.warning(this.$t('login.msgNeedPhone')); return
      }
      this.sending = true
      this.handleSmsSent(this.form.phone, 'login')
        .finally(() => {
          this.sending = false
          this.countdown = 60
          if (this.timer) clearInterval(this.timer)
          this.timer = setInterval(() => {
            if (this.countdown-- <= 1) { clearInterval(this.timer); this.timer = null }
          }, 1000)
        })
    },
    validSms(code) {
      if (!code) { ElMessage.warning(this.$t('login.msgNeedCaptcha')); return false }
      if (!/^\d{6}$/.test(code)) { ElMessage.warning(this.$t('login.msgCaptchaFormat')); return false }
      return true
    },
    async doLogin() {
      if (!this.form.phone) {
        ElMessage.warning(this.$t('login.msgNeedPhone')); return
      }
      if (!this.validSms(this.form.sms_code)) return
      const payload = { mode: 'sms', phone: this.form.phone, sms_code: this.form.sms_code }
      this.loading = true
      try {
        const user = await this.auth.login(payload)
        ElMessage.success(this.$t('login.msgLoginOk'))
        const redirect = this.$route.query.redirect
        if (user && user.affiliation === 'external') {
          this.$router.push(redirect || '/')
        } else {
          this.$router.push(redirect || '/files')
        }
      } finally {
        this.loading = false
      }
    }
  }
}
</script>

<style scoped>
.login-page {
  height: 100%;
  display: flex;
  align-items: center;
  justify-content: center;
  background:
    radial-gradient(circle at 20% 20%, rgba(56,189,248,.18), transparent 50%),
    radial-gradient(circle at 80% 80%, rgba(129,140,248,.2), transparent 50%),
    var(--tech-bg);
  position: relative;
  overflow: hidden;
}
/* 网格科技背景 */
.login-page::before {
  content: '';
  position: absolute;
  inset: 0;
  background:
    linear-gradient(rgba(56,189,248,.06) 1px, transparent 1px),
    linear-gradient(90deg, rgba(56,189,248,.06) 1px, transparent 1px);
  background-size: 44px 44px;
  pointer-events: none;
}
.login-card {
  width: 400px;
  background: rgba(13,18,32,.72) !important;
  backdrop-filter: blur(14px);
  border: 1px solid var(--tech-border) !important;
  border-radius: 14px;
  box-shadow: 0 0 40px rgba(56,189,248,.12);
  z-index: 1;
  animation: fadeUp .5s ease;
}
.login-brand { text-align: center; padding: 2px 0 4px; }
.login-brand .brand-title {
  font-size: 22px; font-weight: 700; line-height: 1.3;
  letter-spacing: .5px;
  background: linear-gradient(90deg, #38bdf8, #a78bfa);
  -webkit-background-clip: text; background-clip: text;
  -webkit-text-fill-color: transparent; color: transparent;
}
.login-card :deep(.el-card__header) {
  color: var(--tech-text);
  font-size: 16px;
  border-bottom: 1px solid var(--tech-border);
  padding: 18px 22px 14px;
}
.login-card :deep(.el-form-item) {
  margin-bottom: 16px;
}
.login-card :deep(.el-form-item__label) {
  color: var(--tech-text);
  font-size: 13px;
  padding: 0 0 6px;
  line-height: 1.2;
}
.login-card :deep(.el-input__wrapper) {
  background: rgba(255,255,255,.05) !important;
  border-radius: 8px;
}
.mode-switch {
  width: 100%;
  display: flex;
}
.mode-switch :deep(.el-radio-button) {
  flex: 1;
}
.mode-switch :deep(.el-radio-button__inner) {
  width: 100%;
}
.captcha-row {
  display: flex;
  width: 100%;
  gap: 10px;
  align-items: center;
}
.captcha-row .el-input { flex: 1; }
.send-btn {
  flex: none; min-width: 108px; font-size: 13px; padding: 0 12px; height: 32px;
  color: var(--tech-accent);
  background: rgba(56, 189, 248, 0.08);
  border: 1px solid rgba(56, 189, 248, 0.4);
  border-radius: 8px;
  transition: all .25s;
}
.send-btn:hover:not(.is-disabled) {
  color: #fff;
  background: rgba(56, 189, 248, 0.18);
  border-color: var(--tech-accent);
  box-shadow: 0 0 14px rgba(56, 189, 248, 0.4);
}
.login-btn {
  width: 100%; height: 42px; font-size: 15px; font-weight: 700; letter-spacing: 2px;
  color: #7dd3fc;
  background: rgba(56, 189, 248, 0.08);
  border: 1px solid rgba(96, 165, 250, 0.4); border-radius: 10px;
  box-shadow: none;
  transition: all .25s;
  animation: loginPulse 2.4s ease-in-out infinite;
}
.login-btn:hover {
  background: rgba(96, 165, 250, 0.15);
  border-color: #60a5fa;
  color: #fff;
  box-shadow: 0 0 18px rgba(96, 165, 250, 0.4);
  transform: translateY(-1px);
}
@keyframes loginPulse {
  0%, 100% { box-shadow: 0 4px 18px rgba(59, 130, 246, 0.3); }
  50% { box-shadow: 0 4px 30px rgba(34, 211, 238, 0.6); }
}
@keyframes fadeUp {
  from { opacity: 0; transform: translateY(14px); }
  to   { opacity: 1; transform: translateY(0); }
}
.reg-affil { display: inline-flex; align-items: center; }
.reg-affil .el-tag {
  background: linear-gradient(90deg, #f59e0b, #f97316) !important;
  border: none !important; font-weight: 600; letter-spacing: 1px;
}
.tip-line {
  font-size: 12px; color: var(--tech-muted);
  margin-top: 8px; line-height: 1.7; opacity: .85;
}
.captcha-row {
  display: flex; align-items: center; gap: 10px; width: 100%;
}
.captcha-row .el-input { flex: 1; }
.captcha-row .el-button { flex-shrink: 0; }
</style>