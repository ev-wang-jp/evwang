import axios from 'axios'
import { ElMessage } from 'element-plus'
import router from '../router'
import { useAuthStore } from '../store/auth'

// 统一 axios 实例：携带 JWT，统一错误提示
const http = axios.create({
  baseURL: '/api/v1',
  timeout: 30000
})

http.interceptors.request.use((config) => {
  const auth = useAuthStore()
  if (auth.accessToken) {
    config.headers.Authorization = `Bearer ${auth.accessToken}`
  }
  return config
})

// 归一化后端错误信息为人类可读文案
function friendlyMessage(data, fallback) {
  if (!data) return fallback
  const m = data.message || data.error
  if (!m) return fallback
  const raw = String(m)
  const key = raw.toLowerCase()
  if (key === 'forbidden' || key.startsWith('forbidden:')) return '暂无权限进行此操作，请联系管理员'
  if (key === 'internal only') return '该功能仅限内部成员使用'
  if (key === 'super admin required' || key.startsWith('only super admin')) return '该操作仅限超级管理员'
  if (key === 'not found') return '未找到相关内容'
  if (key === 'account pending approval, please contact your superior') return '账号审核中，请联系上级审批'
  if (key.startsWith('level>=4 required')) return '当前级别不足以执行此操作，请联系更高级别成员'
  if (key === 'only host can close') return '只有发起人才能关闭该召集'
  if (key.startsWith('cannot appoint to this level')) return '当前级别无法任命到该等级'
  if (key.startsWith('you must be a higher level')) return '需要比创建者更高的级别才能审批'
  return raw
}

// 登录/注册类接口的 401：根据后端 message 细分「验证码失效」「手机号不一致」「账号/密码错误」
function authHint(data) {
  const m = (data && (data.message || data.error)) || ''
  if (m.includes('sms') || m.includes('code')) return '短信验证码错误或已过期，请重新获取'
  if (m.includes('phone')) return '绑定手机号不一致，请使用账号绑定的手机号'
  return '账号或密码错误'
}

// 登录/注册/刷新等无需已登录态的接口：其 401 表示「凭证无效」，而非「会话过期」
function isAuthEndpoint(url) {
  return url ? /(\/auth\/(login|register|refresh)|users\/register)$/.test(url) : false
}

// 相同错误提示去重：同一文案在冷却期内只弹一次，避免多接口同时失败时刷屏
let lastErrorHint = ''
let lastErrorAt = 0
const ERROR_HINT_COOLDOWN = 5000
function notifyError(hint, type) {
  const now = Date.now()
  if (hint === lastErrorHint && now - lastErrorAt < ERROR_HINT_COOLDOWN) return
  lastErrorHint = hint
  lastErrorAt = now
  ElMessage({ type: type || 'error', message: hint })
}

http.interceptors.response.use(
  (resp) => {
    const body = resp.data
    const authEp = isAuthEndpoint(resp.config && resp.config.url)
    // 后端统一 { code, message, data }；code!==0 视为业务失败
    if (body && typeof body.code === 'number' && body.code !== 0) {
      // 特殊码：受保护接口 401 才统一走登录失效
      if (body.code === 401 && !authEp) {
        const auth = useAuthStore()
        auth.clear()
        router.push('/login')
        ElMessage.warning('登录已失效，请重新登录')
      } else {
        const hint = authEp && body.code === 401
          ? authHint(body)
          : friendlyMessage(body, '操作失败，请稍后重试')
        notifyError(hint, body.code === 403 ? 'info' : undefined)
      }
      return Promise.reject(body)
    }
    return resp
  },
  (error) => {
    const status = error.response && error.response.status
    const data = error.response && error.response.data
    const authEp = isAuthEndpoint(error.config && error.config.url)

    if (status === 401 && !authEp) {
      const auth = useAuthStore()
      auth.clear()
      // 防重复跳转
      if (router.currentRoute.value.path !== '/login') router.push('/login')
      ElMessage.warning('登录已失效，请重新登录')
    } else if (status === 403) {
      if (error.config && error.config.silent) return Promise.reject(error)
      notifyError(friendlyMessage(data, '暂无权限进行此操作，请联系管理员'), 'info')
    } else if (status >= 500 && !error.config.silent) {
      const hint = friendlyMessage(data, '操作失败，请稍后重试')
      notifyError(hint)
    } else if (status) {
      // 标记为 silent 的后台请求失败时静默降级，不打扰用户
      if (error.config && error.config.silent) return Promise.reject(error)
      const hint = authEp && status === 401
        ? authHint(data)
        : friendlyMessage(data, '请求失败（HTTP ' + status + '），请检查后重试')
      notifyError(hint)
    } else {
      // 网络层错误（无响应）
      if (!error.__notified) {
        ElMessage.error(typeof navigator !== 'undefined' && !navigator.onLine
          ? '网络已断开，请检查连接'
          : '无法连接服务器，请稍后重试')
      }
    }
    return Promise.reject(error)
  }
)

export default http