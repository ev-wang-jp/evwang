<template>
  <div class="permission-config">
    <el-tabs v-model="activeTab" class="config-tabs">
      <!-- 短信服务 -->
      <el-tab-pane label="短信服务" name="sms">
        <el-form :model="smsForm" label-width="140px" size="default">
          <el-form-item label="AccessKey ID">
            <el-input v-model="smsForm.accessKeyId" placeholder="请输入阿里云 AccessKeyId" />
          </el-form-item>
          <el-form-item label="AccessKey Secret">
            <el-input v-model="smsForm.accessKeySecret" type="password" show-password placeholder="请输入阿里云 AccessKeySecret" />
          </el-form-item>
          <el-form-item label="短信签名">
            <el-input v-model="smsForm.signName" placeholder="已审核通过的短信签名" />
          </el-form-item>
          <el-form-item label="Endpoint">
            <el-input v-model="smsForm.endpoint" placeholder="默认 dysmsapi.aliyuncs.com" />
          </el-form-item>
          <el-divider content-position="left">短信模板编号</el-divider>
          <el-form-item label="注册模板">
            <el-input v-model="smsForm.templateRegister" placeholder="如 SMS_123456789" />
          </el-form-item>
          <el-form-item label="修改密码模板">
            <el-input v-model="smsForm.templateChangePassword" placeholder="如 SMS_123456789" />
          </el-form-item>
          <el-form-item label="登录模板">
            <el-input v-model="smsForm.templateLogin" placeholder="如 SMS_123456789" />
          </el-form-item>
          <el-form-item>
            <el-button type="primary" :loading="smsLoading" @click="saveSms">
              <el-icon><Check /></el-icon> 保存短信配置
            </el-button>
          </el-form-item>
        </el-form>
      </el-tab-pane>

      <!-- 大模型服务 -->
      <el-tab-pane label="大模型服务" name="llm">
        <el-form :model="llmForm" label-width="140px" size="default">
          <el-divider content-position="left">DeepSeek</el-divider>
          <el-form-item label="API Key">
            <el-input v-model="llmForm.deepseekKey" type="password" show-password placeholder="DeepSeek API Key" />
          </el-form-item>
          <el-form-item label="Base URL">
            <el-input v-model="llmForm.deepseekBaseUrl" placeholder="默认 https://api.deepseek.com" />
          </el-form-item>

          <el-divider content-position="left">OpenAI</el-divider>
          <el-form-item label="API Key">
            <el-input v-model="llmForm.openaiKey" type="password" show-password placeholder="OpenAI API Key" />
          </el-form-item>
          <el-form-item label="Base URL">
            <el-input v-model="llmForm.openaiBaseUrl" placeholder="默认 https://api.openai.com/v1" />
          </el-form-item>

          <el-divider content-position="left">豆包（字节）</el-divider>
          <el-form-item label="API Key">
            <el-input v-model="llmForm.doubaoKey" type="password" show-password placeholder="豆包 API Key" />
          </el-form-item>

          <el-form-item>
            <el-button type="primary" :loading="llmLoading" @click="saveLlm">
              <el-icon><Check /></el-icon> 保存大模型配置
            </el-button>
          </el-form-item>
        </el-form>
      </el-tab-pane>
      <!-- 邮件服务 -->
      <el-tab-pane label="邮件服务" name="email">
        <el-form :model="emailForm" label-width="140px" size="default">
          <el-form-item label="SMTP 服务器">
            <el-input v-model="emailForm.host" placeholder="如 smtp.qq.com" />
          </el-form-item>
          <el-form-item label="端口">
            <el-input v-model="emailForm.port" placeholder="默认 465" />
          </el-form-item>
          <el-form-item label="用户名">
            <el-input v-model="emailForm.username" placeholder="发件邮箱地址" />
          </el-form-item>
          <el-form-item label="密码/授权码">
            <el-input v-model="emailForm.password" type="password" show-password placeholder="SMTP 授权码" />
          </el-form-item>
          <el-form-item label="发件人">
            <el-input v-model="emailForm.from" placeholder="如 系统通知 <noreply@example.com>" />
          </el-form-item>
          <el-form-item>
            <el-button type="primary" :loading="emailLoading" @click="saveEmail">
              <el-icon><Check /></el-icon> 保存邮件配置
            </el-button>
          </el-form-item>
        </el-form>
      </el-tab-pane>
    </el-tabs>
  </div>
</template>

<script>
import { Check } from '@element-plus/icons-vue'
import { ElMessage } from 'element-plus'
import http from '../api/http'

export default {
  name: 'PermissionConfig',
  components: { Check },
  data() {
    return {
      activeTab: 'sms',
      smsLoading: false,
      llmLoading: false,
      emailLoading: false,
      smsForm: {
        accessKeyId: '',
        accessKeySecret: '',
        signName: '',
        endpoint: '',
        templateRegister: '',
        templateChangePassword: '',
        templateLogin: ''
      },
      llmForm: {
        deepseekKey: '',
        deepseekBaseUrl: '',
        openaiKey: '',
        openaiBaseUrl: '',
        doubaoKey: ''
      },
      emailForm: {
        host: '',
        port: '',
        username: '',
        password: '',
        from: ''
      }
    }
  },
  mounted() {
    this.loadConfig()
  },
  methods: {
    async loadConfig() {
      try {
        const { data } = await http.get('/admin/config')
        if (data.code === 0) {
          const items = data.data.items || []
          const map = {}
          items.forEach(item => { map[item.key] = item.value })

          this.smsForm.accessKeyId = map['sms_access_key_id'] || ''
          this.smsForm.accessKeySecret = map['sms_access_key_secret'] || ''
          this.smsForm.signName = map['sms_sign_name'] || ''
          this.smsForm.endpoint = map['sms_endpoint'] || ''
          this.smsForm.templateRegister = map['sms_template_register'] || ''
          this.smsForm.templateChangePassword = map['sms_template_change_password'] || ''
          this.smsForm.templateLogin = map['sms_template_login'] || ''

          this.llmForm.deepseekKey = map['deepseek_api_key'] || ''
          this.llmForm.deepseekBaseUrl = map['deepseek_base_url'] || ''
          this.llmForm.openaiKey = map['openai_api_key'] || ''
          this.llmForm.openaiBaseUrl = map['openai_base_url'] || ''
          this.llmForm.doubaoKey = map['doubao_api_key'] || ''

          this.emailForm.host = map['email_host'] || ''
          this.emailForm.port = map['email_port'] || ''
          this.emailForm.username = map['email_username'] || ''
          this.emailForm.password = map['email_password'] || ''
          this.emailForm.from = map['email_from'] || ''
        }
      } catch (e) {
        ElMessage.error('加载配置失败')
      }
    },
    async saveSms() {
      this.smsLoading = true
      try {
        const promises = [
          this.saveOne('sms_access_key_id', this.smsForm.accessKeyId),
          this.saveOne('sms_access_key_secret', this.smsForm.accessKeySecret),
          this.saveOne('sms_sign_name', this.smsForm.signName),
          this.saveOne('sms_endpoint', this.smsForm.endpoint),
          this.saveOne('sms_template_register', this.smsForm.templateRegister),
          this.saveOne('sms_template_change_password', this.smsForm.templateChangePassword),
          this.saveOne('sms_template_login', this.smsForm.templateLogin)
        ]
        await Promise.all(promises)
        ElMessage.success('短信配置已保存')
      } catch (e) {
        ElMessage.error('保存失败')
      } finally {
        this.smsLoading = false
      }
    },
    async saveLlm() {
      this.llmLoading = true
      try {
        const promises = [
          this.saveOne('deepseek_api_key', this.llmForm.deepseekKey),
          this.saveOne('deepseek_base_url', this.llmForm.deepseekBaseUrl),
          this.saveOne('openai_api_key', this.llmForm.openaiKey),
          this.saveOne('openai_base_url', this.llmForm.openaiBaseUrl),
          this.saveOne('doubao_api_key', this.llmForm.doubaoKey)
        ]
        await Promise.all(promises)
        ElMessage.success('大模型配置已保存')
      } catch (e) {
        ElMessage.error('保存失败')
      } finally {
        this.llmLoading = false
      }
    },
    async saveEmail() {
      this.emailLoading = true
      try {
        const promises = [
          this.saveOne('email_host', this.emailForm.host),
          this.saveOne('email_port', this.emailForm.port),
          this.saveOne('email_username', this.emailForm.username),
          this.saveOne('email_password', this.emailForm.password),
          this.saveOne('email_from', this.emailForm.from)
        ]
        await Promise.all(promises)
        ElMessage.success('邮件配置已保存')
      } catch (e) {
        ElMessage.error('保存失败')
      } finally {
        this.emailLoading = false
      }
    },
    async saveOne(key, value) {
      await http.put('/admin/config', { key, value })
    }
  }
}
</script>

<style scoped>
.permission-config {
  max-width: 800px;
}
.config-tabs {
  margin-top: 4px;
}
</style>