#include "appsettings.h"

AppSettings *AppSettings::s_self = nullptr;

AppSettings *AppSettings::instance()
{
    if (!s_self)
        s_self = new AppSettings();
    return s_self;
}

AppSettings::AppSettings(QObject *parent)
    : QObject(parent)
{
}

bool AppSettings::timerEnabled(const QString &key) const
{
    // 默认开启：用户未显式保存过则视为启用
    if (!m_settings.contains(key))
        return true;
    return m_settings.value(key, true).toBool();
}

void AppSettings::setTimerEnabled(const QString &key, bool on)
{
    m_settings.setValue(key, on);
    emit timerToggled(key, on);
}

QVector<AppSettings::AiPreset> AppSettings::aiPresets()
{
    return {
        // ═══ 国内模型 ═══
        // DeepSeek
        { QStringLiteral("deepseek-chat"),           QStringLiteral("deepseek") },
        { QStringLiteral("deepseek-reasoner"),       QStringLiteral("deepseek") },
        // 豆包 (Doubao)
        { QStringLiteral("doubao-pro-32k"),         QStringLiteral("doubao") },
        { QStringLiteral("doubao-lite-32k"),        QStringLiteral("doubao") },
        { QStringLiteral("doubao-pro-128k"),        QStringLiteral("doubao") },
        // 通义千问 (Qwen)
        { QStringLiteral("qwen-turbo"),              QStringLiteral("qwen") },
        { QStringLiteral("qwen-plus"),              QStringLiteral("qwen") },
        { QStringLiteral("qwen-max"),               QStringLiteral("qwen") },
        { QStringLiteral("qwen-long"),               QStringLiteral("qwen") },
        // 文心一言 (ERNIE)
        { QStringLiteral("ernie-bot-4"),            QStringLiteral("ernie") },
        { QStringLiteral("ernie-bot-3.5"),          QStringLiteral("ernie") },
        { QStringLiteral("ernie-speed"),            QStringLiteral("ernie") },
        // 智谱 GLM
        { QStringLiteral("glm-4"),                  QStringLiteral("glm") },
        { QStringLiteral("glm-4v"),                 QStringLiteral("glm") },
        { QStringLiteral("glm-3-turbo"),            QStringLiteral("glm") },
        // Kimi (Moonshot)
        { QStringLiteral("moonshot-v1-8k"),          QStringLiteral("moonshot") },
        { QStringLiteral("moonshot-v1-32k"),        QStringLiteral("moonshot") },
        { QStringLiteral("moonshot-v1-128k"),       QStringLiteral("moonshot") },
        // 腾讯混元
        { QStringLiteral("hunyuan-pro"),            QStringLiteral("hunyuan") },
        { QStringLiteral("hunyuan-standard"),       QStringLiteral("hunyuan") },
        { QStringLiteral("hunyuan-lite"),           QStringLiteral("hunyuan") },
        // 星火
        { QStringLiteral("spark-v4"),                QStringLiteral("spark") },
        { QStringLiteral("spark-3.5"),             QStringLiteral("spark") },

        // ═══ 国外模型 ═══
        // OpenAI
        { QStringLiteral("gpt-6.3"),                 QStringLiteral("openai") },
        { QStringLiteral("gpt-6.3-mini"),           QStringLiteral("openai") },
        { QStringLiteral("gpt-5.5"),                 QStringLiteral("openai") },
        { QStringLiteral("gpt-5.5-mini"),           QStringLiteral("openai") },
        { QStringLiteral("gpt-4o"),                 QStringLiteral("openai") },
        { QStringLiteral("gpt-4o-mini"),          QStringLiteral("openai") },
        { QStringLiteral("gpt-4-turbo"),           QStringLiteral("openai") },
        { QStringLiteral("gpt-3.5-turbo"),          QStringLiteral("openai") },
        { QStringLiteral("o3"),                     QStringLiteral("openai") },
        { QStringLiteral("o3-mini"),               QStringLiteral("openai") },
        { QStringLiteral("o1"),                     QStringLiteral("openai") },
        { QStringLiteral("o1-mini"),               QStringLiteral("openai") },
        { QStringLiteral("o1-preview"),           QStringLiteral("openai") },
        // Anthropic Claude
        { QStringLiteral("claude-4.0-opus"),      QStringLiteral("claude") },
        { QStringLiteral("claude-4.0-sonnet"),    QStringLiteral("claude") },
        { QStringLiteral("claude-3.7-sonnet"),    QStringLiteral("claude") },
        { QStringLiteral("claude-3.5-sonnet"),     QStringLiteral("claude") },
        { QStringLiteral("claude-3-opus"),          QStringLiteral("claude") },
        { QStringLiteral("claude-3-haiku"),        QStringLiteral("claude") },
        // Google Gemini
        { QStringLiteral("gemini-2.5-pro"),        QStringLiteral("gemini") },
        { QStringLiteral("gemini-2.5-flash"),      QStringLiteral("gemini") },
        { QStringLiteral("gemini-2.0-flash"),      QStringLiteral("gemini") },
        { QStringLiteral("gemini-1.5-pro"),        QStringLiteral("gemini") },
        { QStringLiteral("gemini-1.5-flash"),      QStringLiteral("gemini") },
        // Mistral
        { QStringLiteral("mistral-large-3"),        QStringLiteral("mistral") },
        { QStringLiteral("mistral-large"),         QStringLiteral("mistral") },
        { QStringLiteral("mistral-small"),          QStringLiteral("mistral") },
        // 国内新一代
        { QStringLiteral("deepseek-v3"),            QStringLiteral("deepseek") },
        { QStringLiteral("deepseek-r1"),            QStringLiteral("deepseek") },
        { QStringLiteral("qwen-max-2026"),         QStringLiteral("qwen") },
        { QStringLiteral("glm-4.5"),                QStringLiteral("glm") },
    };
}

QString AppSettings::providerForModel(const QString &model) const
{
    for (const auto &p : aiPresets())
        if (p.name == model)
            return p.provider;
    return QString();
}

QString AppSettings::aiModel() const
{
    return m_settings.value(keyAiModel(), QStringLiteral("deepseek-chat")).toString();
}

void AppSettings::setAiModel(const QString &model)
{
    m_settings.setValue(keyAiModel(), model);
}

QString AppSettings::aiApiKey() const
{
    return m_settings.value(keyAiApiKey()).toString();
}

void AppSettings::setAiApiKey(const QString &key)
{
    m_settings.setValue(keyAiApiKey(), key);
}

QString AppSettings::stringValue(const QString &key, const QString &def) const
{
    const QString v = m_settings.value(key).toString();
    return v.isEmpty() ? def : v;
}

void AppSettings::setStringValue(const QString &key, const QString &v)
{
    m_settings.setValue(key, v);
}

bool AppSettings::boolValue(const QString &key, bool def) const
{
    if (!m_settings.contains(key))
        return def;
    return m_settings.value(key, def).toBool();
}

void AppSettings::setBoolValue(const QString &key, bool v)
{
    m_settings.setValue(key, v);
}