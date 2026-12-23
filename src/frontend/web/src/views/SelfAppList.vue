<template>
  <div class="self-list-page">
    <header class="topbar">
      <div class="brand" @click="goHome"><span class="logo">evwang</span></div>
      <el-button class="back-btn" text @click="goHome">← {{ $t('selfApp.back') }}</el-button>
    </header>

    <main class="content">
      <h1 class="page-title">{{ $t('selfApp.section') }}</h1>

      <div v-if="loading" class="empty">{{ $t('third.loading') }}</div>
      <div v-else-if="!apps.length" class="empty">{{ $t('selfApp.empty') }}</div>
      <div v-else class="self-list">
        <div v-for="app in apps" :key="app.slug" class="self-block" @click="openApp(app)">
          <div class="self-head">
            <span class="self-name">{{ app.name }}</span>
            <span v-if="app.desc" class="self-desc">{{ app.desc }}</span>
            <span class="self-arrow">›</span>
          </div>
          <div class="self-ver">
            <span v-if="app.latest" class="self-ver-tag">{{ $t('selfApp.version') }} {{ app.latest }}</span>
            <span v-if="app.latestTime" class="self-ver-time">{{ app.latestTime }}</span>
            <span class="self-ver-space"></span>
            <el-button v-if="app.latestPath" size="small" type="primary" plain @click.stop="downloadLatest(app.latestPath)">
              {{ $t('selfApp.download') }}
            </el-button>
          </div>
        </div>
      </div>
    </main>

    <footer class="statusbar">{{ $t('common.internalUse') }}</footer>
  </div>
</template>

<script>
import { listSelfApps } from '../api'

export default {
  name: 'SelfAppList',
  data() {
    return { apps: [], loading: true }
  },
  async created() {
    try {
      const list = await listSelfApps()
      this.apps = (list || []).map((a) => ({
        ...a,
        latest: a.version || '',
        latestTime: a.time || '',
        latestPath: a.path || ''
      }))
    } catch (e) {
      this.apps = []
    }
    this.loading = false
  },
  methods: {
    goHome() { this.$router.push('/') },
    openApp(app) { this.$router.push('/apps/' + app.slug) },
    downloadLatest(path) {
      if (!path) return
      const a = document.createElement('a')
      a.href = path
      a.download = path.split('/').pop() || path
      a.click()
    }
  }
}
</script>

<style scoped>
.self-list-page {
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

.self-list { display: flex; flex-direction: column; gap: 14px; }
.self-block {
  background: linear-gradient(160deg, rgba(15, 23, 42, 0.9), rgba(11, 16, 32, 0.9));
  border: 1px solid rgba(96, 165, 250, 0.22);
  border-radius: 14px; padding: 16px 20px;
  cursor: pointer; position: relative; overflow: hidden;
  transition: transform .25s, border-color .25s, box-shadow .25s;
}
.self-block:hover {
  transform: translateY(-2px);
  border-color: rgba(96, 165, 250, 0.65);
  box-shadow: 0 8px 30px rgba(59, 130, 246, 0.2);
}
.self-head {
  display: flex; align-items: baseline; gap: 14px;
}
.self-name { font-size: 20px; font-weight: 800; color: #f1f5f9; letter-spacing: 1px; }
.self-desc { color: #7aa2d6; font-size: 13px; flex: 1; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.self-arrow { font-size: 20px; color: #60a5fa; }
.self-ver {
  display: flex; align-items: center; gap: 12px;
  border-top: 1px dashed rgba(96, 165, 250, 0.25);
  padding-top: 12px; margin-top: 12px;
}
.self-ver-tag {
  color: #a5b4fc; font-size: 13.5px; font-family: Consolas, 'Courier New', monospace;
  background: rgba(96, 165, 250, 0.12); border: 1px solid rgba(96, 165, 250, 0.3);
  border-radius: 6px; padding: 2px 10px;
}
.self-ver-time { color: #64748b; font-size: 13px; }
.self-ver-space { flex: 1; }

.statusbar {
  display: flex; align-items: center; justify-content: space-between;
  background: rgba(11, 16, 32, 0.9);
  border-top: 1px solid rgba(96, 165, 250, 0.15);
  padding: 0 32px; height: 44px; font-size: 13px; color: #6b7a99; letter-spacing: 1px;
}
</style>