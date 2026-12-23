// 局域网上位机发现：用户不需要知道 PC 的 IP（不固定）
// 1) 遍历本机所有网卡 IP + 网关，推导候选网段
// 2) 并行扫描这些网段 + 常见家用/办公网段，向 /api/probe 发起 HTTP 探测
// 判定：任一 IP 返回 { t: 'factorycom' } 即认为找到上位机

// 常见家用/办公路由器网段（兜底扫描用）
export const COMMON_SEGMENTS = [
  '192.168.1', '192.168.0', '192.168.31',
  '10.0.0', '192.168.2', '10.0.1',
  '192.168.3', '192.168.10', '172.16.0', '172.20.0'
]

function intToIp(v) {
  return ((v & 255) + '.' + ((v >> 8) & 255) + '.' + ((v >> 16) & 255) + '.' + ((v >> 24) & 255))
}

function validIp(ip) {
  const m = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/.exec(ip || '')
  if (!m) return false
  const a = +m[1]
  if (a === 0 || a === 127 || a >= 224) return false
  if (a === 169 && +m[2] === 254) return false
  return true
}

// 收集本机所有 IPv4（多网卡场景，例如 WiFi + USB 共享网络）
export function getLocalIps() {
  const ips = []
  // #ifdef APP-PLUS
  try {
    const info = uni.getSystemInfoSync()
    if (info.ipAddress && validIp(info.ipAddress)) ips.push(info.ipAddress)
  } catch (e) {}
  try {
    const main = plus.android.runtimeMainActivity()
    const WifiManager = plus.android.importClass('android.net.wifi.WifiManager')
    const manager = main.getSystemService('wifi')
    try {
      const conn = manager.getConnectionInfo()
      const ip = conn.getIpAddress() || 0
      if (ip) ips.push(intToIp(ip))
    } catch (e) {}
    try {
      const dhcp = manager.getDhcpInfo()
      if (dhcp && dhcp.ipAddress) ips.push(intToIp(dhcp.ipAddress))
    } catch (e) {}
  } catch (e) {}
  // 遍历网卡接口（无需任何权限，最可靠）
  try {
    const NetworkInterface = plus.android.importClass('java.net.NetworkInterface')
    const InetAddress = plus.android.importClass('java.net.InetAddress')
    const e = NetworkInterface.getNetworkInterfaces()
    while (e.hasMoreElements()) {
      const nif = e.nextElement()
      const addrs = nif.getInetAddresses()
      while (addrs.hasMoreElements()) {
        const a = addrs.nextElement()
        if (a.isLoopbackAddress()) continue
        const host = a.getHostAddress()
        if (host && host.indexOf(':') === -1) ips.push(host)
      }
    }
  } catch (e) {}
  // #endif
  const out = []
  ips.forEach(ip => {
    if (validIp(ip) && !out.includes(ip)) out.push(ip)
  })
  return out
}

// 拿默认网关（用于推导网段；网关通常为 x.x.x.1）
export function getGateway() {
  // #ifdef APP-PLUS
  try {
    const main = plus.android.runtimeMainActivity()
    const WifiManager = plus.android.importClass('android.net.wifi.WifiManager')
    const manager = main.getSystemService('wifi')
    const dhcp = manager.getDhcpInfo()
    if (dhcp && dhcp.gateway) return intToIp(dhcp.gateway)
  } catch (e) {}
  // #endif
  return ''
}

// 兼容旧用法：返回第一个 IPv4
export function getLocalIp() {
  return getLocalIps()[0] || ''
}

// 由本机 IP/网关推导网段，合并常见网段，去重
export function candidates() {
  const segs = []
  const push = seg => {
    if (seg && /^\d+\.\d+\.\d+$/.test(seg) && !segs.includes(seg)) segs.push(seg)
  }
  getLocalIps().forEach(ip => push(ip.split('.').slice(0, 3).join('.')))
  const gw = getGateway()
  if (gw) push(gw.split('.').slice(0, 3).join('.'))
  COMMON_SEGMENTS.forEach(s => push(s))
  return segs
}

export const DISCOVER_BATCH = 16

export function scanSegments(segments, port, timeout = 700) {
  const segs = segments.filter((s, i) => s && segments.indexOf(s) === i)
  if (!segs.length) return Promise.resolve([])
  return new Promise(resolve => {
    let finished = 0
    const found = []
    segs.forEach(seg => {
      scanHosts(seg, port, timeout).then(hits => {
        hits.forEach(h => {
          if (!found.includes(h)) found.push(h)
        })
        finished++
        // 任一网段完成且已命中，立即返回；全部结束也返回
        if (finished === segs.length || found.length) resolve(found)
      })
    })
  })
}

export function scanHosts(subnet, port, timeout = 700) {
  const hosts = []
  for (let i = 1; i < 255; i++) hosts.push(subnet + '.' + i)
  const hits = []
  let cursor = 0
  return new Promise(resolve => {
    const run = () => {
      const batch = hosts.slice(cursor, cursor + DISCOVER_BATCH)
      cursor += DISCOVER_BATCH
      if (!batch.length) {
        resolve(hits)
        return
      }
      let done = 0
      batch.forEach(h => {
        uni.request({
          url: 'http://' + h + ':' + port + '/api/probe',
          timeout,
          success: res => {
            if (res.statusCode !== 200) return
            let body = res.data
            if (typeof body === 'string') {
              try { body = JSON.parse(body) } catch (e) { return }
            }
            if (body && body.t === 'factorycom' && !hits.includes(h)) hits.push(h)
          },
          fail: () => {},
          complete: () => {
            done++
            if (done === batch.length) run()
          }
        })
      })
    }
    run()
  })
}