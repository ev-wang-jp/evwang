import asyncio
import json
import os
import time
import threading
import tkinter as tk
from tkinter import ttk, messagebox, scrolledtext
from pathlib import Path

import aiohttp

from crawler import (
    tasks, next_task_id, run_task, get_platform_status, PLATFORMS,
    bilibili_search, douyin_crawl, kuaishou_crawl, xiaohongshu_crawl,
    PLAYWRIGHT_AVAILABLE,
)

# ============ 配置 ============
# 主服务地址（唯一对外入口，负责鉴权 + 透传 lead_server 用量接口）
# 生产环境为网站域名（80/443），本地开发默认 127.0.0.1:8080
BACKEND_URL = os.environ.get('LEADAPP_BACKEND', 'http://evwang.top')

# DeepSeek 大模型调用走 llm_server 网关（密钥只存在服务端，前端不持有 key）
# 前端只调主服务 /api/v1/llm/chat，主服务透传到 llm_server(8004)，再转发到上游 DeepSeek
# source 标识 "leadapp" → llm_server 判断为免费（已在 lead_server 付过抓取额度）

# ============ 颜色主题 ============
BG = '#f5f6fa'
CARD = '#ffffff'
PRIMARY = '#4a7cf7'
PRIMARY_HOVER = '#3a6ae5'
TEXT = '#2d3436'
MUTED = '#9ca3af'
BORDER = '#e5e7eb'
SUCCESS = '#10b981'
DANGER = '#ef4444'


# ============ 后端调用 ============
async def backend_send_sms(phone: str):
    """发送短信验证码。"""
    if not phone or len(phone) != 11 or phone[0] != '1':
        return False, '请输入正确的11位手机号', ''
    try:
        async with aiohttp.ClientSession() as session:
            async with session.post(
                f'{BACKEND_URL}/api/v1/sms/send',
                json={'phone': phone, 'scene': 'login'},
                timeout=aiohttp.ClientTimeout(total=10),
            ) as r:
                data = await r.json()
                if data.get('code') == 0:
                    d = data.get('data') or {}
                    mock = d.get('mock_code', '')
                    return True, '验证码已发送', mock
                return False, data.get('message', '发送失败'), ''
    except Exception as e:
        return False, f'连接失败：{e}', ''


async def backend_login(phone: str, sms_code: str):
    """手机号 + 短信验证码登录。"""
    if not phone or not sms_code:
        return False, '', '', '请填写手机号和验证码'
    try:
        async with aiohttp.ClientSession() as session:
            async with session.post(
                f'{BACKEND_URL}/api/v1/auth/login',
                json={'phone': phone, 'sms_code': sms_code},
                timeout=aiohttp.ClientTimeout(total=10),
            ) as r:
                data = await r.json()
                if data.get('code') == 0:
                    d = data.get('data') or {}
                    user = d.get('user') or {}
                    name = user.get('display_name') or user.get('account') or phone
                    return True, name, d.get('access_token', ''), '登录成功'
                return False, '', '', data.get('message', '登录失败')
    except Exception as e:
        return False, '', '', f'主服务连接失败：{e}'


async def backend_consume(token: str, keyword: str, platforms: list):
    """用量扣减。"""
    if not token:
        return False, '登录态失效，请重新登录'
    try:
        async with aiohttp.ClientSession() as session:
            async with session.post(
                f'{BACKEND_URL}/api/v1/leadgen/quota/consume',
                json={'keyword': keyword, 'platforms': platforms},
                headers={'Authorization': f'Bearer {token}'},
                timeout=aiohttp.ClientTimeout(total=10),
            ) as r:
                data = await r.json()
                if data.get('code') == 0:
                    d = data.get('data') or {}
                    return True, d.get('message') or '用量扣减成功'
                return False, data.get('message', '用量不足')
    except Exception as e:
        return False, f'用量服务连接失败：{e}'


async def analyze_leads_with_deepseek(token: str, leads: list):
    """调 llm_server 网关从命中评论中提取结构化线索表格。
    通过主服务 /api/v1/llm/chat 调用，主服务透传到 llm_server(8004)。
    返回 (ok, rows)  rows = [{'user','contact','content'}, ...]
    """
    if not leads:
        return True, []

    # 构造评论清单
    items = []
    for i, l in enumerate(leads, 1):
        items.append({
            'id': i,
            'platform': l.get('platform', ''),
            'user': l.get('username') or l.get('user', ''),
            'content': l.get('comment_text', ''),
        })

    prompt = (
        "你是获客线索分析师。下面是从各大平台抓取到的潜在客户评论列表（JSON）。\n"
        "请从中筛选出真正有价值的线索，提取以下字段，只输出 JSON 数组，不要任何解释或 markdown：\n"
        "- user: 用户昵称\n"
        "- contact: 联系方式（微信/QQ/手机号/邮箱等原文，没有则填空字符串）\n"
        "- content: 评论原文（保留原文，不要改写）\n\n"
        f"评论列表：\n{json.dumps(items, ensure_ascii=False)}\n\n"
        "如果没有联系方式或无明确购买意向的评论，输出空数组 []。"
    )

    try:
        async with aiohttp.ClientSession() as session:
            async with session.post(
                f'{BACKEND_URL}/api/v1/llm/chat',
                headers={
                    'Authorization': f'Bearer {token}',
                    'Content-Type': 'application/json',
                },
                json={
                    'model': 'deepseek-chat',
                    'source': 'leadapp',
                    'temperature': 0.1,
                    'messages': [{'role': 'user', 'content': prompt}],
                },
                timeout=aiohttp.ClientTimeout(total=60),
            ) as r:
                data = await r.json()
                # llm_server 返回的是上游 DeepSeek 的原始响应
                # 上游格式：{choices: [{message: {content: "..."}}]}
                # 但主服务透传时包了一层 {code:0, data:...}，这里要兼容两种格式
                if data.get('code') != 0:
                    err = data.get('message', str(data))
                    return False, f'AI 服务错误: {err}'

                # 主服务透传模式下，data 就是上游响应体
                upstream = data.get('data', data)
                if 'choices' not in upstream:
                    err = upstream.get('error', {}).get('message', str(upstream))
                    return False, f'DeepSeek 错误: {err}'
                content = upstream['choices'][0]['message']['content'].strip()
                # 清理 markdown 包裹
                if content.startswith('```'):
                    content = content.split('\n', 1)[-1].rsplit('```', 1)[0].strip()
                rows = json.loads(content)
                return True, rows
    except Exception as e:
        return False, f'AI 调用失败: {e}'


# ============ 自定义控件 ============
class HoverButton(tk.Button):
    def __init__(self, master, **kw):
        super().__init__(master, **kw)
        self.default_bg = kw.get('bg', PRIMARY)
        self.bind('<Enter>', self.on_enter)
        self.bind('<Leave>', self.on_leave)

    def on_enter(self, e):
        self.config(bg=PRIMARY_HOVER)

    def on_leave(self, e):
        self.config(bg=self.default_bg)


# ============ GUI ============
class LeadApp(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title('获客查询 Agent')
        self.geometry('880x680')
        self.resizable(False, False)
        self.configure(bg=BG)

        # 居中显示
        self.update_idletasks()
        w, h = 880, 680
        x = (self.winfo_screenwidth() - w) // 2
        y = (self.winfo_screenheight() - h) // 2
        self.geometry(f'{w}x{h}+{x}+{y}')

        self.user = ''
        self.token = ''
        self.countdown = 0

        self.show_login()

    def run_async(self, coro, callback=None):
        """在后台线程跑 async 协程，避免阻塞 GUI 主线程。
        callback 收到协程返回值，在主线程执行。"""
        def worker():
            loop = asyncio.new_event_loop()
            try:
                result = loop.run_until_complete(coro)
            finally:
                loop.close()
            if callback is not None:
                self.after(0, lambda: callback(result))
        threading.Thread(target=worker, daemon=True).start()

    # ---------- 登录页 ----------
    def show_login(self):
        for w in self.winfo_children():
            w.destroy()

        # 背景卡片
        card = tk.Frame(self, bg=CARD, width=440, height=420)
        card.place(relx=0.5, rely=0.5, anchor='center')
        card.pack_propagate(False)

        # 标题
        tk.Label(card, text='获客查询 Agent', font=('Arial', 22, 'bold'),
                 bg=CARD, fg=TEXT).pack(pady=(50, 8))
        tk.Label(card, text='多平台评论采集 · 意向客户筛选', font=('Arial', 11),
                 bg=CARD, fg=MUTED).pack(pady=(0, 40))

        # 手机号
        phone_frame = tk.Frame(card, bg=CARD)
        phone_frame.pack(fill='x', padx=50, pady=(0, 15))
        tk.Label(phone_frame, text='手机号', font=('Arial', 10),
                 bg=CARD, fg=MUTED).pack(anchor='w')
        self.phone_entry = tk.Entry(phone_frame, font=('Arial', 14),
                                    bg='#f9fafb', relief='solid', bd=1,
                                    highlightthickness=1, highlightcolor=PRIMARY)
        self.phone_entry.pack(fill='x', pady=(5, 0), ipady=6)

        # 验证码行
        code_frame = tk.Frame(card, bg=CARD)
        code_frame.pack(fill='x', padx=50, pady=(0, 25))
        tk.Label(code_frame, text='验证码', font=('Arial', 10),
                 bg=CARD, fg=MUTED).pack(anchor='w')

        code_row = tk.Frame(card, bg=CARD)
        code_row.pack(fill='x', padx=50, pady=(0, 25))

        self.code_entry = tk.Entry(code_row, font=('Arial', 14),
                                   bg='#f9fafb', relief='solid', bd=1)
        self.code_entry.pack(side='left', fill='x', expand=True, ipady=6)

        self.sms_btn = HoverButton(code_row, text='获取验证码', font=('Arial', 10),
                                   bg=PRIMARY, fg='white', relief='flat',
                                   activebackground=PRIMARY_HOVER,
                                   activeforeground='white', cursor='hand2',
                                   command=self.send_sms)
        self.sms_btn.pack(side='right', padx=(10, 0), ipadx=10, ipady=6)

        # 登录按钮
        HoverButton(card, text='登 录', font=('Arial', 13, 'bold'),
                    bg=PRIMARY, fg='white', relief='flat',
                    activebackground=PRIMARY_HOVER, activeforeground='white',
                    cursor='hand2', command=self.do_login).pack(fill='x', padx=50, ipady=10)

        # 底部提示
        tk.Label(card, text=f'服务地址: {BACKEND_URL}', font=('Arial', 8),
                 bg=CARD, fg=MUTED).pack(side='bottom', pady=10)

    def send_sms(self):
        if self.countdown > 0:
            return
        phone = self.phone_entry.get().strip()
        self.sms_btn.config(state='disabled', text='发送中...')
        self.run_async(backend_send_sms(phone),
                      lambda r: self._on_sms_result(*r))

    def _on_sms_result(self, ok, msg, mock_code):
        if not ok:
            self.sms_btn.config(state='normal', text='获取验证码')
            messagebox.showwarning('提示', msg)
            return
        if mock_code:
            messagebox.showinfo('验证码', f'{msg}\n\n开发模式验证码: {mock_code}')
        # 60秒倒计时
        self.countdown = 60
        self._tick_countdown()

    def _tick_countdown(self):
        if self.countdown <= 0:
            self.sms_btn.config(text='获取验证码', state='normal')
            return
        self.sms_btn.config(text=f'{self.countdown}s 后重发', state='disabled')
        self.countdown -= 1
        self.after(1000, self._tick_countdown)

    def do_login(self):
        phone = self.phone_entry.get().strip()
        code = self.code_entry.get().strip()
        self.run_async(backend_login(phone, code),
                      lambda r: self._on_login_result(*r))

    def _on_login_result(self, ok, user, token, reason):
        if not ok:
            messagebox.showerror('登录失败', reason)
            return
        self.user = user
        self.token = token
        self.show_main()

    # ---------- 主界面 ----------
    def show_main(self):
        for w in self.winfo_children():
            w.destroy()

        # 顶部导航栏
        nav = tk.Frame(self, bg=CARD, height=56)
        nav.pack(fill='x')
        nav.pack_propagate(False)

        tk.Label(nav, text='获客查询 Agent', font=('Arial', 14, 'bold'),
                 bg=CARD, fg=TEXT).pack(side='left', padx=20)

        tk.Label(nav, text=f'👤 {self.user}', font=('Arial', 10),
                 bg=CARD, fg=MUTED).pack(side='right', padx=20)

        tk.Frame(self, bg=BORDER, height=1).pack(fill='x')

        # 左侧控制面板
        left = tk.Frame(self, bg=CARD, width=320)
        left.pack(side='left', fill='y', padx=(0, 1))
        left.pack_propagate(False)

        # 关键词
        tk.Label(left, text='关键词', font=('Arial', 10, 'bold'),
                 bg=CARD, fg=TEXT).pack(anchor='w', padx=20, pady=(20, 5))
        self.keyword_entry = tk.Entry(left, font=('Arial', 12),
                                      bg='#f9fafb', relief='solid', bd=1)
        self.keyword_entry.pack(fill='x', padx=20, ipady=6)

        # 命中词
        tk.Label(left, text='命中词（每行一个）', font=('Arial', 10, 'bold'),
                 bg=CARD, fg=TEXT).pack(anchor='w', padx=20, pady=(15, 5))
        self.hit_text = tk.Text(left, font=('Arial', 11), height=5,
                                bg='#f9fafb', relief='solid', bd=1)
        self.hit_text.insert('1.0', '多少钱\n怎么联系\n价格')
        self.hit_text.pack(fill='x', padx=20)

        # 平台选择
        tk.Label(left, text='抓取平台', font=('Arial', 10, 'bold'),
                 bg=CARD, fg=TEXT).pack(anchor='w', padx=20, pady=(15, 5))
        plat_frame = tk.Frame(left, bg=CARD)
        plat_frame.pack(fill='x', padx=20)
        self.plat_vars = {}
        for p in PLATFORMS:
            var = tk.BooleanVar(value=(p == 'bilibili'))
            self.plat_vars[p] = var
            tk.Checkbutton(plat_frame, text=p, variable=var,
                           bg=CARD, font=('Arial', 10)).pack(anchor='w')

        # 评论数
        tk.Label(left, text='每视频评论数', font=('Arial', 10, 'bold'),
                 bg=CARD, fg=TEXT).pack(anchor='w', padx=20, pady=(15, 5))
        self.max_comments = tk.Entry(left, font=('Arial', 12),
                                     bg='#f9fafb', relief='solid', bd=1)
        self.max_comments.insert(0, '50')
        self.max_comments.pack(fill='x', padx=20, ipady=6)

        # 开始按钮
        HoverButton(left, text='🚀  开始抓取', font=('Arial', 12, 'bold'),
                    bg=PRIMARY, fg='white', relief='flat',
                    activebackground=PRIMARY_HOVER, activeforeground='white',
                    cursor='hand2', command=self.start_crawl).pack(fill='x', padx=20, pady=25, ipady=8)

        # 右侧：上=日志，下=线索表格
        right = tk.Frame(self, bg=BG)
        right.pack(side='right', fill='both', expand=True)

        tk.Label(right, text='运行日志', font=('Arial', 10, 'bold'),
                 bg=BG, fg=MUTED).pack(anchor='w', padx=20, pady=(15, 5))

        self.status_text = scrolledtext.ScrolledText(right, font=('Consolas', 10),
                                                    bg=CARD, relief='flat',
                                                    fg=TEXT, wrap='word', height=8)
        self.status_text.pack(fill='x', padx=20, pady=(0, 10))
        self.status_text.config(state='disabled')

        tk.Label(right, text='线索表格（DeepSeek 提取）', font=('Arial', 10, 'bold'),
                 bg=BG, fg=MUTED).pack(anchor='w', padx=20, pady=(5, 5))

        # 表格：用户 / 联系方式 / 内容
        table_frame = tk.Frame(right, bg=CARD, relief='flat')
        table_frame.pack(fill='both', expand=True, padx=20, pady=(0, 20))

        cols = ('user', 'contact', 'content')
        self.tree = ttk.Treeview(table_frame, columns=cols, show='headings')
        self.tree.heading('user', text='用户')
        self.tree.heading('contact', text='联系方式')
        self.tree.heading('content', text='内容')
        self.tree.column('user', width=120, minwidth=80)
        self.tree.column('contact', width=150, minwidth=100)
        self.tree.column('content', width=320, minwidth=150)

        vsb = ttk.Scrollbar(table_frame, orient='vertical', command=self.tree.yview)
        self.tree.configure(yscrollcommand=vsb.set)
        self.tree.pack(side='left', fill='both', expand=True)
        vsb.pack(side='right', fill='y')

    def start_crawl(self):
        keyword = self.keyword_entry.get().strip()
        if not keyword:
            messagebox.showwarning('提示', '请输入关键词')
            return

        platforms = [p for p, v in self.plat_vars.items() if v.get()]
        if not platforms:
            messagebox.showwarning('提示', '请选择至少一个平台')
            return

        hit_keywords = [k.strip() for k in self.hit_text.get('1.0', 'end').split('\n') if k.strip()]
        if not hit_keywords:
            hit_keywords = ['多少钱', '怎么联系', '价格']

        try:
            max_comments = int(self.max_comments.get())
        except:
            max_comments = 50

        async def _crawl():
            ok, reason = await backend_consume(self.token, keyword, platforms)
            if not ok:
                self.after(0, lambda: messagebox.showerror('用量不足', reason))
                return
            self.after(0, lambda: self.log(f'✓ {reason}'))

            self.after(0, lambda: self.log(f'开始抓取: {keyword} | 平台: {platforms}'))
            scanned = 0
            leads = []

            if 'bilibili' in platforms:
                async with aiohttp.ClientSession() as session:
                    vids, ls = await bilibili_search(session, keyword, hit_keywords, max_comments)
                    scanned += len(vids)
                    leads.extend(ls)
                    self.after(0, lambda: self.log(f'B站: 扫描 {len(vids)} 视频, 命中 {len(ls)} 条'))

            for p, fn in (('douyin', douyin_crawl), ('kuaishou', kuaishou_crawl), ('xiaohongshu', xiaohongshu_crawl)):
                if p in platforms and PLAYWRIGHT_AVAILABLE:
                    vids, ls = await fn(keyword, hit_keywords, max_comments)
                    scanned += len(vids)
                    leads.extend(ls)
                    self.after(0, lambda p=p, v=len(vids), l=len(ls): self.log(f'{p}: 扫描 {v} 视频, 命中 {l} 条'))

            self.after(0, lambda: self.log(f'\n=== 抓取完成 ==='))
            self.after(0, lambda: self.log(f'总扫描: {scanned} 视频, 总命中: {len(leads)} 条'))
            for i, lead in enumerate(leads[:20], 1):
                self.after(0, lambda i=i, lead=lead: self.log(f'{i}. [{lead.get("platform","")}] {lead.get("comment_text","")[:80]}'))
            if len(leads) > 20:
                self.after(0, lambda n=len(leads)-20: self.log(f'... 还有 {n} 条未显示'))

            # 调 llm_server 网关提取结构化线索表格（走主服务透传，密钥不暴露给前端）
            if leads:
                self.after(0, lambda: self.log(f'\n🤖 正在调用 AI 分析线索...'))
                ok, rows = await analyze_leads_with_deepseek(self.token, leads)
                if not ok:
                    self.after(0, lambda m=rows: self.log(f'⚠ {m}'))
                    return
                self.after(0, lambda: self._fill_table(rows))
                self.after(0, lambda n=len(rows): self.log(f'✓ DeepSeek 提取 {n} 条线索'))
            else:
                self.after(0, lambda: self.log('无命中评论，跳过 AI 分析'))

        self.run_async(_crawl())

    def _fill_table(self, rows: list):
        """把 DeepSeek 提取的线索填入表格。"""
        # 清空旧数据
        for item in self.tree.get_children():
            self.tree.delete(item)
        # 填新数据
        for r in rows:
            self.tree.insert('', 'end', values=(
                r.get('user', ''),
                r.get('contact', ''),
                r.get('content', ''),
            ))

    def log(self, msg: str):
        self.status_text.config(state='normal')
        self.status_text.insert('end', msg + '\n')
        self.status_text.see('end')
        self.status_text.config(state='disabled')


if __name__ == '__main__':
    app = LeadApp()
    app.mainloop()