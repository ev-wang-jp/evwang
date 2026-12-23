const { app, BrowserWindow, Menu, shell, session } = require('electron')
const path = require('path')
const fs = require('fs')

function resolveHostServer() {
  const candidates = [
    path.join(__dirname, '..', 'host', 'server.js'),
    path.join(process.resourcesPath, 'app', 'host', 'server.js')
  ]
  const found = candidates.find(p => fs.existsSync(p))
  if (!found) throw new Error('未找到 host/server.js')
  return found
}

let mainWindow = null

// 待上位机服务就绪后再创建窗口
function waitForPort(port, timeoutMs, intervalMs) {
  const http = require('http')
  const started = Date.now()
  return new Promise((resolve) => {
    const tick = () => {
      const req = http.get({ host: '127.0.0.1', port, path: '/api/probe', timeout: 500 }, res => {
        res.resume()
        resolve(true)
      })
      req.on('timeout', () => { req.destroy() })
      req.on('error', () => {
        if (Date.now() - started > timeoutMs) {
          resolve(false)
        } else {
          setTimeout(tick, intervalMs)
        }
      })
    }
    tick()
  })
}

function createWindow(port) {
  mainWindow = new BrowserWindow({
    width: 1440,
    height: 900,
    minWidth: 1100,
    minHeight: 700,
    title: '厂讯',
    autoHideMenuBar: true,
    webPreferences: {
      nodeIntegration: false,
      contextIsolation: true
    }
  })

  mainWindow.webContents.setWindowOpenHandler(({ url }) => {
    if (url.startsWith('http://') || url.startsWith('https://')) {
      shell.openExternal(url)
    }
    return { action: 'deny' }
  })

  mainWindow.loadURL('http://127.0.0.1:' + port)
  mainWindow.on('closed', () => { mainWindow = null })
}

// 在 Electron 主进程中以模块方式启动上位机服务
async function bootHost() {
  const serverPath = resolveHostServer()
  const mod = await import('file://' + serverPath.replace(/\\/g, '/'))
  await mod.startHost()
  return mod.PORT
}

app.whenReady().then(async () => {
  Menu.setApplicationMenu(null)
  // 放行本机管理端页面的录音/摄像头权限，否则 H5 的 getUserMedia 会被拦截导致语音无法使用
  session.defaultSession.setPermissionRequestHandler((wc, permission, callback) => {
    const allowed = ['media', 'audioCapture', 'display-capture']
    if (!wc.isDestroyed()) {
      if (allowed.includes(permission)) {
        callback(true)
      } else {
        callback(false)
      }
    }
  })
  let port = 8087
  try {
    await bootHost()
  } catch (e) {
    console.error('上位机服务启动失败:', e)
  }
  await waitForPort(port, 8000, 300)
  createWindow(port)

  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow(port)
  })
})

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit()
})