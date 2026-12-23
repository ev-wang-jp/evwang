<template>
  <view class="page">
    <view class="bar">
      <text class="bar-back" @tap="goBack">‹</text>
      <view class="bar-main">
        <text class="bar-name">{{ peerName }}</text>
        <text class="bar-sub">{{ peerState }} ｜ 存储卡：{{ selectedLabel }}</text>
      </view>
      <text class="bar-cards" @tap="pickCard">选择存储卡</text>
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

          <view v-if="m.kind !== 'text' && savedInfo(m)" class="saved">
            <text>{{ savedInfo(m) }}</text>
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
import { onLoad, onShow } from '@dcloudio/uni-app'
import { store, findClient, cardsOf, messagesOf, pushMessage } from '@/utils/store'
import { send } from '@/utils/ws'
import { uid, fileToBase64, dataToUrl, formatSize, startRecordVoice, stopRecordVoice, playVoice } from '@/utils/media'

const deviceId = ref('')
const draft = ref('')
const recording = ref(false)
const scrollTarget = ref('')
const playingId = ref('')

onLoad(q => {
  deviceId.value = q.deviceId || ''
})

onShow(() => {
  // 登录保护：未登录直接访问/刷新时回到登录页
  if (!store.selfId) {
    uni.reLaunch({ url: '/pages/admin/index/index' })
  }
})

function goBack() {
  uni.navigateBack()
}

const list = computed(() => messagesOf(deviceId.value))

const peer = computed(() => findClient(deviceId.value))

const peerName = computed(() => (peer.value ? peer.value.name : deviceId.value))

const peerState = computed(() => (peer.value && peer.value.online ? '在线' : '离线'))

const cards = computed(() => cardsOf(deviceId.value))

const selectedCardId = ref('')

watch(
  () => peer.value && peer.value.cards,
  () => {
    const cur = cards.value.find(c => c.id === selectedCardId.value)
    if (!cur) {
      const def = cards.value.find(c => c.id === (peer.value && peer.value.defaultCard))
      selectedCardId.value = def ? def.id : (cards.value[0] ? cards.value[0].id : '')
    }
  },
  { immediate: true }
)

const selectedLabel = computed(() => {
  const c = cards.value.find(x => x.id === selectedCardId.value)
  return c ? c.label : '（未上报）'
})

watch(
  () => list.value.length,
  () => {
    const last = list.value[list.value.length - 1]
    if (last) scrollTarget.value = 'm-' + last.id
  }
)

function pickCard() {
  if (!cards.value.length) {
    uni.showToast({ title: '该设备未上报存储卡', icon: 'none' })
    return
  }
  const items = cards.value.map(c => c.label + '  (' + c.vol + ')')
  uni.showActionSheet({
    itemList: items,
    success: res => {
      const c = cards.value[res.tapIndex]
      selectedCardId.value = c.id
      // 下发默认卡指令，锁定该设备后续写入的存储卡
      send({ t: 'defaultCard', deviceId: deviceId.value, cardId: c.id })
    }
  })
}

function sendText() {
  const text = (draft.value || '').trim()
  if (!text) return
  const id = uid()
  pushMessage(deviceId.value, { id, dir: 'send', kind: 'text', text, stat: 'sending', ts: Date.now() })
  send({ t: 'msg', to: deviceId.value, m: { id, kind: 'text', text } })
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
  const m = {
    id,
    kind: 'voice',
    name,
    size: payload.size,
    mime: payload.mime,
    ext: payload.ext,
    dur: payload.dur || 0,
    data: payload.base64,
    card: selectedCardId.value
  }
  pushMessage(deviceId.value, {
    id,
    dir: 'send',
    kind: 'voice',
    name,
    mime: payload.mime,
    size: payload.size,
    data: payload.base64,
    card: selectedCardId.value,
    stat: 'sending',
    ts: Date.now()
  })
  send({ t: 'msg', to: deviceId.value, m })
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
          card: selectedCardId.value
        }
        pushMessage(deviceId.value, {
          id,
          dir: 'send',
          kind: 'image',
          mime: m.mime,
          data: base64,
          stat: 'sending',
          ts: Date.now()
        })
        send({ t: 'msg', to: deviceId.value, m })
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
          card: selectedCardId.value
        }
        pushMessage(deviceId.value, {
          id,
          dir: 'send',
          kind: 'file',
          name,
          size,
          mime: m.mime,
          data: base64,
          card: selectedCardId.value,
          stat: 'sending',
          ts: Date.now()
        })
        send({ t: 'msg', to: deviceId.value, m })
      })
    }
  })
}

function mimeOf(name) {
  const ext = String(name.split('.').pop()).toLowerCase()
  const map = {
    png: 'image/png',
    jpg: 'image/jpeg',
    jpeg: 'image/jpeg',
    gif: 'image/gif',
    webp: 'image/webp',
    mp4: 'video/mp4',
    m4a: 'audio/mp4',
    webm: 'audio/webm',
    mp3: 'audio/mpeg',
    amr: 'audio/amr',
    wav: 'audio/wav',
    txt: 'text/plain',
    pdf: 'application/pdf',
    zip: 'application/zip',
    apk: 'application/vnd.android.package-archive'
  }
  return map[ext] || 'application/octet-stream'
}

function onBubbleTap(m) {
  if (m.kind !== 'voice') return
  if (playingId.value === m.id) return
  playingId.value = m.id
  playVoice(m.data, m.mime || 'audio/webm', () => {
    playingId.value = ''
  })
}

function statText(m) {
  if (m.stat === 'sending') return '发送中'
  if (m.stat === 'sent') return '已送达'
  if (m.stat === 'saved') return '已保存'
  if (m.stat === 'read') return '已读'
  return ''
}

function savedInfo(m) {
  if (m.kind === 'text') return ''
  if (m.stat === 'saved' && m.card) {
    const c = cards.value.find(x => x.id === m.card)
    return '已存至：' + (c ? c.label : m.card) + (m.path ? ' ' + m.path : '')
  }
  return ''
}

function imageUrl(m) {
  if (!m.data) return ''
  return dataToUrl(m.data, m.mime || 'image/jpeg')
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
  flex: 1;
  flex-direction: column;
}
.bar-back {
  font-size: 40rpx;
  color: #333;
  padding-right: 24rpx;
  cursor: pointer;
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
.bar-cards {
  font-size: 24rpx;
  color: #3a6ff0;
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
  background: #3a6ff0;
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
  background: #3a6ff0;
  color: #fff;
}
</style>