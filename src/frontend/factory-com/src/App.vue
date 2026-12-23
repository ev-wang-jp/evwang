<script>
import { requestRuntimePermissions } from '@/utils/permission'
export default {
  onLaunch() {
    requestRuntimePermissions()
  }
}
</script>

<style>
page {
  height: 100%;
  background-color: #f5f6f8;
}
</style>