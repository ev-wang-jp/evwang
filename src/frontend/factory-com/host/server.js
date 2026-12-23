import http from 'http'
import crypto from 'crypto'
import fs from 'fs'
import path from 'path'
import os from 'os'
import dgram from 'dgram'
import { fileURLToPath } from 'url'

const ROOT = fileURLToPath(new URL('.', import.meta.url))
const ADMIN_DIST = path.resolve(process.env.ADMIN_DIST || path.resolve(ROOT, '../dist/build/h5'))
export const PORT = Number(process.env.PORT || 8087)
const DISCOVER_PORT = Number(process.env.DISCOVER_PORT || 8089)
// 厂讯全局密码：登录密码只保存在各端本地（首次 123456），
// 任一端修改后通过 setPwd 同步到上位机；join 鉴权以此为准。
let bindPassword = String(process.env.BIND_PASSWORD || '123456')
const WS_GUID = '258EAFA5-E914-47DA-95CA-C5AB0DC85B11'
const OFFLINE_AFTER = 45000

const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.png': 'image/png',
  '.jpg': 'image/jpeg',
  '.jpeg': 'image/jpeg',
  '.gif': 'image/gif',
  '.svg': 'image/svg+xml',
  '.ico': 'image/x-icon',
  '.webp': 'image/webp',
  '.woff': 'font/woff',
  '.woff2': 'font/woff2',
  '.ttf': 'font/ttf',
  '.map': 'application/json'
}

const clients = new Map()
const history = []
const MAX_HISTORY = 500
let idSeq = 0

class WsConn {
  constructor(socket) {
    this.socket = socket
    this.buffer = Buffer.alloc(0)
    this.frames = null
    this.peer = null
    socket.setNoDelay(true)
    socket.setKeepAlive(true)
    socket.on('data', d => { this.buffer = Buffer.concat([this.buffer, d]); this.drain() })
    socket.on('close', () => this.onclose && this.onclose())
    socket.on('error', () => {})
  }

  drain() {
    for (;;) {
      const frame = this.readFrame()
      if (!frame) break
      this.handle(frame)
    }
  }

  readFrame() {
    const b = this.buffer
    if (b.length < 2) return null
    const b0 = b[0]
    const b1 = b[1]
    const fin = (b0 & 0x80) !== 0
    const opcode = b0 & 0x0f
    const masked = (b1 & 0x80) !== 0
    let len = b1 & 0x7f
    let off = 2
    if (len === 126) {
      if (b.length < off + 2) return null
      len = b.readUInt16BE(off)
      off += 2
    } else if (len === 127) {
      if (b.length < off + 8) return null
      len = Number(b.readBigUInt64BE(off))
      off += 8
    }
    let mask = null
    if (masked) {
      if (b.length < off + 4) return null
      mask = b.slice(off, off + 4)
      off += 4
    }
    if (b.length < off + len) return null
    let payload = b.slice(off, off + len)
    this.buffer = b.slice(off + len)
    if (mask) {
      const out = Buffer.allocUnsafe(len)
      for (let i = 0; i < len; i++) out[i] = payload[i] ^ mask[i & 3]
      payload = out
    }
    return { fin, opcode, payload }
  }

  handle({ fin, opcode, payload }) {
    if (opcode === 0x8) {
      console.log('[帧] 客户端发关闭帧 opcode=8 code=' + (payload.length >= 2 ? payload.readUInt16BE(0) : '-'))
      try { this.sendFrame(0x8, Buffer.from([0x03, 0xe8])) } catch (e) {}
      try { this.socket.end() } catch (e) {}
      return
    }
    if (opcode === 0x9) { this.sendFrame(0xa, payload); return }
    if (opcode === 0xa) {
      console.log('[帧] 客户端pong')
      return
    }
    if (this.frames) {
      this.frames.data = Buffer.concat([this.frames.data, payload])
      if (fin) {
        const f = this.frames
        this.frames = null
        if (f.opcode !== 0) this.onmessage && this.onmessage(f)
      }
      return
    }
    if (!fin) {
      this.frames = { opcode, data: payload }
      return
    }
    this.onmessage && this.onmessage({ opcode, data: payload })
  }

  send(data) {
    const isText = typeof data === 'string'
    const payload = isText ? Buffer.from(data, 'utf8') : data
    this.sendFrame(isText ? 0x1 : 0x2, payload)
  }

  sendFrame(opcode, payload) {
    const len = payload.length
    let header
    if (len < 126) {
      header = Buffer.from([0x80 | opcode, len])
    } else if (len < 65536) {
      header = Buffer.alloc(4)
      header[0] = 0x80 | opcode
      header[1] = 126
      header.writeUInt16BE(len, 2)
    } else {
      header = Buffer.alloc(10)
      header[0] = 0x80 | opcode
      header[1] = 127
      header.writeBigUInt64BE(BigInt(len), 2)
    }
    this.socket.write(Buffer.concat([header, payload]))
  }

  close() {
    try { this.sendFrame(0x8, Buffer.from([0x03, 0xe8])) } catch (e) {}
    try { this.socket.destroy() } catch (e) {}
  }
}

function ipOf(socket) {
  return (socket.remoteAddress || '').replace(/^::ffff:/, '')
}

function onMessage(conn, obj) {
  if (!conn.peer && obj.t !== 'join') return
  const peer = conn.peer
  switch (obj.t) {
    case 'join': {
      // 手机与上位机之间无需鉴权，直接接入（密码仅为本地登录门槛）
      console.log('[接入] 直接接入: role=' + obj.role + ' name=' + obj.name + ' remote=' + ipOf(conn.socket))
      const id = 'p' + (++idSeq)
      conn.peer = {
        id,
        ws: conn,
        role: obj.role === 'admin' ? 'admin' : 'client',
        name: String(obj.name || (obj.role === 'admin' ? '管理员' : '客户端')),
        cards: [],
        defaultCard: '',
        lastSeen: Date.now(),
        online: true
      }
      clients.set(id, conn.peer)
      conn.send(JSON.stringify({ t: 'welcome', id, role: conn.peer.role }))
      conn.send(JSON.stringify({ t: 'peers', list: peerInfoList() }))
      broadcast(conn.peer, JSON.stringify({ t: 'peer', peer: pub(conn.peer) }))
      if (conn.peer.role === 'admin') {
        conn.send(JSON.stringify({ t: 'history', msgs: history.slice(-MAX_HISTORY) }))
      }
      break
    }
    case 'cards': {
      if (peer.role !== 'client') break
      peer.cards = Array.isArray(obj.cards) ? obj.cards.map(c => ({
        id: String(c && c.id),
        vol: String(c && c.vol),
        label: String((c && c.label) || c && c.vol || '')
      })) : []
      if (!peer.defaultCard && peer.cards.length) peer.defaultCard = peer.cards[0].id
      broadcast(peer, JSON.stringify({ t: 'peer', peer: pub(peer) }))
      break
    }
    case 'defaultCard': {
      if (peer.role !== 'admin' || !obj.deviceId) break
      const target = clients.get(String(obj.deviceId))
      if (!target || target.role !== 'client') break
      target.defaultCard = String(obj.cardId || '')
      relay(target, { t: 'defaultCard', cardId: target.defaultCard })
      broadcast(peer, JSON.stringify({ t: 'peer', peer: pub(target) }))
      break
    }
    case 'msg': {
      const m = obj.m
      if (!m || !m.id) break
      const item = { from: peer.id, fromRole: peer.role, to: '', m: { ...m }, ts: Date.now() }
      if (peer.role === 'admin') {
        const target = obj.to ? clients.get(String(obj.to)) : null
        if (!target || target.role !== 'client') break
        item.to = target.id
        pushHistory(item)
        relay(target, { t: 'msg', ...item })
      } else {
        item.to = 'admin'
        pushHistory(item)
        broadcastToRole('admin', JSON.stringify({ t: 'msg', ...item }))
      }
      break
    }
    case 'ack': {
      const payload = { t: 'ack', from: peer.id, mId: obj.mId, state: obj.state, card: obj.card, path: obj.path }
      broadcastToRole('admin', JSON.stringify(payload))
      break
    }
    case 'ping': {
      peer.lastSeen = Date.now()
      if (!peer.online) {
        peer.online = true
        broadcast(peer, JSON.stringify({ t: 'peer', peer: pub(peer) }))
      }
      conn.send(JSON.stringify({ t: 'pong' }))
      break
    }
    case 'setPwd': {
      // 修改厂讯密码：校验旧密码 -> 更新 -> 通知所有在线设备（含发起者）
      if (obj.old !== bindPassword) {
        conn.send(JSON.stringify({ t: 'setPwd', state: 'fail', msg: '原密码不正确' }))
        break
      }
      const next = String(obj.next || '').trim()
      if (!next) {
        conn.send(JSON.stringify({ t: 'setPwd', state: 'fail', msg: '新密码不能为空' }))
        break
      }
      if (next.length > 32) {
        conn.send(JSON.stringify({ t: 'setPwd', state: 'fail', msg: '密码不能超过32位' }))
        break
      }
      bindPassword = next
      broadcastAll(JSON.stringify({ t: 'setPwd', state: 'ok', next, from: peer.id }))
      break
    }
  }
}

function broadcastAll(json) {
  clients.forEach(c => {
    if (!c.online) return
    try { c.ws.send(json) } catch (e) {}
  })
}

function onClose(conn) {
  const peer = conn.peer
  if (!peer) return
  peer.online = false
  peer.lastSeen = Date.now()
  clients.delete(peer.id)
  broadcast(null, JSON.stringify({ t: 'peer', peer: pub(peer) }))
}

function pub(peer) {
  return {
    id: peer.id,
    role: peer.role,
    name: peer.name,
    cards: peer.cards,
    defaultCard: peer.defaultCard,
    online: peer.online,
    lastSeen: peer.lastSeen
  }
}

function peerInfoList() {
  const out = []
  clients.forEach(c => out.push(pub(c)))
  return out
}

function broadcastToRole(role, json) {
  clients.forEach(c => {
    if (c.role === role && c.online) {
      try { c.ws.send(json) } catch (e) {}
    }
  })
}

function broadcast(fromPeer, json) {
  clients.forEach(c => {
    if (c === fromPeer) return
    if (!c.online) return
    try { c.ws.send(json) } catch (e) {}
  })
}

function relay(target, obj) {
  if (!target || !target.online) return
  try { target.ws.send(JSON.stringify(obj)) } catch (e) {}
}

function pushHistory(item) {
  history.push(item)
  if (history.length > MAX_HISTORY) history.shift()
}

setInterval(() => {
  const now = Date.now()
  clients.forEach(c => {
    if (c.online && now - c.lastSeen > OFFLINE_AFTER) {
      c.online = false
      c.lastSeen = now
      broadcast(null, JSON.stringify({ t: 'peer', peer: pub(c) }))
    }
  })
}, 10000)

const httpServer = http.createServer((req, res) => {
  const url = decodeURIComponent((req.url || '/').split('?')[0])
  if (url === '/api/probe') {
    console.log('[探测] from=' + ipOf(req.socket) + ' time=' + new Date().toTimeString().slice(0, 8))
    res.writeHead(200, { 'Content-Type': 'application/json; charset=utf-8' })
    res.end(JSON.stringify({ t: 'factorycom', name: '厂讯', port: PORT }))
    return
  }
  // 供管理员端界面显示本机局域网地址，帮助核对手机与电脑是否同一网段
  if (url === '/api/lan') {
    res.writeHead(200, { 'Content-Type': 'application/json; charset=utf-8' })
    res.end(JSON.stringify({ ips: lanIps() }))
    return
  }
  // 管理端界面仅允许本机访问（Electron 窗口走 127.0.0.1）；
  // 局域网浏览器打开会收到 403——上位机现在只有桌面程序入口。
  const raddr = req.socket.remoteAddress || ''
  const isLoopback = raddr === '::1' || raddr === '127.0.0.1' || raddr.startsWith('::ffff:127.')
  if (!isLoopback) {
    res.writeHead(403, { 'Content-Type': 'text/html; charset=utf-8' })
    res.end('<h2>403</h2><p>上位机管理端请通过桌面上位机程序打开。</p>')
    return
  }
  const target = url === '/' ? '/index.html' : url
  const filePath = path.join(ADMIN_DIST, target)
  const rel = path.relative(ADMIN_DIST, filePath)
  if (rel.startsWith('..') || path.isAbsolute(rel)) {
    res.writeHead(403)
    res.end()
    return
  }
  fs.readFile(filePath, (err, data) => {
    if (err) {
      res.writeHead(404, { 'Content-Type': 'text/html; charset=utf-8' })
      res.end('<h2>管理员界面尚未构建</h2><p>在 src/frontend/factory-com 下执行 <code>npm install</code> 和 <code>npm run build:h5</code> 后再访问本页。</p>')
      return
    }
    res.writeHead(200, {
      'Content-Type': MIME[path.extname(filePath).toLowerCase()] || 'application/octet-stream',
      'Cache-Control': 'no-cache'
    })
    res.end(data)
  })
})

httpServer.on('upgrade', (req, socket) => {
  const key = req.headers['sec-websocket-key']
  console.log('[WS] upgrade from=' + ipOf(req.socket) + ' path=' + req.url)
  if (!key) {
    socket.destroy()
    return
  }
  const accept = crypto.createHash('sha1').update(key + WS_GUID).digest('base64')
  socket.write(
    'HTTP/1.1 101 Switching Protocols\r\n' +
    'Upgrade: websocket\r\n' +
    'Connection: Upgrade\r\n' +
    'Sec-WebSocket-Accept: ' + accept + '\r\n\r\n'
  )
  const conn = new WsConn(socket)
  conn.onmessage = ({ opcode, data }) => {
    console.log('[帧] opcode=' + opcode + ' len=' + data.length + ' data=' + data.toString('utf8').slice(0, 80))
    if (opcode !== 1) return
    let obj
    try { obj = JSON.parse(data.toString('utf8')) } catch (e) { return }
    onMessage(conn, obj)
  }
  conn.onclose = () => {
    console.log('[WS连接关闭] from=' + ipOf(socket))
    onClose(conn)
  }
})

function lanIps() {
  const out = []
  const nets = os.networkInterfaces()
  for (const name of Object.keys(nets)) {
    for (const ni of nets[name] || []) {
      if (ni.family === 'IPv4' && !ni.internal) out.push(ni.address)
    }
  }
  return out
}

// UDP 周期广播：局域网内 IP 不固定，上位机主动广播自己，客户端据此发现地址
function startUdpBeacon() {
  const sock = dgram.createSocket('udp4')
  sock.on('error', () => {})
  const send = () => {
    const payload = Buffer.from(JSON.stringify({
      t: 'factorycom-discover',
      name: '厂讯',
      port: PORT
    }))
    const targets = ['255.255.255.255']
    lanIps().forEach(ip => {
      // 从本机单播地址推导网段广播地址（如 192.168.1.100 -> 192.168.1.255）
      const m = /^(\d+)\.(\d+)\.(\d+)\.\d+$/.exec(ip)
      if (m && +m[1] !== 127 && +m[1] !== 169 && !targets.includes(m[1] + '.' + m[2] + '.' + m[3] + '.255')) {
        targets.push(m[1] + '.' + m[2] + '.' + m[3] + '.255')
      }
    })
    targets.forEach(t => {
      try {
        sock.send(payload, 0, payload.length, DISCOVER_PORT, t)
      } catch (e) {}
    })
  }
  sock.bind(() => { sock.setBroadcast(true); send() })
  setInterval(send, 3000)
}

export function startHost() {
  return new Promise((resolve, reject) => {
    httpServer.listen(PORT, err => {
      if (err) {
        reject(err)
        return
      }
      const addrs = lanIps().length ? lanIps().join(', ') : '127.0.0.1'
      console.log('厂讯上位机已启动（桌面上位机程序）')
      console.log('  客户端连接: ws://' + addrs + ':' + PORT + '  (端口 ' + PORT + ')')
      console.log('  UDP 发现广播: 255.255.255.255:' + DISCOVER_PORT + '  探测端点: /api/probe')
      console.log('  管理端界面: 仅桌面上位机窗口可打开（本机回环地址）')
      startUdpBeacon()
      resolve()
    })
  })
}

// 直接 node host/server.js 运行时自启动；被 Electron/模块导入时不自动启动
if (process.argv[1] && process.argv[1].endsWith('server.js')) {
  startHost()
}