<template>
  <div>
    <div class="title-row">
      <h2>系统监控</h2>
    </div>
    <el-alert v-if="unsupported" type="warning" :closable="false" style="margin-bottom:12px"
      title="当前平台暂不支持实时采集（需 Linux 部署）。" />

    <div class="grid">
      <!-- CPU -->
      <div class="card">
        <div class="spark-title"><el-icon><Cpu /></el-icon> CPU</div>
        <div class="spark-wrap">
          <sparkline :data="cpuHistory" :max="100" :color="barColor(cpuPercent)"
            :avg="cpuPercent" unit="%" />
        </div>
        <div class="spark-meta">{{ stats.cpu_usage ?? '--' }}% · {{ stats.cpu_cores ?? '--' }} 核</div>
      </div>

      <!-- 内存 -->
      <div class="card">
        <div class="spark-title"><el-icon><Coin /></el-icon> 内存</div>
        <div class="spark-wrap">
          <sparkline :data="memHistory" :max="100" :color="barColor(memPercent)"
            :avg="memPercent" unit="%" />
        </div>
        <div class="spark-meta">{{ stats.mem_usage ?? '--' }}%<br />{{ toGB(stats.mem_used) }}/{{ toGB(stats.mem_total) }}</div>
      </div>

      <!-- 磁盘 -->
      <div class="card">
        <div class="spark-title"><el-icon><UploadFilled /></el-icon> 磁盘</div>
        <div class="spark-wrap">
          <sparkline :data="diskHistory" :max="100" :color="barColor(diskPercent)"
            :avg="diskPercent" unit="%" />
        </div>
        <div class="spark-meta">{{ stats.disk_usage ?? '--' }}%<br />{{ toGB(stats.disk_used) }}/{{ toGB(stats.disk_total) }}</div>
      </div>

      <!-- 负载 -->
      <div class="card">
        <div class="spark-title"><el-icon><Odometer /></el-icon> 系统负载</div>
        <div class="spark-wrap">
          <sparkline :data="loadHistory" :max="loadMax()" :color="loadPercent() >= 100 ? '#fb923c' : '#22d3ee'"
            :avg="loadPercent()" unit="%" />
        </div>
        <div class="spark-meta">{{ loadText }}<br />{{ stats.hostname || '--' }}</div>
      </div>
    </div>
  </div>
</template>

<script>
import { sysStats } from '../api'
import { h } from 'vue'
import { Cpu, Coin, UploadFilled, Odometer } from '@element-plus/icons-vue'

// 轻量 SVG 折线图组件：展示短时间趋势，无数据时显示空骨架
const Sparkline = {
  name: 'Sparkline',
  props: {
    data: { type: Array, default: () => [] },
    max: { type: Number, default: 100 },
    color: { type: String, default: '#22d3ee' },
    avg: { type: [Number, String], default: 0 },
    unit: { type: String, default: '' },
    height: { type: Number, default: 90 }
  },
  setup(props) {
    const points = () => {
      if (!Array.isArray(props.data)) return ''
      const data = props.data
      if (data.length < 2) return ''
      const hgt = Number(props.height)
      const cell = 240 / (data.length - 1)
      const peak = Math.max(Number(props.max) || 1, 1e-6)
      return data.map((v, i) => {
        const x = (i * cell).toFixed(1)
        const y = (hgt - Math.min(Math.max(Number(v) || 0, 0), peak) / peak * hgt).toFixed(1)
        return `${x},${y}`
      }).join(' ')
    }
    const areaFrom = () => {
      if (!Array.isArray(props.data) || props.data.length < 2) return ''
      const hgt = Number(props.height)
      const cell = 240 / (props.data.length - 1)
      const peak = Math.max(Number(props.max) || 1, 1e-6)
      let pts = '0,' + hgt + ' '
      pts += props.data.map((v, i) => {
        const x = (i * cell).toFixed(1)
        const y = (hgt - Math.min(Math.max(Number(v) || 0, 0), peak) / peak * hgt).toFixed(1)
        return `${x},${y}`
      }).join(' ')
      pts += ' 240,' + hgt
      return pts
    }
    return () => h('svg', {
      width: '100%', height: props.height,
      viewBox: `0 0 240 ${props.height}`,
      preserveAspectRatio: 'none', style: 'display:block'
    }, [
      // 底部参考线
      h('line', { x1: 0, y1: props.height, x2: 240, y2: props.height,
        stroke: 'rgba(255,255,255,.08)', 'stroke-width': 1 }),
      // 渐变面积
      h('polygon', { points: areaFrom(), fill: props.color, opacity: 0.12 }),
      // 折线
      h('polyline', { points: points(), fill: 'none', stroke: props.color,
        'stroke-width': 2, 'stroke-linecap': 'round', 'stroke-linejoin': 'round' })
    ])
  }
}

export default {
  name: 'SysMonitor',
  components: { sparkline: Sparkline },
  data() {
    return {
      stats: {}, loading: false,
      unsupported: false,
      cpuHistory: [], memHistory: [], diskHistory: [], loadHistory: []
    }
  },
  computed: {
    cpuPercent() { return Number(this.stats.cpu_usage) || 0 },
    memPercent() { return Number(this.stats.mem_usage) || 0 },
    diskPercent() { return Number(this.stats.disk_usage) || 0 },
    loadText() {
      const l = this.stats.loadavg ? this.stats.loadavg.trim() : '--'
      return l
    },
    loadWarn() {
      const first = parseFloat(this.loadText)
      const cores = this.stats.cpu_cores || 1
      return first >= cores
    }
  },
  mounted() { this.timer = setInterval(() => this.load(), 2000); this.load() },
  beforeUnmount() { if (this.timer) clearInterval(this.timer) },
  methods: {
    async load() {
      this.loading = true
      try {
        const d = await sysStats()
        if (d && d.platform === 'unsupported') {
          this.unsupported = true
          this.stats = {}
          return
        }
        this.stats = d || {}
        this.pushHistory()
      } catch (e) {
        // 后端无数据/异常时不中断，保留空历史，折线显示为空骨架
        this.stats = this.stats || {}
      } finally {
        this.loading = false
      }
    },
    pushHistory() {
      const cap = 60
      const push = (arr, v) => { arr.push(Number(v) || 0); if (arr.length > cap) arr.shift() }
      push(this.cpuHistory, this.stats.cpu_usage)
      push(this.memHistory, this.stats.mem_usage)
      push(this.diskHistory, this.stats.disk_usage)
      const firstLoad = parseFloat(this.stats.loadavg) || 0
      push(this.loadHistory, firstLoad)
    },
    loadMax() {
      let m = 1
      for (const v of this.loadHistory) if (v > m) m = v
      return m
    },
    loadPercent() {
      const first = parseFloat(this.loadText) || 0
      const cores = this.stats.cpu_cores || 1
      return cores ? first / cores * 100 : 0
    },
    toGB(bytes) {
      if (!bytes || bytes <= 0) return '0'
      return (bytes / 1024 / 1024 / 1024).toFixed(2)
    },
    progressColor(p) {
      if (p >= 90) return '#f43f5e'
      if (p >= 70) return '#f59e0b'
      return '#22d3ee'
    },
    barColor(p) {
      if (p >= 90) return '#f43f5e'
      if (p >= 70) return '#f59e0b'
      return '#22d3ee'
    }
  }
}
</script>

<style scoped>
.title-row {
  display: flex; align-items: center; justify-content: space-between;
  margin-bottom: 16px;
}
.grid {
  display: flex;
  flex-direction: column;
  gap: 14px;
}
.card {
  background: rgba(17,26,44,.7);
  border: 1px solid var(--tech-border);
  border-radius: 12px;
  padding: 14px 18px;
  display: flex; align-items: center; gap: 20px;
}
.spark-wrap { flex: 1; min-width: 0; }
.spark-title {
  display: flex; align-items: center; gap: 8px;
  color: var(--tech-muted); font-size: 13px; letter-spacing: 1px;
  min-width: 96px; flex-shrink: 0;
}
.spark-meta { color: var(--tech-muted); font-size: 12px; flex-shrink: 0; text-align: right; }
.card-head {
  display: flex; align-items: center; gap: 6px;
  color: var(--tech-muted); font-size: 13px; letter-spacing: 1px;
  margin-bottom: 10px;
}
.sub {
  color: var(--tech-muted); font-size: 12px; margin-top: 8px;
}
</style>