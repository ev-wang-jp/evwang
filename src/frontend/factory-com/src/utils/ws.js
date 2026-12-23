import { store, pushMessage } from './store'
import { getDeviceId } from './device'
import { saveLocalPwd } from './pwd'
// #ifdef APP-PLUS
import { getVolumes, currentCard, savePickedDefault } from './storage'
// #endif

let socket = null
let url = ''
let connected = false
let connecting = false
let closedByUser = false
let peerName = ''
let passwd = ''
let retryCount = 0
let retryTimer = null
let handlers = {}
let heartTimer = null
// 全局回调是否已注册（避免多次重连时重复挂监听）
let globalHooked = false

export function on(type, fn) {
  handlers[type] = fn
}

export function connect(addr, name, password, keepIdentity) {
  clearTimeout(retryTimer)
  retryTimer = null
  if (connecting && url === addr) {
    // 同一目标已有在途连接（正在握手或已连上）：不重建，避免互相踢
    peerName = name
    passwd = password || ''
    return
  }
  if (socket) close(keepIdentity)
  connecting = true
  closedByUser = false
  url = addr
  peerName = name
  passwd = password || ''
  openSocket()
}

export function close(keepIdentity) {
  closedByUser = true
  connecting = false
  clearTimeout(retryTimer)
  clearInterval(heartTimer)
  try { uni.closeSocket({ code: 1000, reason: 'bye' }) } catch (e) {}
  socket = null
  store.connected = false
  if (!keepIdentity) store.selfId = ''
  // #ifdef H5
  if (!keepIdentity) store.clients = []
  // #endif
  // #ifdef APP-PLUS
  if (!keepIdentity) store.admin = null
  // #endif
}

// 密码已更新时重新接入（保留登录身份）
export function reconnectWithPwd(name, password) {
  // 先取消可能由 onClose 触发的自动重试，避免产生重复连接
  clearTimeout(retryTimer)
  retryTimer = null
  retryCount = 0
  try { uni.closeSocket({ code: 1000, reason: 'bye' }) } catch (e) {}
  socket = null
  store.connected = false
  connect(url, name, password, true)
}

export function send(obj) {
  if (!connected) return false
  try {
    uni.sendSocketMessage({ data: JSON.stringify(obj) })
    return true
  } catch (e) {
    return false
  }
}

function ensureGlobalHooks() {
  if (globalHooked) return
  globalHooked = true
  uni.onSocketOpen(() => {
    console.log('[ws] onOpen 触发')
    connected = true
    connecting = false
    retryCount = 0
    store.connected = true
    // #ifdef H5
    send({ t: 'join', role: 'admin', name: peerName, password: passwd })
    clearInterval(heartTimer)
    heartTimer = setInterval(() => send({ t: 'ping' }), 15000)
    // #endif
    // #ifdef APP-PLUS
    let v = []
    try { v = getVolumes() } catch (e) { v = [] }
    const ok = send({
      t: 'join',
      role: 'client',
      name: peerName,
      deviceId: (() => { try { return getDeviceId() } catch (e) { return 'dev_unknown' } })(),
      password: passwd,
      cards: v.map(c => ({
        id: c.id,
        vol: c.path,
        label: c.label + (c.writable ? '' : '（不可写）')
      }))
    })
    console.log('[ws] join 发送结果=' + ok)
    clearInterval(heartTimer)
    heartTimer = setInterval(() => {
      send({ t: 'ping' })
      send({
        t: 'cards',
        cards: ((() => { try { return getVolumes() } catch (e) { return [] } })().map(c => ({ id: c.id, vol: c.path, label: c.label })))
      })
    }, 15000)
    // #endif
  })
  uni.onSocketMessage((res) => {
    const data = res && res.data != null ? res.data : ''
    console.log('[ws] onMessage data=' + String(data).slice(0, 100))
    let obj
    try { obj = JSON.parse(data) } catch (e) { return }
    handleMessage(obj)
  })
  uni.onSocketClose(() => {
    console.log('[ws] onClose 触发')
    connected = false
    connecting = false
    store.connected = false
    clearInterval(heartTimer)
    socket = null
    scheduleRetry()
    const fn = handlers.disconnected
    if (fn) fn()
  })
  uni.onSocketError(() => {
    console.log('[ws] onError 触发')
    connected = false
    connecting = false
    store.connected = false
  })
}

function openSocket() {
  console.log('[ws] openSocket url=' + url)
  ensureGlobalHooks()
  try {
    uni.connectSocket({ url })
  } catch (e) {
    console.log('[ws] connectSocket 异常=' + String(e))
    scheduleRetry()
  }
}

function scheduleRetry() {
  if (closedByUser) return
  clearTimeout(retryTimer)
  const delay = Math.min(1000 * Math.pow(1.6, retryCount++), 15000)
  retryTimer = setTimeout(() => openSocket(), delay)
}

function handleMessage(obj) {
  switch (obj.t) {
    case 'authFail': {
      // 密码错误：拒绝继续连接与重试，交由登录页提示
      closedByUser = true
      clearInterval(heartTimer)
      connected = false
      store.connected = false
      const fn = handlers.authFail
      if (fn) fn(obj.msg || '密码错误')
      try { uni.closeSocket({ code: 4001, reason: 'auth' }) } catch (e) {}
      try { uni.closeSocket() } catch (e) {}
      socket = null
      break
    }
    case 'welcome':
      store.selfId = obj.id
      break
    // #ifdef H5
    case 'peers':
      store.clients = obj.list.filter(c => c.role === 'client')
      break
    case 'peer': {
      const p = obj.peer
      if (p.role !== 'client') break
      const idx = store.clients.findIndex(c => c.id === p.id)
      if (idx >= 0) store.clients.splice(idx, 1, p)
      else store.clients.push(p)
      break
    }
    case 'history':
      obj.msgs.forEach(item => {
        const deviceId = item.fromRole === 'admin' ? item.to : item.from
        pushMessage(deviceId, {
          id: item.m.id,
          dir: item.fromRole === 'admin' ? 'send' : 'recv',
          kind: item.m.kind,
          text: item.m.text || '',
          name: item.m.name || '',
          size: item.m.size || 0,
          mime: item.m.mime || '',
          data: item.m.data || '',
          card: item.m.card || '',
          stat: 'sent',
          ts: item.ts
        })
      })
      break
    case 'msg': {
      const item = pushMessage(obj.from, {
        id: obj.m.id,
        dir: 'recv',
        kind: obj.m.kind,
        text: obj.m.text || '',
        name: obj.m.name || '',
        size: obj.m.size || 0,
        mime: obj.m.mime || '',
        data: obj.m.data || '',
        card: obj.m.card || '',
        stat: 'sent',
        ts: obj.ts
      })
      const fn = handlers.msg
      if (fn) fn(item, obj.from)
      break
    }
    case 'ack': {
      const deviceId = obj.from
      const list = store.messages[deviceId]
      if (!list) break
      const item = list.find(x => x.id === obj.mId)
      if (!item) break
      if (obj.state) item.stat = obj.state
      if (obj.card) item.card = obj.card
      if (obj.path) item.path = obj.path
      break
    }
    // #endif
    // #ifdef APP-PLUS
    case 'peers': {
      const a = obj.list.find(c => c.role === 'admin')
      store.admin = a ? { id: a.id, name: a.name, online: a.online } : null
      break
    }
    case 'peer': {
      if (obj.peer.role === 'admin') {
        store.admin = { id: obj.peer.id, name: obj.peer.name, online: obj.peer.online }
      }
      break
    }
    case 'defaultCard': {
      if (obj.cardId) {
        savePickedDefault(obj.cardId)
        store.defaultCard = obj.cardId
        const fn = handlers.defaultCard
        if (fn) fn(obj.cardId)
      }
      break
    }
    case 'msg': {
      const m = obj.m
      if (!m || !m.id) break
      const item = pushMessage({
        id: m.id,
        dir: 'recv',
        kind: m.kind,
        text: m.text || '',
        name: m.name || '',
        size: m.size || 0,
        mime: m.mime || '',
        ext: m.ext || '',
        data: m.data || '',
        card: m.card || currentCard().id,
        stat: 'recv',
        ts: obj.ts || Date.now()
      })
      const fn = handlers.msg
      if (fn) fn(item)
      break
    }
    // #endif
  }
  if (obj.t === 'msg' || obj.t === 'defaultCard') return
  const fn = handlers[obj.t]
  if (fn) fn(obj)
  // 厂讯密码已修改：本地保存新密码，请求页面用新密码重新接入
  if (obj.t === 'setPwd' && obj.state === 'ok' && obj.next) {
    // #ifdef H5
    saveLocalPwd('admin', obj.next)
    // #endif
    // #ifdef APP-PLUS
    saveLocalPwd('client', obj.next)
    // #endif
    const h = handlers.pwdChanged
    if (h) h(obj.next)
  }
}