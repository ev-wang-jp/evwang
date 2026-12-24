<template>
  <div>
    <div class="page-head">
      <div>
        <h2>点数监控</h2>
        <div class="sub">查看每位成员的点数余额与变动轨迹（1 元 = 100 点数）</div>
      </div>
      <div class="head-right">
        <el-input v-model="q" placeholder="搜索账号/姓名" style="width:220px" clearable @change="load">
          <template #prefix><el-icon><Search /></el-icon></template>
        </el-input>
        <el-button :loading="loading" @click="load">刷新</el-button>
      </div>
    </div>

    <div class="pm-layout">
      <!-- 左侧：成员点数列表 -->
      <div class="pm-user-list">
        <el-table :data="users" stripe v-loading="loading" height="calc(100vh - 220px)"
                  highlight-current-row @row-click="onSelect">
          <el-table-column label="成员" min-width="170">
            <template #default="{ row }">
              <div class="u-cell">
                <div class="u-ava">{{ initials(row.display_name || row.account) }}</div>
                <div>
                  <div class="u-name">{{ row.display_name || row.account }}</div>
                  <div class="u-sub">@{{ row.account }}</div>
                </div>
              </div>
            </template>
          </el-table-column>
          <el-table-column label="当前点数" width="110" align="right">
            <template #default="{ row }">
              <span class="pt-val" :class="{ low: (row.points||0) < 0 }">{{ row.points || 0 }}</span>
            </template>
          </el-table-column>
        </el-table>
      </div>

      <!-- 右侧：选中成员的详情 -->
      <div class="pm-detail" v-loading="chartLoading">
        <template v-if="cur">
          <div class="d-head">
            <div class="d-title">{{ cur.display_name || cur.account }}</div>
            <div class="d-sub">@{{ cur.account }} · 当前 {{ chartCurrent }} 点</div>
          </div>

          <div class="d-stats">
            <div class="s-item"><span class="s-lbl">累计变动</span><span class="s-val">{{ chartTotalDelta >= 0 ? '+' : '' }}{{ chartTotalDelta }}</span></div>
            <div class="s-item"><span class="s-lbl">变动次数</span><span class="s-val">{{ chartRecords.length }}</span></div>
            <div class="s-item"><span class="s-lbl">约合人民币</span><span class="s-val">¥{{ (chartCurrent / 100).toFixed(2) }}</span></div>
          </div>

          <div v-if="chartRecords.length" class="d-chart">
            <svg :viewBox="`0 0 ${chartW} ${chartH}`" class="chart-svg" preserveAspectRatio="none">
              <line v-for="g in gridYs" :key="'gy'+g.y" :x1="0" :x2="chartW" :y1="g.y" :y2="g.y" stroke="rgba(148,163,184,.15)" stroke-dasharray="3 4"/>
              <polyline :points="chartPoints.map(p => `${p.x},${p.y}`).join(' ')" fill="none" stroke="#38b6f8" stroke-width="2.5" stroke-linejoin="round" stroke-linecap="round"/>
              <circle v-for="(p,i) in chartPoints" :key="'c'+i" :cx="p.x" :cy="p.y" r="3.5" :fill="chartRecords[i].delta >= 0 ? '#22c55e' : '#f0415b'"/>
            </svg>
          </div>
          <div v-else class="d-empty">该成员暂无点数变动记录</div>

          <el-table :data="chartRecords" size="small" stripe max-height="280" class="d-table">
            <el-table-column label="时间" width="150">
              <template #default="{ row }">{{ fmtTime(row.created_at) }}</template>
            </el-table-column>
            <el-table-column label="变动" width="90">
              <template #default="{ row }">
                <span :style="{ color: row.delta >= 0 ? '#22c55e' : '#f0415b', fontWeight: 600 }">
                  {{ row.delta >= 0 ? '+' : '' }}{{ row.delta }}
                </span>
              </template>
            </el-table-column>
            <el-table-column label="变动后余额" width="110">
              <template #default="{ row }">{{ row.balance_after }}</template>
            </el-table-column>
            <el-table-column label="原因" min-width="140">
              <template #default="{ row }">{{ row.reason || '—' }}</template>
            </el-table-column>
          </el-table>
        </template>
        <div v-else class="d-placeholder">
          <el-icon :size="48"><DataAnalysis /></el-icon>
          <p>请从左侧选择一位成员查看点数变动</p>
        </div>
      </div>
    </div>
  </div>
</template>

<script>
import { ElMessage } from 'element-plus'
import { Search, DataAnalysis } from '@element-plus/icons-vue'
import { listUsers, pointsHistory } from '../api'

const pad = (x) => String(x).padStart(2, '0')

export default {
  name: 'PointsMonitor',
  components: { Search, DataAnalysis },
  data() {
    return {
      users: [], loading: false, q: '',
      cur: null, chartLoading: false, chartRecords: [], chartCurrent: 0
    }
  },
  mounted() { this.load() },
  methods: {
    initials(name) {
      if (!name) return '?'
      const s = String(name).trim()
      return s.length > 1 ? s.slice(0, 2).toUpperCase() : s.toUpperCase()
    },
    fmtTime(t) {
      if (!t) return '—'
      const s = String(t).replace('T', ' ').replace(/\.[\d]+Z?$/, '')
      return s.length >= 19 ? s.slice(0, 19) : (s || '—')
    },
    async load() {
      this.loading = true
      try {
        this.users = await listUsers(this.q)
      } catch (e) { /* 拦截器已提示 */ } finally { this.loading = false }
    },
    async onSelect(row) {
      this.cur = row
      this.chartLoading = true
      try {
        const d = await pointsHistory(row.account)
        console.log('pointsHistory response:', d)
        this.chartRecords = d.records || []
        this.chartCurrent = d.current_points || 0
      } catch (e) {
        console.error('pointsHistory failed:', e?.response?.data || e)
      } finally { this.chartLoading = false }
    }
  },
  computed: {
    chartW() { return 600 },
    chartH() { return 200 },
    chartPoints() {
      const recs = this.chartRecords
      if (!recs.length) return []
      const balances = recs.map(r => Number(r.balance_after) || 0)
      const min = Math.min(...balances, 0)
      const max = Math.max(...balances, 1)
      const range = (max - min) || 1
      const padV = 20
      const n = recs.length
      return recs.map((r, i) => {
        const bal = Number(r.balance_after) || 0
        const x = n === 1 ? this.chartW / 2 : (i / (n - 1)) * (this.chartW - padV * 2) + padV
        const y = this.chartH - padV - ((bal - min) / range) * (this.chartH - padV * 2)
        return { x: Math.round(x), y: Math.round(y) }
      })
    },
    gridYs() {
      const padV = 20
      const lines = []
      for (let i = 0; i <= 4; i++) {
        lines.push({ y: Math.round(this.chartH - padV - (i / 4) * (this.chartH - padV * 2)) })
      }
      return lines
    },
    chartTotalDelta() {
      return this.chartRecords.reduce((s, r) => s + (Number(r.delta) || 0), 0)
    }
  }
}
</script>

<style scoped>
.page-head { display: flex; align-items: center; justify-content: space-between; margin-bottom: 18px; flex-wrap: wrap; gap: 12px; }
.page-head h2 { margin: 0 0 4px; }
.page-head .sub { color: var(--tech-muted); font-size: 13px; }
.head-right { display: flex; gap: 10px; align-items: center; }

.pm-layout { display: flex; gap: 16px; }
.pm-user-list { width: 380px; flex: none; }
.pm-detail { flex: 1; min-width: 0; }

.u-cell { display: flex; align-items: center; gap: 10px; }
.u-ava {
  width: 30px; height: 30px; border-radius: 8px; flex: none;
  display: flex; align-items: center; justify-content: center;
  color: #fff; font-weight: 600; font-size: 12px;
  background: linear-gradient(135deg,#38b6f8,#6f7cf3);
}
.u-name { font-weight: 600; line-height: 1.3; }
.u-sub { color: var(--tech-muted); font-size: 12px; }
.pt-val { font-weight: 700; font-family: 'SFMono-Regular',Consolas,monospace; color: #38b6f8; }
.pt-val.low { color: #f0415b; }

.d-head { margin-bottom: 14px; }
.d-title { font-size: 18px; font-weight: 700; }
.d-sub { color: var(--tech-muted); font-size: 13px; margin-top: 2px; }

.d-stats { display: flex; gap: 12px; margin-bottom: 16px; }
.s-item {
  flex: 1; padding: 10px 14px; border-radius: 10px;
  background: rgba(56,182,248,.06); border: 1px solid rgba(56,182,248,.15);
  display: flex; flex-direction: column; gap: 2px;
}
.s-lbl { font-size: 11px; color: var(--tech-muted); }
.s-val { font-size: 18px; font-weight: 700; color: #38b6f8; }

.d-chart { margin-bottom: 12px; }
.chart-svg { width: 100%; height: 180px; background: rgba(15,23,42,.3); border-radius: 10px; border: 1px solid rgba(148,163,184,.1); }
.d-empty { padding: 30px 0; text-align: center; color: var(--tech-muted); }
.d-table { margin-top: 8px; }

.d-placeholder {
  display: flex; flex-direction: column; align-items: center; justify-content: center;
  height: 400px; color: var(--tech-muted); gap: 12px;
}
</style>