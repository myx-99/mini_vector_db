<template>
  <div class="vector-search-panel">
    <el-card header="Vector Search">
      <el-form :model="form" label-position="top">
        <el-form-item label="Database">
          <el-input v-model="form.database" placeholder="e.g. mydb" />
        </el-form-item>
        <el-form-item label="Table">
          <el-input v-model="form.table" placeholder="e.g. docs" />
        </el-form-item>
        <el-form-item label="Search Query (Natural Language)">
          <el-input
            v-model="form.text"
            type="textarea"
            :rows="3"
            placeholder="Describe what you're looking for..."
          />
        </el-form-item>
        <el-form-item label="Results Limit">
          <el-slider v-model="form.limit" :min="1" :max="50" show-input />
        </el-form-item>
        <el-form-item>
          <el-button type="primary" :loading="loading" @click="doSearch">
            Search
          </el-button>
        </el-form-item>
      </el-form>

      <el-divider v-if="results.length > 0" />

      <div v-if="results.length > 0">
        <h4>Results ({{ results.length }})</h4>
        <el-table :data="results" stripe style="width: 100%">
          <el-table-column type="index" width="50" />
          <el-table-column
            v-for="col in columns"
            :key="col"
            :prop="col"
            :label="col"
          />
          <el-table-column label="Distance" width="120">
            <template #default="{ row }">
              <el-tag v-if="row._distance !== undefined" type="info" size="small">
                {{ row._distance.toFixed(4) }}
              </el-tag>
            </template>
          </el-table-column>
        </el-table>
      </div>

      <el-empty v-if="searched && results.length === 0" description="No results found" />
    </el-card>
  </div>
</template>

<script setup>
import { ref, reactive } from 'vue'
import axios from 'axios'

const form = reactive({
  database: '',
  table: '',
  text: '',
  limit: 10
})

const loading = ref(false)
const searched = ref(false)
const results = ref([])
const columns = ref([])

async function doSearch() {
  if (!form.database || !form.table || !form.text) return
  loading.value = true
  searched.value = true
  try {
    const resp = await axios.post('/api/vector/search', {
      database: form.database,
      table: form.table,
      text: form.text,
      limit: form.limit
    })
    results.value = resp.data.rows || []
    columns.value = resp.data.columns || []
  } catch (e) {
    console.error('Search failed:', e)
    results.value = []
  } finally {
    loading.value = false
  }
}
</script>

<style scoped>
.vector-search-panel {
  max-width: 800px;
  margin: 0 auto;
  padding: 20px;
}
</style>
