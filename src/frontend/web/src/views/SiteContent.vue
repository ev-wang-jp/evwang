<template>
  <div>
    <div class="title-row">
      <h2>{{ $t('siteContent.showTab') }}</h2>
    </div>

    <div class="toolbar">
      <el-button type="primary" @click="openShowcaseAdd">+ {{ $t('siteContent.addShowcase') }}</el-button>
    </div>
    <el-table :data="showcases" stripe v-loading="scLoading">
      <el-table-column prop="id" label="ID" width="70" />
      <el-table-column prop="sort" :label="$t('siteContent.sort')" width="70" />
      <el-table-column prop="title" :label="$t('siteContent.tableName')" min-width="160" />
      <el-table-column prop="intro" :label="$t('siteContent.intro')" min-width="220" show-overflow-tooltip />
      <el-table-column :label="$t('siteContent.state')" width="90">
        <template #default="{ row }">
          <el-tag :type="row.enabled ? 'success' : 'info'" size="small">{{ row.enabled ? $t('siteContent.statusOn') : $t('siteContent.statusOff') }}</el-tag>
        </template>
      </el-table-column>
      <el-table-column :label="$t('siteContent.image')" width="110">
        <template #default="{ row }">
          <el-link v-if="row.image_name" type="primary" @click="previewImage(row)">{{ $t('siteContent.view') }}<span v-if="row.images && row.images.length" class="img-count">{{ row.images.length }}</span></el-link>
          <span v-else class="muted">{{ $t('siteContent.none') }}</span>
        </template>
      </el-table-column>
      <el-table-column :label="$t('siteContent.edit')" width="160">
        <template #default="{ row }">
          <el-button link type="primary" @click="openShowcaseEdit(row)">{{ $t('siteContent.edit') }}</el-button>
          <el-button link type="danger" @click="removeShowcase(row)">{{ $t('siteContent.delete') }}</el-button>
        </template>
      </el-table-column>
    </el-table>

    <!-- 产品新增/编辑 -->
    <el-dialog v-model="scDialog" :title="scForm.id ? $t('siteContent.editShowcase') : $t('siteContent.addShowcase')" width="560px">
      <el-form :model="scForm" label-width="80px">
        <el-form-item :label="$t('siteContent.titleLabel')" required>
          <el-input v-model="scForm.title" :placeholder="$t('siteContent.titlePh')" />
        </el-form-item>
        <el-form-item :label="$t('siteContent.intro')">
          <el-input v-model="scForm.intro" :placeholder="$t('siteContent.introPh')" />
        </el-form-item>
        <el-form-item :label="$t('siteContent.detail')">
          <el-input v-model="scForm.detail" type="textarea" :rows="5" :placeholder="$t('siteContent.detailPh')" />
        </el-form-item>
        <el-form-item :label="$t('siteContent.sort')">
          <el-input-number v-model="scForm.sort" :min="0" />
        </el-form-item>
        <el-form-item :label="$t('siteContent.enabled')">
          <el-switch v-model="scForm.enabled" />
        </el-form-item>
        <el-form-item :label="$t('siteContent.image')">
          <div v-if="existingImages.length || newImageFiles.length" class="img-list">
            <div v-for="(im, i) in existingImages" :key="'ex' + i" class="img-cell">
              <img :src="existingImageUrl(im)" class="img-thumb" />
              <el-button link type="danger" size="small" class="img-del" @click="removeExistingImage(im)">{{ $t('siteContent.delete') }}</el-button>
            </div>
            <div v-for="(f, i) in newImageFiles" :key="'new' + i" class="img-cell img-cell-new">
              <span class="new-name">{{ f.name }}</span>
              <el-button link type="danger" size="small" @click="removeNewImage(i)">{{ $t('siteContent.delete') }}</el-button>
            </div>
          </div>
          <el-upload :auto-upload="false" multiple accept="image/*" :show-file-list="false" :on-change="onAddImage">
            <el-button>{{ $t('siteContent.chooseImage') }}</el-button>
          </el-upload>
          <div v-if="scForm.image_name && !existingImages.length" class="hint">{{ $t('siteContent.currentImage', { name: scForm.image_name }) }}</div>
        </el-form-item>
      </el-form>
      <template #footer>
        <el-button @click="scDialog = false">{{ $t('siteContent.cancel') }}</el-button>
        <el-button type="primary" :loading="scSaving" @click="submitShowcase">{{ $t('siteContent.save') }}</el-button>
      </template>
    </el-dialog>
  </div>
</template>

<script>
import {
  manageShowcases, createShowcase, updateShowcase, deleteShowcase,
  uploadShowcaseImage, deleteShowcaseImage, showcaseImageUrl, showcaseImageItemUrl
} from '../api'
import { ElMessage, ElMessageBox } from 'element-plus'

export default {
  name: 'SiteContent',
  data() {
    return {
      showcases: [], scLoading: false, scDialog: false, scSaving: false,
      existingImages: [],
      newImageFiles: [],
      removedImageIdx: [],
      removedLegacy: false,
      scForm: { id: 0, title: '', intro: '', detail: '', sort: 0, enabled: false, image_name: '', images: [] }
    }
  },
  mounted() { this.loadShowcases() },
  methods: {
    loadShowcases() {
      this.scLoading = true
      manageShowcases().then((d) => (this.showcases = d || [])).finally(() => (this.scLoading = false))
    },
    resetSc() {
      this.scForm = { id: 0, title: '', intro: '', detail: '', sort: 0, enabled: false, image_name: '', images: [] }
      this.existingImages = []
      this.newImageFiles = []
      this.removedImageIdx = []
      this.removedLegacy = false
    },
    openShowcaseAdd() {
      this.resetSc()
      this.scDialog = true
    },
    openShowcaseEdit(row) {
      this.resetSc()
      this.scForm = { ...row, id: row.id, enabled: !!row.enabled, images: row.images || [] }
      if (Array.isArray(row.images) && row.images.length) {
        this.existingImages = row.images.map((im, i) => ({ name: im.name, idx: i, legacy: false }))
      } else if (row.image_name) {
        this.existingImages = [{ name: row.image_name, idx: 0, legacy: true }]
      }
      this.scDialog = true
    },
    existingImageUrl(im) {
      return im.legacy ? showcaseImageUrl(this.scForm.id) : showcaseImageItemUrl(this.scForm.id, im.idx)
    },
    onAddImage(f) { if (f && f.raw) this.newImageFiles.push(f.raw) },
    removeNewImage(i) { this.newImageFiles.splice(i, 1) },
    removeExistingImage(im) {
      if (im.legacy) this.removedLegacy = true
      else this.removedImageIdx.push(im.idx)
      this.existingImages = this.existingImages.filter((x) => x !== im)
    },
    async submitShowcase() {
      if (!this.scForm.title) { ElMessage.warning(this.$t('siteContent.msgNeedTitle')); return }
      this.scSaving = true
      try {
        let id = this.scForm.id
        if (id) {
          await updateShowcase(id, this.scForm)
          const idxs = [...this.removedImageIdx].sort((a, b) => b - a)
          for (const i of idxs) await deleteShowcaseImage(id, i)
          if (this.removedLegacy) await deleteShowcaseImage(id, 0)
        } else {
          const r = await createShowcase(this.scForm)
          id = r && r.id
        }
        for (const f of this.newImageFiles) await uploadShowcaseImage(id, f, f.name)
        ElMessage.success(this.$t('siteContent.msgSaved'))
        this.scDialog = false
        this.loadShowcases()
      } catch (e) {
        this.scSaving = false
      } finally { this.scSaving = false }
    },
    async removeShowcase(row) {
      await ElMessageBox.confirm(this.$t('siteContent.confirmDelShowcase', { name: row.title }), this.$t('common.confirm'), { type: 'warning' })
      await deleteShowcase(row.id)
      ElMessage.success(this.$t('siteContent.msgDeleted'))
      this.loadShowcases()
    },
    previewImage(row) {
      window.open(showcaseImageUrl(row.id), '_blank')
    }
  }
}
</script>

<style scoped>
.title-row { display: flex; justify-content: space-between; align-items: center; }
.toolbar { margin-bottom: 12px; }
.muted { color: #909399; }
.hint { color: #909399; font-size: 12px; margin-top: 4px; }
.img-count { color: #409eff; margin-left: 2px; }
.img-list { display: flex; flex-wrap: wrap; gap: 8px; margin-bottom: 8px; }
.img-cell { position: relative; width: 72px; height: 72px; border-radius: 6px; overflow: hidden; border: 1px solid #dcdfe6; }
.img-thumb { width: 100%; height: 100%; object-fit: cover; display: block; }
.img-del { position: absolute; right: 2px; top: 2px; }
.img-cell-new { display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 4px; padding: 4px; background: #f5f7fa; }
.new-name { font-size: 11px; color: #606266; text-align: center; word-break: break-all; }
</style>