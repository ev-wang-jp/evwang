<template>
  <el-config-provider :locale="epLocale">
    <router-view />
  </el-config-provider>
</template>

<script setup>
import { computed } from 'vue'
import zhCn from 'element-plus/es/locale/lang/zh-cn'
import en from 'element-plus/es/locale/lang/en'
import ja from 'element-plus/es/locale/lang/ja'
import ko from 'element-plus/es/locale/lang/ko'
import es from 'element-plus/es/locale/lang/es'
import fr from 'element-plus/es/locale/lang/fr'
import de from 'element-plus/es/locale/lang/de'
import ru from 'element-plus/es/locale/lang/ru'
import { useLangStore } from './store/lang'

const lang = useLangStore()
const epLocale = computed(() => {
  if (lang.locale === 'en') return en
  if (lang.locale === 'ja') return ja
  if (lang.locale === 'ko') return ko
  if (lang.locale === 'es') return es
  if (lang.locale === 'fr') return fr
  if (lang.locale === 'de') return de
  if (lang.locale === 'ru') return ru
  return zhCn
})
</script>

<style>
:root {
  --tech-bg: #0a0e17;
  --tech-side: #0d1220;
  --tech-panel: rgba(255, 255, 255, 0.03);
  --tech-border: rgba(96, 165, 250, 0.2);
  --tech-accent: #38bdf8;
  --tech-accent2: #818cf8;
  --tech-text: #dbe4f3;
  --tech-muted: #7b8aa5;

  /* 统一 Element Plus 主色为科技青，消除默认死蓝 #409eff */
  --el-color-primary: #38bdf8;
  --el-color-primary-light-3: #74d1fa;
  --el-color-primary-light-5: #9cdefb;
  --el-color-primary-light-7: #c3ebfd;
  --el-color-primary-light-8: #d7f2fe;
  --el-color-primary-light-9: #ebf8fe;
  --el-color-primary-dark-2: #2d97c6;
}

* { box-sizing: border-box; }
html, body, #app { height: 100%; margin: 0; }
body {
  font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, 'Helvetica Neue', Arial, 'PingFang SC', 'Microsoft YaHei', sans-serif;
  background: var(--tech-bg);
  color: var(--tech-text);
  -webkit-font-smoothing: antialiased;
  cursor: var(--cursor);
}

/* 全局科技风鼠标样式（内联 SVG，无需额外图片资源） */
:root {
  --cursor-url: url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='22' height='22' viewBox='0 0 22 22'%3E%3Cdefs%3E%3ClinearGradient id='g' x1='0' y1='0' x2='1' y2='1'%3E%3Cstop offset='0' stop-color='%2338bdf8'/%3E%3Cstop offset='1' stop-color='%23818cf8'/%3E%3C/linearGradient%3E%3C/defs%3E%3Cpath d='M4 2 L18 13 L11 14 L8 20 Z' fill='url(%23g)' stroke='%23e8f4ff' stroke-width='1.2' stroke-linejoin='round'/%3E%3C/svg%3E") 4 2, auto;
  --cursor: var(--cursor-url);
}
button, a, [role="button"], .el-button, .el-link,
.el-menu-item, .el-dropdown-menu__item,
.el-table__body td, .el-table__row, .el-select, .el-switch, .el-checkbox, .el-radio,
.el-tree-node__content, .el-tag, .el-pagination li, .el-pager li,
label, input[type="checkbox"], input[type="radio"], summary, .el-avatar {
  cursor: pointer;
}
input, textarea, .el-input__inner, .el-textarea__inner, [contenteditable="true"] {
  cursor: text;
}

/* 全局滚动条科技风 */
::-webkit-scrollbar { width: 9px; height: 9px; }
::-webkit-scrollbar-track { background: transparent; }
::-webkit-scrollbar-thumb { background: rgba(96, 165, 250, 0.25); border-radius: 5px; }
::-webkit-scrollbar-thumb:hover { background: rgba(96, 165, 250, 0.45); }

/* 科技风卡片 */
.tech-card {
  background: var(--tech-panel);
  border: 1px solid var(--tech-border);
  border-radius: 12px;
  backdrop-filter: blur(6px);
}

/* 顶部发光标题 */
.tech-title {
  font-size: 20px;
  font-weight: 700;
  letter-spacing: 1px;
  background: linear-gradient(90deg, var(--tech-accent), var(--tech-accent2));
  -webkit-background-clip: text;
  background-clip: text;
  -webkit-text-fill-color: transparent;
  color: transparent;
}

/* Element Plus 深色微调 */
.el-table {
  --el-table-bg-color: transparent;
  --el-table-tr-bg-color: transparent;
  --el-table-header-bg-color: rgba(96,165,250,.08);
  --el-table-header-text-color: #a9c4e6;
  --el-table-text-color: var(--tech-text);
  --el-table-border-color: rgba(96,165,250,.14);
  --el-table-row-hover-bg-color: rgba(56,189,248,.08);
  --el-table-striped-row-bg-color: rgba(255,255,255,.02);
  background: transparent;
}
.el-table th.el-table__cell { background: rgba(96,165,250,.08) !important; }
.el-table td.el-table__cell { border-bottom: 1px solid rgba(96,165,250,.08); background: transparent !important; }
.el-table .el-table__row { background: transparent !important; }
.el-table .el-table__row--striped { background: transparent !important; }
.el-card, .el-dialog, .el-message-box { background: #0f1524 !important; border-color: var(--tech-border) !important; }
.el-dialog__title, .el-message-box__title { color: var(--tech-text) !important; }
.el-dialog__body, .el-message-box__message { color: var(--tech-muted) !important; }
.el-drawer { background: #0f1524 !important; }
.el-drawer__header { color: var(--tech-text); margin-bottom: 12px; }
.el-drawer__title { color: var(--tech-text) !important; font-weight: 600; }
.el-drawer__close-btn { color: var(--tech-muted); }
.el-drawer__body { color: var(--tech-muted); }
.el-input__wrapper, .el-textarea__inner, .el-select__wrapper {
  background: rgba(255,255,255,.04) !important;
  box-shadow: 0 0 0 1px var(--tech-border) inset !important;
}
.el-input__inner, .el-textarea__inner { color: var(--tech-text) !important; }
.el-pagination { --el-pagination-bg-color: transparent; --el-pagination-text-color: var(--tech-muted); }
.el-pagination .el-pager li { background: transparent !important; }
.el-empty { --el-empty-text-color: var(--tech-muted); }
.el-link { --el-link-text-color: var(--tech-accent); }
.el-form-item__label { color: var(--tech-muted) !important; }

/* primary 按钮统一为描边透明科技风，与主页右上角按钮一致，去除蓝色渐变 */
.el-button--primary {
  --el-button-bg-color: rgba(56, 189, 248, 0.08);
  --el-button-border-color: rgba(96, 165, 250, 0.4);
  --el-button-text-color: #7dd3fc;
  --el-button-hover-bg-color: rgba(96, 165, 250, 0.15);
  --el-button-hover-border-color: #60a5fa;
  --el-button-hover-text-color: #ffffff;
  background: rgba(56, 189, 248, 0.08) !important;
  border: 1px solid rgba(96, 165, 250, 0.4) !important;
  color: #7dd3fc !important;
  font-weight: 600;
  box-shadow: none;
  transition: all .25s;
}
.el-button--primary:hover, .el-button--primary:focus {
  background: rgba(96, 165, 250, 0.15) !important;
  border-color: #60a5fa !important;
  color: #fff !important;
  box-shadow: 0 0 16px rgba(96, 165, 250, 0.4);
  transform: translateY(-1px);
}
.el-button--primary.is-plain {
  background: rgba(56,189,248,.1) !important;
  color: var(--tech-accent) !important;
  box-shadow: inset 0 0 0 1px var(--tech-border) !important;
}

/* link/text 型 primary 按钮：文字跟随科技青，不再残留死蓝 */
.el-button--primary.is-link,
.el-button--primary.is-text {
  background: transparent !important;
  color: var(--tech-accent) !important;
  border: none !important;
  box-shadow: none !important;
}
.el-button--primary.is-link:hover,
.el-button--primary.is-link:focus,
.el-button--primary.is-text:hover,
.el-button--primary.is-text:focus {
  color: #7dd3fc !important;
}

/* 默认（无 type）按钮统一为暗色科技风，替代默认浅色底 */
.el-button:not(.el-button--primary):not(.el-button--success):not(.el-button--warning):not(.el-button--danger):not(.el-button--info) {
  --el-button-bg-color: rgba(255, 255, 255, 0.04);
  --el-button-border-color: var(--tech-border);
  --el-button-text-color: var(--tech-text);
  --el-button-hover-bg-color: rgba(56, 189, 248, 0.12);
  --el-button-hover-border-color: var(--tech-accent);
  --el-button-hover-text-color: var(--tech-accent);
  --el-button-active-bg-color: rgba(56, 189, 248, 0.16);
  --el-button-active-border-color: var(--tech-accent);
  --el-button-active-text-color: var(--tech-accent);
}
.el-button:not(.el-button--primary):not(.el-button--success):not(.el-button--warning):not(.el-button--danger):not(.el-button--info).is-link,
.el-button:not(.el-button--primary):not(.el-button--success):not(.el-button--warning):not(.el-button--danger):not(.el-button--info).is-text {
  background: transparent !important;
}

/* 浮层深色（下拉/弹层/提示框，避免白底突兀） */
.el-popper {
  --el-bg-color-overlay: #111a2c !important;
  --el-box-shadow-light: 0 8px 26px rgba(0, 0, 0, 0.45) !important;
  --el-text-color-primary: var(--tech-text);
  --el-text-color-regular: var(--tech-text);
  --el-text-color-secondary: var(--tech-muted);
  --el-border-color-light: rgba(96, 165, 250, 0.14);
  --el-border-color: rgba(96, 165, 250, 0.2);
}
.el-popper.is-light,
.el-select__popper,
.el-dropdown__popper,
.el-picker__popper {
  background: #111a2c !important;
  border: 1px solid var(--tech-border) !important;
}
/* 统一各泛型浮层面板底色，杜绝残留白底 */
.el-popper__panel,
.el-select-dropdown,
.el-dropdown-menu,
.el-picker-panel {
  color: var(--tech-text) !important;
}
.el-select-dropdown__item,
.el-dropdown-menu__item,
.el-select-group__title {
  background: transparent !important;
  color: var(--tech-text) !important;
}
.el-dropdown-menu__item:not(.is-disabled):hover,
.el-dropdown-menu__item:not(.is-disabled):focus {
  background: rgba(56, 189, 248, 0.12) !important;
}
.el-dropdown-menu__item.is-disabled { color: var(--tech-muted) !important; }
.el-select-dropdown__item.hover, .el-select-dropdown__item:hover { background: rgba(56, 189, 248, 0.12) !important; }
.el-select-dropdown__item.is-selected { color: var(--tech-accent) !important; }
.el-select-dropdown__wrap { background: transparent !important; }
.el-select-group__title { color: var(--tech-muted) !important; }
/* 日期/时间选择器面板内部，彻底消除白底 */
.el-picker-panel { background: #111a2c !important; }
.el-picker-panel,
.el-date-picker,
.el-time-panel {
  --el-datepicker-cell-hover-bg-color: rgba(56, 189, 248, 0.12);
  --el-datepicker-selected-range-bg-color: rgba(56, 189, 248, 0.18);
  --el-datepicker-border-color: rgba(96, 165, 250, 0.14);
  --el-bg-color-overlay: #111a2c;
  --el-fill-color-blank: transparent;
  --el-fill-color-light: rgba(56, 189, 248, 0.1);
}
.el-picker-panel__icon-btn { color: var(--tech-muted) !important; }
.el-date-picker__header, .el-picker-panel__footer { background: transparent !important; }
.el-date-table th { color: var(--tech-muted) !important; border-bottom: 1px solid rgba(96, 165, 250, 0.1) !important; }
.el-date-table td { color: var(--tech-text) !important; }
.el-date-table td.today .el-date-table-cell__text { color: var(--tech-accent) !important; }
.el-date-table td.selected .el-date-table-cell { background: #2563eb !important; color: #fff !important; }
.el-time-panel { background: #111a2c !important; }
.el-time-spinner__item { color: var(--tech-text) !important; }
.el-time-spinner__item:hover { background: rgba(56, 189, 248, 0.1) !important; }

/* ---------- 补齐其余组件深色，消除白块 ---------- */
/* 齐像素边框表格（概览的 descriptions） */
.el-descriptions {
  --el-descriptions-item-bordered-label-background: rgba(96,165,250,.08);
  --el-descriptions-table-border: rgba(96,165,250,.14);
  --el-descriptions-item-label-color: var(--tech-muted);
}
.el-descriptions .el-descriptions__label { color: var(--tech-muted) !important; background: rgba(96,165,250,.08) !important; }
.el-descriptions .el-descriptions__content { background: transparent !important; color: var(--tech-text) !important; }
.el-descriptions table, .el-descriptions__cell { background: transparent !important; }
.el-descriptions td { background: transparent !important; }

/* 提示条（分支合入规则顶部说明、权限提示） */
.el-alert { background: rgba(96,165,250,.08) !important; border: 1px solid var(--tech-border) !important; }
.el-alert__title { color: var(--tech-text) !important; }
.el-alert--info .el-alert__description { color: var(--tech-muted) !important; }
.el-alert--warning { background: rgba(245,158,11,.1) !important; }

/* 标签页（导航 + 内容区，消除白底） */
.el-tabs { background: transparent; }
.el-tabs__nav-wrap::after { background: rgba(96,165,250,.14) !important; }
.el-tabs__item { color: var(--tech-muted) !important; }
.el-tabs__item.is-active { color: var(--tech-accent) !important; }
.el-tabs__item:hover { color: var(--tech-text) !important; }
.el-tabs__active-bar { background-color: var(--tech-accent) !important; }
.el-tabs__content { background: transparent !important; }
.el-tab-pane { background: transparent !important; }

/* 页面顶栏返回头 */
.el-page-header { background: transparent; }
.el-page-header__title { color: var(--tech-muted) !important; }
.el-page-header__content { color: var(--tech-text) !important; font-weight: 600; }
.el-page-header .el-icon { color: var(--tech-text); }

/* 分割线 */
.el-divider { border-color: rgba(96,165,250,.14) !important; }
.el-divider__text { background: var(--tech-bg) !important; color: var(--tech-muted) !important; }

/* 标签（tag），避免浅色白底 */
.el-tag { --el-tag-bg-color: rgba(96,165,250,.1); --el-tag-border-color: rgba(96,165,250,.25); --el-tag-text-color: var(--tech-text); background: rgba(96,165,250,.1) !important; border-color: rgba(96,165,250,.25) !important; color: var(--tech-text) !important; }
.el-tag.el-tag--info { background: rgba(148,163,184,.12) !important; border-color: rgba(148,163,184,.25) !important; }
.el-tag.el-tag--warning { background: rgba(245,158,11,.15) !important; border-color: rgba(245,158,11,.3) !important; }
.el-tag.el-tag--danger { background: rgba(239,68,68,.15) !important; border-color: rgba(239,68,68,.3) !important; }
.el-tag.el-tag--primary { background: rgba(56,189,248,.15) !important; border-color: rgba(56,189,248,.3) !important; }

/* 单选按钮组/开关（下拉筛选等） */
.el-radio-button__inner { background: rgba(255,255,255,.04) !important; color: var(--tech-muted) !important; border-color: var(--tech-border) !important; box-shadow: none !important; }
.el-radio-button__inner:hover { color: var(--tech-accent) !important; }
.el-radio-button.is-active .el-radio-button__inner {
  background: rgba(56, 189, 248, 0.18) !important;
  border-color: rgba(96, 165, 250, 0.5) !important;
  color: #7dd3fc !important;
}

/* 底部状态栏（Home 用到的简浅色条） */
.el-footer { background: transparent !important; }
</style>