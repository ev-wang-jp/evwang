const STORE_KEY = 'device_client_default_card'

const mockVolumes = [
  { id: 'internal', path: 'mock://internal', label: '内部存储（模拟）', writable: true, removable: false },
  { id: 'ext1', path: 'mock://ext1', label: '外置存储卡（模拟）', writable: true, removable: true }
]

export function isApp() {
  return typeof plus !== 'undefined'
}

function androidVolumes() {
  const out = []
  if (!isApp()) return mockVolumes.slice()
  const A = plus.android
  try {
    const act = A.runtimeMainActivity()
    const Environment = A.importClass('android.os.Environment')
    const dirs = act.getExternalFilesDirs(null)
    if (!dirs) return out
    const n = dirs.length || 0
    for (let i = 0; i < n; i++) {
      try {
        const dir = dirs[i]
        A.importClass(dir)
        const filePath = dir.getAbsolutePath()
        const removable = A.invoke(Environment, 'isExternalStorageRemovable', dir)
        const writable = dir.canWrite()
        const label = i === 0 ? '内部存储' : '外置存储卡 ' + i
        out.push({
          id: filePath,
          path: filePath,
          label,
          writable: !!writable,
          removable: !!removable
        })
      } catch (e) {
        out.push({
          id: 'vol' + i,
          path: '',
          label: '存储卷' + (i + 1),
          writable: false,
          removable: i > 0
        })
      }
    }
  } catch (e) {}
  return out
}

export function getVolumes() {
  try {
    return androidVolumes()
  } catch (e) {
    return mockVolumes.slice()
  }
}

export function currentCard() {
  const vols = getVolumes()
  const def = uni.getStorageSync(STORE_KEY)
  let found = vols.find(v => v.id === def)
  if (!found) {
    found = vols.find(v => v.removable) || vols[0] || null
  }
  return found || { id: '', path: '', label: '无存储', writable: false, removable: false }
}

// 按存储卷 id 查找（管理员下发的 cardId 即存储卷 id/路径）
export function volumeById(id) {
  if (!id) return null
  return getVolumes().find(v => v.id === id) || null
}

export function savePickedDefault(id) {
  uni.setStorageSync(STORE_KEY, id)
}

export function loadPickedDefault() {
  return uni.getStorageSync(STORE_KEY) || ''
}

export function writeBase64(vol, fileName, base64) {
  return new Promise((resolve, reject) => {
    if (!isApp() || !vol || !vol.path) {
      reject(new Error('当前环境不支持写入存储卡'))
      return
    }
    const A = plus.android
    try {
      const File = A.importClass('java.io.File')
      const FileOutputStream = A.importClass('java.io.FileOutputStream')
      const dir = File.newInstance(vol.path)
      if (!dir.exists()) dir.mkdirs()
      const file = File.newInstance(vol.path, fileName)
      const out = FileOutputStream.newInstance(file)
      const bin = atob(base64)
      const len = bin.length
      const bytes = A.iarray(len, 'byte')
      for (let i = 0; i < len; i++) bytes[i] = bin.charCodeAt(i)
      out.write(bytes)
      out.flush()
      out.close()
      resolve({ path: file.getAbsolutePath() })
    } catch (e) {
      reject(new Error(String((e && e.message) || e) || '写入失败'))
    }
  })
}

export function openSystemSettings() {
  if (!isApp()) return
  const A = plus.android
  try {
    const Intent = A.importClass('android.content.Intent')
    const Uri = A.importClass('android.net.Uri')
    const act = A.runtimeMainActivity()
    const intent = Intent.newInstance('android.settings.APPLICATION_DETAILS_SETTINGS')
    intent.setData(Uri.parse('package:' + act.getPackageName()))
    act.startActivity(intent)
  } catch (e) {}
}