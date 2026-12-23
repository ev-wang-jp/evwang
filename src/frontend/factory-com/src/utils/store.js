import { reactive } from 'vue'

// #ifdef H5
export const store = reactive({
  connected: false,
  selfId: '',
  clients: [],
  messages: {}
})

export function findClient(id) {
  return store.clients.find(c => c.id === id)
}

export function cardsOf(id) {
  const c = findClient(id)
  return c && c.cards ? c.cards : []
}

export function messagesOf(id) {
  if (!store.messages[id]) store.messages[id] = []
  return store.messages[id]
}

export function pushMessage(deviceId, item) {
  const list = messagesOf(deviceId)
  const found = list.find(x => x.id === item.id)
  if (found) return found
  list.push(item)
  return item
}
// #endif

// #ifdef APP-PLUS
export const store = reactive({
  connected: false,
  selfId: '',
  admin: null,
  cards: [],
  defaultCard: '',
  messages: []
})

export function messages() {
  return store.messages
}

export function pushMessage(item) {
  const found = store.messages.find(x => x.id === item.id)
  if (found) return found
  store.messages.push(item)
  return item
}

// 兼容导出：管理端页面在 pages.json 中无条件注册，
// App 打包时同样会编译管理端页面，故需提供同名 API。
// 这些函数在本端（客户端）不会被真正调用。
export function findClient() {
  return null
}

export function cardsOf() {
  return []
}

export function messagesOf() {
  return store.messages
}
// #endif