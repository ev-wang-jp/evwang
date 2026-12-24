<template>
  <div class="chess-page">
    <div class="chess-header">
      <h2>五子棋 · 人机对弈</h2>
      <p class="subtitle">你执黑先行，AI 执白。率先连成五子者胜。</p>
      <div class="status-bar" v-if="sessionId">
        <span v-if="winner === 0" class="status playing">对局进行中 · 第 {{ moveCount }} 手</span>
        <span v-else-if="winner === 1" class="status win">🎉 你赢了！</span>
        <span v-else-if="winner === 2" class="status lose">😅 AI 获胜</span>
        <span v-else class="status draw">平局</span>
      </div>
    </div>

    <div class="chess-container" v-if="!sessionId">
      <button class="new-game-btn" @click="newGame">开始新对局</button>
    </div>

    <div class="chess-container" v-else>
      <div class="board-wrapper">
        <svg
          class="board"
          viewBox="0 0 600 600"
          @click="onBoardClick"
          ref="boardSvg"
        >
          <!-- 棋盘网格 -->
          <g v-for="i in 15" :key="'h'+i">
            <line :x1="20" :y1="20+(i-1)*40" :x2="580" :y2="20+(i-1)*40" stroke="#8b7355" stroke-width="1"/>
          </g>
          <g v-for="i in 15" :key="'v'+i">
            <line :x1="20+(i-1)*40" :y1="20" :x2="20+(i-1)*40" :y2="580" stroke="#8b7355" stroke-width="1"/>
          </g>

          <!-- 棋子 -->
          <g v-for="(row, r) in board" :key="'row'+r">
            <circle
              v-for="(cell, c) in row"
              v-if="cell !== 0"
              :key="'piece'+r+'-'+c"
              :cx="20+c*40"
              :cy="20+r*40"
              :r="16"
              :fill="cell === 1 ? '#1a1a1a' : '#f5f5f5'"
              :stroke="cell === 1 ? '#333' : '#ccc'"
              stroke-width="1"
            />
          </g>
        </svg>
      </div>

      <div class="side-panel">
        <div class="panel-card">
          <h3>对局信息</h3>
          <p>总局数：{{ moveCount }}</p>
          <p>你的棋子：⚫ 黑棋</p>
          <p>AI 棋子：⚪ 白棋</p>
        </div>
        <button class="new-game-btn small" @click="newGame">重新开始</button>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, onMounted } from 'vue'
import { ElMessage } from 'element-plus'
import { api } from '../api'

const sessionId = ref('')
const board = ref(Array(15).fill(null).map(() => Array(15).fill(0)))
const winner = ref(0)
const moveCount = ref(0)
const boardSvg = ref(null)

async function newGame() {
  try {
    const res = await api.post('/chess/new')
    sessionId.value = res.session_id
    board.value = Array(15).fill(null).map(() => Array(15).fill(0))
    winner.value = 0
    moveCount.value = 0
    ElMessage.success(res.message || '新对局已开始')
  } catch (e) {
    ElMessage.error('创建对局失败')
  }
}

function onBoardClick(e) {
  if (winner.value !== 0) return
  if (!boardSvg.value) return

  const rect = boardSvg.value.getBoundingClientRect()
  const scaleX = 600 / rect.width
  const scaleY = 600 / rect.height
  const x = (e.clientX - rect.left) * scaleX
  const y = (e.clientY - rect.top) * scaleY

  const col = Math.round((x - 20) / 40)
  const row = Math.round((y - 20) / 40)

  if (row < 0 || row >= 15 || col < 0 || col >= 15) return
  if (board.value[row][col] !== 0) {
    ElMessage.warning('该位置已被占用')
    return
  }

  makeMove(row, col)
}

async function makeMove(row, col) {
  try {
    const res = await api.post('/chess/move', {
      session_id: sessionId.value,
      row, col
    })
    board.value = res.board
    winner.value = res.winner
    moveCount.value = res.move_count
  } catch (e) {
    ElMessage.error('落子失败')
  }
}

onMounted(() => {
  // 自动创建新对局
  newGame()
})
</script>

<style scoped>
.chess-page {
  max-width: 900px;
  margin: 0 auto;
  padding: 24px;
}

.chess-header {
  text-align: center;
  margin-bottom: 24px;
}

.chess-header h2 {
  margin: 0 0 8px;
  color: #1a1a2e;
}

.subtitle {
  color: #8a8a96;
  margin: 0 0 16px;
}

.status-bar {
  display: flex;
  justify-content: center;
  gap: 12px;
}

.status {
  padding: 6px 16px;
  border-radius: 20px;
  font-size: 14px;
  font-weight: 500;
}

.status.playing { background: #e6f7ff; color: #1890ff; }
.status.win { background: #f6ffed; color: #52c41a; }
.status.lose { background: #fff2f0; color: #ff4d4f; }
.status.draw { background: #fafafa; color: #8a8a96; }

.chess-container {
  display: flex;
  gap: 32px;
  justify-content: center;
  align-items: flex-start;
}

.board-wrapper {
  background: #deb887;
  padding: 16px;
  border-radius: 8px;
  box-shadow: 0 4px 12px rgba(0,0,0,0.15);
}

.board {
  width: 560px;
  height: 560px;
  cursor: pointer;
}

.side-panel {
  width: 200px;
  display: flex;
  flex-direction: column;
  gap: 16px;
}

.panel-card {
  background: #fff;
  border-radius: 8px;
  padding: 16px;
  box-shadow: 0 2px 8px rgba(0,0,0,0.08);
}

.panel-card h3 {
  margin: 0 0 12px;
  font-size: 14px;
  color: #1a1a2e;
}

.panel-card p {
  margin: 8px 0;
  font-size: 13px;
  color: #555;
}

.new-game-btn {
  padding: 12px 32px;
  background: linear-gradient(135deg, #667eea, #764ba2);
  color: white;
  border: none;
  border-radius: 8px;
  font-size: 15px;
  cursor: pointer;
  transition: transform 0.2s;
}

.new-game-btn:hover {
  transform: translateY(-2px);
}

.new-game-btn.small {
  padding: 8px 16px;
  font-size: 13px;
}
</style>