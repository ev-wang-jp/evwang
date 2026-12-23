import { defineStore } from 'pinia'
import { ref } from 'vue'
import i18n from '../i18n'

const KEY = 'evang_locale'

export const useLangStore = defineStore('lang', () => {
  const locale = ref((typeof localStorage !== 'undefined' && localStorage.getItem(KEY)) || 'zh')

  function setLang(l) {
    locale.value = l
    try { localStorage.setItem(KEY, l) } catch (e) {}
    i18n.global.locale.value = l
  }

  return { locale, setLang }
})