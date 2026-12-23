import { defineStore } from 'pinia'
import { login as apiLogin, refresh as apiRefresh, me as apiMe } from '../api'

export const useAuthStore = defineStore('auth', {
  state: () => {
    const rawUser = JSON.parse(localStorage.getItem('evwang_user') || 'null')
    const norm = (u) => (u ? { ...u, uid: u.uid ?? u.id } : u)
    return {
      accessToken: localStorage.getItem('evwang_access') || '',
      refreshToken: localStorage.getItem('evwang_refresh') || '',
      user: norm(rawUser)
    }
  },
  getters: {
    isLoggedIn: (s) => !!s.accessToken
  },
  actions: {
    async login(payload) {
      const data = await apiLogin(payload)
      this.accessToken = data.access_token
      this.refreshToken = data.refresh_token
      this.user = this.normalizeUser(data.user)
      localStorage.setItem('evwang_access', data.access_token)
      localStorage.setItem('evwang_refresh', data.refresh_token)
      localStorage.setItem('evwang_user', JSON.stringify(this.user))
      return this.user
    },
    async fetchMe() {
      const u = await apiMe()
      this.user = this.normalizeUser(u)
      localStorage.setItem('evwang_user', JSON.stringify(this.user))
    },
    // 后端用户对象字段名为 id，前端统一以 uid 引用
    normalizeUser(u) {
      if (!u) return u
      return { ...u, uid: u.uid ?? u.id }
    },
    clear() {
      this.accessToken = ''
      this.refreshToken = ''
      this.user = null
      localStorage.removeItem('evwang_access')
      localStorage.removeItem('evwang_refresh')
      localStorage.removeItem('evwang_user')
    }
  }
})