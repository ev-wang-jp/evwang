<template>
  <div class="permission-config">
    <!-- 短信服务配置 -->
    <el-card class="panel">
      <template #header>
        <div class="card-header">
          <el-icon><Message /></el-icon>
          <span>阿里云短信服务</span>
        </div>
      </template>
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
        <el-form-item>
          <el-button type="primary" :loading="smsLoading" @click="saveSms">
            <el-icon><Check /></el-icon>保存短信配置
          </el-button>
        </el-form-item>
      </el-form>
    </el-card>

    <!-- 大模型服务配置 -->
    <el-card class="panel">
      <template #header>
        <div class="card-header">
          <el-icon><MagicStick /></el-icon>
          <span>大模型服务</span>
        </div>
      </template>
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
            <el-icon><Check /></el-icon>保存大模型配置
          </el-button>
        </el-form-item>
      </el-form>
    </el-card>
  </div>
</template>

<script>
import { Message, MagicStick, Check } from '@element-plus/icons-vue'
import { ElMessage } from 'element-plus'
import { http } from '../api/http'

export default {
  name: 'PermissionConfig',
  components: { Message, MagicStick, Check },
  data() {
    return {
      smsLoading: false,
      llmLoading: false,
      smsForm: {
        accessKeyId: '',
        accessKeySecret: '',
        signName: '',
        endpoint: ''
      },
      llmForm: {
        deepseekKey: '',
        deepseekBaseUrl: '',
        openaiKey: '',
        openaiBaseUrl: '',
        doubaoKey: ''
      }
    }
  },
  mounted() {
    this.loadConfig()
  },
  methods: {
    async loadConfig() {
      try {
        const { data } = await http.get('/api/v1/admin/config')
        if (data.code === 0) {
          const items = data.data.items || []
          const map = {}
          items.forEach(item => { map[item.key] = item.value })

          this.smsForm.accessKeyId = map['sms_access_key_id'] || ''
          this.smsForm.accessKeySecret = map['sms_access_key_secret'] || ''
          this.smsForm.signName = map['sms_sign_name'] || ''
          this.smsForm.endpoint = map['sms_endpoint'] || ''

          this.llmForm.deepseekKey = map['deepseek_api_key'] || ''
          this.llmForm.deepseekBaseUrl = map['deepseek_base_url'] || ''
          this.llmForm.openaiKey = map['openai_api_key'] || ''
          this.llmForm.openaiBaseUrl = map['openai_base_url'] || ''
          this.llmForm.doubaoKey = map['doubao_api_key'] || ''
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
          this.saveOne('sms_endpoint', this.smsForm.endpoint)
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
    async saveOne(key, value) {
      await http.put('/api/v1/admin/config', { key, value })
    }
  }
}
</script>

<style scoped>
.permission-config {
  max-width: 800px;
}
.panel {
  margin-bottom: 20px;
}
.card-header {
  display: flex;
  align-items: center;
  gap: 8px;
  font-weight: 600;
}
.card-header .el-icon {
  font-size: 18px;
}
</style>