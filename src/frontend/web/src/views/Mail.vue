<template>
  <div class="mail-layout">
    <!-- 左：文件夹 -->
    <aside class="mail-side">
      <div class="folder" :class="{ active: folder === 'inbox' }" @click="switchFolder('inbox')">
        <el-icon><Message /></el-icon>
        <span>收件箱</span>
        <el-tag v-if="unread" size="small" class="count">{{ unread }}</el-tag>
      </div>
      <div class="folder" :class="{ active: folder === 'sent' }" @click="switchFolder('sent')">
        <el-icon><Promotion /></el-icon>
        <span>已发送</span>
      </div>
      <div class="folder" :class="{ active: folder === 'draft' }" @click="switchFolder('draft')">
        <el-icon><Tickets /></el-icon>
        <span>未发送</span>
      </div>
      <el-button class="compose-btn" type="primary" @click="compose">
        <el-icon><EditPen /></el-icon>写邮件
      </el-button>
    </aside>

    <!-- 中：邮件列表 -->
    <section class="mail-list-pane">
      <div class="list-head">
        <div class="list-title">{{ folderName }}</div>
        <el-input v-model="kw" clearable placeholder="搜索发件人/主题" class="search" size="small" />
        <el-button size="small" text @click="reload">
          <el-icon><Refresh /></el-icon>
        </el-button>
      </div>

      <div v-loading="loading" class="mail-list">
        <el-empty v-if="!loading && filtered.length === 0" description="暂无邮件" :image-size="80" />
        <div v-for="m in filtered" :key="m.id"
             class="mail-item"
             :class="{ unread: !m.is_read, active: cur && cur.id === m.id }"
             @click="open(m)">
          <span class="dot" :class="{ on: !m.is_read }"></span>
          <div class="avatar" :class="{ seen: m.is_read }">
            {{ avatar(folder === 'inbox' ? m.from : m.to) }}
          </div>
          <div class="body">
            <div class="top">
              <span class="sender">{{ folder === 'inbox' ? personName(m.from) : personName(m.to) }}</span>
              <span class="time">{{ fmtTime(m.created_at) }}</span>
            </div>
            <div class="subj">{{ m.subject }}</div>
            <div class="prev">{{ preview(m) }}</div>
          </div>
        </div>
      </div>
    </section>

    <!-- 右：阅读 / 写邮件 -->
    <section class="mail-detail">
      <!-- 写邮件 -->
      <div v-if="showCompose" class="compose-pane">
        <div class="detail-head">
          <span class="d-title">{{ composeTitle }}</span>
          <el-button link @click="showCompose = false"><el-icon><Close /></el-icon></el-button>
        </div>
        <div class="compose">
          <div class="compose-row">
            <div class="compose-label">收件人</div>
            <el-select v-model="form.toAccounts" multiple filterable clearable collapse-tags
                       class="to-select" :loading="usersLoading" placeholder="选择收件人">
              <el-option v-for="u in users" :key="u.account" :value="u.account"
                         :label="`${u.display_name || u.account}${u.display_name && u.display_name !== u.account ? '（' + u.account + '）' : ''}`" />
            </el-select>
          </div>
          <div class="compose-row">
            <div class="compose-label">主题</div>
            <el-input v-model="form.subject" placeholder="邮件主题" clearable />
          </div>
          <div class="compose-toolbar">
            <span class="toolbar-label">快捷插入</span>
            <el-button size="small" text @click="insertText('您好，\n')">问候</el-button>
            <el-button size="small" text @click="insertText('感谢您的关注与支持！\n')">致谢</el-button>
            <el-button size="small" text @click="insertText('收到请回复，谢谢！\n')">待确认</el-button>
            <span class="emoji-group">
              <button v-for="e in emojis" :key="e" type="button" class="emoji-btn" @click="insertText(e)">{{ e }}</button>
            </span>
            <el-button size="small" text class="toolbar-right" @click="form.body = ''">清空正文</el-button>
          </div>
          <div class="compose-body">
            <el-input v-model="form.body" type="textarea" :rows="16" resize="vertical" placeholder="邮件正文…" />
          </div>
          <div class="compose-actions">
            <el-button :loading="saving" @click="doSaveDraft">
              <el-icon><Tickets /></el-icon>存草稿
            </el-button>
            <el-button type="primary" :loading="sending" @click="doSend">
              <el-icon><Promotion /></el-icon>发送
            </el-button>
          </div>
        </div>
      </div>

      <!-- 阅读 -->
      <template v-else-if="cur">
        <div class="detail-head">
          <span class="d-title">{{ cur.subject || '无主题' }}</span>
          <div class="detail-actions">
            <el-button size="small" @click="reply"><el-icon><Back /></el-icon>回复</el-button>
          </div>
        </div>
        <div class="d-head">
          <div class="avatar lg">{{ avatar(folder === 'inbox' ? cur.from : cur.to) }}</div>
          <div class="d-meta">
            <div class="d-sender">{{ folder === 'inbox' ? personName(cur.from) : '我' }}</div>
            <div class="d-to">收件人：{{ personName(cur.to) }}</div>
            <div class="d-time">{{ fmtFull(cur.created_at) }}</div>
          </div>
        </div>
        <el-divider />
        <div class="d-body">
          <p class="content">{{ cur.body }}</p>
        </div>
      </template>

      <!-- 空态 -->
      <div v-else class="detail-empty">
        <el-empty description="选择左侧邮件查看内容" :image-size="100" />
      </div>
    </section>
  </div>
</template>

<script>
import { listMails, mailDetail, sendMail, saveMailDraft, markMailRead, unreadCount, listUsers } from '../api'
import { ElMessage } from 'element-plus'
import { Message, Promotion, EditPen, Refresh, Back, Close, Tickets } from '@element-plus/icons-vue'

export default {
  name: 'Mail',
  components: { Message, Promotion, EditPen, Refresh, Back, Close, Tickets },
  data() {
    return {
      folder: 'inbox',
      mails: [],
      unread: 0,
      loading: false,
      cur: null,
      kw: '',
      showCompose: false,
      sending: false,
      saving: false,
      form: { toAccounts: [], subject: '', body: '' },
      users: [],
      usersLoading: false,
      emojis: ['😊', '👍', '🙏', '❤️', '✨', '🎉', '💡', '📌']
    }
  },
  computed: {
    filtered() {
      if (!this.kw) return this.mails
      const q = this.kw.toLowerCase()
      return this.mails.filter((m) => {
        const peer = this.folder === 'inbox' ? m.from : m.to
        return (peer && peer.toLowerCase().includes(q)) ||
               (m.subject && m.subject.toLowerCase().includes(q))
      })
    },
    composeTitle() {
      return (this.form.subject || '').startsWith('RE:') ? '回复邮件' : '写邮件'
    },
    folderName() {
      return { inbox: '收件箱', sent: '已发送', draft: '未发送' }[this.folder] || '收件箱'
    }
  },
  mounted() { this.load(); this.loadUnread(); this.loadUsers() },
  methods: {
    loadUsers() {
      this.usersLoading = true
      listUsers('').then((d) => (this.users = d || [])).catch(() => (this.users = [])).finally(() => (this.usersLoading = false))
    },
    addr(account) { return account || '' },
    personName(account) {
      if (!account) return '—'
      const u = (this.users || []).find((x) => x.account === account)
      return (u && u.display_name) || account
    },
    avatar(s) { return (s || '?').charAt(0).toUpperCase() },
    preview(m) {
      return (m.preview || m.body || '').replace(/[\r\n]+/g, ' ').slice(0, 80)
    },
    fmtTime(t) {
      if (!t) return ''
      const d = new Date(t)
      const now = new Date()
      const sameDay = d.toDateString() === now.toDateString()
      if (sameDay) return d.toTimeString().slice(0, 5)
      const diff = (now - d) / 86400000
      if (diff < 7) return ['周日', '周一', '周二', '周三', '周四', '周五', '周六'][d.getDay()]
      return `${d.getMonth() + 1}/${d.getDate()}`
    },
    fmtFull(t) {
      if (!t) return ''
      const d = new Date(t)
      const p = (n) => String(n).padStart(2, '0')
      return `${d.getFullYear()}-${p(d.getMonth() + 1)}-${p(d.getDate())} ${p(d.getHours())}:${p(d.getMinutes())}`
    },
    switchFolder(f) {
      this.folder = f
      this.kw = ''
      this.cur = null
      this.showCompose = false
      this.load()
    },
    reload() { this.load() },
    load() {
      this.loading = true
      listMails(this.folder).then((d) => {
        this.mails = d || []
      }).finally(() => (this.loading = false))
    },
    loadUnread() {
      unreadCount().then((c) => (this.unread = (c && c.unread) || 0)).catch(() => {})
    },
    async open(row) {
      if (!row.is_read) {
        try { await markMailRead(row.id); row.is_read = 1 } catch (e) { /* ignore */ }
        this.loadUnread()
      }
      this.showCompose = false
      mailDetail(row.id).then((d) => { this.cur = d })
    },
    insertText(text) {
      this.form.body = (this.form.body || '') + text
    },
    compose() {
      this.cur = null
      this.form = { toAccounts: [], subject: '', body: '' }
      this.showCompose = true
    },
    reply() {
      const c = this.cur
      this.form = {
        toAccounts: (this.folder === 'inbox' && c.from) ? [c.from] : [],
        subject: (c.subject || '').startsWith('RE:') ? c.subject : `RE: ${c.subject || ''}`,
        body: `\n\n—— 原文 ——\n${c.body || ''}`
      }
      this.showCompose = true
    },
    buildPayload() {
      return {
        to: (this.form.toAccounts || []).join(','),
        subject: this.form.subject,
        body: this.form.body
      }
    },
    async doSaveDraft() {
      if (!this.form.subject && !this.form.body.trim()) {
        ElMessage.warning('主题或正文至少填写一项')
        return
      }
      this.saving = true
      try {
        await saveMailDraft(this.buildPayload())
        ElMessage.success('已保存到未发送')
      } catch (e) { /* ignore */ } finally {
        this.saving = false
      }
    },
    async doSend() {
      if (!this.form.toAccounts.length || !this.form.subject) {
        ElMessage.warning('收件人和主题必填')
        return
      }
      this.sending = true
      try {
        await sendMail(this.buildPayload())
        ElMessage.success('已发送')
        this.showCompose = false
        this.cur = null
        this.form = { toAccounts: [], subject: '', body: '' }
        this.load()
      } catch (e) { /* ignore */ } finally {
        this.sending = false
      }
    }
  }
}
</script>

<style scoped>
.mail-layout {
  display: flex;
  gap: 14px;
  align-items: stretch;
  height: calc(100vh - 92px);
  min-height: 420px;
}

/* 左：文件夹 */
.mail-side {
  width: 190px;
  flex-shrink: 0;
  background: rgba(255,255,255,.03);
  border: 1px solid var(--tech-border);
  border-radius: 12px;
  padding: 14px;
  display: flex;
  flex-direction: column;
}
.folder {
  display: flex;
  align-items: center;
  gap: 8px;
  height: 40px;
  padding: 0 12px;
  margin: 2px 0;
  border-radius: 8px;
  cursor: pointer;
  color: var(--tech-text);
  transition: all .2s;
}
.folder .el-icon { color: var(--tech-muted); }
.folder:hover { background: rgba(56,189,248,.08); }
.folder.active {
  background: linear-gradient(90deg, rgba(56,189,248,.18), rgba(129,140,248,.12));
  color: var(--tech-accent);
}
.folder.active .el-icon { color: var(--tech-accent); }
.count {
  margin-left: auto;
  --el-tag-bg-color: rgba(56,189,248,.16);
  --el-tag-text-color: var(--tech-accent);
  --el-tag-border-color: rgba(56,189,248,.3);
}
.compose-btn { margin-top: 12px; height: 40px; }

/* 中：列表 */
.mail-list-pane {
  width: 360px;
  flex-shrink: 0;
  display: flex;
  flex-direction: column;
  min-width: 0;
}
.list-head {
  display: flex;
  align-items: center;
  gap: 10px;
  padding: 6px 4px 12px;
}
.list-title {
  font-size: 16px;
  font-weight: 600;
  color: var(--tech-text);
  white-space: nowrap;
}
.search { flex: 1; min-width: 0; }
.mail-list {
  flex: 1;
  background: rgba(255,255,255,.02);
  border: 1px solid var(--tech-border);
  border-radius: 12px;
  overflow: auto;
  min-height: 0;
}
.mail-item {
  display: flex;
  align-items: center;
  gap: 12px;
  padding: 13px 16px;
  cursor: pointer;
  border-bottom: 1px solid rgba(96,165,250,.08);
  transition: all .2s;
}
.mail-item:last-child { border-bottom: none; }
.mail-item:hover { background: rgba(56,189,248,.06); }
.mail-item.unread { background: rgba(56,189,248,.07); }
.mail-item.active {
  background: linear-gradient(90deg, rgba(56,189,248,.16), rgba(129,140,248,.1));
  box-shadow: inset 2px 0 0 var(--tech-accent);
}
.dot { width: 8px; height: 8px; border-radius: 50%; flex-shrink: 0; background: transparent; }
.dot.on { background: #38bdf8; box-shadow: 0 0 8px #38bdf8; }
.avatar {
  width: 38px; height: 38px; border-radius: 50%; flex-shrink: 0;
  display: flex; align-items: center; justify-content: center;
  font-size: 15px; font-weight: 700; color: #0a0e17;
  background: linear-gradient(135deg, #60a5fa, #22d3ee);
}
.avatar.seen { background: rgba(96,165,250,.3); color: #9fc3ff; }
.avatar.lg { width: 46px; height: 46px; font-size: 18px; }
.body { flex: 1; min-width: 0; }
.top { display: flex; justify-content: space-between; align-items: center; gap: 10px; }
.sender { font-size: 13.5px; font-weight: 600; color: var(--tech-text); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mail-item.unread .sender { color: var(--tech-accent); }
.time { font-size: 12px; color: var(--tech-muted); flex-shrink: 0; }
.subj { font-size: 13px; color: var(--tech-text); margin-top: 3px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mail-item.unread .subj { font-weight: 600; }
.prev { font-size: 12px; color: var(--tech-muted); margin-top: 3px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }

/* 右：阅读/写邮件 */
.mail-detail {
  flex: 1;
  min-width: 0;
  background: rgba(255,255,255,.02);
  border: 1px solid var(--tech-border);
  border-radius: 12px;
  padding: 18px 22px;
  overflow: auto;
}
.detail-head {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  margin-bottom: 14px;
}
.d-title { font-size: 17px; font-weight: 700; color: var(--tech-text); word-break: break-all; }
.detail-actions { flex-shrink: 0; }
.d-head { display: flex; align-items: center; gap: 14px; }
.d-meta { min-width: 0; }
.d-sender { font-size: 15px; font-weight: 700; color: var(--tech-text); }
.d-to, .d-time { font-size: 12.5px; color: var(--tech-muted); margin-top: 2px; }
.d-body { min-height: 120px; }
.d-body .content { white-space: pre-wrap; color: var(--tech-text); line-height: 1.8; font-size: 14px; word-break: break-word; }
.detail-empty { height: 100%; display: flex; align-items: center; justify-content: center; }

/* 写邮件 */
.compose-pane { height: 100%; display: flex; flex-direction: column; }
.compose { flex: 1; display: flex; flex-direction: column; }
.compose-row {
  display: flex; align-items: center; gap: 10px;
  padding: 10px 0; border-bottom: 1px solid rgba(96,165,250,.08);
}
.compose-label {
  width: 60px; flex-shrink: 0;
  color: var(--tech-muted); font-size: 13px;
}
.to-select { flex: 1; min-width: 0; }
.compose-toolbar {
  display: flex; align-items: center; flex-wrap: wrap; gap: 4px;
  padding: 10px 0; border-bottom: 1px solid rgba(96,165,250,.08);
}
.toolbar-label { color: var(--tech-muted); font-size: 12px; margin-right: 6px; }
.emoji-group { display: inline-flex; align-items: center; gap: 2px; margin: 0 4px; }
.emoji-btn {
  border: none; background: transparent; cursor: pointer;
  font-size: 16px; padding: 2px 5px; border-radius: 6px; line-height: 1;
  transition: background .2s, transform .2s;
}
.emoji-btn:hover { background: rgba(56,189,248,.15); transform: scale(1.15); }
.toolbar-right { margin-left: auto; }
.compose-body { padding: 12px 0; flex: 1; min-height: 0; }
.compose-body :deep(.el-textarea) { height: 100%; }
.compose-body :deep(.el-textarea__inner) {
  height: 100%; min-height: 200px;
  font-family: inherit; line-height: 1.6;
}
.compose-actions { display: flex; justify-content: flex-end; gap: 10px; padding-top: 12px; }

@media (max-width: 900px) {
  .mail-layout { flex-direction: column; height: auto; }
  .mail-side { width: 100%; flex-direction: row; align-items: center; flex-wrap: wrap; gap: 4px; }
  .mail-side .folder { margin: 0 2px; }
  .mail-side .compose { margin-top: 0; margin-left: auto; }
  .mail-list-pane { width: 100%; }
  .mail-list { max-height: 320px; }
}
</style>