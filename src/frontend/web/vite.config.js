import { defineConfig } from 'vite'
import vue from '@vitejs/plugin-vue'

// 前端开发服务器；生产由 Nginx 反代到后端 /api/v1
export default defineConfig({
  plugins: [vue()],
  server: {
    port: 5173,
    proxy: {
      '/api/v1': {
        target: 'http://127.0.0.1:8080',
        changeOrigin: true
      },
      '/health': {
        target: 'http://127.0.0.1:8080',
        changeOrigin: true
      }
    }
  }
})