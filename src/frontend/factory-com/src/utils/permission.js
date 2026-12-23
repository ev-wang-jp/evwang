// 安卓运行时权限申请（Android 6+ 危险权限必须在运行时弹窗请求）
// 定位权限：获取 WiFi 信息/本机 IP 所需（Android 12+ 必须在 List<Permission> 中声明）
export function requestRuntimePermissions() {
  // #ifdef APP-PLUS
  try {
    const perms = [
      'android.permission.ACCESS_FINE_LOCATION',
      'android.permission.ACCESS_COARSE_LOCATION',
      'android.permission.READ_EXTERNAL_STORAGE',
      'android.permission.WRITE_EXTERNAL_STORAGE'
    ]
    plus.android.requestPermissions(
      perms,
      result => {},
      err => {}
    )
  } catch (e) {}
  // #endif
}