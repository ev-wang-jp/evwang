import asyncio
import os
import time
from pathlib import Path

from fastapi import FastAPI, Request, Form
from fastapi.responses import HTMLResponse, RedirectResponse, JSONResponse
from fastapi.staticfiles import StaticFiles
from fastapi.templating import Jinja2Templates

from crawler import (
    tasks, next_task_id, run_task, get_platform_status, PLATFORMS,
    login_jobs, login_platform, get_login_status, LOGIN_URLS,
)

app = FastAPI(title='获客查询 Agent')

BASE_DIR = Path(__file__).parent
app.mount('/static', StaticFiles(directory=BASE_DIR / 'static'), name='static')
templates = Jinja2Templates(directory=str(BASE_DIR / 'templates'))

# ============ 后端服务地址（待后端就绪后配置；留空则走本地 mock 占位）============
# 例: set LEADAPP_BACKEND=http://127.0.0.1:9000
BACKEND_URL = os.environ.get('LEADAPP_BACKEND', '')


# ============ 后端鉴权 / 用量限制子服务（占位，待后端就绪后替换为真实HTTP调用）============
async def backend_login(phone: str, sms_code: str):
    """登录鉴权。后端未对接（BACKEND_URL 为空）时 mock 放行。
    后端就绪后改为 POST {BACKEND_URL}/auth/login。
    返回 (ok, user, token, reason)
    """
    if not phone or not sms_code:
        return False, '', '', '请填写手机号和验证码'
    if not BACKEND_URL:
        return True, phone, 'mock-token', '本地模式：未对接后端，任意验证码可登录'
    # TODO: 对接后端鉴权服务
    return True, phone, 'mock-token', '已对接后端'


async def backend_consume(phone: str, keyword: str, platforms: list):
    """用量扣减/校验：每次抓取消耗一次，首次免费、后续收费。
    后端未对接时 mock 放行。后端就绪后改为 POST {BACKEND_URL}/quota/consume。
    返回 (ok, reason)
    """
    if not BACKEND_URL:
        return True, '本地模式：未对接后端，本次免费放行'
    # TODO: 对接后端用量限制子服务
    return True, '已对接后端'


# ============ 页面路由 ============
@app.get('/', response_class=HTMLResponse)
async def index(request: Request):
    user = request.cookies.get('lead_user')
    if not user:
        return RedirectResponse('/login')
    return templates.TemplateResponse('index.html', {
        'request': request,
        'user': user,
        'error': None,
        'platform_status': get_platform_status(),
        'platforms': PLATFORMS,
        'tasks': sorted(tasks.values(), key=lambda t: t['id'], reverse=True)
    })


@app.get('/login', response_class=HTMLResponse)
async def login_page(request: Request):
    return templates.TemplateResponse('login.html', {'request': request, 'error': None})


@app.post('/login')
async def login(phone: str = Form(...), sms_code: str = Form(...)):
    ok, user, token, reason = await backend_login(phone, sms_code)
    if not ok:
        return templates.TemplateResponse('login.html', {'request': request, 'error': reason}, status_code=401)
    resp = RedirectResponse('/', status_code=302)
    resp.set_cookie('lead_user', user, max_age=86400)
    resp.set_cookie('lead_token', token, max_age=86400)
    return resp


@app.get('/logout')
async def logout():
    resp = RedirectResponse('/login')
    resp.delete_cookie('lead_user')
    resp.delete_cookie('lead_token')
    return resp


@app.post('/tasks')
async def create_task(
    request: Request,
    keyword: str = Form(...),
    platforms: str = Form(''),
    hit_keywords: str = Form(''),
    max_comments: int = Form(50)
):
    user = request.cookies.get('lead_user')
    if not user:
        return RedirectResponse('/login')

    platform_list = [p.strip() for p in platforms.split(',') if p.strip()]
    keyword_list = [k.strip() for k in hit_keywords.split('\n') if k.strip()]
    if not keyword_list:
        keyword_list = ['多少钱', '怎么联系', '价格']

    # 调用前先经后端用量校验（首次免费、后续收费）；不通过则不进入抓取
    ok, reason = await backend_consume(user, keyword, platform_list)
    if not ok:
        return templates.TemplateResponse('index.html', {
            'request': request, 'user': user, 'error': reason,
            'platform_status': get_platform_status(), 'platforms': PLATFORMS,
            'tasks': sorted(tasks.values(), key=lambda t: t['id'], reverse=True)
        }, status_code=402)

    task_id = next_task_id()
    tasks[task_id] = {
        'id': task_id,
        'keyword': keyword,
        'platforms': platform_list,
        'hit_keywords': keyword_list,
        'max_comments': max_comments,
        'status': 'pending',
        'progress': {'scanned_videos': 0, 'hit_comments': 0},
        'leads': [],
        'created_at': time.strftime('%Y-%m-%d %H:%M:%S')
    }

    asyncio.create_task(run_task(task_id, keyword, platform_list, keyword_list, max_comments))
    return RedirectResponse(f'/tasks/{task_id}/progress')


@app.get('/tasks/{task_id}/progress', response_class=HTMLResponse)
async def progress_page(request: Request, task_id: int):
    user = request.cookies.get('lead_user')
    if not user:
        return RedirectResponse('/login')
    task = tasks.get(task_id)
    if not task:
        return RedirectResponse('/')
    return templates.TemplateResponse('progress.html', {
        'request': request, 'task': task, 'user': user
    })


@app.get('/tasks/{task_id}/result', response_class=HTMLResponse)
async def result_page(request: Request, task_id: int):
    user = request.cookies.get('lead_user')
    if not user:
        return RedirectResponse('/login')
    task = tasks.get(task_id)
    if not task:
        return RedirectResponse('/')
    return templates.TemplateResponse('result.html', {
        'request': request, 'task': task, 'user': user
    })


@app.get('/api/tasks/{task_id}/status')
async def task_status(task_id: int):
    task = tasks.get(task_id)
    if not task:
        return JSONResponse({'error': 'not found'}, status_code=404)
    return JSONResponse({
        'id': task['id'],
        'status': task['status'],
        'progress': task['progress'],
        'lead_count': len(task['leads'])
    })


@app.get('/api/platforms/status')
async def platforms_status():
    """各平台登录/cookie 状态，供前端展示 token 是否失效。"""
    return JSONResponse(get_platform_status())


@app.post('/login/{platform}/start')
async def start_platform_login(request: Request, platform: str):
    user = request.cookies.get('lead_user')
    if not user:
        return RedirectResponse('/login')
    if platform not in LOGIN_URLS:
        return RedirectResponse('/')
    asyncio.create_task(login_platform(platform))
    return RedirectResponse('/')


@app.get('/api/login/{platform}/status')
async def platform_login_status(platform: str):
    return JSONResponse(get_login_status(platform))


if __name__ == '__main__':
    import uvicorn
    uvicorn.run(app, host='127.0.0.1', port=8000)