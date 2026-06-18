import axios from 'axios'

const api = axios.create({
  baseURL: import.meta.env.VITE_API_BASE || '',
  timeout: 120000,
})

export async function health() {
  const { data } = await api.get('/api/health')
  return data
}

export async function getCatalog() {
  const { data } = await api.get('/api/catalog')
  return data
}

export async function getMetricsConfig() {
  const { data } = await api.get('/api/metrics/config')
  return data
}

export async function executeSql(sql, database) {
  const { data } = await api.post('/api/sql/execute', { sql, database })
  return data
}

export async function explainSql(sql, database) {
  const { data } = await api.post('/api/sql/explain', { sql, database })
  return data
}

export async function getBtree(database, table, index) {
  const { data } = await api.get('/api/index/btree', {
    params: { database, table, index: index || undefined },
  })
  return data
}

export async function execfileSql(file, database) {
  const form = new FormData()
  form.append('file', file)
  const { data } = await api.post('/api/sql/execfile', form, {
    params: database ? { database } : {},
    headers: { 'Content-Type': 'multipart/form-data' },
    timeout: 600000,
  })
  return data
}

export default api
