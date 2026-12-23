import { ElMessage } from 'element-plus'

// 兼容剪贴板：优先 navigator.clipboard，必要时降级 document.execCommand
export function copyText(text) {
  if (!text) { ElMessage.warning('无内容可复制'); return }
  const done = () => ElMessage.success('已复制')
  const fail = () => {
    // 降级方案：临时 textarea 选中执行复制
    try {
      const ta = document.createElement('textarea')
      ta.value = text
      ta.style.position = 'fixed'
      ta.style.opacity = '0'
      document.body.appendChild(ta)
      ta.select()
      const ok = document.execCommand('copy')
      document.body.removeChild(ta)
      if (ok) done()
      else ElMessage.warning('复制失败，请手动复制')
    } catch (e) {
      ElMessage.warning('复制失败，请手动复制')
    }
  }
  if (navigator.clipboard && window.isSecureContext) {
    navigator.clipboard.writeText(text).then(done, fail)
  } else {
    fail()
  }
}