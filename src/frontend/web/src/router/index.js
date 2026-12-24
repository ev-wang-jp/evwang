import { createRouter, createWebHistory } from 'vue-router'

const routes = [
  {
    path: '/',
    name: 'Home',
    component: () => import('../views/Home.vue')
  },
  {
    path: '/login',
    name: 'Login',
    component: () => import('../views/Login.vue')
  },
  {
    path: '/third-party',
    name: 'ThirdParty',
    component: () => import('../views/ThirdParty.vue')
  },
  {
    path: '/meal',
    name: 'Meal',
    component: () => import('../views/Meal.vue')
  },
  {
    path: '/leadgen',
    name: 'LeadGen',
    component: () => import('../views/LeadGen.vue')
  },
  {
    path: '/self-apps',
    name: 'SelfAppList',
    component: () => import('../views/SelfAppList.vue')
  },
  {
    path: '/apps/:slug',
    name: 'SelfAppDetail',
    component: () => import('../views/SelfAppDetail.vue')
  },
  {
    path: '/settings',
    component: () => import('../layout/MainLayout.vue'),
    meta: { requiresAuth: true },
    children: [
      { path: '', name: 'Settings', component: () => import('../views/Settings.vue') }
    ]
  },
  {
    path: '',
    component: () => import('../layout/MainLayout.vue'),
    meta: { requiresAuth: true, internalOnly: true },
    children: [
      { path: '/mail', name: 'Mail', component: () => import('../views/Mail.vue') },
      { path: '/messages', name: 'Messages', component: () => import('../views/Messages.vue') },
      { path: '/users', name: 'Users', component: () => import('../views/Users.vue') },
      { path: '/departments', name: 'Departments', component: () => import('../views/Departments.vue') },
      { path: '/sysmonitor', name: 'SysMonitor', component: () => import('../views/SysMonitor.vue') },
      { path: '/services', name: 'Services', component: () => import('../views/Services.vue') },
      { path: '/network', name: 'Network', component: () => import('../views/Network.vue') },
      { path: '/sitecontent', name: 'SiteContent', component: () => import('../views/SiteContent.vue') },
      { path: '/projects', name: 'Projects', component: () => import('../views/Projects.vue') },
      { path: '/files', name: 'FileManage', component: () => import('../views/FileManage.vue') },
      { path: '/permission-config', name: 'PermissionConfig', component: () => import('../views/PermissionConfig.vue') }
    ]
  }
]

const router = createRouter({
  history: createWebHistory(),
  routes
})

// 懒加载分包加载失败时自动刷新一次页面恢复（仅一次，防死循环）
router.onError((err) => {
  const msg = String((err && err.message) || err)
  console.error('[router error]', msg, '| from:', router.currentRoute.value.fullPath)
  if (/Loading (chunk|CSS) .* failed|Failed to fetch dynamically imported module|error loading dynamically imported module/i.test(msg)) {
    if (!window.__chunkReloaded) {
      window.__chunkReloaded = true
      window.location.reload()
    }
  }
})

router.beforeEach(async (to) => {
  const { useAuthStore } = await import('../store/auth')
  const auth = useAuthStore()
  // 需要登录的内部页面：未登录 → 登录页；外部账号不进入内部
  if (to.meta.requiresAuth) {
    if (!auth.isLoggedIn) return { name: 'Login', query: { redirect: to.fullPath } }
    if (to.meta.internalOnly && (!auth.user || auth.user.affiliation !== 'internal')) {
      return { name: 'Home' }
    }
    return true
  }
  return true
})

export default router