<template>
  <el-container class="app-layout">
    <!-- 手机端侧栏遮罩 -->
    <div v-if="mobileOpen" class="aside-mask" @click="mobileOpen = false"></div>

    <!-- 左侧导航栏 -->
    <el-aside width="200px" class="aside" :class="{ 'aside-open': mobileOpen }">
      <div class="side-brand">
        <span class="brand-glow">EV</span><span class="brand-sub">ANG</span>
      </div>
      <el-menu :default-active="active" router class="side-menu" @select="mobileOpen = false">
        <el-menu-item v-if="canProjects" index="/projects">
          <el-icon><Box /></el-icon>
          <span>{{ $t('menu.projects') }}</span>
        </el-menu-item>

        <el-menu-item v-if="isInternal" index="/files">
          <el-icon><Files /></el-icon>
          <span>{{ $t('menu.files') }}</span>
        </el-menu-item>

        <el-menu-item v-if="canContent" index="/sitecontent">
          <el-icon><Grid /></el-icon>
          <span>{{ $t('siteContent.showTab') }}</span>
        </el-menu-item>

        <el-menu-item v-if="isInternal" index="/mail">
          <el-icon><Message /></el-icon>
          <span>{{ $t('menu.mail') }}</span>
          <el-badge :value="unread" :hidden="!unread" class="menu-badge" />
        </el-menu-item>

        <el-menu-item v-if="isInternal" index="/messages">
          <el-icon><ChatLineRound /></el-icon>
          <span>{{ $t('menu.msg') }}</span>
          <el-badge :value="contactUnread" :hidden="!contactUnread" class="menu-badge" />
        </el-menu-item>

        <template v-if="canUsers">
          <el-menu-item index="/users">
            <el-icon><User /></el-icon>
            <span>{{ $t('menu.users') }}</span>
          </el-menu-item>
          <el-menu-item index="/points-monitor">
            <el-icon><DataAnalysis /></el-icon>
            <span>点数监控</span>
          </el-menu-item>
          <el-menu-item v-if="isSuperAdmin" index="/departments">
            <el-icon><OfficeBuilding /></el-icon>
            <span>{{ $t('menu.departments') }}</span>
          </el-menu-item>
        </template>

        <el-menu-item v-if="canMonitor" index="/sysmonitor">
          <el-icon><Monitor /></el-icon>
          <span>{{ $t('menu.monitor') }}</span>
        </el-menu-item>
        <el-menu-item v-if="canService" index="/services">
          <el-icon><Cpu /></el-icon>
          <span>{{ $t('menu.services') }}</span>
        </el-menu-item>
        <el-menu-item v-if="isSuperAdmin" index="/network">
          <el-icon><Connection /></el-icon>
          <span>网络网关</span>
        </el-menu-item>
        <el-menu-item v-if="canService" index="/permission-config">
          <el-icon><Key /></el-icon>
          <span>权限设置</span>
        </el-menu-item>
        <el-menu-item v-if="isInternal" index="/chess">
          <el-icon><Grid /></el-icon>
          <span>五子棋对弈</span>
        </el-menu-item>
        <el-menu-item v-if="isInternal" index="/videos">
          <el-icon><VideoPlay /></el-icon>
          <span>视频点播</span>
        </el-menu-item>
        <el-menu-item index="/settings">
          <el-icon><Setting /></el-icon>
          <span>{{ $t('menu.settings') }}</span>
        </el-menu-item>
      </el-menu>
    </el-aside>

    <!-- 右侧内容区 -->
    <el-container class="right-side">
      <el-header class="topbar" height="52px">
        <div class="left">
          <el-icon class="hamburger" @click="mobileOpen = true"><Menu /></el-icon>
          <span class="page-title">{{ pageTitle }}</span>
        </div>
        <div class="right">
          <lang-switch />
          <span class="points-chip" @click="refreshPoints" title="点击刷新点数">
            <span class="points-dot"></span>{{ points }}
          </span>
          <el-dropdown @command="onCommand" popper-class="user-popper">
            <span class="user">
              <el-avatar :size="28">{{ avatar }}</el-avatar>
              <span class="name">{{ userName }}</span>
            </span>
            <template #dropdown>
              <el-dropdown-menu>
                <el-dropdown-item command="home">
                  <el-icon><HomeFilled /></el-icon>{{ $t('common.back') }}
                </el-dropdown-item>
                <el-dropdown-item command="settings">
                  <el-icon><Setting /></el-icon>{{ $t('menu.settings') }}
                </el-dropdown-item>
                <el-dropdown-item divided command="logout">
                  <el-icon><SwitchButton /></el-icon>{{ $t('home.logout') }}
                </el-dropdown-item>
              </el-dropdown-menu>
            </template>
          </el-dropdown>
        </div>
      </el-header>
      <el-main class="content">
        <router-view />
      </el-main>
    </el-container>
  </el-container>
</template>

<script>
import { Message, ChatLineRound, User, Setting, SwitchButton, Monitor, Cpu, Grid, OfficeBuilding, Connection, Box, Menu, Key, DataAnalysis, VideoPlay } from '@element-plus/icons-vue'
import { ElMessageBox, ElMessage } from 'element-plus'
import { useAuthStore } from '../store/auth'
import { unreadCount, contactUnreadCount } from '../api'

export default {
  name: 'MainLayout',
  setup() {
    const auth = useAuthStore()
    return { auth }
  },
  data() {
    return { unread: 0, contactUnread: 0, mobileOpen: false }
  },
  computed: {
    active() {
      const p = this.$route.path
      if (p.startsWith('/users')) return '/users'
      if (p.startsWith('/points-monitor')) return '/points-monitor'
      if (p.startsWith('/departments')) return '/departments'
      if (p.startsWith('/mail')) return '/mail'
      if (p.startsWith('/messages')) return '/messages'
      if (p.startsWith('/settings')) return '/settings'
      if (p.startsWith('/sysmonitor')) return '/sysmonitor'
      if (p.startsWith('/services')) return '/services'
      if (p.startsWith('/network')) return '/network'
      if (p.startsWith('/permission-config')) return '/permission-config'
      if (p.startsWith('/sitecontent')) return '/sitecontent'
      if (p.startsWith('/projects')) return '/projects'
      return p
    },
    user() { return this.auth.user },
    points() { return (this.user && (this.user.points | 0)) || 0 },
    isSuperAdmin() { return this.user && this.user.global_role === 'super_admin' },
    isInternal() { return this.user && this.user.affiliation === 'internal' },
    canMonitor() {
      const u = this.user
      if (!u) return false
      if (u.global_role === 'super_admin') return true
      // 系统监控仅 5/6 级（CEO/董事长）可见
      return (u.main_level || 0) >= 5
    },
    canService() {
      const u = this.user
      if (!u) return false
      if (u.global_role === 'super_admin') return true
      // 服务控制：经理(4)/CEO(5)/董事长(6) 均可上传与操作
      return (u.main_level || 0) >= 4
    },
    canUsers() {
      const u = this.user
      if (!u) return false
      if (u.global_role === 'super_admin') return true
      // 大等级 ≥4（经理/CEO/董事长）可管理并审核人员
      return (u.main_level || 0) >= 4
    },
    canContent() {
      const u = this.user
      if (!u) return false
      if (u.global_role === 'super_admin') return true
      // 主页内容管理：经理(4)/CEO(5)/董事长(6)
      return (u.main_level || 0) >= 4
    },
    canProjects() {
      const u = this.user
      if (!u) return false
      if (u.global_role === 'super_admin') return true
      // 项目管理：1 级及以上可查看（1~3 级仅查看），4 级及以上可管理
      return this.isInternal && (u.main_level || 0) >= 1
    },
    userName() {
      const u = this.user
      return u ? (u.display_name || u.account) : ''
    },
    avatar() {
      const n = (this.user && (this.user.display_name || this.user.account)) || '?'
      return n.charAt(0).toUpperCase()
    },
    pageTitle() {
      const p = this.$route.path
      if (p.startsWith('/mail')) return this.$t('menu.mail')
      if (p.startsWith('/messages')) return this.$t('menu.msg')
      if (p.startsWith('/settings')) return this.$t('menu.settings')
      if (p.startsWith('/users')) return this.$t('menu.users')
      if (p.startsWith('/points-monitor')) return '点数监控'
      if (p.startsWith('/departments')) return this.$t('menu.departments')
      if (p.startsWith('/sysmonitor')) return this.$t('menu.monitor')
      if (p.startsWith('/services')) return this.$t('menu.services')
      if (p.startsWith('/network')) return '网络网关'
      if (p.startsWith('/permission-config')) return '权限设置'
      if (p.startsWith('/sitecontent')) return this.$t('siteContent.showTab')
      if (p.startsWith('/projects')) return this.$t('menu.projects')
      if (p.startsWith('/files')) return this.$t('menu.files')
      if (p.startsWith('/chess')) return '五子棋对弈'
      if (p.startsWith('/videos')) return '视频点播'
      return this.$t('dash.title')
    }
  },
  mounted() { this.loadUnread(); this.loadContactUnread(); this.refreshPoints() },
  watch: {
    $route() { this.refreshPoints() }
  },
  methods: {
    async refreshPoints() {
      try { await this.auth.fetchMe() } catch (e) {}
    },
    async loadUnread() {
      try { this.unread = (await unreadCount()).unread || 0 } catch (e) {}
    },
    async loadContactUnread() {
      try { this.contactUnread = (await contactUnreadCount()).unread || 0 } catch (e) {}
    },
    async onCommand(cmd) {
      if (cmd === 'home') {
        this.$router.push('/')
      } else if (cmd === 'settings') {
        this.$router.push('/settings')
      } else if (cmd === 'logout') {
        await ElMessageBox.confirm(this.$t('home.confirmLogout'), this.$t('common.confirm'))
        this.auth.clear()
        ElMessage.success(this.$t('home.logout'))
        this.$router.push('/')
      }
    }
  }
}
</script>

<style scoped>
.app-layout { height: 100vh; }
.aside {
  background: var(--tech-side);
  border-right: 1px solid var(--tech-border);
  display: flex;
  flex-direction: column;
}
.side-brand {
  height: 52px;
  display: flex;
  align-items: center;
  padding: 0 20px;
  font-weight: 800;
  font-size: 17px;
  letter-spacing: 1px;
  border-bottom: 1px solid var(--tech-border);
}
.brand-glow {
  background: linear-gradient(90deg, var(--tech-accent), var(--tech-accent2));
  -webkit-background-clip: text;
  background-clip: text;
  -webkit-text-fill-color: transparent;
  filter: drop-shadow(0 0 8px rgba(56,189,248,.5));
}
.brand-sub { color: var(--tech-muted); font-weight: 600; }
.side-menu { background: transparent; border: none; flex: 1; overflow: auto; }
.side-menu :deep(.el-menu-item) {
  color: var(--tech-muted);
  height: 44px;
  line-height: 44px;
  border-radius: 8px;
  margin: 2px 8px;
  transition: all .2s;
}
.side-menu :deep(.el-menu-item.is-active) {
  background: linear-gradient(90deg, rgba(56,189,248,.18), rgba(129,140,248,.12));
  color: var(--tech-accent);
  box-shadow: inset 0 0 0 1px var(--tech-border);
}
.side-menu :deep(.el-menu-item:hover) { background: rgba(56,189,248,.1); color: var(--tech-text); }
.menu-group {
  padding: 14px 20px 6px;
  font-size: 11px;
  color: var(--tech-muted);
  letter-spacing: 2px;
  opacity: .7;
}
.menu-badge { margin-left: 8px; }

.right-side { min-width: 0; }
.topbar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  background: rgba(13,18,32,.6);
  backdrop-filter: blur(10px);
  border-bottom: 1px solid var(--tech-border);
  padding: 0 24px;
}
.page-title {
  font-weight: 700;
  letter-spacing: 1px;
  background: linear-gradient(90deg, var(--tech-accent), var(--tech-accent2));
  -webkit-background-clip: text;
  background-clip: text;
  -webkit-text-fill-color: transparent;
}
.right { display: flex; align-items: center; }
.points-chip {
  display: inline-flex; align-items: center; gap: 6px;
  margin-right: 4px;
  padding: 2px 14px;
  height: 30px;
  border: 1px solid rgba(96, 165, 250, 0.4);
  border-radius: 15px;
  background: rgba(56, 189, 248, 0.08);
  font-size: 13px; font-weight: 700;
  letter-spacing: .5px;
  color: #7dd3fc;
  cursor: pointer;
  transition: all .25s;
}
.points-chip:hover {
  background: rgba(96, 165, 250, 0.15);
  border-color: #60a5fa;
  color: #fff;
  box-shadow: 0 0 14px rgba(96,165,250,.45);
}
.points-dot {
  width: 8px; height: 8px; border-radius: 50%;
  background: #ffffff;
  box-shadow: 0 0 8px rgba(255,255,255,.9);
}
.user { display: flex; align-items: center; gap: 8px; cursor: pointer; }
.user .name { color: var(--tech-text); transition: color .2s; }
.user:hover .name { color: var(--tech-accent); }
.content { padding: 20px 24px; overflow: auto; }

/* 移动端：侧栏抽屉化 + 顶栏精简 */
.left { display: flex; align-items: center; gap: 10px; min-width: 0; }
.hamburger { display: none; font-size: 20px; color: var(--tech-text); cursor: pointer; flex: none; }
.hamburger:hover { color: var(--tech-accent); }
.aside-mask { display: none; }

@media (max-width: 768px) {
  .hamburger { display: inline-flex; }
  .aside {
    position: fixed; top: 0; left: 0; bottom: 0; z-index: 200;
    transform: translateX(-100%);
    transition: transform .25s ease;
  }
  .aside.aside-open { transform: translateX(0); box-shadow: 8px 0 40px rgba(0,0,0,.5); }
  .aside-mask { display: block; position: fixed; inset: 0; z-index: 199; background: rgba(0,0,0,.55); }
  .topbar { padding: 0 12px; }
  .page-title { font-size: 15px; letter-spacing: 0; }
  .points-chip { display: none; }
  .user .name { display: none; }
  .user { gap: 4px; }
  .content { padding: 12px; }
  .right { gap: 6px; }
}
</style>

<!-- 用户下拉菜单（teleport 到 body，需非 scoped 样式） -->
<style>
/* 统一各 Tab 页面标题与内容间距，消除不同页面的细节差异 */
.content h2 { margin: 0; }
.content .title-row { margin-bottom: 16px; }

.user-popper.el-dropdown__popper,
.user-popper.el-popper.is-light {
  background: #111a2c !important;
  border: 1px solid var(--tech-border) !important;
}
.user-popper .el-dropdown-menu {
  background: transparent !important;
}
.user-popper .el-dropdown-menu__item {
  background: transparent !important;
  color: var(--tech-text) !important;
}
.user-popper .el-dropdown-menu__item:not(.is-disabled):hover {
  background: rgba(56,189,248,.12) !important;
}
</style>