<template>
  <view class="page">
    <view class="bar">
      <view class="bar-main">
        <text class="bar-name">{{ adminName }}</text>
        <text class="bar-sub">当前存储卡：{{ currentLabel }}</text>
      </view>
      <text class="bar-set" @tap="goSettings">存储卡设置</text>
    </view>

    <view class="link-badge" :class="store.connected ? 'on' : 'off'">
      <text class="link-dot"></text>
      <text class="link-text">{{ store.connected ? '已连接' : '连接中…' }}</text>
    </view>

    <scroll-view class="msgs" scroll-y :scroll-into-view="scrollTarget">
      <view v-for="m in list" :key="m.id" :id="'m-' + m.id" class="one">
        <view
          class="bubble"
          :class="m.dir === 'send' ? 'send' : 'recv'"
          @tap.stop="onBubbleTap(m)"
        >
          <view v-if="m.kind === 'text'" class="txt">{{ m.text }}</view>

          <view v-else-if="m.kind === 'voice'" class="voice">
            <text class="icon">▶</text>
            <text>语音</text>
            <text v-if="m.dur" class="dur">{{ Math.round(m.dur / 1000) }}s</text>
          </view>

          <image
            v-else-if="m.kind === 'image' && imageUrl(m)"
            class="img"
            mode="widthFix"
            :src="imageUrl(m)"
          />

          <view v-else-if="m.kind === 'file'" class="file">
            <text class="f-name">{{ m.name || '文件' }}</text>
            <text class="f-size">{{ formatSize(m.size) }}</text>
          </view>

          <view v-if="m.kind !== 'text' && statLine(m)" class="saved">
            {{ statLine(m) }}
          </view>
          <view class="stat">{{ statText(m) }}</view>
        </view>
      </view>
    </scroll-view>

    <view class="inputbar">
      <input
        v-model="draft"
        class="text-input"
        placeholder="输入消息…"
        confirm-type="send"
        @confirm="sendText"
      />
      <view class="btn-group">
        <button class="mini" :class="recording ? 'mini-on' : ''" @tap="toggleRecord">
          {{ recording ? '结束' : '语音' }}
        </button>
        <button class="mini" @tap="sendImage">图片</button>
        <button class="mini" @tap="sendFile">文件</button>
        <button class="mini primary" @tap="sendText">发送</button>
      </view>
    </view>
  </view>
</template>

<script setup>
import { computed, ref, watch } from 'vue'
import { onShow, onHide } from '@dcloudio/uni-app'
import { store, messages, pushMessage } from '@/utils/store'
import { send, on, reconnectWithPwd } from '@/utils/ws'
import { currentCard, volumeById, writeBase64 } from '@/utils/storage'
import { uid, fileToBase64, dataToUrl, formatSize, startRecordVoice, stopRecordVoice, playFromPath, mimeOf } from '@/utils/media'
import { autoConnect, stopAutoConnect } from '@/utils/autoconnect'
import { saveLocalPwd } from '@/utils/pwd'

const draft = ref('')
const recording = ref(false)
const scrollTarget = ref('')
const playingId = ref('')
const currentCardInfo = ref(currentCard())

let registered = false

onShow(() => {
  currentCardInfo.value = currentCard()
  if (!registered) {
    registered = true
    on('defaultCard', id => {
      currentCardInfo.value = volumeById(id) || currentCard()
    })
    on('msg', item => {
      handleRecv(item)
      scrollBottom()
    })
    on('authFail', msg => {
      uni.showModal({
        title: '连接提醒',
        content: `${msg || '密码错误'}，请退出后与管理员确认密码`,
        showCancel: false
      })
    })
    on('disconnected', () => {
      // 上位机断开后继续后台寻找，尝试自动再接上
      const pw = pwSession()
      if (pw && !store.connected) autoConnect(currentName(), pw)
    })
    on('pwdChanged', next => {
      // 管理员已修改厂讯密码：保存新密码，本机自动用新密码重新接入
      saveLocalPwd('client', next)
      try { uni.setStorageSync('factorycom_client_pwd_session', next) } catch (e) {}
      uni.showToast({ title: '厂讯密码已更新', icon: 'none' })
      if (store.connected) {
        reconnectWithPwd(currentName(), next)
      } else if (pwSession()) {
        autoConnect(currentName(), next)
      }
    })
  }
  scrollBottom()
  // 已登录但未连接时，后台自动寻找管理员并接入
  if (!store.connected) {
    const pw = pwSession()
    if (pw) autoConnect(currentName(), pw)
  }
})

function pwSession() {
  try {
    return uni.getStorageSync('factorycom_client_pwd_session') || ''
  } catch (e) { return '' }
}

onHide(() => {
  if (recording.value) {
    stopRecordVoice(() => { recording.value = false })
  }
})

function currentName() {
  try {
    const n = uni.getStorageSync('factorycom_client_name') || ''
    return n
  } catch (e) { return '' }
}

const list = computed(() => messages())

const adminName = computed(() => (store.admin ? store.admin.name : '管理员'))

const currentLabel = computed(() => currentCardInfo.value.label || '未识别')

const card = computed(() => currentCardInfo.value)

watch(() => store.connected, () => {
  if (store.connected) {
    currentCardInfo.value = currentCard()
    // 已接入上位机，停止后台扫描与广播监听，避免多余消耗
    stopAutoConnect()
  }
})

watch(() => list.value.length, () => scrollBottom())

function scrollBottom() {
  const last = list.value[list.value.length - 1]
  if (last) scrollTarget.value = 'm-' + last.id
}

function handleRecv(item) {
  if (item.kind === 'text') {
    send({ t: 'ack', mId: item.id, state: 'read' })
    return
  }
  item.stat = 'saving'
  saveRecvFile(item)
}

function saveRecvFile(item) {
  // 优先写入管理员指定的存储卡（消息携带 card），否则回退到当前默认卡
  const vol = volumeById(item.card) || card.value
  const name = item.name || (item.kind + '-' + item.id + '.' + (item.ext || 'bin'))
  writeBase64(vol, name, item.data)
    .then(res => {
      item.stat = 'saved'
      item.path = res.path
      send({ t: 'ack', mId: item.id, state: 'saved', card: vol.id, path: res.path })
    })
    .catch(() => {
      item.stat = 'failed'
      send({ t: 'ack', mId: item.id, state: 'failed' })
    })
}

function onBubbleTap(m) {
  if (m.kind === 'voice') {
    if (playingId.value === m.id) return
    if (m.path) {
      playingId.value = m.id
      playFromPath(m.path, () => { playingId.value = '' })
    } else {
      uni.showToast({ title: '语音尚未保存完成', icon: 'none' })
    }
  } else if (m.kind === 'image') {
    if (m.path) {
      uni.previewImage({ urls: [m.path] })
    }
  } else if (m.kind === 'file' && m.path) {
    uni.showToast({ title: m.path, icon: 'none' })
  }
}

function sendText() {
  const text = (draft.value || '').trim()
  if (!text) return
  const id = uid()
  const item = pushMessage({ id, dir: 'send', kind: 'text', text, stat: 'sending', ts: Date.now() })
  const ok = send({ t: 'msg', m: { id, kind: 'text', text } })
  if (ok) item.stat = 'sent'
  draft.value = ''
}

function toggleRecord() {
  if (recording.value) {
    stopRecordVoice(payload => {
      recording.value = false
      if (!payload) {
        uni.showToast({ title: '录音失败', icon: 'none' })
        return
      }
      sendVoice(payload)
    })
  } else {
    startRecordVoice()
    recording.value = true
  }
}

function sendVoice(payload) {
  const id = uid()
  const name = 'voice-' + Date.now() + '.' + payload.ext
  const m = { id, kind: 'voice', name, dur: payload.dur, size: payload.size, mime: payload.mime, ext: payload.ext, data: payload.base64, card: card.value.id }
  pushMessage({ id, dir: 'send', kind: 'voice', name, dur: payload.dur, mime: payload.mime, size: payload.size, data: payload.base64, stat: 'sent', ts: Date.now() })
  send({ t: 'msg', m })
}

function sendImage() {
  uni.chooseImage({
    count: 1,
    success: res => {
      const path = res.tempFilePaths[0]
      const ext = String(path.split('.').pop()).toLowerCase()
      fileToBase64(path).then(base64 => {
        const id = uid()
        const m = {
          id,
          kind: 'image',
          name: 'image-' + Date.now() + '.' + ext,
          mime: 'image/' + (ext === 'jpg' ? 'jpeg' : ext),
          data: base64,
          card: card.value.id
        }
        pushMessage({ id, dir: 'send', kind: 'image', mime: m.mime, data: base64, stat: 'sent', ts: Date.now() })
        send({ t: 'msg', m })
      })
    }
  })
}

function sendFile() {
  uni.chooseFile({
    count: 1,
    success: res => {
      const f = res.tempFiles && res.tempFiles[0]
      const path = (f && f.path) || res.tempFilePaths[0]
      const name = (f && f.name) || path.split('/').pop()
      const size = (f && f.size) || 0
      fileToBase64(path).then(base64 => {
        const id = uid()
        const m = {
          id,
          kind: 'file',
          name,
          size,
          mime: mimeOf(name),
          data: base64,
          card: card.value.id
        }
        pushMessage({ id, dir: 'send', kind: 'file', name, size, mime: m.mime, data: base64, stat: 'sent', ts: Date.now() })
        send({ t: 'msg', m })
      })
    }
  })
}

function statText(m) {
  if (m.stat === 'recv') return ''
  if (m.stat === 'saving') return '保存中…'
  if (m.stat === 'saved') return '已保存'
  if (m.stat === 'failed') return '保存失败'
  if (m.stat === 'sending') return '发送中'
  if (m.stat === 'read') return '已读'
  return ''
}

function statLine(m) {
  if (m.kind === 'text') return ''
  if (m.stat === 'saved' && m.path) return '已存至：' + m.path
  if (m.stat === 'recv' && m.card) return '目标卡：' + m.card
  return ''
}

function imageUrl(m) {
  if (!m.data) return m.path || ''
  return dataToUrl(m.data, m.mime || 'image/jpeg')
}

function goSettings() {
  uni.navigateTo({ url: '/pages/client/settings/settings' })
}
</script>

<style>
.page {
  height: 100vh;
  display: flex;
  flex-direction: column;
}
.bar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 20rpx;
  background: #fff;
  border-bottom: 1rpx solid #eee;
}
.bar-main {
  display: flex;
  flex-direction: column;
}
.bar-name {
  font-size: 30rpx;
  font-weight: 600;
}
.bar-sub {
  font-size: 22rpx;
  color: #999;
  margin-top: 4rpx;
}
.bar-set {
  font-size: 24rpx;
  color: #07c160;
}
.link-badge {
  display: flex;
  align-items: center;
  padding: 12rpx 20rpx;
  background: #fffbe6;
}
.link-badge.on {
  background: #eefff4;
}
.link-dot {
  width: 12rpx;
  height: 12rpx;
  border-radius: 50%;
  background: #f5a623;
  margin-right: 12rpx;
  flex-shrink: 0;
}
.link-badge.on .link-dot {
  background: #07c160;
}
.link-text {
  font-size: 22rpx;
  color: #8a7a2d;
}
.link-badge.on .link-text {
  color: #07a254;
}
.msgs {
  flex: 1;
  overflow: hidden;
  padding: 20rpx;
  box-sizing: border-box;
}
.one {
  display: flex;
  margin-bottom: 20rpx;
}
.bubble {
  max-width: 70%;
  border-radius: 16rpx;
  padding: 18rpx 24rpx;
  position: relative;
}
.bubble.send {
  margin-left: auto;
  background: #07c160;
  color: #fff;
}
.bubble.recv {
  margin-right: auto;
  background: #fff;
}
.txt {
  font-size: 30rpx;
  word-break: break-all;
}
.voice {
  display: flex;
  align-items: center;
  font-size: 30rpx;
}
.voice .icon {
  margin-right: 12rpx;
}
.voice .dur {
  margin-left: 12rpx;
  font-size: 24rpx;
  opacity: 0.7;
}
.img {
  max-width: 300rpx;
  border-radius: 12rpx;
}
.file {
  display: flex;
  flex-direction: column;
}
.f-name {
  font-size: 28rpx;
  word-break: break-all;
}
.f-size {
  font-size: 22rpx;
  opacity: 0.7;
  margin-top: 4rpx;
}
.saved {
  margin-top: 10rpx;
  font-size: 20rpx;
  opacity: 0.7;
}
.stat {
  text-align: right;
  font-size: 20rpx;
  opacity: 0.65;
  margin-top: 6rpx;
}
.inputbar {
  padding: 16rpx 20rpx;
  background: #fff;
  border-top: 1rpx solid #eee;
}
.text-input {
  background: #f5f6f8;
  border-radius: 12rpx;
  padding: 16rpx 20rpx;
  font-size: 28rpx;
  margin-bottom: 16rpx;
}
.btn-group {
  display: flex;
  gap: 16rpx;
}
.mini {
  flex: 1;
  font-size: 26rpx;
  padding: 12rpx 0;
  margin: 0;
}
.mini-on {
  background: #ff6034;
  color: #fff;
}
.mini.primary {
  background: #07c160;
  color: #fff;
}
</style>