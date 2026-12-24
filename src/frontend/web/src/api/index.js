import http from './http'

// ===== 鉴权 =====
export const login = (payload) =>
  http.post('/auth/login', payload).then((r) => r.data.data)
export const refresh = (refreshToken) =>
  http.post('/auth/refresh', { refresh_token: refreshToken }).then((r) => r.data.data)
export const logoutApi = () => http.post('/auth/logout').then((r) => r.data.data)
export const me = () => http.get('/auth/me').then((r) => r.data.data)
export const updateProfile = (payload) =>
  http.put('/me/profile', payload).then((r) => r.data.data)
export const uploadAvatar = (file, filename) => {
  const params = new URLSearchParams()
  if (filename) params.set('filename', filename)
  return http.post(`/me/avatar?${params.toString()}`, file, {
    headers: { 'Content-Type': 'application/octet-stream' }
  }).then((r) => r.data.data)
}
export const avatarUrl = (id) => `/api/v1/users/avatar?id=${id}`

// ===== 用户 =====
export const listUsers = (q) =>
  http.get('/users', { params: { q } }).then((r) => r.data.data)
export const createUser = (payload) =>
  http.post('/users', payload).then((r) => r.data.data)
export const updateUser = (uid, payload) =>
  http.put(`/users/${uid}`, payload).then((r) => r.data.data)
export const deleteUser = (uid) =>
  http.delete(`/users/${uid}`).then((r) => r.data.data)
export const approveUser = (uid, approve) =>
  http.post(`/users/${uid}/approve`, { user_id: uid, approve }).then((r) => r.data.data)
export const listManagers = () =>
  http.get('/users/managers').then((r) => r.data.data)

// ===== 邮箱 =====
export const listMails = (folder) =>
  http.get('/mails', { params: { folder } }).then((r) => r.data.data)
export const mailDetail = (id) => http.get(`/mails/${id}`).then((r) => r.data.data)
export const sendMail = (payload) =>
  http.post('/mails/send', payload).then((r) => r.data.data)
export const saveMailDraft = (payload) =>
  http.post('/mails/draft', payload).then((r) => r.data.data)
export const unreadCount = () =>
  http.get('/mails/unread-count', { silent: true }).then((r) => r.data.data)
export const markMailRead = (id) => http.put(`/mails/${id}/read`).then((r) => r.data.data)

// ===== 联系我们 / 消息管理（与邮箱独立） =====
export const submitContact = (payload) =>
  http.post('/contact', payload).then((r) => r.data.data)
export const listMessages = (status) =>
  http.get('/messages', { params: { status } }).then((r) => r.data.data)
export const messageDetail = (id) => http.get(`/messages/${id}`).then((r) => r.data.data)
export const contactUnreadCount = () =>
  http.get('/messages/unread-count', { silent: true }).then((r) => r.data.data)
export const markMessageRead = (id) =>
  http.put(`/messages/${id}`).then((r) => r.data.data)
export const deleteMessage = (id) =>
  http.delete(`/messages/${id}`).then((r) => r.data.data)

// ===== 站点内容（主页：产品展示 / 三方服务） =====
export const listShowcases = () =>
  http.get('/site/showcases').then((r) => r.data.data)
export const showcaseImageUrl = (id) => `/api/v1/site/showcases/${id}/image`
export const showcaseImageItemUrl = (id, idx) => `/api/v1/site/showcases/${id}/image/${idx}`
export const showcaseDownloadUrl = (id) => `/api/v1/site/showcases/${id}/download`
export const listThirdServices = () =>
  http.get('/site/third-services').then((r) => r.data.data)
export const siteContactInfo = () =>
  http.get('/site/contact').then((r) => r.data.data)
// 内部管理
export const manageShowcases = () =>
  http.get('/site/manage/showcases').then((r) => r.data.data)
export const manageThirds = () =>
  http.get('/site/manage/third-services').then((r) => r.data.data)
export const createShowcase = (payload, file) => {
  const params = new URLSearchParams()
  if (payload.title) params.set('title', payload.title)
  if (payload.intro) params.set('intro', payload.intro)
  if (payload.detail) params.set('detail', payload.detail)
  if (payload.sort != null) params.set('sort', payload.sort)
  if (payload.enabled != null) params.set('enabled', payload.enabled ? 1 : 0)
  if (payload.filename) params.set('filename', payload.filename)
  return http.post(`/site/showcases?${params.toString()}`, file || '', {
    headers: { 'Content-Type': 'application/octet-stream' }
  }).then((r) => r.data.data)
}
export const updateShowcase = (id, payload) => {
  const params = new URLSearchParams()
  if (payload.title) params.set('title', payload.title)
  else params.set('title', '')
  params.set('intro', payload.intro || '')
  params.set('detail', payload.detail || '')
  params.set('sort', payload.sort ?? 0)
  params.set('enabled', payload.enabled ? 1 : 0)
  return http.put(`/site/manage/showcases/${id}?${params.toString()}`).then((r) => r.data.data)
}
export const deleteShowcaseImage = (id, idx) =>
  http.delete(`/site/manage/showcases/${id}/images/${idx}`).then((r) => r.data.data)
export const deleteShowcase = (id) =>
  http.delete(`/site/manage/showcases/${id}`).then((r) => r.data.data)
export const uploadShowcaseImage = (id, file, filename) => {
  const params = new URLSearchParams()
  params.set('id', id)
  if (filename) params.set('filename', filename)
  return http.post(`/site/manage/showcases/image?${params.toString()}`, file, {
    headers: { 'Content-Type': 'application/octet-stream' }
  }).then((r) => r.data.data)
}

// ===== 文件管理器 =====
export const fsTree = (path) =>
  http.get('/fs/tree', { params: { path } }).then((r) => r.data.data)
export const fsMkdir = (path, name) =>
  http.post('/fs/mkdir', null, { params: { path, name } }).then((r) => r.data.data)
export const fsUpload = (path, filename, file, onProgress) =>
  http.post('/fs/upload', file, {
    params: { path, filename },
    headers: { 'Content-Type': 'application/octet-stream' },
    onUploadProgress: onProgress
  }).then((r) => r.data.data)
export const fsDownload = (path) =>
  http.get('/fs/download', { params: { path }, responseType: 'blob' })
export const fsDelete = (path) =>
  http.delete('/fs/delete', { params: { path } }).then((r) => r.data.data)
export const fsRename = (path, newName) =>
  http.post('/fs/rename', null, { params: { path, new_name: newName } }).then((r) => r.data.data)
export const createThird = (payload) => {
  const params = new URLSearchParams()
  if (payload.name) params.set('name', payload.name)
  if (payload.description) params.set('description', payload.description)
  if (payload.external_url) params.set('external_url', payload.external_url)
  if (payload.sort != null) params.set('sort', payload.sort)
  if (payload.enabled != null) params.set('enabled', payload.enabled ? 1 : 0)
  return http.post(`/site/third-services?${params.toString()}`).then((r) => r.data.data)
}
export const updateThird = (id, payload) => {
  const params = new URLSearchParams()
  if (payload.name) params.set('name', payload.name)
  else params.set('name', '')
  params.set('description', payload.description || '')
  params.set('external_url', payload.external_url || '')
  params.set('sort', payload.sort ?? 0)
  params.set('enabled', payload.enabled ? 1 : 0)
  return http.put(`/site/manage/third-services/${id}?${params.toString()}`).then((r) => r.data.data)
}
export const deleteThird = (id) =>
  http.delete(`/site/manage/third-services/${id}`).then((r) => r.data.data)

// ===== 系统监控（5/6 级） =====
export const sysStats = () => http.get('/sys/stats').then((r) => r.data.data)

// ===== 服务控制（4/5/6 上传，5 级批准） =====
export const listServices = () => http.get('/services').then((r) => r.data.data)

// ===== 网络网关（仅超管）：监听站点 =====
export const netSites = () => http.get('/net/sites').then((r) => r.data.data)
export const netCreateSite = (payload) =>
  http.post('/net/sites', payload).then((r) => r.data.data)
export const netUpdateSite = (payload) =>
  http.put('/net/sites', payload).then((r) => r.data.data)
export const netDeleteSite = (id) =>
  http.delete(`/net/sites?id=${id}`).then((r) => r.data.data)
export const netReload = () =>
  http.post('/net/reload').then((r) => r.data)

// ===== 网络网关（仅超管）：系统防火墙端口 =====
export const fwPorts = () => http.get('/net/firewall').then((r) => r.data.data)
export const fwOpenPort = (payload) =>
  http.post('/net/firewall', payload).then((r) => r.data.data)
export const fwTogglePort = (payload) =>
  http.put('/net/firewall', payload).then((r) => r.data.data)
export const fwRemovePort = (id) =>
  http.delete(`/net/firewall?id=${id}`).then((r) => r.data.data)
export const listSystemServices = () =>
  http.get('/system/services').then((r) => r.data.data)
export const uploadService = (payload, file) => {
  const params = new URLSearchParams()
  if (payload.name) params.set('name', payload.name)
  if (payload.description) params.set('description', payload.description)
  if (payload.filename) params.set('filename', payload.filename)
  if (payload.cmd) params.set('cmd', payload.cmd)
  return http.post(`/services?${params.toString()}`, file, {
    headers: { 'Content-Type': 'application/octet-stream' }
  }).then((r) => r.data.data)
}
export const approveService = (id) =>
  http.post(`/services/approve?id=${id}`).then((r) => r.data.data)
export const startService = (id) =>
  http.post(`/services/${id}/start`).then((r) => r.data.data)
export const stopService = (id) =>
  http.post(`/services/${id}/stop`).then((r) => r.data.data)
export const deleteService = (id) =>
  http.delete(`/services/${id}`).then((r) => r.data.data)
export const replaceService = (id, file) =>
  http.post(`/services/${id}/replace`, file, {
    headers: { 'Content-Type': 'application/octet-stream' }
  }).then((r) => r.data.data)

// ===== 部门 =====
export const listDepartments = () =>
  http.get('/departments').then((r) => r.data.data)
export const departmentDetail = (id) =>
  http.get(`/departments/${id}`).then((r) => r.data.data)
export const createDepartment = (payload) =>
  http.post('/departments', payload).then((r) => r.data.data)
export const updateDepartment = (id, payload) =>
  http.put(`/departments/${id}`, payload).then((r) => r.data.data)
export const deleteDepartment = (id) =>
  http.delete(`/departments/${id}`).then((r) => r.data.data)
export const setDeptManager = (id, payload) =>
  http.post(`/departments/${id}/manager`, payload).then((r) => r.data.data)
export const addDeptMember = (id, account) =>
  http.post(`/departments/${id}/member`, { user_account: account }).then((r) => r.data.data)
export const removeDeptMember = (id, account) =>
  http.delete(`/departments/${id}/member`, { data: { user_account: account } }).then((r) => r.data.data)

// ===== 短信（sandbox 打桩，后续接入真实服务商） =====
export const sendSms = (payload) =>
  http.post('/sms/send', payload).then((r) => r.data.data)

// ===== 点数管理：6 级超管手动给他人加/扣点数 =====
export const grantPoints = (payload) =>
  http.post('/users/grant-points', payload).then((r) => r.data.data)

// ===== 餐品（吃了么）：统一鉴权入口 /api/v1/meal/*，由主服务透传到 meal_server =====
export const mealListDishes = () =>
  http.get('/meal/dishes').then((r) => r.data.data)
export const mealAddDish = (payload) =>
  http.post('/meal/dishes', payload).then((r) => r.data.data)
export const mealClickDish = (id) =>
  http.post(`/meal/dishes/${id}/click`).then((r) => r.data.data)
export const mealListPendingDishes = () =>
  http.get('/meal/dishes/pending').then((r) => r.data.data)
export const mealReviewDish = (id, action) =>
  http.post(`/meal/dishes/review`, { id, action }).then((r) => r.data.data)
export const mealListIngredients = () =>
  http.get('/meal/ingredients').then((r) => r.data.data)
export const mealListSeasonings = () =>
  http.get('/meal/seasonings').then((r) => r.data.data)

// ===== 自营项目：公开列表（数据源为项目管理项目，下载走 path 静态文件） =====
export const listSelfApps = () =>
  http.get('/self-apps').then((r) => r.data.data)

// ===== 项目管理：1~3 级仅查看，4 级及以上创建/编辑/删除/成员管理 =====
export const listProjects = () =>
  http.get('/projects').then((r) => r.data.data)
export const createProject = (payload) =>
  http.post('/projects', payload).then((r) => r.data.data)
export const updateProject = (id, payload) =>
  http.put(`/projects/${id}`, payload).then((r) => r.data.data)
export const deleteProject = (id) =>
  http.delete(`/projects/${id}`).then((r) => r.data.data)
export const addProjectMember = (id, account) =>
  http.post(`/projects/${id}/members`, { account }).then((r) => r.data.data)
export const removeProjectMember = (id, account) =>
  http.delete(`/projects/${id}/members`, { data: { account } }).then((r) => r.data.data)

// 项目附件：上传主页 MD 文档 / 安装包（直接以二进制 body 提交）
export const uploadProjectDoc = (id, file) =>
  http.post(`/projects/${id}/doc`, file, {
    headers: { 'Content-Type': 'application/octet-stream' }
  }).then((r) => r.data.data)
export const uploadProjectPkg = (id, file) =>
  http.post(`/projects/${id}/pkg`, file, {
    headers: { 'Content-Type': 'application/octet-stream' }
  }).then((r) => r.data.data)

// ===== 获客查询 Agent：抖音/快手/B站/小红书 关键词搜视频→筛时间窗→拉评论→命中意向词收录 =====
export const leadCreateTask = (payload) =>
  http.post('/leadgen/tasks', payload).then((r) => r.data.data)
export const leadListTasks = () =>
  http.get('/leadgen/tasks').then((r) => r.data.data)
export const leadTaskDetail = (id) =>
  http.get(`/leadgen/tasks/${id}`).then((r) => r.data.data)
export const leadDeleteTask = (id) =>
  http.delete(`/leadgen/tasks/${id}`).then((r) => r.data.data)