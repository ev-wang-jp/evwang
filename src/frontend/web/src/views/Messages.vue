<template>
  <div>
    <div class="title-row">
      <h2>来访消息</h2>
      <div>
        <el-radio-group v-model="status" size="default" @change="load">
          <el-radio-button value="new">未读</el-radio-button>
          <el-radio-button value="read">已读</el-radio-button>
          <el-radio-button value="">全部</el-radio-button>
        </el-radio-group>
      </div>
    </div>

    <el-table :data="msgs" stripe v-loading="loading" @row-click="open">
      <el-table-column width="40">
        <template #default="{ row }">
          <span v-if="row.status === 'new'" style="color:#f0883a">●</span>
        </template>
      </el-table-column>
      <el-table-column prop="name" label="联系人" min-width="120" />
      <el-table-column prop="contact" label="联系方式" min-width="150" />
      <el-table-column prop="subject" label="主题" min-width="160" show-overflow-tooltip />
      <el-table-column prop="content" label="留言内容" min-width="220" show-overflow-tooltip />
      <el-table-column label="状态" width="90">
        <template #default="{ row }">
          <el-tag size="small" :type="row.status === 'new' ? 'warning' : 'info'">
            {{ row.status === 'new' ? '未读' : '已读' }}
          </el-tag>
        </template>
      </el-table-column>
      <el-table-column prop="created_at" label="时间" width="170" />
      <el-table-column label="操作" width="120">
        <template #default="{ row }">
          <el-button link type="danger" @click.stop="doDelete(row)">删除</el-button>
        </template>
      </el-table-column>
    </el-table>

    <el-drawer v-model="drawer" size="52%" title="消息详情">
      <template v-if="cur">
        <div class="meta">
          <p><b>联系人：</b>{{ cur.name }}</p>
          <p><b>联系方式：</b>{{ cur.contact }}</p>
          <p v-if="cur.subject"><b>主题：</b>{{ cur.subject }}</p>
          <p><b>时间：</b>{{ cur.created_at }}</p>
        </div>
        <el-divider />
        <p style="white-space: pre-wrap">{{ cur.content }}</p>
      </template>
    </el-drawer>
  </div>
</template>

<script>
import { listMessages, messageDetail, deleteMessage } from '../api'
import { ElMessage, ElMessageBox } from 'element-plus'
export default {
  name: 'Messages',
  data() {
    return { msgs: [], loading: false, status: '', drawer: false, cur: null }
  },
  created() { this.load() },
  methods: {
    load() {
      this.loading = true
      listMessages(this.status).then((d) => (this.msgs = d)).finally(() => (this.loading = false))
    },
    async open(row) {
      messageDetail(row.id).then((d) => {
        this.cur = d
        this.drawer = true
        if (row.status === 'new') { row.status = 'read'; this.load() }
      })
    },
    async doDelete(row) {
      await ElMessageBox.confirm('确认删除该消息吗？', '提示', { type: 'warning' })
      await deleteMessage(row.id)
      ElMessage.success('已删除')
      this.load()
    }
  }
}
</script>

<style scoped>
.title-row { display: flex; justify-content: space-between; align-items: center; }
.meta p { margin: 6px 0; color: #c8ccd6; }
</style>