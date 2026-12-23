<template>
  <div class="tnode">
    <div class="vline"></div>
    <div class="tnode-card" @click="$emit('manage', node)">
      <div class="node-icon"><el-icon><Collection /></el-icon></div>
      <div class="node-name">{{ node.name }}</div>
      <div class="node-desc">{{ node.description || '—' }}</div>
      <div class="node-count"><el-icon><User /></el-icon>{{ node.member_count || 0 }} 人</div>
    </div>
    <template v-if="node.children && node.children.length">
      <div class="vline"></div>
      <div class="tnode-children">
        <DeptNode v-for="c in node.children" :key="c.id" :node="c" @manage="$emit('manage', $event)" />
      </div>
    </template>
  </div>
</template>

<script>
import { Collection, User } from '@element-plus/icons-vue'

export default {
  name: 'DeptNode',
  components: { Collection, User },
  props: { node: { type: Object, required: true } },
  emits: ['manage']
}
</script>

<style scoped>
.tnode { display: flex; flex-direction: column; align-items: center; }
.vline {
  width: 2px; height: 30px; flex-shrink: 0;
  background: linear-gradient(180deg, var(--tech-accent), rgba(56,189,248,.15));
}
.tnode-card {
  width: 190px; padding: 16px 14px 14px; border-radius: 16px;
  background: rgba(255,255,255,.03); border: 1px solid var(--tech-border);
  text-align: center; cursor: pointer; transition: all .22s;
}
.tnode-card:hover {
  border-color: var(--tech-accent);
  box-shadow: 0 10px 28px rgba(56,189,248,.28);
  transform: translateY(-4px);
}
.node-icon {
  width: 44px; height: 44px; margin: 0 auto 10px; border-radius: 12px;
  display: flex; align-items: center; justify-content: center;
  background: linear-gradient(135deg, rgba(59,130,246,.2), rgba(34,211,238,.14));
  border: 1px solid rgba(96,165,250,.35); color: #7df1ff; font-size: 20px;
}
.node-name { font-size: 15px; font-weight: 700; color: var(--tech-text); }
.node-desc {
  margin-top: 6px; font-size: 12px; color: var(--tech-muted); line-height: 1.5;
  display: -webkit-box; -webkit-line-clamp: 2; -webkit-box-orient: vertical; overflow: hidden;
  min-height: 36px;
}
.node-count {
  margin-top: 10px; display: inline-flex; align-items: center; gap: 4px;
  font-size: 12px; font-weight: 600; color: var(--tech-accent);
  padding: 3px 12px; border-radius: 12px;
  background: rgba(56,189,248,.1); border: 1px solid rgba(56,189,248,.3);
}
.tnode-children {
  position: relative;
  display: flex; flex-wrap: wrap; justify-content: center; gap: 20px;
  padding-top: 0;
}
.tnode-children::before {
  content: ''; position: absolute; top: 0; left: 8%; right: 8%; height: 2px;
  background: linear-gradient(90deg, transparent, var(--tech-accent), transparent);
}
</style>