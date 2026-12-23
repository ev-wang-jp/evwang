import { createI18n } from 'vue-i18n'
import zh from './locales/zh'
import en from './locales/en'
import ja from './locales/ja'
import ko from './locales/ko'
import es from './locales/es'
import fr from './locales/fr'
import de from './locales/de'
import ru from './locales/ru'

const saved = (typeof localStorage !== 'undefined' && localStorage.getItem('evang_locale')) || 'zh'

const i18n = createI18n({
  legacy: false,
  globalInjection: true,
  locale: saved,
  fallbackLocale: 'zh',
  messages: { zh, en, ja, ko, es, fr, de, ru }
})

export default i18n