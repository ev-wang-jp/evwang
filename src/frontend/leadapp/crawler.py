import asyncio
import hashlib
import json
import time
import urllib.parse
import os
from pathlib import Path

import aiohttp

try:
    from playwright.async_api import async_playwright
    PLAYWRIGHT_AVAILABLE = True
except ImportError:
    PLAYWRIGHT_AVAILABLE = False

# ============ 全局状态 ============
tasks = {}
task_counter = 0

# 浏览器单例
_browser = None
_playwright = None
_cookies_dir = Path(__file__).parent / 'cookies'
_cookies_dir.mkdir(exist_ok=True)


def next_task_id():
    global task_counter
    task_counter += 1
    return task_counter


# 意向分级：命中强意向词（直接询价/求购）为 hot，其余命中为 warm
STRONG_INTENT_WORDS = {
    '多少钱', '价格', '怎么联系', '怎么买', '购买', '报价',
    '费用', '链接', '哪里买', '怎么获取', '如何购买',
}

def _intent_level(hit: str) -> str:
    return 'hot' if hit in STRONG_INTENT_WORDS else 'warm'


# ============ B站 WBI 签名 ============
MIXIN_KEY_ENC_TAB = [
    46, 47, 18, 2, 53, 8, 23, 32, 15, 50, 10, 31, 58, 3, 45, 35,
    27, 43, 5, 49, 39, 21, 29, 51, 11, 1, 42, 20, 28, 55, 37, 6,
    16, 40, 56, 17, 44, 34, 25, 36, 19, 41, 52, 13, 7, 38, 9, 14,
    24, 30, 12, 48, 54, 33, 57, 70, 22, 61, 83, 64, 91, 68, 76]

WBI_KEY = None
WBI_KEY_TS = 0


def get_mixin_key(orig: str) -> str:
    return reduce(lambda s, i: s + orig[i], MIXIN_KEY_ENC_TAB, '')[:32]


from functools import reduce


async def fetch_wbi_key(session: aiohttp.ClientSession):
    global WBI_KEY, WBI_KEY_TS
    if WBI_KEY and time.time() - WBI_KEY_TS < 3600:
        return WBI_KEY
    headers = {'User-Agent': 'Mozilla/5.0', 'Referer': 'https://www.bilibili.com'}
    async with session.get('https://api.bilibili.com/x/web-interface/nav', headers=headers) as r:
        data = await r.json()
        wbi_img = data['data']['wbi_img']
        img = wbi_img['img_url'].rsplit('/', 1)[-1].split('.')[0]
        sub = wbi_img['sub_url'].rsplit('/', 1)[-1].split('.')[0]
        WBI_KEY = get_mixin_key(img + sub)
        WBI_KEY_TS = time.time()
        return WBI_KEY


def wbi_sign(params: dict, mixin_key: str) -> dict:
    params = dict(params)
    params['wts'] = int(time.time())
    query = urllib.parse.urlencode(
        {k: ''.join(c for c in str(v) if c not in "!'()*") for k, v in sorted(params.items())}
    )
    params['w_rid'] = hashlib.md5((query + mixin_key).encode()).hexdigest()
    return params


async def bilibili_search(session, keyword, hit_keywords, max_comments):
    mixin_key = await fetch_wbi_key(session)
    headers = {'User-Agent': 'Mozilla/5.0', 'Referer': 'https://search.bilibili.com'}
    params = wbi_sign({'search_type': 'video', 'keyword': keyword, 'page': 1, 'page_size': 10}, mixin_key)
    async with session.get('https://api.bilibili.com/x/web-interface/search/type', params=params, headers=headers) as r:
        data = await r.json()
    videos = []
    for item in data.get('data', {}).get('result', [])[:5]:
        videos.append({
            'video_id': item['bvid'],
            'title': item['title'].replace('<em class="keyword">', '').replace('</em>', ''),
            'author': item.get('author', ''),
            'url': f"https://www.bilibili.com/video/{item['bvid']}",
            'publish_time': item.get('pubdate', 0)
        })

    results = []
    for v in videos:
        c_params = wbi_sign({'type': 1, 'oid': v['video_id'], 'sort': 2, 'ps': max_comments}, mixin_key)
        try:
            async with session.get('https://api.bilibili.com/x/v2/reply/wbi/main', params=c_params, headers=headers) as r:
                cdata = await r.json()
            replies = cdata.get('data', {}).get('replies', []) or []
            for rep in replies:
                text = rep['content']['message']
                hit = next((kw for kw in hit_keywords if kw in text), '')
                if not hit:
                    continue
                results.append({
                    'platform': 'bilibili',
                    'video_id': v['video_id'],
                    'video_title': v['title'],
                    'video_url': v['url'],
                    'video_author': v['author'],
                    'comment_user': rep['member']['uname'],
                    'comment_user_uid': rep['member']['mid'],
                    'comment_text': text,
                    'comment_time': time.strftime('%Y-%m-%d %H:%M', time.localtime(rep['ctime'])),
                    'matched_keyword': hit,
                    'intent_level': _intent_level(hit)
                })
        except Exception as e:
            print(f'[bilibili] comment error: {e}')
        await asyncio.sleep(1)
    return videos, results


# ============ Playwright 浏览器管理 ============
async def get_browser():
    global _browser, _playwright
    if not PLAYWRIGHT_AVAILABLE:
        raise RuntimeError('playwright not installed')
    if _browser is None or not _browser.is_connected():
        _playwright = await async_playwright().start()
        _browser = await _playwright.chromium.launch(headless=True)
    return _browser


def load_cookie(platform):
    f = _cookies_dir / f'{platform}.json'
    if f.exists():
        return json.loads(f.read_text())
    return None


# ============ 平台登录状态 ============
PLATFORMS = {
    'bilibili': 'B站',
    'douyin': '抖音',
    'kuaishou': '快手',
    'xiaohongshu': '小红书',
}


def get_platform_status():
    """返回各平台登录/cookie 状态，供前端展示 token 是否失效。"""
    status = {}
    for key, name in PLATFORMS.items():
        f = _cookies_dir / f'{key}.json'
        if key == 'bilibili':
            status[key] = {'name': name, 'logged_in': True, 'note': '匿名API（WBI签名），无需扫码'}
        elif f.exists():
            status[key] = {'name': name, 'logged_in': True, 'note': '已保存cookie，抓取时校验是否失效'}
        else:
            status[key] = {'name': name, 'logged_in': False, 'note': '未登录，首次使用需扫码'}
    return status


# ============ 平台扫码登录（headful，用户手动扫码）============
LOGIN_URLS = {
    'douyin': 'https://www.douyin.com/',
    'kuaishou': 'https://www.kuaishou.com/',
    'xiaohongshu': 'https://www.xiaohongshu.com/',
}
# 登录成功标志 cookie：storage_state 中出现即视为已登录
LOGIN_COOKIE_MARK = {
    'douyin': 'sessionid',
    'kuaishou': 'userId',
    'xiaohongshu': 'web_session',
}

login_jobs = {}


def get_login_status(platform):
    return login_jobs.get(platform, {'status': 'idle', 'message': ''})


async def login_platform(platform):
    """弹出有头浏览器让用户扫码，检测到登录成功 cookie 后保存 storage_state。"""
    login_jobs[platform] = {'status': 'waiting', 'message': '请在弹出的浏览器中扫码登录…'}
    if not PLAYWRIGHT_AVAILABLE:
        login_jobs[platform] = {'status': 'failed', 'message': 'playwright 未安装，无法扫码'}
        return
    pw = None
    browser = None
    try:
        pw = await async_playwright().start()
        browser = await pw.chromium.launch(headless=False)
        ctx = await browser.new_context(
            user_agent='Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36',
            locale='zh-CN',
            viewport={'width': 1280, 'height': 800},
        )
        page = await ctx.new_page()
        await page.goto(LOGIN_URLS[platform], wait_until='networkidle', timeout=60000)
        mark = LOGIN_COOKIE_MARK[platform]
        deadline = time.time() + 180
        logged = False
        while time.time() < deadline:
            await asyncio.sleep(3)
            state = await ctx.storage_state()
            cookies = {c['name'] for c in state.get('cookies', [])}
            if mark in cookies:
                logged = True
                break
        if logged:
            await ctx.storage_state(path=str(_cookies_dir / f'{platform}.json'))
            login_jobs[platform] = {'status': 'done', 'message': '登录成功，cookie 已保存'}
        else:
            login_jobs[platform] = {'status': 'timeout', 'message': '3 分钟内未检测到登录，请重试'}
    except Exception as e:
        login_jobs[platform] = {'status': 'failed', 'message': f'扫码失败：{e}'}
    finally:
        if browser:
            try:
                await browser.close()
            except Exception:
                pass
        if pw:
            try:
                await pw.stop()
            except Exception:
                pass


async def new_context(platform):
    browser = await get_browser()
    opts = {
        'user_agent': 'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36',
        'locale': 'zh-CN',
        'viewport': {'width': 1920, 'height': 1080}
    }
    storage = load_cookie(platform)
    if storage:
        opts['storage_state'] = storage
        print(f'[{platform}] using saved cookie')
    return await browser.new_context(**opts)


async def douyin_crawl(keyword, hit_keywords, max_comments):
    ctx = await new_context('douyin')
    videos = []
    results = []
    try:
        page = await ctx.new_page()
        await page.goto(f'https://www.douyin.com/search/{urllib.parse.quote(keyword)}?type=video',
                        wait_until='networkidle', timeout=45000)
        await page.wait_for_timeout(4000)

        videos = await page.evaluate('''() => {
            const items = document.querySelectorAll('div[class*="search-result"] li, div[class*="video-card"], div[class*="search-card"]');
            const out = [];
            for (const el of items) {
                const linkEl = el.querySelector('a[href*="/video/"]');
                const titleEl = el.querySelector('p[class*="title"], span[class*="desc"], a[class*="title"]');
                const authorEl = el.querySelector('span[class*="author"], p[class*="user"], a[class*="name"]');
                if (!linkEl) continue;
                const href = linkEl.getAttribute('href') || '';
                const m = href.match(/\\/video\\/(\\d+)/);
                out.push({
                    video_id: m ? m[1] : href,
                    title: (titleEl?.textContent || '').trim().slice(0, 100),
                    author: (authorEl?.textContent || '').trim(),
                    url: href.startsWith('http') ? href : `https:${href}`,
                    publish_time: ''
                });
            }
            return out;
        }''')
        print(f'[douyin] found {len(videos)} videos')

        for v in videos[:5]:
            cpage = await ctx.new_page()
            try:
                await cpage.goto(v['url'], wait_until='networkidle', timeout=45000)
                await cpage.wait_for_timeout(3000)
                for _ in range(4):
                    await cpage.evaluate('window.scrollBy(0, 1000)')
                    await cpage.wait_for_timeout(1500)
                comments = await cpage.evaluate(f'''() => {{
                    const items = document.querySelectorAll('div[class*="comment-item"], div[class*="comment"]');
                    const out = [];
                    for (const el of items) {{
                        const textEl = el.querySelector('span[class*="content"], p[class*="text"], div[class*="comment-content"]');
                        const userEl = el.querySelector('span[class*="name"], a[class*="user"], div[class*="author"]');
                        if (!textEl) continue;
                        const text = textEl.textContent.trim();
                        if (!text || text.length < 4) continue;
                        out.push({{ user: (userEl?.textContent || '').trim(), text }});
                        if (out.length >= {max_comments}) break;
                    }}
                    return out;
                }}''')
                for c in comments:
                    hit = next((kw for kw in hit_keywords if kw in c['text']), '')
                    if hit:
                        results.append({
                            'platform': 'douyin',
                            'video_id': v['video_id'],
                            'video_title': v['title'],
                            'video_url': v['url'],
                            'video_author': v['author'],
                            'comment_user': c['user'],
                            'comment_text': c['text'],
                            'matched_keyword': hit,
                            'intent_level': _intent_level(hit)
                        })
            finally:
                await cpage.close()
            await asyncio.sleep(2)
    finally:
        await ctx.close()
    return videos, results


async def kuaishou_crawl(keyword, hit_keywords, max_comments):
    ctx = await new_context('kuaishou')
    videos = []
    results = []
    try:
        page = await ctx.new_page()
        await page.goto(f'https://www.kuaishou.com/search/video?searchKey={urllib.parse.quote(keyword)}',
                        wait_until='networkidle', timeout=45000)
        await page.wait_for_timeout(4000)

        videos = await page.evaluate('''() => {
            const items = document.querySelectorAll('div[class*="video-item"], li[class*="videoCard"], div[class*="search-item"]');
            const out = [];
            for (const el of items) {
                const linkEl = el.querySelector('a[href*="/short-video/"]');
                const titleEl = el.querySelector('span[class*="title"], div[class*="caption"], a[class*="title"]');
                const authorEl = el.querySelector('span[class*="name"], a[class*="author"]');
                if (!linkEl) continue;
                const href = linkEl.getAttribute('href') || '';
                out.push({
                    video_id: href,
                    title: (titleEl?.textContent || '').trim().slice(0, 100),
                    author: (authorEl?.textContent || '').trim(),
                    url: href.startsWith('http') ? href : `https://www.kuaishou.com${href}`,
                    publish_time: ''
                });
            }
            return out;
        }''')
        print(f'[kuaishou] found {len(videos)} videos')

        for v in videos[:5]:
            cpage = await ctx.new_page()
            try:
                await cpage.goto(v['url'], wait_until='networkidle', timeout=45000)
                await cpage.wait_for_timeout(3000)
                for _ in range(3):
                    await cpage.evaluate('window.scrollBy(0, 1000)')
                    await cpage.wait_for_timeout(1500)
                comments = await cpage.evaluate(f'''() => {{
                    const items = document.querySelectorAll('div[class*="comment-item"], div[class*="commentContent"], div[class*="comment"]');
                    const out = [];
                    for (const el of items) {{
                        const textEl = el.querySelector('span[class*="text"], p[class*="content"], div[class*="comment-content"]');
                        const userEl = el.querySelector('span[class*="name"], a[class*="user"], div[class*="author"]');
                        if (!textEl) continue;
                        const text = textEl.textContent.trim();
                        if (!text || text.length < 4) continue;
                        out.push({{ user: (userEl?.textContent || '').trim(), text }});
                        if (out.length >= {max_comments}) break;
                    }}
                    return out;
                }}''')
                for c in comments:
                    hit = next((kw for kw in hit_keywords if kw in c['text']), '')
                    if hit:
                        results.append({
                            'platform': 'kuaishou',
                            'video_id': v['video_id'],
                            'video_title': v['title'],
                            'video_url': v['url'],
                            'video_author': v['author'],
                            'comment_user': c['user'],
                            'comment_text': c['text'],
                            'matched_keyword': hit,
                            'intent_level': _intent_level(hit)
                        })
            finally:
                await cpage.close()
            await asyncio.sleep(2)
    finally:
        await ctx.close()
    return videos, results


async def xiaohongshu_crawl(keyword, hit_keywords, max_comments):
    ctx = await new_context('xiaohongshu')
    videos = []
    results = []
    try:
        page = await ctx.new_page()
        await page.goto(f'https://www.xiaohongshu.com/search_result?keyword={urllib.parse.quote(keyword)}&source=web_explore_feed',
                        wait_until='networkidle', timeout=45000)
        await page.wait_for_timeout(4000)

        videos = await page.evaluate('''() => {
            const items = document.querySelectorAll('section[class*="note-item"], div[class*="note"], div[class*="search-item"]');
            const out = [];
            for (const el of items) {
                const linkEl = el.querySelector('a[href*="/search_result/"], a[href*="/explore/"]');
                const titleEl = el.querySelector('span[class*="title"], div[class*="title"], a[class*="title"]');
                const authorEl = el.querySelector('span[class*="name"], a[class*="author"]');
                if (!linkEl) continue;
                const href = linkEl.getAttribute('href') || '';
                out.push({
                    video_id: href,
                    title: (titleEl?.textContent || '').trim().slice(0, 100),
                    author: (authorEl?.textContent || '').trim(),
                    url: href.startsWith('http') ? href : `https://www.xiaohongshu.com${href}`,
                    publish_time: ''
                });
            }
            return out;
        }''')
        print(f'[xiaohongshu] found {len(videos)} videos')

        for v in videos[:5]:
            cpage = await ctx.new_page()
            try:
                await cpage.goto(v['url'], wait_until='networkidle', timeout=45000)
                await cpage.wait_for_timeout(3000)
                for _ in range(3):
                    await cpage.evaluate('window.scrollBy(0, 1000)')
                    await cpage.wait_for_timeout(1500)
                comments = await cpage.evaluate(f'''() => {{
                    const items = document.querySelectorAll('div[class*="comment-item"], div[class*="comment"]');
                    const out = [];
                    for (const el of items) {{
                        const textEl = el.querySelector('span[class*="content"], p[class*="text"], div[class*="comment-content"]');
                        const userEl = el.querySelector('span[class*="name"], a[class*="user"], div[class*="author"]');
                        if (!textEl) continue;
                        const text = textEl.textContent.trim();
                        if (!text || text.length < 4) continue;
                        out.push({{ user: (userEl?.textContent || '').trim(), text }});
                        if (out.length >= {max_comments}) break;
                    }}
                    return out;
                }}''')
                for c in comments:
                    hit = next((kw for kw in hit_keywords if kw in c['text']), '')
                    if hit:
                        results.append({
                            'platform': 'xiaohongshu',
                            'video_id': v['video_id'],
                            'video_title': v['title'],
                            'video_url': v['url'],
                            'video_author': v['author'],
                            'comment_user': c['user'],
                            'comment_text': c['text'],
                            'matched_keyword': hit,
                            'intent_level': _intent_level(hit)
                        })
            finally:
                await cpage.close()
            await asyncio.sleep(2)
    finally:
        await ctx.close()
    return videos, results


# ============ 任务执行 ============
async def run_task(task_id, keyword, platforms, hit_keywords, max_comments):
    task = tasks[task_id]
    task['status'] = 'running'
    total_scanned = 0
    all_leads = []

    try:
        if 'bilibili' in platforms:
            async with aiohttp.ClientSession() as session:
                vids, leads = await bilibili_search(session, keyword, hit_keywords, max_comments)
                total_scanned += len(vids)
                all_leads.extend(leads)
                task['progress']['scanned_videos'] = total_scanned
                task['progress']['hit_comments'] = len(all_leads)

        if 'douyin' in platforms:
            if PLAYWRIGHT_AVAILABLE:
                vids, leads = await douyin_crawl(keyword, hit_keywords, max_comments)
                total_scanned += len(vids)
                all_leads.extend(leads)
            else:
                print('[douyin] skipped: playwright not installed')

        if 'kuaishou' in platforms:
            if PLAYWRIGHT_AVAILABLE:
                vids, leads = await kuaishou_crawl(keyword, hit_keywords, max_comments)
                total_scanned += len(vids)
                all_leads.extend(leads)
            else:
                print('[kuaishou] skipped: playwright not installed')

        if 'xiaohongshu' in platforms:
            if PLAYWRIGHT_AVAILABLE:
                vids, leads = await xiaohongshu_crawl(keyword, hit_keywords, max_comments)
                total_scanned += len(vids)
                all_leads.extend(leads)
            else:
                print('[xiaohongshu] skipped: playwright not installed')

        task['progress']['scanned_videos'] = total_scanned
        task['progress']['hit_comments'] = len(all_leads)

        task['leads'] = all_leads
        task['status'] = 'done'
        print(f'[task {task_id}] done: {total_scanned} videos, {len(all_leads)} leads')
    except Exception as e:
        task['status'] = 'failed'
        task['error'] = str(e)
        print(f'[task {task_id}] failed: {e}')