export function uid() {
  return Date.now().toString(36) + Math.random().toString(36).slice(2, 8)
}

export function fileToBase64(filePath) {
  return fetch(filePath)
    .then(r => r.blob())
    .then(blob => new Promise((resolve, reject) => {
      const fr = new FileReader()
      fr.onload = () => resolve(String(fr.result).split(',')[1])
      fr.onerror = reject
      fr.readAsDataURL(blob)
    }))
}

export function dataToUrl(base64, mime) {
  if (typeof URL !== 'undefined' && URL.createObjectURL) {
    try {
      const bin = atob(base64)
      const bytes = new Uint8Array(bin.length)
      for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i)
      return URL.createObjectURL(new Blob([bytes], { type: mime }))
    } catch (e) {
      return ''
    }
  }
  return 'data:' + mime + ';base64,' + base64
}

export function formatSize(bytes) {
  if (!bytes) return ''
  if (bytes < 1024) return bytes + ' B'
  if (bytes < 1024 * 1024) return (bytes / 1024).toFixed(1) + ' KB'
  return (bytes / 1024 / 1024).toFixed(1) + ' MB'
}

let voiceRecorder = null

// #ifdef APP-PLUS
export function startRecordVoice() {
  const rm = uni.getRecorderManager()
  voiceRecorder = rm
  rm.start({ duration: 300000, sampleRate: 16000, numberOfChannels: 1 })
}
// #endif

// #ifdef H5
let h5Rec = null
let h5Stream = null
let h5Chunks = []
let h5StartAt = 0

export function startRecordVoice() {
  if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) {
    uni.showToast({ title: '当前浏览器不支持录音', icon: 'none' })
    return
  }
  navigator.mediaDevices
    .getUserMedia({ audio: true })
    .then(stream => {
      h5Stream = stream
      const mime = MediaRecorder.isTypeSupported('audio/webm')
        ? 'audio/webm'
        : ''
      h5Rec = new MediaRecorder(stream, mime ? { mimeType: mime } : undefined)
      h5Chunks = []
      h5StartAt = Date.now()
      h5Rec.ondataavailable = e => {
        if (e.data && e.data.size) h5Chunks.push(e.data)
      }
      h5Rec.start()
    })
    .catch(() => {
      uni.showToast({ title: '录音权限被拒绝', icon: 'none' })
    })
}

function blobToBase64(blob) {
  return new Promise((resolve, reject) => {
    const fr = new FileReader()
    fr.onload = () => resolve(String(fr.result).split(',')[1])
    fr.onerror = reject
    fr.readAsDataURL(blob)
  })
}
// #endif

export function stopRecordVoice(cb) {
  // #ifdef APP-PLUS
  if (!voiceRecorder) {
    cb && cb(null)
    return
  }
  voiceRecorder.onStop(res => {
    const ext = String(res.tempFilePath || '').split('.').pop()
    const mime = ext === 'mp4' || ext === 'm4a' ? 'audio/mp4' : 'audio/webm'
    fileToBase64(res.tempFilePath)
      .then(base64 => cb && cb({
        base64,
        mime,
        ext: mime === 'audio/mp4' ? 'm4a' : 'webm',
        size: res.fileSize || 0,
        dur: res.duration || 0
      }))
      .catch(() => cb && cb(null))
  })
  voiceRecorder.stop()
  // #endif

  // #ifdef H5
  if (!h5Rec || h5Rec.state !== 'recording') {
    cb && cb(null)
    return
  }
  h5Rec.onstop = async () => {
    const dur = Date.now() - h5StartAt
    try {
      const mime = h5Rec.mimeType || 'audio/webm'
      const blob = new Blob(h5Chunks, { type: mime })
      const base64 = await blobToBase64(blob)
      cb && cb({
        base64,
        mime: 'audio/webm',
        ext: 'webm',
        size: blob.size || 0,
        dur
      })
    } catch (e) {
      cb && cb(null)
    }
    if (h5Stream && h5Stream.getTracks) h5Stream.getTracks().forEach(t => t.stop())
    h5Rec = null
    h5Stream = null
    h5Chunks = []
  }
  h5Rec.stop()
  // #endif
}

// 管理员端（H5 上位机）播放语音：基于 base64 的临时 URL
export function playVoice(base64, mime, onEnd) {
  // #ifdef APP-PLUS
  const ctx = uni.createInnerAudioContext()
  ctx.src = dataToUrl(base64, mime)
  ctx.onEnded(() => { ctx.destroy(); onEnd && onEnd() })
  ctx.onError(() => { ctx.destroy(); onEnd && onEnd() })
  ctx.play()
  // #endif

  // #ifdef H5
  const url = dataToUrl(base64, mime)
  const audio = new Audio(url)
  audio.onended = () => { onEnd && onEnd() }
  audio.onerror = () => { onEnd && onEnd() }
  audio.play().catch(() => { onEnd && onEnd() })
  // #endif
}

// 安卓客户端播放语音：已落盘的本地路径
export function playFromPath(p, onEnd) {
  const ctx = uni.createInnerAudioContext()
  ctx.src = p
  ctx.onEnded(() => { ctx.destroy(); onEnd && onEnd() })
  ctx.onError(() => { ctx.destroy(); onEnd && onEnd() })
  ctx.play()
}

export function mimeOf(name) {
  const ext = String(name.split('.').pop()).toLowerCase()
  const map = {
    png: 'image/png',
    jpg: 'image/jpeg',
    jpeg: 'image/jpeg',
    gif: 'image/gif',
    webp: 'image/webp',
    mp4: 'video/mp4',
    m4a: 'audio/mp4',
    webm: 'audio/webm',
    mp3: 'audio/mpeg',
    amr: 'audio/amr',
    wav: 'audio/wav',
    txt: 'text/plain',
    pdf: 'application/pdf',
    zip: 'application/zip',
    apk: 'application/vnd.android.package-archive'
  }
  return map[ext] || 'application/octet-stream'
}