<template>
  <view class="page">
    <!-- 登录界面：管理端也需密码登录 -->
    <view v-if="!loggedIn" class="login-wrap">
      <view class="login-card">
        <view class="brand">
          <view class="logo">厂讯</view>
          <view class="sub">上位机 · 管理员端</view>
        </view>
        <view class="field">
          <input
            v-model="password"
            class="input"
            type="password"
            password
            placeholder="请输入厂讯密码"
            confirm-type="done"
            @confirm="doLogin"
          />
        </view>
        <button class="btn primary" :disabled="busy" @tap="doLogin">
          {{ busy ? '登录中…' : '登 录' }}
        </button>
        <view class="tip">厂讯上位机正在监听局域网，等待工人设备接入</view>
      </view>
    </view>

    <!-- 管理界面 -->
    <block v-else>
      <!-- 菜单 -->
      <view class="menu">
        <view class="menu-item" :class="tab === 'workers' ? 'active' : ''" @tap="switchTab('workers')">
          工人列表
        </view>
        <view class="menu-item" :class="tab === 'settings' ? 'active' : ''" @tap="switchTab('settings')">
          用户设置
        </view>
      </view>

      <!-- 工人列表 -->
      <block v-if="tab === 'workers'">
        <view class="head">
          <view class="state-wrap">
            <view class="dot" :class="store.connected ? 'on' : ''"></view>
            <text class="state-text">{{ store.connected ? '厂讯运行中' : '厂讯服务启动中…' }}</text>
          </view>
          <text class="count">在线工人 {{ onlineCount }} / {{ store.clients.length }}</text>
        </view>

        <view class="lan-card" v-if="lanIps.length">
          <text class="lan-title">本机局域网 IP</text>
          <text class="lan-addrs">{{ lanIps.join('　') }}</text>
          <text class="lan-tip">手机需连接与电脑同一 WiFi 网段（前三段一致），并已授予定位权限</text>
        </view>

        <view v-if="!store.clients.length" class="empty">
          <view class="empty-icon">👷</view>
          <view class="empty-title">暂无工人接入</view>
          <view class="empty-sub">工人打开安卓端 App 后会自动发现厂讯上位机并接入</view>
        </view>

        <view v-for="c in store.clients" :key="c.id" class="item" @tap="openChat(c.id)">
          <view class="item-left">
            <view class="avatar">{{ (c.name || '工')[0] }}</view>
          </view>
          <view class="item-body">
            <view class="row">
              <text class="name">{{ c.name || '未命名工人' }}</text>
              <text class="tag" :class="c.online ? 'tag-on' : 'tag-off'">{{ c.online ? '在线' : '离线' }}</text>
            </view>
            <view class="row sub">
              <text class="dim">{{ c.id }}</text>
            </view>
            <view class="row sub">
              <text class="dim">默认存储卡：{{ defaultCardLabel(c) }}</text>
            </view>
          </view>
        </view>
      </block>

      <!-- 用户设置 -->
      <block v-else>
        <view class="card">
          <view class="card-title">管理员名称</view>
          <view class="field">
            <text class="label">管理员名称</text>
            <input v-model="adminName" class="input" placeholder="管理员" @blur="saveAdminName" />
          </view>
          <button class="btn primary" @tap="saveAdminName">保存设置</button>
          <view class="tip">厂讯的连接端口为默认端口，自动监听，无需配置。</view>
        </view>

        <view class="card">
          <view class="card-title">修改厂讯密码</view>
          <view class="field">
            <text class="label">原密码</text>
            <input
              v-model="pwdOld"
              class="input"
              type="password"
              password
              placeholder="请输入当前密码"
            />
          </view>
          <view class="field">
            <text class="label">新密码</text>
            <input
              v-model="pwdNew"
              class="input"
              type="password"
              password
              placeholder="请输入新密码（≤32位）"
            />
          </view>
          <view class="field">
            <text class="label">确认新密码</text>
            <input
              v-model="pwdConfirm"
              class="input"
              type="password"
              password
              placeholder="再次输入新密码"
            />
          </view>
          <button class="btn primary" :disabled="pwdBusy" @tap="doChangePwd">
            {{ pwdBusy ? '修改中…' : '修改密码' }}
          </button>
          <view class="tip">修改后所有工人端将同步使用新密码登录。首次默认密码 123456。</view>
        </view>
      </block>
    </block>
  </view>
</template>

<script setup>
import { ref, computed } from 'vue'
import { onShow } from '@dcloudio/uni-app'
import { store } from '@/utils/store'
import { connect, close, send, on } from '@/utils/ws'
import { getLocalPwd, saveLocalPwd, DEFAULT_PWD } from '@/utils/pwd'

const ADMIN_NAME_KEY = 'factorycom_admin_name'
const tab = ref('workers')
const adminName = ref('管理员')
const password = ref('')
const busy = ref(false)
// 登录状态为本地标志：密码本地校验通过即进入管理界面，不依赖服务端连接
const loggedIn = ref(false)

// ---- 密码修改 ----
const pwdOld = ref('')
const pwdNew = ref('')
const pwdConfirm = ref('')
const pwdBusy = ref(false)

const onlineCount = computed(() => store.clients.filter(c => c.online).length)

const lanIps = ref([])

function loadLanIps() {
  uni.request({
    url: 'http://' + (location && location.host ? location.host : '127.0.0.1:8087') + '/api/lan',
    timeout: 3000,
    success: res => {
      if (res.statusCode === 200 && res.data && Array.isArray(res.data.ips)) {
        lanIps.value = res.data.ips
      }
    },
    fail: () => {}
  })
}

function defaultAddr() {
  if (typeof location !== 'undefined' && location.host) {
    return (location.protocol === 'https:' ? 'wss://' : 'ws://') + location.host
  }
  return 'ws://127.0.0.1:8087'
}

function defaultCardLabel(c) {
  if (!c.cards || !c.cards.length) return '未上报'
  const d = c.cards.find(x => x.id === c.defaultCard)
  return d ? d.label : c.cards[0].label
}

function switchTab(name) {
  tab.value = name
}

function openChat(id) {
  uni.navigateTo({ url: '/pages/admin/chat/chat?deviceId=' + id })
}

function registerAuthFail() {
  // 服务端拒绝（密码与上位机 BIND_PASSWORD 不一致时）仅提示，不干扰本地登录状态
  on('authFail', msg => {
    uni.showToast({ title: `${msg || '密码错误'}，服务端校验未通过`, icon: 'none' })
  })
}

// 其他设备已修改厂讯密码：通知本端用新密码重新接入
function registerPwdChanged() {
  on('pwdChanged', next => {
    uni.showToast({ title: '厂讯密码已更新', icon: 'none' })
    // 更新会话密码，之后自动恢复连接也用新密码
    try { uni.setStorageSync('factorycom_pwd_session', next) } catch (e) {}
    // 本地保存新密码；若当前未连接，等待用户重新登录
    if (store.selfId) {
      connect(defaultAddr(), adminName.value, next, true)
    }
  })
}

function doLogin() {
  const pw = (password.value || '').trim()
  if (!pw) {
    uni.showToast({ title: '请输入厂讯密码', icon: 'none' })
    return
  }
  const localPwd = getLocalPwd('admin')
  if (pw !== localPwd) {
    uni.showModal({
      title: '登录失败',
      content: '厂讯密码错误，请重试',
      showCancel: false
    })
    return
  }
  // 本地校验通过，立即进入管理界面（不等待服务端连接/握手）
  busy.value = true
  uni.showLoading({ title: '登录中…', mask: true })
  try {
    uni.setStorageSync('factorycom_pwd_session', pw)
  } catch (e) {}
  registerAuthFail()
  registerPwdChanged()
  store.selfId = 'admin'
  loggedIn.value = true
  busy.value = false
  try { uni.hideLoading() } catch (e) {}
  loadLanIps()
  // 登录成功后再启动后台连接：服务端会自动完成密码鉴权（join 带 password）
  connect(defaultAddr(), adminName.value, pw, true)
}

// 处理修改密码结果回调（单一注册，避免覆盖）
let pwdResultTimer = null
let pwdResult = null
function registerPwdResult(timerMs, ok, fail) {
  pwdResult = { ok, fail }
  clearTimeout(pwdResultTimer)
  pwdResultTimer = setTimeout(() => {
    if (pwdResult) {
      pwdResult = null
      fail && fail('timeout')
    }
  }, timerMs)
}

// setPwd 指令结果：唯一注册，同时处理成功与失败
function handleSetPwd(obj) {
  if (!pwdResult) return
  const r = pwdResult
  pwdResult = null
  clearTimeout(pwdResultTimer)
  if (obj.state === 'ok') {
    saveLocalPwd('admin', obj.next)
    if (r.ok) r.ok(obj.next)
  } else {
    pwdBusy.value = false
    if (r.fail) r.fail(obj.msg || '修改失败')
  }
}
on('setPwd', handleSetPwd)

function doChangePwd() {
  if (pwdBusy.value) return
  const old = (pwdOld.value || '').trim()
  const next = (pwdNew.value || '').trim()
  const cf = (pwdConfirm.value || '').trim()
  if (old !== getLocalPwd('admin')) {
    uni.showToast({ title: '原密码不正确', icon: 'none' })
    return
  }
  if (!next) {
    uni.showToast({ title: '请输入新密码', icon: 'none' })
    return
  }
  if (next !== cf) {
    uni.showToast({ title: '两次新密码不一致', icon: 'none' })
    return
  }
  if (next.length > 32) {
    uni.showToast({ title: '密码不能超过32位', icon: 'none' })
    return
  }
  if (next === old) {
    uni.showToast({ title: '新密码与旧密码相同', icon: 'none' })
    return
  }
  pwdBusy.value = true
  // 服务器在线：走服务端同步（所有设备统一改密）
  if (store.connected && send({ t: 'setPwd', old, next })) {
    registerPwdResult(
      8000,
      () => {
        pwdOld.value = ''
        pwdNew.value = ''
        pwdConfirm.value = ''
        uni.showToast({ title: '密码已修改', icon: 'success' })
      },
      msg => {
        if (msg !== 'timeout') uni.showToast({ title: msg || '修改失败', icon: 'none' })
        else uni.showToast({ title: '修改密码超时，请确认网络', icon: 'none' })
      }
    )
    return
  }
  // 服务器离线：仅本地修改，之后用新密码重连
  saveLocalPwd('admin', next)
  pwdBusy.value = false
  pwdOld.value = ''
  pwdNew.value = ''
  pwdConfirm.value = ''
  uni.showToast({ title: '密码已修改（服务器离线）', icon: 'success' })
  connect(defaultAddr(), adminName.value, next, true)
}

function saveAdminName() {
  const name = (adminName.value || '管理员').trim()
  adminName.value = name
  try {
    uni.setStorageSync(ADMIN_NAME_KEY, name)
  } catch (e) {}
  // 改名后需携带登录密码重新接入（保留登录身份，不闪回登录页）
  let pw = ''
  try { pw = uni.getStorageSync('factorycom_pwd_session') || '' } catch (e) {}
  connect(defaultAddr(), name, pw, true)
  uni.showToast({ title: '设置已保存', icon: 'success' })
}

onShow(() => {
  try {
    const saved = uni.getStorageSync(ADMIN_NAME_KEY)
    if (saved) adminName.value = saved
  } catch (e) {}
  if (!loggedIn.value) return
  loadLanIps()
  // 已登录但连接断开时自动恢复，并携带会话密码（保留登录身份）
  if (!store.connected) {
    let pw = ''
    try { pw = uni.getStorageSync('factorycom_pwd_session') || '' } catch (e) {}
    connect(defaultAddr(), adminName.value, pw, true)
  }
})
</script>

<style>
.page {
  min-height: 100vh;
  padding: 24rpx;
  box-sizing: border-box;
}
.login-wrap {
  min-height: 100vh;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 60rpx 40rpx;
  box-sizing: border-box;
  background: linear-gradient(160deg, #f0f4ff 0%, #e8effa 100%);
}
.login-card {
  width: 100%;
  background: #fff;
  border-radius: 24rpx;
  padding: 70rpx 50rpx;
  box-shadow: 0 12rpx 40rpx rgba(58, 111, 240, 0.1);
}
.brand {
  text-align: center;
  margin-bottom: 70rpx;
}
.logo {
  font-size: 64rpx;
  font-weight: 700;
  color: #3a6ff0;
  letter-spacing: 8rpx;
}
.sub {
  margin-top: 16rpx;
  font-size: 26rpx;
  color: #999;
}
.field {
  margin-bottom: 40rpx;
}
.input {
  background: #f5f6f8;
  border-radius: 16rpx;
  padding: 24rpx 28rpx;
  font-size: 32rpx;
  text-align: center;
  letter-spacing: 4rpx;
}
.btn {
  border-radius: 16rpx;
  font-size: 32rpx;
}
.btn.primary {
  background: #3a6ff0;
  color: #fff;
}
.tip {
  margin-top: 30rpx;
  font-size: 24rpx;
  color: #999;
  text-align: center;
  line-height: 1.6;
}
.menu {
  display: flex;
  background: #fff;
  border-radius: 16rpx;
  padding: 8rpx;
  margin-bottom: 24rpx;
}
.menu-item {
  flex: 1;
  text-align: center;
  padding: 20rpx 0;
  font-size: 30rpx;
  color: #666;
  border-radius: 12rpx;
}
.menu-item.active {
  background: #3a6ff0;
  color: #fff;
  font-weight: 600;
}
.head {
  display: flex;
  justify-content: space-between;
  align-items: center;
  padding: 10rpx 10rpx 20rpx;
}
.state-wrap {
  display: flex;
  align-items: center;
}
.dot {
  width: 16rpx;
  height: 16rpx;
  border-radius: 50%;
  background: #ccc;
  margin-right: 10rpx;
}
.dot.on {
  background: #07c160;
}
.state-text {
  font-size: 28rpx;
  color: #333;
}
.count {
  color: #666;
  font-size: 26rpx;
}
.lan-card {
  background: #f0f6ff;
  border: 1rpx solid #d5e4ff;
  border-radius: 16rpx;
  padding: 24rpx 28rpx;
  margin-bottom: 24rpx;
}
.lan-title {
  display: block;
  font-size: 24rpx;
  color: #5a7db8;
  margin-bottom: 10rpx;
}
.lan-addrs {
  display: block;
  font-size: 34rpx;
  font-weight: 700;
  color: #2b4f8a;
  letter-spacing: 2rpx;
  word-break: break-all;
}
.lan-tip {
  display: block;
  margin-top: 10rpx;
  font-size: 22rpx;
  color: #8aa3c8;
  line-height: 1.6;
}
.empty {
  text-align: center;
  padding: 140rpx 40rpx;
}
.empty-icon {
  font-size: 80rpx;
}
.empty-title {
  margin-top: 30rpx;
  font-size: 34rpx;
  color: #333;
}
.empty-sub {
  margin-top: 14rpx;
  font-size: 26rpx;
  color: #999;
}
.item {
  display: flex;
  align-items: center;
  background: #fff;
  border-radius: 16rpx;
  padding: 24rpx;
  margin-bottom: 20rpx;
}
.item-left {
  margin-right: 20rpx;
}
.avatar {
  width: 84rpx;
  height: 84rpx;
  border-radius: 50%;
  background: #3a6ff0;
  color: #fff;
  font-size: 36rpx;
  display: flex;
  align-items: center;
  justify-content: center;
}
.item-body {
  flex: 1;
}
.row {
  display: flex;
  align-items: center;
}
.row.sub {
  margin-top: 6rpx;
}
.name {
  font-size: 32rpx;
  font-weight: 600;
  margin-right: 16rpx;
}
.tag {
  font-size: 22rpx;
  padding: 4rpx 14rpx;
  border-radius: 20rpx;
}
.tag-on {
  color: #07c160;
  background: #e8f8ef;
}
.tag-off {
  color: #999;
  background: #f0f0f0;
}
.dim {
  color: #999;
  font-size: 24rpx;
}
.card {
  background: #fff;
  border-radius: 16rpx;
  padding: 40rpx;
}
.card-title {
  font-size: 34rpx;
  font-weight: 600;
  margin-bottom: 30rpx;
}
.field {
  display: flex;
  align-items: center;
  margin-bottom: 30rpx;
}
.label {
  width: 180rpx;
  color: #666;
  font-size: 28rpx;
}
.input {
  flex: 1;
  background: #f5f6f8;
  border-radius: 12rpx;
  padding: 16rpx 20rpx;
  font-size: 28rpx;
}
.btn {
  margin-top: 30rpx;
}
.btn.primary {
  background: #3a6ff0;
  color: #fff;
}
.tip {
  margin-top: 30rpx;
  font-size: 24rpx;
  color: #999;
}
</style>