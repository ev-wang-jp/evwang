<template>
  <div class="meal-page">
    <header class="topbar">
      <div class="brand" @click="goHome">
        <span class="logo">🍜 吃了么</span>
      </div>
      <el-button class="back-btn" text @click="goBack">← 返回第三方服务</el-button>
    </header>

    <main class="content">
      <div class="hero">
        <h1 class="page-title">今天吃什么？🍽️</h1>
        <p class="subtitle">拍脑袋选菜，点一下帮大家避雷～</p>
        <div class="hero-btns">
          <el-button type="primary" class="upload-btn" @click="openUpload">🧁 上传菜品</el-button>
          <el-button class="review-btn" @click="dictVisible = true">
            🥕 食材库<span v-if="ingredients.length" class="pending-badge">{{ ingredients.length }}</span>
          </el-button>
          <el-button class="review-btn" @click="dictVisible = true; dictTab = 'seasoning'">
            🧂 调料库<span v-if="seasonings.length" class="pending-badge">{{ seasonings.length }}</span>
          </el-button>
          <el-button v-if="canReview" class="review-btn" @click="openReview">
            📋 待审核<span v-if="pending.length" class="pending-badge">{{ pending.length }}</span>
          </el-button>
        </div>
      </div>

      <div class="tabs">
        <span
          v-for="c in allCategories"
          :key="c"
          class="tab"
          :class="{ active: activeCategory === c }"
          @click="activeCategory = c"
        >{{ c }}</span>
      </div>

      <div class="toolbar">
        <div class="sort-group">
          <span class="sort-label">排序</span>
          <span class="chip" :class="{ on: sortMode === 'clicks' }" @click="sortMode = 'clicks'">🔥 热度</span>
          <span class="chip" :class="{ on: sortMode === 'latest' }" @click="sortMode = 'latest'">✨ 最新</span>
        </div>
        <span class="chip mine" :class="{ on: onlyMine }" @click="onlyMine = !onlyMine">💖 只看我上传的</span>
      </div>

      <div class="layout">
        <section class="dish-area">
          <div v-if="loading" class="empty">加载中…</div>
          <div v-else-if="!filteredDishes.length" class="empty">这个分类还没有菜品，快来上传第一个吧 🌸</div>
          <div v-else class="dish-grid">
            <div
              v-for="d in filteredDishes"
              :key="d.id"
              class="dish-card"
              @click="onDishClick(d)"
            >
              <div v-if="d.image" class="dish-img-wrap">
                <img :src="dishImageUrl(d)" :alt="d.name" class="dish-img" />
              </div>
              <div class="dish-head">
                <span class="dish-name">{{ d.name }}</span>
                <span class="dish-tag">{{ d.category }}</span>
              </div>
              <div v-if="d.ingredients" class="dish-ing">🧺 食材：{{ d.ingredients }}</div>
              <div v-if="d.seasonings" class="dish-ing">🧂 调料：{{ d.seasonings }}</div>
              <div v-if="stepsOf(d).length" class="dish-method">
                <div class="method-title">👩‍🍳 做法</div>
                <ol class="method-list">
                  <li v-for="(s, i) in stepsOf(d)" :key="i">{{ s }}</li>
                </ol>
              </div>
              <div class="dish-foot">
                <span class="dish-clicks">🔥 {{ d.clicks }}</span>
                <span class="dish-uploader">by {{ d.uploader || '匿名' }}</span>
              </div>
            </div>
          </div>
        </section>

        <aside class="rank-area">
          <h2 class="rank-title">🏆 人气排行</h2>
          <div v-if="!ranking.length" class="empty small">暂无数据</div>
          <ol class="rank-list">
            <li v-for="(d, i) in ranking" :key="d.id" class="rank-item">
              <span class="rank-no" :class="'no-' + (i + 1)">{{ i + 1 }}</span>
              <span class="rank-name">{{ d.name }}</span>
              <span class="rank-clicks">{{ d.clicks }}</span>
            </li>
          </ol>
        </aside>
      </div>
    </main>

    <footer class="statusbar">🍜 吃了么 · 好好吃饭</footer>

    <el-dialog v-model="uploadVisible" title="上传菜品" width="520px" class="meal-dialog">
      <el-form :model="form" label-position="top">
        <el-form-item label="菜名" required>
          <el-input v-model="form.name" placeholder="例如：番茄炒蛋" maxlength="40" />
        </el-form-item>
        <el-form-item label="分类" required>
          <el-select v-model="form.category" placeholder="选择分类" style="width: 100%">
            <el-option v-for="c in categories" :key="c" :label="c" :value="c" />
          </el-select>
        </el-form-item>
        <el-form-item label="主要食材">
          <el-input v-model="form.ingredients" placeholder="例如：番茄、鸡蛋、葱" maxlength="200" />
        </el-form-item>
        <el-form-item label="调料/腌料">
          <el-input v-model="form.seasonings" placeholder="例如：盐、糖、生抽" maxlength="200" />
        </el-form-item>
        <el-form-item label="做法">
          <div class="step-list">
            <div v-for="(s, i) in form.steps" :key="i" class="step-row">
              <span class="step-no">{{ i + 1 }}</span>
              <el-input v-model="form.steps[i]" :placeholder="`第 ${i + 1} 步`" maxlength="100" />
              <el-button
                v-if="form.steps.length > 1"
                link
                type="danger"
                class="step-del"
                @click="removeStep(i)"
              >删除</el-button>
            </div>
            <el-button link type="primary" @click="addStep">+ 添加步骤</el-button>
          </div>
        </el-form-item>
      </el-form>
      <template #footer>
        <el-button @click="uploadVisible = false">取消</el-button>
        <el-button type="primary" :loading="submitting" @click="submit">提交</el-button>
      </template>
    </el-dialog>

    <el-dialog v-model="detailVisible" width="640px" class="meal-dialog" :show-close="true">
      <div v-if="detailDish" class="detail-wrap">
        <div v-if="detailDish.image" class="detail-img-wrap">
          <img :src="dishImageUrl(detailDish)" :alt="detailDish.name" class="detail-img" />
        </div>
        <div class="detail-head">
          <span class="detail-name">{{ detailDish.name }}</span>
          <span class="dish-tag">{{ detailDish.category }}</span>
        </div>
        <div class="detail-meta">
          <span>🔥 {{ detailDish.clicks }}</span>
          <span>by {{ detailDish.uploader || '匿名' }}</span>
        </div>
        <div v-if="detailDish.ingredients" class="detail-row">
          <span class="detail-label">🧺 食材</span>
          <span>{{ detailDish.ingredients }}</span>
        </div>
        <div v-if="detailDish.seasonings" class="detail-row">
          <span class="detail-label">🧂 调料</span>
          <span>{{ detailDish.seasonings }}</span>
        </div>
        <div v-if="stepsOf(detailDish).length" class="detail-row">
          <span class="detail-label">👩‍🍳 做法</span>
          <ol class="method-list">
            <li v-for="(s, i) in stepsOf(detailDish)" :key="i">{{ s }}</li>
          </ol>
        </div>
      </div>
    </el-dialog>

    <el-dialog v-model="reviewVisible" title="菜品审核" width="620px" class="meal-dialog">
      <div v-if="!pending.length" class="empty small">暂无待审核的菜品 🎉</div>
      <div v-else class="review-list">
        <div v-for="d in pending" :key="d.id" class="review-item">
          <div class="review-info">
            <div class="review-name">{{ d.name }} <span class="dish-tag">{{ d.category }}</span></div>
            <div class="review-meta">by {{ d.uploader || '匿名' }} · {{ d.created_at || '' }}</div>
            <div v-if="d.ingredients" class="dish-ing">🧺 食材：{{ d.ingredients }}</div>
            <div v-if="d.seasonings" class="dish-ing">🧂 调料：{{ d.seasonings }}</div>
            <div v-if="stepsOf(d).length" class="dish-method">
              <ol class="method-list">
                <li v-for="(s, i) in stepsOf(d)" :key="i">{{ s }}</li>
              </ol>
            </div>
          </div>
          <div class="review-actions">
            <el-button type="success" size="small"
              :loading="d._op === 'approve'" @click="review(d, 'approve')">通过</el-button>
            <el-button type="danger" size="small"
              :loading="d._op === 'reject'" @click="review(d, 'reject')">驳回</el-button>
          </div>
        </div>
      </div>
    </el-dialog>

    <el-dialog v-model="dictVisible" title="食材 & 调料库" width="720px" class="meal-dialog">
      <div class="dict-tabs">
        <span class="dict-tab" :class="{ active: dictTab === 'ingredient' }" @click="dictTab = 'ingredient'">🥕 食材 ({{ ingredients.length }})</span>
        <span class="dict-tab" :class="{ active: dictTab === 'seasoning' }" @click="dictTab = 'seasoning'">🧂 调料 ({{ seasonings.length }})</span>
      </div>
      <div v-if="dictTab === 'ingredient'" class="dict-grid">
        <div v-for="item in ingredients" :key="'i-' + item.id" class="dict-item">
          <div v-if="item.image" class="dict-img-wrap">
            <img :src="mealIngUrl(item.image)" class="dict-img" />
          </div>
          <span class="dict-name">{{ item.name }}</span>
        </div>
        <div v-if="!ingredients.length" class="empty small">暂无食材数据</div>
      </div>
      <div v-else class="dict-grid">
        <div v-for="item in seasonings" :key="'s-' + item.id" class="dict-item">
          <div v-if="item.image" class="dict-img-wrap">
            <img :src="mealSeaUrl(item.image)" class="dict-img" />
          </div>
          <span class="dict-name">{{ item.name }}</span>
        </div>
        <div v-if="!seasonings.length" class="empty small">暂无调料数据</div>
      </div>
    </el-dialog>
  </div>
</template>

<script>
import { ElMessage } from 'element-plus'
import {
  mealListDishes, mealAddDish, mealClickDish, mealListPendingDishes, mealReviewDish,
  mealListIngredients, mealListSeasonings
} from '../api'
import { useAuthStore } from '../store/auth'

const MEAL_STATIC = import.meta.env.VITE_MEAL_STATIC || '/meal-static'

export default {
  name: 'Meal',
  data() {
    return {
      loading: true,
      dishes: [],
      pending: [],
      ingredients: [],
      seasonings: [],
      categories: ['川菜', '粤菜', '湘菜', '鲁菜', '东北菜', '家常菜', '西餐', '小吃'],
      activeCategory: '全部',
      sortMode: 'clicks',
      onlyMine: false,
      uploadVisible: false,
      reviewVisible: false,
      detailVisible: false,
      detailDish: null,
      dictVisible: false,
      dictTab: 'ingredient',
      submitting: false,
      form: { name: '', category: '', ingredients: '', seasonings: '', steps: [''] }
    }
  },
  computed: {
    allCategories() {
      return ['全部', ...this.categories]
    },
    myUid() {
      const auth = useAuthStore()
      return auth.user ? auth.user.uid : null
    },
    level() {
      const auth = useAuthStore()
      return (auth.user && auth.user.main_level) || 0
    },
    canReview() {
      return this.level >= 4
    },
    filteredDishes() {
      let list = this.dishes.slice()
      if (this.activeCategory !== '全部') {
        list = list.filter((d) => d.category === this.activeCategory)
      }
      if (this.onlyMine && this.myUid != null) {
        list = list.filter((d) => Number(d.uploader_id) === Number(this.myUid))
      }
      if (this.sortMode === 'clicks') {
        list.sort((a, b) => b.clicks - a.clicks)
      } else {
        list.sort((a, b) => Number(b.id) - Number(a.id))
      }
      return list
    },
    ranking() {
      return this.dishes
        .slice()
        .sort((a, b) => b.clicks - a.clicks)
        .slice(0, 5)
    }
  },
  async created() {
    await this.load()
    if (this.canReview) await this.loadPending()
    this.loadDicts()
  },
  methods: {
    dishImageUrl(d) {
      if (!d || !d.image) return ''
      return `${MEAL_STATIC}/dishes/${encodeURIComponent(d.image)}`
    },
    mealIngUrl(name) {
      return `${MEAL_STATIC}/ingredients/${encodeURIComponent(name)}`
    },
    mealSeaUrl(name) {
      return `${MEAL_STATIC}/seasonings/${encodeURIComponent(name)}`
    },
    async load() {
      this.loading = true
      try {
        const data = await mealListDishes()
        this.dishes = (data && data.dishes) || []
      } catch (e) {
        this.dishes = []
      }
      this.loading = false
    },
    async loadDicts() {
      try { this.ingredients = await mealListIngredients() || [] } catch (e) {}
      try { this.seasonings = await mealListSeasonings() || [] } catch (e) {}
    },
    async loadPending() {
      try {
        const data = await mealListPendingDishes()
        this.pending = (data && data.dishes) || []
      } catch (e) { this.pending = [] }
    },
    openReview() {
      this.reviewVisible = true
      this.loadPending()
    },
    async review(d, action) {
      d._op = action
      try {
        await mealReviewDish(d.id, action)
        ElMessage.success(action === 'approve' ? '已通过' : '已驳回')
        this.pending = this.pending.filter((x) => Number(x.id) !== Number(d.id))
        await this.load()
      } catch (e) {} finally { d._op = '' }
    },
    goHome() { this.$router.push('/') },
    goBack() { this.$router.push('/third-party') },
    openUpload() {
      this.form = { name: '', category: '', ingredients: '', seasonings: '', steps: [''] }
      this.uploadVisible = true
    },
    addStep() { this.form.steps.push('') },
    removeStep(i) { this.form.steps.splice(i, 1) },
    stepsOf(d) {
      const m = (d && d.method) || ''
      if (!m) return []
      const lines = m.split('\n').map((s) => s.trim()).filter(Boolean)
      if (lines.length > 1) return lines
      const circled = m.split(/[①-⑩]/).map((s) => s.trim()).filter(Boolean)
      return circled.length > 1 ? circled : lines
    },
    async onDishClick(d) {
      this.detailDish = d
      this.detailVisible = true
      try {
        const r = await mealClickDish(d.id)
        if (r && r.dish) {
          const idx = this.dishes.findIndex((x) => Number(x.id) === Number(d.id))
          if (idx >= 0) {
            this.dishes[idx] = { ...this.dishes[idx], clicks: r.dish.clicks }
            if (this.detailDish && Number(this.detailDish.id) === Number(d.id)) {
              this.detailDish = { ...this.detailDish, clicks: r.dish.clicks }
            }
          }
        }
      } catch (e) {}
    },
    async submit() {
      if (!this.form.name.trim()) { ElMessage.warning('请填写菜名'); return }
      if (!this.form.category) { ElMessage.warning('请选择分类'); return }
      const steps = (this.form.steps || []).map((s) => (s || '').trim()).filter(Boolean)
      this.submitting = true
      try {
        await mealAddDish({
          name: this.form.name.trim(),
          category: this.form.category,
          ingredients: this.form.ingredients.trim(),
          seasonings: this.form.seasonings.trim(),
          method: steps.join('\n')
        })
        ElMessage.success(this.level >= 4 ? '上传成功，已直接上架 🎉' : '上传成功，等待审核 ⏳')
        this.uploadVisible = false
        await this.load()
      } catch (e) {
      } finally {
        this.submitting = false
      }
    }
  }
}
</script>

<style scoped>
.meal-page {
  min-height: 100vh;
  background: linear-gradient(180deg, #fff6f8 0%, #ffeef3 45%, #ffe9f0 100%);
  color: #5b4a52;
  font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', 'PingFang SC', 'Microsoft YaHei', sans-serif;
  display: flex; flex-direction: column;
}
.topbar {
  display: flex; align-items: center; justify-content: space-between;
  padding: 0 28px; height: 64px;
  background: rgba(255, 255, 255, 0.85);
  border-bottom: 1px solid #ffe0e8;
  position: sticky; top: 0; z-index: 10; backdrop-filter: blur(10px);
}
.brand { display: flex; align-items: center; cursor: pointer; }
.logo {
  font-size: 22px; font-weight: 800; letter-spacing: 2px;
  background: linear-gradient(90deg, #ff5c8a, #ff9a56);
  -webkit-background-clip: text; background-clip: text;
  -webkit-text-fill-color: transparent;
}
.back-btn { color: #ff7ea3 !important; letter-spacing: 1px; }
.back-btn:hover { color: #ff5c8a !important; }

.content { flex: 1; padding: 32px 28px 64px; max-width: 1080px; width: 100%; margin: 0 auto; box-sizing: border-box; }
.hero { text-align: center; margin-bottom: 26px; }
.page-title {
  font-size: 32px; letter-spacing: 2px; margin: 0; color: #ff5c8a; font-weight: 800;
}
.subtitle { color: #d394a3; font-size: 14px; margin: 8px 0 18px; }
.upload-btn {
  letter-spacing: 1px;
  background: linear-gradient(135deg, #ff6b9d, #ff9a56) !important;
  border: none !important;
  box-shadow: 0 6px 20px rgba(255, 107, 157, 0.35) !important;
  border-radius: 999px;
  padding: 0 26px;
  height: 40px;
}
.hero-btns { display: flex; justify-content: center; gap: 12px; flex-wrap: wrap; }
.review-btn {
  letter-spacing: 1px; border-radius: 999px; padding: 0 22px; height: 40px;
  color: #ff6b9d; background: #ffffff; border: 1px solid #ffb1c8;
}
.review-btn:hover {
  color: #ffffff; border-color: transparent;
  background: linear-gradient(135deg, #ff6b9d, #ff9a56);
}
.pending-badge {
  display: inline-block; min-width: 18px; height: 18px; line-height: 18px;
  border-radius: 999px; background: #ff5c8a; color: #ffffff; font-size: 11px;
  padding: 0 5px; margin-left: 6px; vertical-align: middle;
}
.review-list { max-height: 60vh; overflow-y: auto; }
.review-item {
  display: flex; gap: 14px; padding: 14px; border: 1px solid #ffe0e8;
  border-radius: 16px; margin-bottom: 12px; background: #ffffff;
}
.review-info { flex: 1; min-width: 0; }
.review-name { font-size: 16px; font-weight: 700; color: #5b4a52; display: flex; align-items: center; gap: 8px; }
.review-meta { color: #c99aa7; font-size: 12px; margin-top: 4px; }
.review-actions { display: flex; flex-direction: column; gap: 8px; justify-content: center; }

.tabs { display: flex; flex-wrap: wrap; gap: 10px; justify-content: center; margin-bottom: 18px; }
.tab {
  padding: 7px 16px; border-radius: 999px; cursor: pointer; font-size: 13px;
  color: #b07a8c; background: #ffffff;
  border: 1px solid #ffd9e3;
  transition: all .2s;
  box-shadow: 0 2px 8px rgba(255, 107, 157, 0.06);
}
.tab:hover { color: #ff5c8a; border-color: #ffb1c8; }
.tab.active {
  color: #fff; background: linear-gradient(135deg, #ff6b9d, #ff9a56);
  font-weight: 700; border-color: transparent;
  box-shadow: 0 4px 14px rgba(255, 107, 157, 0.4);
}

.toolbar { display: flex; align-items: center; justify-content: space-between; margin-bottom: 20px; flex-wrap: wrap; gap: 10px; }
.sort-group { display: flex; align-items: center; gap: 8px; }
.sort-label { color: #d394a3; font-size: 13px; }
.chip {
  padding: 6px 14px; border-radius: 999px; cursor: pointer; font-size: 13px;
  color: #b07a8c; background: #ffffff;
  border: 1px solid #ffd9e3; transition: all .2s;
  box-shadow: 0 2px 8px rgba(255, 107, 157, 0.06);
}
.chip:hover { color: #ff5c8a; }
.chip.on {
  color: #ff5c8a; border-color: #ff9aaf; background: #fff0f4;
}

.layout { display: grid; grid-template-columns: 1fr 260px; gap: 20px; align-items: start; }
@media (max-width: 860px) { .layout { grid-template-columns: 1fr; } }

.empty { text-align: center; color: #c99aa7; padding: 60px 0; font-size: 15px; }
.empty.small { padding: 24px 0; font-size: 13px; }

.dish-grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(240px, 1fr)); gap: 16px; }
.dish-card {
  background: #ffffff;
  border: 1px solid #ffe0e8; border-radius: 20px;
  padding: 18px; cursor: pointer;
  box-shadow: 0 4px 16px rgba(255, 107, 157, 0.08);
  transition: transform .2s, border-color .2s, box-shadow .2s;
  overflow: hidden;
}
.dish-card:hover {
  transform: translateY(-4px); border-color: #ffb1c8;
  box-shadow: 0 12px 30px rgba(255, 107, 157, 0.18);
}
.dish-img-wrap {
  margin: -18px -18px 12px; height: 140px; overflow: hidden;
  border-radius: 20px 20px 0 0;
}
.dish-img { width: 100%; height: 100%; object-fit: cover; }
.dish-head { display: flex; align-items: center; justify-content: space-between; gap: 8px; }
.dish-name { font-size: 17px; font-weight: 700; color: #5b4a52; }
.dish-tag {
  flex: 0 0 auto; font-size: 12px; color: #ff9a56; padding: 3px 10px; border-radius: 999px;
  background: #fff3e6; border: 1px solid #ffe0c2;
}
.dish-ing { color: #b07a8c; font-size: 13px; margin-top: 10px; line-height: 1.6; }
.dish-method { color: #d394a3; font-size: 13px; margin-top: 8px; line-height: 1.6; }
.method-title { color: #b07a8c; font-weight: 600; margin-bottom: 4px; }
.method-list { margin: 0; padding-left: 20px; }
.method-list li { margin: 2px 0; }

.step-list { width: 100%; }
.step-row { display: flex; align-items: center; gap: 8px; margin-bottom: 8px; }
.step-no {
  flex: 0 0 22px; height: 22px; border-radius: 50%;
  display: flex; align-items: center; justify-content: center;
  font-size: 12px; font-weight: 700; color: #fff;
  background: linear-gradient(135deg, #ff6b9d, #ff9a56);
}
.step-row .el-input { flex: 1; }
.step-del { flex: 0 0 auto; }
.dish-foot { display: flex; align-items: center; justify-content: space-between; margin-top: 12px; }
.dish-clicks { color: #ff6b9d; font-size: 14px; font-weight: 700; }
.dish-uploader { color: #c99aa7; font-size: 12px; }

.rank-area {
  background: #ffffff;
  border: 1px solid #ffe0e8; border-radius: 20px; padding: 18px;
  box-shadow: 0 4px 16px rgba(255, 107, 157, 0.08);
  position: sticky; top: 84px;
}
.rank-title { font-size: 16px; font-weight: 700; color: #ff5c8a; margin: 0 0 14px; }
.rank-list { list-style: none; margin: 0; padding: 0; }
.rank-item { display: flex; align-items: center; gap: 10px; padding: 9px 0; border-bottom: 1px dashed #ffe0e8; }
.rank-item:last-child { border-bottom: none; }
.rank-no {
  flex: 0 0 22px; height: 22px; border-radius: 50%; display: flex; align-items: center;
  justify-content: center; font-size: 12px; font-weight: 800; color: #fff;
  background: #ffc2d4;
}
.rank-no.no-1 { background: linear-gradient(135deg, #ff6b9d, #ff9a56); }
.rank-no.no-2 { background: linear-gradient(135deg, #ff9ab0, #ffb08a); }
.rank-no.no-3 { background: linear-gradient(135deg, #ffb08a, #ffc2a0); }
.rank-name { flex: 1; min-width: 0; color: #5b4a52; font-size: 14px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.rank-clicks { color: #ff6b9d; font-size: 13px; font-weight: 700; }

.dict-tabs { display: flex; gap: 12px; margin-bottom: 18px; }
.dict-tab {
  padding: 8px 20px; border-radius: 999px; cursor: pointer; font-size: 14px;
  color: #b07a8c; background: #fff6f8;
  border: 1px solid #ffd9e3;
  transition: all .2s;
}
.dict-tab:hover { color: #ff5c8a; }
.dict-tab.active {
  color: #fff; background: linear-gradient(135deg, #ff6b9d, #ff9a56);
  font-weight: 700; border-color: transparent;
}
.dict-grid {
  display: grid; grid-template-columns: repeat(auto-fill, minmax(120px, 1fr)); gap: 12px;
  max-height: 60vh; overflow-y: auto;
}
.dict-item {
  text-align: center; background: #fff6f8; border: 1px solid #ffe0e8;
  border-radius: 14px; padding: 10px;
}
.dict-img-wrap { width: 80px; height: 80px; margin: 0 auto 8px; border-radius: 12px; overflow: hidden; background: #ffeef3; }
.dict-img { width: 100%; height: 100%; object-fit: cover; }
.dict-name { font-size: 13px; color: #5b4a52; font-weight: 600; }

.statusbar {
  text-align: center; padding: 16px; font-size: 13px; color: #d394a3;
  border-top: 1px solid #ffe0e8;
}

.detail-wrap { display: flex; flex-direction: column; gap: 14px; }
.detail-img-wrap {
  width: 100%; height: 220px; border-radius: 16px; overflow: hidden;
  background: #ffeef3;
}
.detail-img { width: 100%; height: 100%; object-fit: cover; }
.detail-head { display: flex; align-items: center; gap: 10px; }
.detail-name { font-size: 22px; font-weight: 800; color: #5b4a52; }
.detail-meta { display: flex; gap: 16px; color: #c99aa7; font-size: 13px; }
.detail-row {
  display: flex; flex-direction: column; gap: 6px;
  padding: 12px 14px; border-radius: 12px; background: #fff6f8;
  border: 1px solid #ffe0e8; color: #8a6a76; font-size: 14px; line-height: 1.7;
}
.detail-label { font-weight: 700; color: #b07a8c; font-size: 13px; }

.meal-dialog :deep(.el-dialog) {
  border-radius: 20px;
}
</style>