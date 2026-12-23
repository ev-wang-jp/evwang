// UDP 发现广播监听（App 端）：
// 上位机每 3 秒向 255.255.255.255:8089（及各网卡 IP）广播自身地址，
// 本模块在安卓端绑定 8089 端口接收该广播，第一时间拿到上位机地址。
// 优点：无需定位权限、无需猜测网段、也不受本机 IP 获取失败的影响。
// 实现关键：使用 DatagramChannel 非阻塞模式轮询，绝不阻塞 JS/UI 线程。
const BEACON_PORT = 8089

let beaconChannel = null
let beaconTimer = null
let beaconBuf = null

export function stopBeaconListen() {
  clearInterval(beaconTimer)
  beaconTimer = null
  try {
    if (beaconChannel) beaconChannel.close()
  } catch (e) {}
  beaconChannel = null
  beaconBuf = null
}

// onFound(host, serverPort)：收到厂讯发现广播后回调
export function startBeaconListen(onFound) {
  // #ifdef APP-PLUS
  if (beaconChannel) return stopBeaconListen
  try {
    const A = plus.android
    const DatagramChannel = A.importClass('java.nio.channels.DatagramChannel')
    const InetSocketAddress = A.importClass('java.net.InetSocketAddress')
    const ByteBuffer = A.importClass('java.nio.ByteBuffer')

    const ch = DatagramChannel.open()
    ch.configureBlocking(false)
    ch.socket().setBroadcast(true)
    ch.bind(InetSocketAddress.newInstance(BEACON_PORT))
    beaconChannel = ch
    beaconBuf = ByteBuffer.allocate(1024)

    // 部分机型需持有组播锁才能稳定收到广播/组播（获取失败不影响主流程）
    try {
      const main = A.runtimeMainActivity()
      const WifiManager = A.importClass('android.net.wifi.WifiManager')
      const manager = main.getSystemService('wifi')
      const lock = manager.createMulticastLock('factorycom')
      lock.setReferenceCounted(false)
      lock.acquire()
    } catch (e) {}

    beaconTimer = setInterval(() => {
      try {
        const buf = beaconBuf
        buf.clear()
        const src = ch.receive(buf)
        if (!src) return
        buf.flip()
        const len = buf.remaining()
        if (!len) return
        const arr = buf.array()
        let str = ''
        for (let i = 0; i < len; i++) str += String.fromCharCode(arr[i] & 0xff)
        let obj = null
        try { obj = JSON.parse(str) } catch (e) {}
        if (obj && obj.t === 'factorycom-discover' && obj.port) {
          const addr = src.getAddress()
          const host = addr ? String(addr.getHostAddress()) : ''
          if (host && host.indexOf(':') === -1) onFound(host, obj.port)
        }
      } catch (e) {
        // 非阻塞轮询，此处仅捕获偶发异常，不影响下一次
      }
    }, 1000)
  } catch (e) {}
  // #endif
  return stopBeaconListen
}