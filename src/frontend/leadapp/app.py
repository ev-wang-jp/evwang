import asyncio
import time
from pathlib import Path

from fastapi import FastAPI, Request, Form
from fastapi.responses import HTMLResponse, RedirectResponse, JSONResponse
from fastapi.staticfiles import StaticFiles
from fastapi.templating import Jinja2Templates

from crawler import tasks, next_task_id, run_task

app = FastAPI(title='获客查询 Agent')

BASE_DIR = Path(__file__).parent
app.mount('/static', StaticFiles(directory=BASE_DIR / 'static'), name='static')
templates = Jinja2Templates(directory=str(BASE_DIR / 'templates'))

# 简单会话（内存）
session_user = {}


@app.get('/', response_class=HTMLResponse)
async def index(request: Request):
    user = request.cookies.get('lead_user')
    if not user:
        return RedirectResponse('/login')
    return templates.TemplateResponse('index.html', {
        'request': request,
        'user': user,
        'tasks': sorted(tasks.values(), key=lambda t: t['id'], reverse=True)
    })


@app.get('/login', response_class=HTMLResponse)
async def login_page(request: Request):
    return templates.TemplateResponse('login.html', {'request': request})


@app.post('/login')
async def login(phone: str = Form(...), sms_code: str = Form(...)):
    if not phone or not sms_code:
        return HTMLResponse('请填写手机号和验证码', status_code=400)
    resp = RedirectResponse('/', status_code=302)
    resp.set_cookie('lead_user', phone, max_age=86400)
    return resp


@app.get('/logout')
async def logout():
    resp = RedirectResponse('/login')
    resp.delete_cookie('lead_user')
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
        'request': request,
        'task': task,
        'user': user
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
        'request': request,
        'task': task,
        'user': user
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


if __name__ == '__main__':
    import uvicorn
    uvicorn.run(app, host='127.0.0.1', port=8000)