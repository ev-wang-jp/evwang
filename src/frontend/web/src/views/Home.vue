<template>
  <el-container class="home-page">
    <!-- 顶部标题栏 -->
    <el-header class="topbar" height="64px">
      <div class="brand" @click="goTop">
        <span class="logo">evwang</span>
      </div>
      <div class="actions">
        <lang-switch />
        <el-button class="action-btn" text @click="goSelfApps">{{ $t('selfApp.section') }}</el-button>
        <el-button class="action-btn" text @click="goThird">{{ $t('home.third') }}</el-button>
        <el-button class="action-btn" text @click="openContact">{{ $t('home.contact') }}</el-button>
        <el-button v-if="!isLoggedIn" class="action-btn login-btn" text @click="goLogin">{{ $t('home.userLogin') }}</el-button>
        <el-dropdown v-else class="user-drop" @command="onUserCmd">
          <span class="user-chip">
            <span class="user-avatar">{{ avatar }}</span>
            <span class="user-name">{{ displayName }}</span>
            <span class="user-points">● {{ points }}</span>
          </span>
          <template #dropdown>
            <el-dropdown-menu>
              <el-dropdown-item v-if="isInternal" command="internal">{{ $t('home.enterInternal') }}</el-dropdown-item>
              <el-dropdown-item command="settings">{{ $t('menu.settings') }}</el-dropdown-item>
              <el-dropdown-item divided command="logout">{{ $t('home.logout') }}</el-dropdown-item>
            </el-dropdown-menu>
          </template>
        </el-dropdown>
      </div>
    </el-header>

    <!-- 中间主体：纯 LOGO 展示 -->
    <el-main class="body">
      <div class="hero">
        <div class="grid-bg"></div>
        <div class="orb orb-1"></div>
        <div class="orb orb-2"></div>
        <div class="orb orb-3"></div>
        <!-- 主界面散落旅行照片墙 -->
        <div class="gallery" v-if="spots.length">
          <div
            class="shot"
            v-for="s in spots"
            :key="s.key"
            :style="shotStyle(s)"
            @mouseenter="hoverShot = s"
            @mouseleave="hoverShot = null"
            @click.stop="pinned = pinned === s ? pinned : s"
            @dblclick.stop="pinned = null"
          >
            <div class="shot-thumb" :class="{ 'shot-empty': !s.img }" :style="shotThumb(s)"></div>
            <span v-if="s.isGallery" class="shot-badge"><el-icon><Picture /></el-icon>{{ s.imgs.length }}</span>
            <span v-if="!s.img" class="shot-place">{{ s.title }}</span>
          </div>
          <!-- 悬停 / 单击固定的照片预览 -->
          <transition name="pop">
            <div v-if="activeShot" class="shot-pop" @mouseenter="hoverShot = activeShot" @mouseleave="hoverShot = null" @dblclick.stop="pinned = null">
              <div class="pop-img" :class="{ 'pop-empty': !activeImg }" :style="activeImg ? { backgroundImage: `url('${activeImg}')` } : {}">
                <template v-if="activeShot.isGallery">
                  <span class="gallery-nav gallery-prev" @click.stop="prevImg"><el-icon><ArrowLeft /></el-icon></span>
                  <span class="gallery-nav gallery-next" @click.stop="nextImg"><el-icon><ArrowRight /></el-icon></span>
                  <span class="gallery-count">{{ shotIdx + 1 }} / {{ activeShot.imgs.length }}</span>
                </template>
              </div>
              <div v-if="activeShot.isGallery" class="pop-thumbs">
                <img
                  v-for="(im, i) in activeShot.imgs"
                  :key="i"
                  :src="im"
                  class="pop-thumb"
                  :class="{ 'pop-thumb-on': i === shotIdx % activeShot.imgs.length }"
                  @click.stop="pickImg(i)"
                />
              </div>
              <div class="pop-meta">
                <span class="pop-title">{{ activeShot.title }}</span>
                <span v-if="activeShot.intro" class="pop-intro">{{ activeShot.intro }}</span>
              </div>
            </div>
          </transition>
        </div>
      </div>
    </el-main>

    <!-- 底部状态栏 -->
    <el-footer class="statusbar" height="44px">
      <span>© evwang</span>
    </el-footer>

    <!-- 联系我们 -->
    <el-dialog v-model="showContact" :title="$t('home.contactTitle')" width="560px" class="contact-dialog" :teleported="false">
      <div class="contact-body">
        <div v-if="qqGroup" class="contact-hero">
          <span class="ch-icon"><el-icon><ChatDotRound /></el-icon></span>
          <div class="ch-text">
            <div class="ch-label">{{ $t('home.qqGroup') }}</div>
            <div class="ch-value" @click="copyQQ">{{ qqGroup }}</div>
          </div>
          <el-button class="ch-copy" size="small" type="primary" plain @click="copyQQ">
            <el-icon><CopyDocument /></el-icon>{{ $t('common.copy') }}
          </el-button>
        </div>

        <el-form label-position="top" class="contact-form">
          <div class="form-row">
            <el-form-item :label="$t('home.contactName')" class="col">
              <el-input v-model="cf.name" :placeholder="$t('home.namePh')" />
            </el-form-item>
            <el-form-item :label="$t('home.contactWay')" class="col">
              <el-input v-model="cf.contact" :placeholder="$t('home.wayPh')" />
            </el-form-item>
          </div>
          <el-form-item :label="$t('home.subject')" class="full">
            <el-input v-model="cf.subject" :placeholder="$t('home.subjectPh')" />
          </el-form-item>
          <el-form-item :label="$t('home.content')" class="full">
            <el-input v-model="cf.content" type="textarea" :rows="5" :placeholder="$t('home.contentPh')" />
          </el-form-item>
        </el-form>

        <div class="contact-foot">
          <div class="foot-btns">
            <el-button @click="showContact = false">{{ $t('common.cancel') }}</el-button>
            <el-button type="primary" :loading="contactLoading" @click="doContact">{{ $t('common.submit') }}</el-button>
          </div>
        </div>
      </div>
    </el-dialog>
  </el-container>
</template>

<script>
import { ElMessage } from 'element-plus'
import { ChatDotRound, CopyDocument, ArrowLeft, ArrowRight, Picture } from '@element-plus/icons-vue'
import { useAuthStore } from '../store/auth'
import { submitContact, siteContactInfo, listShowcases, showcaseImageUrl, showcaseImageItemUrl } from '../api'
export default {
  name: 'Home',
  components: { ChatDotRound, CopyDocument, ArrowLeft, ArrowRight, Picture },
  data() {
    return {
      showContact: false,
      contactLoading: false,
      qqGroup: '',
      cf: { name: '', contact: '', subject: '', content: '' },
      spots: [],
      hoverShot: null,
      pinned: null,
      shotIdx: 0
    }
  },
  created() {
    this.auth = useAuthStore()
    this.loadContactInfo()
    this.loadShowcases()
  },
  mounted() {
    document.addEventListener('click', this.onDocClick)
  },
  beforeUnmount() {
    document.removeEventListener('click', this.onDocClick)
  },
  computed: {
    // 预览内容：悬停优先，否则用单击固定的对象；固定时不随鼠标消失
    activeShot() { return this.pinned || this.hoverShot },
    isLoggedIn() { return !!(this.auth && this.auth.accessToken) },
    isInternal() {
      return this.isLoggedIn && this.auth.user && this.auth.user.affiliation === 'internal'
    },
    user() { return this.auth && this.auth.user ? this.auth.user : null },
    displayName() { return this.user ? (this.user.display_name || this.user.account) : '' },
    points() { return (this.user && (this.user.points | 0)) || 0 },
    avatar() {
      const n = (this.user && (this.user.display_name || this.user.account)) || '?'
      return n.charAt(0).toUpperCase()
    },
    activeImg() {
      const s = this.activeShot
      if (!s) return ''
      if (s.isGallery && s.imgs.length) return s.imgs[this.shotIdx % s.imgs.length]
      return s.img || ''
    }
  },
  watch: {
    activeShot() { this.shotIdx = 0 }
  },
  methods: {
    goTop() { window.scrollTo({ top: 0 }) },
    goLogin() { this.$router.push('/login') },
    goThird() {
      // 三方服务需登录访问：未登录先跳登录页，登录后回跳三方服务
      if (!this.isLoggedIn) {
        this.$router.push({ name: 'Login', query: { redirect: '/third-party' } })
      } else {
        this.$router.push('/third-party')
      }
    },
    goSelfApps() { this.$router.push('/self-apps') },
    // 从后台产品展示加载浮动框：管理员添加一个 → 前台浮动框多一个
    async loadShowcases() {
      try {
        const items = (await listShowcases().catch(() => [])) || []
        this.buildSpots(items)
      } catch (e) {}
    },
    // 根据产品展示项生成「七零八落」的散落卡片位（环形散布，避开中心区域）
    buildSpots(items) {
      const n = items.length
      const spots = items.map((it, i) => {
        const angle = n > 1 ? (i * 2 * Math.PI) / n : 0
        const cx = 50, cy = 44, rx = 30, ry = 25
        const jx = (Math.random() - 0.5) * 14
        const jy = (Math.random() - 0.5) * 12
        const size = 116 + (i % 3) * 14
        const imgs = (Array.isArray(it.images) && it.images.length)
          ? it.images.map((im, idx) => showcaseImageItemUrl(it.id, idx))
          : (it.image_name ? [showcaseImageUrl(it.id)] : [])
        const isGallery = !it.attach_name && imgs.length > 1
        return {
          key: 'sc' + it.id,
          id: it.id,
          title: it.title,
          intro: it.intro || '',
          img: imgs[0] || '',
          imgs,
          isGallery,
          top: Math.max(4, Math.min(84, cy + ry * Math.sin(angle) + jy)),
          left: Math.max(3, Math.min(78, cx + rx * Math.cos(angle) + jx)),
          size,
          rot: (Math.random() - 0.5) * 9
        }
      })
      this.spots = spots
    },
    shotStyle(s) {
      return {
        top: Math.max(4, Math.min(84, s.top)) + '%',
        left: Math.max(3, Math.min(78, s.left)) + '%',
        width: s.size + 'px',
        height: Math.round(s.size * 0.7) + 'px',
        transform: 'rotate(' + s.rot.toFixed(1) + 'deg)'
      }
    },
    shotThumb(s) {
      return s && s.img ? { backgroundImage: `url("${s.img}")` } : {}
    },
    nextImg() { const s = this.activeShot; if (s && s.imgs.length) this.shotIdx = (this.shotIdx + 1) % s.imgs.length },
    prevImg() { const s = this.activeShot; if (s && s.imgs.length) this.shotIdx = (this.shotIdx - 1 + s.imgs.length) % s.imgs.length },
    pickImg(i) { this.shotIdx = i },
    onDocClick(e) {
      if (!this.pinned) return
      const t = e.target
      if (t && t.closest && (t.closest('.shot-pop') || t.closest('.shot'))) return
      this.pinned = null
    },
    async loadContactInfo() {
      try {
        const info = await siteContactInfo()
        if (info) this.qqGroup = info.qq_group || ''
      } catch (e) {}
    },
    async copyQQ() {
      if (!this.qqGroup) return
      try {
        await navigator.clipboard.writeText(this.qqGroup)
        ElMessage.success(this.$t('common.copied'))
      } catch (e) {
        ElMessage.warning(this.$t('common.copyFail'))
      }
    },
    openContact() {
      this.cf = { name: '', contact: '', subject: '', content: '' }
      this.showContact = true
    },
    async doContact() {
      if (!this.cf.name || !this.cf.contact || !this.cf.content) {
        ElMessage.warning(this.$t('home.msgNeedContact'))
        return
      }
      this.contactLoading = true
      try {
        await submitContact(this.cf)
        ElMessage.success(this.$t('home.msgContactOk'))
        this.showContact = false
      } finally {
        this.contactLoading = false
      }
    },
    onUserCmd(cmd) {
      if (cmd === 'internal') this.$router.push('/files')
      else if (cmd === 'settings') this.$router.push('/settings')
      else if (cmd === 'logout') {
        this.auth.clear()
        ElMessage.success(this.$t('home.logout'))
      }
    }
  }
}
</script>

<style scoped>
.home-page {
  height: 100vh;
  display: flex;
  flex-direction: column;
  background: #0b1020;
  color: #d8e0f0;
  font-family: 'Segoe UI', 'Helvetica Neue', Arial, sans-serif;
}

/* ---- 顶部标题栏 ---- */
.topbar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  background: rgba(11, 16, 32, 0.85);
  backdrop-filter: blur(10px);
  border-bottom: 1px solid rgba(96, 165, 250, 0.15);
  padding: 0 32px;
  z-index: 10;
}
.brand { display: flex; align-items: center; cursor: pointer; }
.logo {
  font-size: 24px; font-weight: 800; letter-spacing: 4px;
  background: linear-gradient(90deg, #60a5fa, #22d3ee);
  -webkit-background-clip: text; background-clip: text;
  -webkit-text-fill-color: transparent;
}
.actions { display: flex; align-items: center; gap: 20px; }
.actions :deep(.el-button + .el-button) { margin-left: 0; }
.action-btn {
  height: 32px;
  padding: 0 18px;
  color: #93c5fd !important;
  font-size: 14px;
  line-height: 1;
  letter-spacing: 1px;
  border: 1px solid rgba(96, 165, 250, 0.4);
  border-radius: 20px;
  transition: all .25s;
}
.action-btn:hover {
  color: #fff !important;
  background: rgba(96, 165, 250, 0.15);
  border-color: #60a5fa;
  box-shadow: 0 0 16px rgba(96, 165, 250, 0.4);
}
.login-btn {
  color: #fff !important;
  font-weight: 600;
  animation: loginGlow 2.6s ease-in-out infinite;
}
.login-btn:hover {
  color: #fff !important;
  background: rgba(96, 165, 250, 0.15);
  border-color: #60a5fa;
  box-shadow: 0 0 20px rgba(96, 165, 250, 0.55);
}
@keyframes loginGlow {
  0%, 100% { box-shadow: 0 0 6px rgba(96, 165, 250, 0.25); }
  50% { box-shadow: 0 0 18px rgba(96, 165, 250, 0.55); }
}

/* ---- 已登录用户芯片 ---- */
.user-drop { cursor: pointer; }
.user-chip {
  display: flex; align-items: center; gap: 8px;
  padding: 5px 14px 5px 6px;
  border: 1px solid rgba(96, 165, 250, 0.4);
  border-radius: 22px;
  background: rgba(96, 165, 250, 0.1);
  transition: all .25s;
}
.user-chip:hover { border-color: #60a5fa; box-shadow: 0 0 14px rgba(96,165,250,.35); }
.user-avatar {
  width: 26px; height: 26px; border-radius: 50%;
  display: flex; align-items: center; justify-content: center;
  font-size: 13px; font-weight: 700; color: #0a0e17;
  background: linear-gradient(135deg, #60a5fa, #22d3ee);
}
.user-name { color: #e2e8f0; font-size: 14px; letter-spacing: 0; }
.user-points {
  display: inline-flex; align-items: center; gap: 5px;
  font-size: 12px; font-weight: 700;
  padding: 1px 10px; margin-left: 8px;
  border-radius: 12px;
  border: 1px solid rgba(96, 165, 250, 0.35);
  background: linear-gradient(135deg, rgba(59,130,246,.16), rgba(34,211,238,.12));
  color: #7df1ff;
  letter-spacing: .3px;
  text-shadow: 0 0 8px rgba(34, 211, 238, 0.5);
}

/* ---- 主体：科技感背景 + 照片墙 ---- */
.body { flex: 1; position: relative; overflow: hidden; background: #0b1020; padding: 0; }
.hero {
  position: relative;
  width: 100%; height: 100%;
  display: flex; flex-direction: column;
  align-items: center; justify-content: center;
  gap: 44px;
  padding-top: 30px;
  background:
    radial-gradient(ellipse at 20% -10%, #0e2a57 0%, transparent 55%),
    radial-gradient(ellipse at 80% 110%, #0c2838 0%, transparent 50%),
    linear-gradient(180deg, #0b1020 0%, #0a0d1a 100%);
}
/* 网格背景 */
.grid-bg {
  position: absolute; inset: 0;
  background-image:
    linear-gradient(rgba(96, 165, 250, 0.06) 1px, transparent 1px),
    linear-gradient(90deg, rgba(96, 165, 250, 0.06) 1px, transparent 1px);
  background-size: 46px 46px;
  mask-image: radial-gradient(ellipse 60% 55% at 50% 42%, #000 30%, transparent 75%);
  -webkit-mask-image: radial-gradient(ellipse 60% 55% at 50% 42%, #000 30%, transparent 75%);
}
/* 发光球体装饰 */
.orb {
  position: absolute; border-radius: 50%; filter: blur(60px); opacity: .5;
  animation: float 8s ease-in-out infinite;
}
.orb-1 { width: 320px; height: 320px; left: 12%; bottom: 18%; background: #1d4ed8; }
.orb-2 { width: 260px; height: 260px; right: 14%; top: 16%; background: #0e7490; animation-delay: -3s; }
.orb-3 { width: 180px; height: 180px; right: 30%; bottom: 8%; background: #312e81; animation-delay: -5s; }

@keyframes float {
  0%, 100% { transform: translateY(0) }
  50% { transform: translateY(-26px) }
}

/* ---- 主界面散落旅行照片墙 ---- */
.gallery {
  position: absolute; inset: 0; z-index: 1;
  pointer-events: none;
}
.shot {
  position: absolute;
  pointer-events: auto;
  border-radius: 12px;
  overflow: hidden;
  border: 1px solid rgba(96, 165, 250, 0.4);
  box-shadow: 0 8px 24px rgba(0, 0, 0, 0.35);
  cursor: zoom-in;
  background: linear-gradient(160deg, #1e3a6e, #0c2540);
  transition: all .3s cubic-bezier(.4, 0, .2, 1);
  animation: breathe 6s ease-in-out infinite;
}
.shot:nth-child(2n) { animation-delay: -2s; }
.shot:nth-child(3n) { animation-delay: -4s; }
@keyframes breathe {
  0%, 100% { margin-top: 0; }
  50% { margin-top: -5px; }
}
.shot:hover {
  z-index: 3;
  border-color: #60a5fa;
  box-shadow: 0 14px 34px rgba(37, 99, 235, 0.45), 0 0 0 1px rgba(96, 165, 250, 0.5);
}
.shot-thumb {
  position: absolute; inset: 0;
  background-position: center;
  background-size: cover;
  opacity: .2;
  transform: scale(1.1);
  transition: opacity .4s ease, transform .4s ease;
}
.shot:hover .shot-thumb { opacity: 1; transform: scale(1); }
.shot-empty {
  opacity: .9;
  background: radial-gradient(circle at 30% 20%, rgba(59,130,246,.6), transparent 60%),
              radial-gradient(circle at 75% 80%, rgba(34,211,238,.55), transparent 55%),
              linear-gradient(150deg, #1e3a6e, #0c2540);
}
.shot-place {
  position: absolute; inset: 0;
  display: flex; align-items: center; justify-content: center;
  font-size: 14px; font-weight: 700; letter-spacing: 1px;
  color: #e2e8f0; text-align: center; padding: 0 6px;
}
.shot-badge {
  position: absolute; right: 6px; top: 6px; z-index: 4;
  display: inline-flex; align-items: center; gap: 3px;
  padding: 2px 8px; font-size: 12px; font-weight: 700;
  color: #eaf6ff; border-radius: 12px;
  background: rgba(11, 16, 32, 0.75);
  border: 1px solid rgba(96, 165, 250, 0.55);
  box-shadow: 0 0 10px rgba(34, 211, 238, 0.35);
}

/* 悬停弹出的照片预览卡（居中） */
.shot-pop {
  position: absolute; z-index: 20;
  top: 50%; left: 50%;
  transform: translate(-50%, -50%);
  width: 420px;
  border: 1px solid rgba(96, 165, 250, 0.55);
  border-radius: 18px;
  overflow: hidden;
  background: rgba(11, 18, 36, 0.96);
  box-shadow: 0 24px 70px rgba(0, 0, 0, 0.6), 0 0 0 1px rgba(96, 165, 250, 0.3);
  backdrop-filter: blur(8px);
  pointer-events: auto;
}
.pop-img {
  position: relative;
  height: 280px;
  background-position: center;
  background-size: cover;
  border-bottom: 1px solid rgba(96, 165, 250, 0.2);
}
.pop-empty {
  background: radial-gradient(circle at 30% 20%, rgba(59,130,246,.55), transparent 60%),
              radial-gradient(circle at 75% 80%, rgba(34,211,238,.5), transparent 55%),
              linear-gradient(150deg, #1e3a6e, #0c2540);
}
.pop-meta { padding: 16px 20px 18px; }
.pop-title {
  display: block;
  font-size: 18px; font-weight: 700; letter-spacing: 1px;
  color: #e2e8f0; margin-bottom: 6px;
}
.pop-hint { font-size: 13px; color: #7aa2d6; letter-spacing: 1px; }
.pop-intro {
  display: block; font-size: 13px; line-height: 1.6; color: #a8b6cf;
  letter-spacing: .5px; white-space: pre-wrap;
}
.gallery-nav {
  position: absolute; top: 50%; transform: translateY(-50%);
  width: 30px; height: 30px; border-radius: 50%;
  display: flex; align-items: center; justify-content: center;
  color: #eaf6ff; background: rgba(11, 16, 32, 0.65);
  border: 1px solid rgba(96, 165, 250, 0.5);
  cursor: pointer; transition: all .2s; z-index: 5;
}
.gallery-nav:hover { background: rgba(59, 130, 246, 0.6); }
.gallery-prev { left: 10px; }
.gallery-next { right: 10px; }
.gallery-count {
  position: absolute; right: 12px; bottom: 10px; z-index: 5;
  font-size: 12px; color: #eaf6ff; padding: 2px 9px; border-radius: 10px;
  background: rgba(11, 16, 32, 0.7); border: 1px solid rgba(96, 165, 250, 0.4);
}
.pop-thumbs {
  display: flex; gap: 8px; padding: 10px 14px; overflow-x: auto;
  border-bottom: 1px solid rgba(96, 165, 250, 0.2);
}
.pop-thumb {
  width: 52px; height: 52px; object-fit: cover; flex-shrink: 0;
  border-radius: 6px; cursor: pointer; opacity: .55;
  border: 2px solid transparent; transition: all .2s;
}
.pop-thumb:hover { opacity: .85; }
.pop-thumb-on { opacity: 1; border-color: #60a5fa; box-shadow: 0 0 8px rgba(96, 165, 250, 0.5); }

.pop-enter-active, .pop-leave-active { transition: all .28s ease; }
.pop-enter-from, .pop-leave-to { opacity: 0; transform: translate(-50%, -50%) scale(.86); }
.pop-enter-to, .pop-leave-from { opacity: 1; transform: translate(-50%, -50%) scale(1); }

/* ---- 底部状态栏 ---- */
.statusbar {
  display: flex; align-items: center; justify-content: center;
  background: rgba(11, 16, 32, 0.9);
  border-top: 1px solid rgba(96, 165, 250, 0.15);
  padding: 0 32px; font-size: 13px; color: #6b7a99; letter-spacing: 1px;
}

/* ---- 联系我们 ---- */
.contact-dialog :deep(.el-dialog) {
  background: #0f172a;
  border: 1px solid rgba(96, 165, 250, 0.3);
  border-radius: 14px;
  color: #d8e0f0;
}
.contact-body { padding: 2px 6px; }
.contact-hero {
  display: flex; align-items: center; gap: 14px;
  padding: 14px 16px; margin-bottom: 20px;
  background: linear-gradient(135deg, rgba(59,130,246,.18), rgba(34,211,238,.12));
  border: 1px solid rgba(96,165,250,.4);
  border-radius: 12px;
}
.ch-icon {
  width: 42px; height: 42px; border-radius: 10px;
  display: flex; align-items: center; justify-content: center;
  font-size: 22px; color: #7df1ff;
  background: rgba(56,189,248,.16);
  box-shadow: inset 0 0 0 1px rgba(96,165,250,.35);
  flex-shrink: 0;
}
.ch-text { flex: 1; min-width: 0; }
.ch-label { font-size: 12px; color: #93c5fd; letter-spacing: 1px; margin-bottom: 2px; }
.ch-value {
  font-weight: 800; font-size: 18px; color: #7df1ff; cursor: pointer;
  letter-spacing: 3px; text-shadow: 0 0 10px rgba(34,211,238,.4);
}
.ch-copy { flex-shrink: 0; }
.contact-form :deep(.el-form-item) { margin-bottom: 16px; }
.contact-form :deep(.el-form-item__label) { color: #93c5fd; font-weight: 600; padding-bottom: 4px; }
.contact-form :deep(.el-input__wrapper),
.contact-form :deep(.el-textarea__inner) {
  background: rgba(11, 16, 32, 0.7);
  box-shadow: inset 0 0 0 1px rgba(96, 165, 250, 0.25);
  color: #d8e0f0;
}
.contact-form :deep(.el-input__inner::placeholder),
.contact-form :deep(.el-textarea__inner::placeholder) { color: #5b6a86; }
.form-row { display: grid; grid-template-columns: 1fr 1fr; gap: 16px; }
.contact-foot {
  display: flex; align-items: center; justify-content: space-between;
  margin-top: 8px;
}
.reply-tip { font-size: 12px; color: #5b6a86; }
.foot-btns { display: flex; gap: 10px; }
@media (max-width: 480px) {
  .form-row { grid-template-columns: 1fr; }
  .contact-foot { flex-direction: column; align-items: stretch; gap: 12px; }
}

@media (max-width: 768px) {
  .topbar { padding: 0 12px; }
  .logo { font-size: 18px; letter-spacing: 2px; }
  .actions { gap: 8px; }
  .action-btn { height: 30px; padding: 0 12px; font-size: 13px; border-radius: 16px; }
  .user-chip { padding: 4px 10px 4px 4px; }
  .user-name { display: none; }
  .user-points { margin-left: 0; }
  .shot-pop { width: 90vw; max-width: 420px; }
  .pop-img { height: 200px; }
}
</style>