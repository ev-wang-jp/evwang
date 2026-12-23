<template>
  <div class="third-page">
    <header class="topbar">
      <div class="brand" @click="goHome">
        <span class="logo">evwang</span>
      </div>
      <el-button class="back-btn" text @click="goHome">← {{ $t('third.back') }}</el-button>
    </header>

    <main class="content">
      <h1 class="page-title">{{ $t('third.title') }}</h1>

      <div v-if="loading" class="empty">{{ $t('third.loading') }}</div>
      <div v-else-if="!items.length" class="empty">{{ $t('third.empty') }}</div>
      <div v-else class="grid">
        <div
          v-for="(s, i) in items"
          :key="s.id"
          class="block"
          :class="{ 'block-dim': !s.enabled }"
          @click="onEnter(s)"
        >
          <span class="block-num">{{ i + 1 }}</span>
          <div class="block-info">
            <div class="block-name">{{ s.name }}</div>
            <div v-if="s.description" class="block-desc">{{ s.description }}</div>
          </div>
          <span class="block-arrow">›</span>
        </div>
      </div>
    </main>

    <footer class="statusbar">© evwang</footer>
  </div>
</template>

<script>
import { ElMessage } from 'element-plus'
import { listThirdServices } from '../api'
export default {
  name: 'ThirdParty',
  data() {
    return { loading: true, items: [] }
  },
  async created() {
    try {
      const r = await listThirdServices()
      this.items = r || []
    } catch (e) {}
    // 餐饮服务（吃了么）为内置三方服务，常驻首位，无需登录即可访问
    this.items.unshift({
      id: 'builtin-meal',
      name: '餐饮服务 · 吃了么',
      description: '在线点餐，快捷下单',
      external_url: '/meal',
      enabled: true,
      builtin: true
    })
    // 获客查询 Agent：抖音/快手/B站/小红书 关键词自动获客
    this.items.unshift({
      id: 'builtin-leadgen',
      name: '获客查询 Agent',
      description: '抖音/快手/B站/小红书 关键词自动获客',
      external_url: '/leadgen',
      enabled: true,
      builtin: true
    })
    this.loading = false
  },
  methods: {
    goHome() { this.$router.push('/') },
    onEnter(s) {
      const url = (s.external_url || '').trim()
      if (!url) {
        ElMessage.info(this.$t('third.comingSoon', { name: s.name }))
        return
      }
      // 站内入口（如 /meal）走前端路由；完整 URL 走新窗口外链
      if (url.startsWith('/')) {
        this.$router.push(url)
      } else {
        window.open(url, '_blank', 'noopener')
      }
    }
  }
}
</script>

<style scoped>
.third-page {
  min-height: 100vh;
  background: #0b1020;
  color: #d8e0f0;
  font-family: 'Segoe UI', 'Helvetica Neue', Arial, sans-serif;
  display: flex; flex-direction: column;
}
.topbar {
  display: flex; align-items: center; justify-content: space-between;
  padding: 0 32px; height: 64px;
  background: rgba(11, 16, 32, 0.85);
  border-bottom: 1px solid rgba(96, 165, 250, 0.15);
  position: sticky; top: 0; z-index: 10; backdrop-filter: blur(10px);
}
.brand { display: flex; align-items: center; cursor: pointer; }
.logo {
  font-size: 22px; font-weight: 800; letter-spacing: 4px;
  background: linear-gradient(90deg, #60a5fa, #22d3ee);
  -webkit-background-clip: text; background-clip: text;
  -webkit-text-fill-color: transparent;
}
.back-btn { color: #93c5fd !important; letter-spacing: 1px; }
.back-btn:hover { color: #fff !important; }

.content { flex: 1; padding: 40px 32px 64px; max-width: 960px; width: 100%; margin: 0 auto; box-sizing: border-box; }
.page-title {
  text-align: center; font-size: 30px; letter-spacing: 6px; margin: 0 0 24px;
  color: #e2e8f0; font-weight: 700;
}
.empty { text-align: center; color: #6b7a99; padding: 60px 0; font-size: 15px; }

.grid {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: 20px;
}
.block {
  display: flex; align-items: center; gap: 14px;
  background: linear-gradient(160deg, rgba(15, 23, 42, 0.9), rgba(11, 16, 32, 0.9));
  border: 1px solid rgba(96, 165, 250, 0.22);
  border-radius: 16px; padding: 20px;
  cursor: pointer; position: relative; overflow: hidden;
  transition: transform .25s, border-color .25s, box-shadow .25s;
}
.block:hover {
  transform: translateY(-3px);
  border-color: rgba(96, 165, 250, 0.65);
  box-shadow: 0 8px 30px rgba(59, 130, 246, 0.2);
}
.block-num {
  flex: 0 0 36px; height: 36px; border-radius: 10px;
  display: flex; align-items: center; justify-content: center;
  font-size: 17px; font-weight: 800; color: #0a0e17;
  background: linear-gradient(135deg, #60a5fa, #22d3ee);
}
.block-info { flex: 1; min-width: 0; }
.block-name { font-size: 17px; font-weight: 700; color: #f1f5f9; }
.block-desc { color: #7aa2d6; font-size: 13px; margin-top: 4px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.block-arrow { font-size: 22px; color: #60a5fa; }
.block-dim { opacity: .55; }

@media (max-width: 768px) {
  .grid { grid-template-columns: repeat(2, 1fr); }
}
.statusbar {
  text-align: center; padding: 16px; font-size: 13px; color: #6b7a99;
  border-top: 1px solid rgba(96, 165, 250, 0.15);
}
</style>