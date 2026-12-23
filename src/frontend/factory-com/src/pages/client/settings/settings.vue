<template>
  <view class="page">
    <view class="card">
      <view class="card-title">当前默认存储卡</view>
      <view class="row">
        <view class="dot" :class="card.writable ? 'ok' : 'bad'"></view>
        <text>{{ card.label || '未识别' }}</text>
      </view>
      <view v-if="card.path" class="path">{{ card.path }}</view>
    </view>

    <view class="card">
      <view class="card-title">识别到的存储卷</view>
      <view v-for="v in volumes" :key="v.id" class="vol">
        <view class="vol-main">
          <text class="vol-name">{{ v.label }}</text>
          <text class="vol-w">状态：{{ v.writable ? '可写入' : '不可写' }}</text>
        </view>
        <text v-if="v.removable" class="vol-tag">外置</text>
        <view class="vol-path">{{ v.path || '（无法读取路径）' }}</view>
      </view>
      <view v-if="!volumes.length" class="empty">未识别到存储卷</view>
    </view>

    <button class="btn primary" @tap="refresh">重新扫描存储卷</button>
    <button class="btn" @tap="openSettings">打开系统存储权限</button>

    <view class="card">
      <view class="card-title">修改厂讯密码</view>
      <input class="ipt" v-model="pwdOld" type="password" password placeholder="原密码" />
      <input class="ipt" v-model="pwdNew" type="password" password placeholder="新密码" />
      <input class="ipt" v-model="pwdConfirm" type="password" password placeholder="再次输入新密码" />
      <button class="btn primary" :disabled="pwdBusy" @tap="doChangePwd">
        {{ pwdBusy ? '修改中…' : '修改密码' }}
      </button>
    </view>
  </view>
</template>

<script setup>
import { ref } from 'vue'
import { onShow } from '@dcloudio/uni-app'
import { getVolumes, currentCard, openSystemSettings } from '@/utils/storage'
import { send, on } from '@/utils/ws'
import { getLocalPwd, saveLocalPwd } from '@/utils/pwd'

const volumes = ref([])
const card = ref(currentCard())
const pwdOld = ref('')
const pwdNew = ref('')
const pwdConfirm = ref('')
const pwdBusy = ref(false)

let pwdResultTimer = null
let pwdPending = false

function refresh() {
  volumes.value = getVolumes()
  card.value = currentCard()
  send({ t: 'cards', cards: volumes.value.map(v => ({ id: v.id, vol: v.path, label: v.label })) })
}

onShow(refresh)

function openSettings() {
  openSystemSettings()
}

function doChangePwd() {
  if (pwdBusy.value) return
  const old = (pwdOld.value || '').trim()
  const next = (pwdNew.value || '').trim()
  const cf = (pwdConfirm.value || '').trim()
  if (old !== getLocalPwd('client')) {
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
  pwdBusy.value = true
  pwdPending = true
  clearTimeout(pwdResultTimer)
  pwdResultTimer = setTimeout(() => {
    if (pwdPending) {
      pwdPending = false
      pwdBusy.value = false
      uni.showToast({ title: '修改密码超时，请确认网络', icon: 'none' })
    }
  }, 8000)
  send({ t: 'setPwd', old, next })
}

on('setPwd', obj => {
  if (!pwdPending) return
  pwdPending = false
  clearTimeout(pwdResultTimer)
  const next = (pwdNew.value || '').trim()
  if (obj.state === 'ok') {
    saveLocalPwd('client', obj.next || next)
    pwdOld.value = ''
    pwdNew.value = ''
    pwdConfirm.value = ''
    pwdBusy.value = false
    uni.showToast({ title: '密码已修改', icon: 'success' })
  } else {
    pwdBusy.value = false
    uni.showToast({ title: obj.msg || '修改失败', icon: 'none' })
  }
})
</script>

<style>
.page {
  padding: 24rpx;
}
.card {
  background: #fff;
  border-radius: 16rpx;
  padding: 24rpx;
  margin-bottom: 20rpx;
}
.card-title {
  font-size: 28rpx;
  font-weight: 600;
  margin-bottom: 16rpx;
}
.row {
  display: flex;
  align-items: center;
  font-size: 28rpx;
}
.dot {
  width: 16rpx;
  height: 16rpx;
  border-radius: 50%;
  margin-right: 12rpx;
}
.dot.ok {
  background: #07c160;
}
.dot.bad {
  background: #ff6034;
}
.path {
  margin-top: 12rpx;
  font-size: 22rpx;
  color: #999;
  word-break: break-all;
}
.vol {
  background: #f5f6f8;
  border-radius: 12rpx;
  padding: 20rpx;
  margin-bottom: 16rpx;
}
.vol-main {
  display: flex;
  align-items: center;
  justify-content: space-between;
}
.vol-name {
  font-size: 28rpx;
  font-weight: 600;
}
.vol-w {
  font-size: 22rpx;
  color: #666;
}
.vol-tag {
  font-size: 22rpx;
  color: #07c160;
  background: #e8f8ef;
  padding: 4rpx 14rpx;
  border-radius: 20rpx;
}
.vol-path {
  margin-top: 10rpx;
  font-size: 22rpx;
  color: #999;
  word-break: break-all;
}
.empty {
  text-align: center;
  color: #999;
  padding: 40rpx 0;
}
.btn {
  margin-top: 24rpx;
}
.btn.primary {
  background: #07c160;
  color: #fff;
}
.ipt {
  border: 1rpx solid #e5e5e5;
  border-radius: 12rpx;
  background: #f5f6f8;
  padding: 18rpx 20rpx;
  font-size: 28rpx;
  margin-bottom: 16rpx;
}
</style>