<template>
  <view class="page">
    <view class="card">
      <view class="brand">
        <view class="logo">厂讯</view>
        <view class="sub">{{ deviceName }}</view>
      </view>
      <view class="field">
        <input
          v-model="password"
          class="input"
          type="password"
          password
          placeholder="请输入绑定密码"
          confirm-type="done"
          @confirm="doLogin"
        />
      </view>
      <button class="btn primary" :disabled="busy" @tap="doLogin">
        {{ busy ? '登录中…' : '登 录' }}
      </button>
    </view>
  </view>
</template>

<script setup>
import { ref } from 'vue'
import { onShow } from '@dcloudio/uni-app'
import { getDeviceName } from '@/utils/device'
import { autoConnect, stopAutoConnect } from '@/utils/autoconnect'
import { getLocalPwd } from '@/utils/pwd'

const password = ref('')
const busy = ref(false)
const deviceName = getDeviceName()

onShow(() => {
  stopAutoConnect()
})

function doLogin() {
  if (busy.value) return
  const pw = (password.value || '').trim()
  if (!pw) {
    uni.showToast({ title: '请输入绑定密码', icon: 'none' })
    return
  }
  // 密码为本地存储，首次默认 123456；管理员修改后会同步到本机
  if (pw !== getLocalPwd('client')) {
    uni.showModal({
      title: '登录失败',
      content: '绑定密码错误，请重试',
      showCancel: false
    })
    return
  }
  busy.value = true
  uni.showLoading({ title: '登录中…', mask: true })
  try {
    uni.setStorageSync('factorycom_client_pwd_session', pw)
  } catch (e) {}
  busy.value = false
  try { uni.hideLoading() } catch (e) {}
  try { uni.setStorageSync('factorycom_client_name', deviceName) } catch (e) {}
  // 本地校验通过，立即进入聊天界面；后台自动寻找管理员
  uni.navigateTo({ url: '/pages/client/chat/chat' })
  autoConnect(deviceName, pw)
}
</script>

<style>
.page {
  min-height: 100vh;
  display: flex;
  align-items: center;
  justify-content: center;
  padding: 60rpx 50rpx;
  box-sizing: border-box;
  background: linear-gradient(160deg, #f4f9f6 0%, #e8f3ef 100%);
}
.card {
  width: 100%;
  background: #fff;
  border-radius: 24rpx;
  padding: 70rpx 50rpx;
  box-shadow: 0 12rpx 40rpx rgba(7, 193, 96, 0.08);
}
.brand {
  text-align: center;
  margin-bottom: 70rpx;
}
.logo {
  font-size: 64rpx;
  font-weight: 700;
  color: #07c160;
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
.btn.primary {
  background: #07c160;
  color: #fff;
  font-size: 32rpx;
  letter-spacing: 8rpx;
  border-radius: 16rpx;
}
</style>