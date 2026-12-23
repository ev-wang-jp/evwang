<template>
  <view class="page">
    <view class="head">
      <text class="state" :class="store.connected ? 'ok' : 'off'">
        {{ store.connected ? '已连接' : '已断开' }}
      </text>
      <text class="count">在线设备 {{ onlineCount }}/{{ store.clients.length }}</text>
    </view>
    <view v-if="!store.clients.length" class="empty">暂无客户端接入</view>
    <view v-for="c in store.clients" :key="c.id" class="item" @tap="openChat(c.id)">
      <view class="item-left">
        <view class="dot" :class="c.online ? 'online' : ''"></view>
      </view>
      <view class="item-body">
        <view class="row">
          <text class="name">{{ c.name }}</text>
          <text class="tag" :class="c.online ? 'tag-on' : 'tag-off'">{{ c.online ? '在线' : '离线' }}</text>
        </view>
        <view class="row sub">
          <text class="dim">{{ c.id }}</text>
        </view>
        <view class="row sub">
          <text class="dim">默认存储卡：{{ defaultCardLabel(c) }}</text>
        </view>
      </view>
      <view class="item-right" @tap.stop="setDefaultCard(c)">
        <text class="act">设置默认卡</text>
      </view>
    </view>
  </view>
</template>

<script setup>
import { computed } from 'vue'
import { onShow } from '@dcloudio/uni-app'
import { store } from '@/utils/store'
import { send } from '@/utils/ws'

onShow(() => {
  // 登录保护：未登录直接访问/刷新时回到登录页
  if (!store.selfId) {
    uni.reLaunch({ url: '/pages/admin/index/index' })
  }
})

const onlineCount = computed(() => store.clients.filter(c => c.online).length)

function defaultCardLabel(c) {
  if (!c.cards || !c.cards.length) return '未上报'
  const d = c.cards.find(x => x.id === c.defaultCard)
  return d ? d.label : c.cards[0].label
}

function openChat(id) {
  uni.navigateTo({ url: '/pages/admin/chat/chat?deviceId=' + id })
}

function setDefaultCard(c) {
  if (!c.cards || !c.cards.length) {
    uni.showToast({ title: '该设备未上报存储卡', icon: 'none' })
    return
  }
  const list = c.cards.map(x => x.label + '  (' + x.vol + ')')
  uni.showActionSheet({
    itemList: list,
    success: res => {
      const card = c.cards[res.tapIndex]
      send({ t: 'defaultCard', deviceId: c.id, cardId: card.id })
      uni.showToast({ title: '已下发', icon: 'none' })
    }
  })
}
</script>

<style>
.page {
  padding: 24rpx;
}
.head {
  display: flex;
  justify-content: space-between;
  padding: 10rpx 10rpx 20rpx;
}
.state.ok {
  color: #07c160;
}
.state.off {
  color: #999;
}
.count {
  color: #666;
}
.empty {
  text-align: center;
  color: #999;
  padding: 120rpx 0;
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
.dot {
  width: 20rpx;
  height: 20rpx;
  border-radius: 50%;
  background: #ccc;
}
.dot.online {
  background: #07c160;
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
.act {
  color: #3a6ff0;
  font-size: 26rpx;
}
</style>