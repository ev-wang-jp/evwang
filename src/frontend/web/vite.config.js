import { defineConfig } from 'vite'
import vue from '@vitejs/plugin-vue'

// 前端开发服务器；dev 代理指向真实后端 http://evwang.top
export default defineConfig({
  plugins: [vue()],
  server: {
    port: 5173,
    proxy: {
      '/api/v1': {
        target: 'http://evwang.top',
        changeOrigin: true
      },
      '/health': {
        target: 'http://evwang.top',
        changeOrigin: true
      },
      '/meal-static': {
        target: 'http://evwang.top',
        changeOrigin: true
      }
    }
  }
})