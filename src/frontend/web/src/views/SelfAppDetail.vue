<template>
  <div class="app-detail-page">
    <header class="topbar">
      <div class="brand" @click="goBack"><span class="logo">evwang</span></div>
      <el-button class="back-btn" text @click="goBack">← {{ $t('selfApp.back') }}</el-button>
    </header>

    <main class="content">
      <div v-if="loading" class="empty">{{ $t('third.loading') }}</div>
      <div v-else-if="!app" class="empty">{{ $t('selfApp.notFound') }}</div>
      <template v-else>
        <div class="app-head">
          <h1 class="app-name">{{ app.name }}</h1>
          <p class="app-desc">{{ app.desc || $t('selfApp.noIntro') }}</p>
        </div>

        <div class="download-row">
          <el-button v-if="app.latestPath" type="primary" @click="download(app.latestPath)">
            {{ $t('selfApp.download') }}
          </el-button>
          <span v-else class="no-file">{{ $t('selfApp.noFile') }}</span>
        </div>

        <div v-if="docText" class="doc-section">
          <div class="doc-title">项目说明</div>
          <pre class="doc-body">{{ docText }}</pre>
        </div>
        <div v-else-if="app.doc_path" class="doc-section">
          <div class="doc-title">项目说明</div>
          <pre class="doc-body">文档加载中…</pre>
        </div>
      </template>
    </main>

    <footer class="statusbar">{{ $t('common.internalUse') }}</footer>
  </div>
</template>

<script>
import { listSelfApps } from '../api'

export default {
  name: 'SelfAppDetail',
  data() {
    return { app: null, loading: true, docText: '' }
  },
  async created() {
    try {
      const list = await listSelfApps()
      const found = (list || []).find((a) => a.slug === this.$route.params.slug) || null
      this.app = found ? { ...found, latestPath: found.path || '' } : null
      if (this.app && this.app.doc_path) {
        try {
          const resp = await fetch(this.app.doc_path)
          this.docText = resp.ok ? await resp.text() : ''
        } catch (e) { this.docText = '' }
      }
    } catch (e) {
      this.app = null
    }
    this.loading = false
  },
  methods: {
    goBack() { this.$router.push('/self-apps') },
    download(path) {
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
.app-detail-page {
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
.empty { text-align: center; color: #6b7a99; padding: 60px 0; font-size: 15px; }

.app-head { margin-bottom: 32px; }
.app-name {
  font-size: 34px; font-weight: 800; letter-spacing: 4px; color: #f1f5f9; margin: 0;
}
.app-desc { color: #7aa2d6; font-size: 15px; margin-top: 10px; }

.download-row { margin-top: 24px; }
.no-file { color: #64748b; font-size: 14px; }

.doc-section { margin-top: 32px; }
.doc-title { font-size: 16px; font-weight: 700; color: #e2e8f0; margin-bottom: 12px; letter-spacing: 1px; }
.doc-body {
  background: rgba(11, 16, 32, 0.6); border: 1px solid rgba(96, 165, 250, 0.18);
  border-radius: 12px; padding: 18px 20px; font-size: 13.5px; line-height: 1.8;
  color: #c7d6f0; white-space: pre-wrap; word-break: break-word;
  font-family: Consolas, 'Courier New', monospace; overflow: auto;
}

.statusbar {
  height: 34px; line-height: 34px; text-align: center;
  font-size: 12px; letter-spacing: 2px; color: #475569;
  border-top: 1px solid rgba(96, 165, 250, 0.12);
  background: rgba(11, 16, 32, 0.6);
}
</style>