// 厂讯登录密码本地存储：首次默认为 123456，可自行修改。
// 管理端与工人端使用各自的 key，避免互相覆盖。
const KEY_ADMIN = 'factorycom_admin_pwd'
const KEY_CLIENT = 'factorycom_client_pwd'
export const DEFAULT_PWD = '123456'

export function getLocalPwd(role = 'admin') {
  const key = role === 'client' ? KEY_CLIENT : KEY_ADMIN
  try {
    const v = uni.getStorageSync(key)
    if (v) return v
  } catch (e) {}
  try {
    uni.setStorageSync(key, DEFAULT_PWD)
  } catch (e) {}
  return DEFAULT_PWD
}

export function saveLocalPwd(role, pwd) {
  try {
    uni.setStorageSync(role === 'client' ? KEY_CLIENT : KEY_ADMIN, pwd)
  } catch (e) {}
}