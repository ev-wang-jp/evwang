// 客户端默认名称：取安卓设备名（机器名），取不到退回型号 / 默认名
export function getDeviceName() {
  // #ifdef APP-PLUS
  try {
    const main = plus.android.runtimeMainActivity()
    const Settings = plus.android.importClass('android.provider.Settings')
    const resolver = main.getContentResolver()
    const name = Settings.Global.getString(resolver, 'device_name') ||
      Settings.System.getString(resolver, 'device_name')
    if (name) return String(name).trim()
  } catch (e) {}
  try {
    const info = uni.getSystemInfoSync()
    if (info.deviceModel) return info.deviceModel + '（' + getVendor() + '）'
  } catch (e) {}
  return '设备'
  // #endif
  // #ifdef H5
  try {
    const info = uni.getSystemInfoSync()
    return info.deviceModel || '设备'
  } catch (e) {
    return '设备'
  }
  // #endif
}

function getVendor() {
  // #ifdef APP-PLUS
  try {
    const main = plus.android.runtimeMainActivity()
    const Build = plus.android.importClass('android.os.Build')
    return Build.MANUFACTURER || ''
  } catch (e) {
    return ''
  }
  // #endif
  // #ifdef H5
  return ''
  // #endif
}

// 设备唯一指纹：首次生成后持久化，用于绑定手机身份
export function getDeviceId() {
  const KEY = 'factory_com_device_id'
  let id = uni.getStorageSync(KEY)
  if (!id) {
    // #ifdef APP-PLUS
    try {
      const main = plus.android.runtimeMainActivity()
      const Settings = plus.android.importClass('android.provider.Settings')
      const resolver = main.getContentResolver()
      const androidId = Settings.Secure.getString(resolver, 'android_id')
      if (androidId && androidId !== '9774d56d682e549c') id = androidId
    } catch (e) {}
    // #endif
  }
  if (!id) {
    id = 'dev_' + Math.random().toString(36).slice(2, 10) + Date.now().toString(36)
  }
  uni.setStorageSync(KEY, id)
  return id
}