// 客户端后台自动找上位机：登录成功后本地立即进主界面，
// 由本模块在后台监听 UDP 发现广播，同时扫描网段，找到管理员并接入；
// 找不到则周期重试，不打扰用户。
import { reactive } from 'vue'
import { store } from './store'
import { connect } from './ws'
import { candidates, scanSegments, getLocalIps, getGateway } from './discover'
import { startBeaconListen, stopBeaconListen } from './beacon'

const PORT = '8087'
const RETRY_DELAY = 8000

let scanning = false
let timer = null
let beaconStarted = false
let linkName = ''
let linkPw = ''

// 诊断状态：仅供界面低调显示，帮助确认手机端正在做什么
export const linkState = reactive({
  localIps: [],
  gateway: '',
  segments: [],
  beaconAlive: false,
  lastHit: '',
  lastTime: 0
})

export function stopAutoConnect() {
  clearTimeout(timer)
  timer = null
  scanning = false
  beaconStarted = false
  stopBeaconListen()
  linkState.beaconAlive = false
}

function hit(host, port) {
  linkState.lastHit = host
  linkState.lastTime = Date.now()
  if (!store.connected) connect('ws://' + host + ':' + (port || PORT), linkName, linkPw)
}

function ensureBeacon() {
  if (beaconStarted) return
  beaconStarted = true
  startBeaconListen((host, sport) => {
    linkState.beaconAlive = true
    hit(host, sport)
  })
  // 兜底重试：广播若被路由器拦截，则周期扫描网段
  clearTimeout(timer)
  timer = setTimeout(() => autoConnect(linkName, linkPw), RETRY_DELAY)
}

export function autoConnect(name, pw) {
  if (store.connected) {
    // 已接入上位机后停止后台寻找
    stopAutoConnect()
    return
  }
  linkName = name
  linkPw = pw
  ensureBeacon()
  if (scanning) return
  scanning = true
  const segs = candidates()
  linkState.localIps = getLocalIps()
  linkState.gateway = getGateway()
  linkState.segments = segs
  scanSegments(segs, PORT).then(hits => {
    scanning = false
    if (!hits.length || store.connected) return
    hit(hits[0], PORT)
  })
}