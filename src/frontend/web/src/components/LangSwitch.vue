<template>
  <el-dropdown class="lang-switch" trigger="click" @command="onChange" popper-class="lang-popper">
    <span class="lang-chip" role="button" :aria-label="$t('lang.label')">
      <span class="lang-icon">&#127760;</span>
      <span class="lang-name">{{ currentLabel }}</span>
      <span class="lang-caret"><el-icon><ArrowDown /></el-icon></span>
    </span>
    <template #dropdown>
      <el-dropdown-menu>
        <el-dropdown-item v-for="opt in options" :key="opt.value" :command="opt.value" :class="{ on: opt.value === current }">
          <span class="opt-row"><span class="opt-label">{{ opt.label }}</span><span v-if="opt.value === current" class="opt-check">&#10003;</span></span>
        </el-dropdown-item>
      </el-dropdown-menu>
    </template>
  </el-dropdown>
</template>

<script>
import { ArrowDown } from '@element-plus/icons-vue'
import { useLangStore } from '../store/lang'
export default {
  name: 'LangSwitch',
  components: { ArrowDown },
  data() {
    const lang = useLangStore()
    return {
      lang,
      options: [
        { value: 'zh', label: '中文' },
        { value: 'en', label: 'English' },
        { value: 'ja', label: '日本語' },
        { value: 'ko', label: '한국어' },
        { value: 'es', label: 'Español' },
        { value: 'fr', label: 'Français' },
        { value: 'de', label: 'Deutsch' },
        { value: 'ru', label: 'Русский' }
      ]
    }
  },
  computed: {
    current() {
      return ['zh', 'en', 'ja', 'ko', 'es', 'fr', 'de', 'ru'].includes(this.lang.locale) ? this.lang.locale : 'zh'
    },
    currentLabel() {
      return this.$t(`lang.${this.current}`)
    }
  },
  methods: {
    onChange(l) {
      this.lang.setLang(l)
    }
  }
}
</script>

<style scoped>
.lang-switch { cursor: pointer; user-select: none; }
.lang-chip {
  display: inline-flex; align-items: center; gap: 6px;
  height: 32px;
  padding: 0 18px;
  box-sizing: border-box;
  color: #93c5fd;
  font-size: 14px;
  line-height: 1;
  letter-spacing: 1px;
  border: 1px solid rgba(96, 165, 250, 0.4);
  border-radius: 20px;
  background: transparent;
  transition: all .25s ease;
  white-space: nowrap;
}
.lang-chip:hover {
  color: #fff;
  background: rgba(96, 165, 250, 0.15);
  border-color: #60a5fa;
  box-shadow: 0 0 16px rgba(96, 165, 250, 0.4);
}
.lang-icon { font-size: 14px; line-height: 1; }
.lang-name { letter-spacing: 1px; }
.lang-caret { display: inline-flex; align-items: center; color: var(--tech-muted); font-size: 12px; transition: transform .2s; }
.lang-switch:hover .lang-caret { color: #fff; }

@media (max-width: 768px) {
  .lang-chip { height: 30px; padding: 0 12px; font-size: 13px; gap: 4px; }
  .lang-name { letter-spacing: 0; }
}
</style>

<style>
/* 下拉面板内选项对齐与选中态（非 scoped，作用于 popper 内层） */
.lang-popper .el-dropdown-menu__item { height: auto; line-height: normal; }
.lang-popper .opt-row { display: flex; align-items: center; justify-content: space-between; gap: 14px; min-width: 108px; }
.lang-popper .opt-label { letter-spacing: .3px; }
.lang-popper .opt-check { color: var(--tech-accent); font-weight: 700; }
.lang-popper .el-dropdown-menu__item.on { color: var(--tech-accent); }
.lang-popper .el-dropdown-menu__item.on .opt-label { color: var(--tech-accent); }
</style>