<template>
  <div class="app-root">
    <header class="top-bar">
      <div class="brand">
        <span class="brand-icon">🎲</span>
        <span class="brand-text">Mini Vector DB Console</span>
      </div>
      <div class="top-meta">
        <span class="meta-chip">CLOCK</span>
        <span class="meta-chip meta-heap">.heap 独占</span>
        <span class="meta-chip">B+ Root #1</span>
        <span class="meta-chip" :class="healthOk ? 'meta-online' : 'meta-offline'">
          {{ healthOk ? '🟢 API Connected' : '🔴 API Offline' }}
        </span>
        <div class="theme-switch" title="背景：碳黑 / 奶白">
          <button type="button" :class="{ active: uiTheme === 'carbon' }" @click="setUiTheme('carbon')">碳黑</button>
          <button type="button" :class="{ active: uiTheme === 'cream' }" @click="setUiTheme('cream')">奶白</button>
        </div>
      </div>
    </header>

    <div class="workspace">
      <!-- 左侧 Catalog -->
      <aside class="panel left-panel">
        <div class="panel-title catalog-title">
          <span>📁 Catalog Browser</span>
          <el-button size="small" text type="primary" :loading="catalogLoading" @click="loadCatalog">刷新</el-button>
        </div>
        <el-select v-model="currentDb" placeholder="选择数据库" size="small" style="width:100%;margin-bottom:8px" @change="loadCatalog">
          <el-option v-for="db in catalog.databases" :key="db.name" :label="db.name" :value="db.name" />
        </el-select>
        <el-tree
          :data="treeData"
          :props="{ label: 'label', children: 'children' }"
          default-expand-all
          highlight-current
          class="catalog-tree"
          @node-click="onTreeClick"
        >
          <template #default="{ data }">
            <span class="tree-node">
              <span v-if="data.icon" class="tree-icon">{{ data.icon }}</span>
              <span class="tree-label">{{ data.label }}</span>
              <span v-if="data.badge" class="tree-badge">{{ data.badge }}</span>
            </span>
          </template>
        </el-tree>
        <div class="engine-monitor">
          <div class="panel-subtitle">⚙️ Engine Monitor</div>
          <div class="monitor-row"><span>Replacer</span><b>{{ metricsConfig.replacer || 'CLOCK' }}</b></div>
          <div class="monitor-row"><span>LSN</span><b>#{{ lastResult.metrics?.lsn ?? '—' }}</b></div>
          <div class="monitor-row"><span>Root Page</span><b>{{ metricsConfig.index_roots_page_id ?? 1 }}</b></div>
          <div class="monitor-row"><span>Txn Status</span><b>{{ txnStatus }}</b></div>
        </div>
        <div class="bpm-box">
          <div class="panel-subtitle">📥 Buffer Pool</div>
          <div class="bpm-row">策略: <b>{{ metricsConfig.replacer || 'CLOCK' }}</b></div>
          <el-progress :percentage="bpmUsage" :stroke-width="14" />
          <div class="bpm-hint">
            池容量 {{ metricsConfig.buffer_pool_size || 20480 }} 帧 ·
            占用 {{ lastResult.metrics?.bpm_used ?? '-' }} 帧 ·
            Fetch/Hit {{ lastResult.metrics?.fetch ?? 0 }}/{{ lastResult.metrics?.hit ?? 0 }}
          </div>
          <div class="clock-disk" title="CLOCK 扫描指针示意">
            <div
              v-for="i in 10"
              :key="i"
              class="clock-sector"
              :class="{ active: clockHand === i - 1 }"
            />
          </div>
        </div>
      </aside>

      <!-- 右上 SQL -->
      <section class="panel editor-panel">
        <div class="panel-title">⚡ SQL Editor <span class="panel-sub">Monaco · vs-dark</span></div>
        <MonacoSqlEditor v-model="sqlText" class="editor-grow" :light="uiTheme === 'cream'" />
        <div class="toolbar">
          <el-button type="primary" class="btn-run" :icon="VideoPlay" :loading="running" @click="runSql">
            ▶ Run Selection
          </el-button>
          <el-button class="btn-ghost" :icon="Document" :loading="running" @click="runExplain">📑 Explain</el-button>
          <el-upload :show-file-list="false" :auto-upload="false" accept=".sql,.txt" @change="onExecfile">
            <el-button class="btn-ghost" :icon="FolderOpened">📂 execfile</el-button>
          </el-upload>
          <el-button class="btn-ghost" @click="sqlText = ''">🗑 Clear</el-button>
          <el-button class="btn-ghost" @click="insertSample">Sample</el-button>
        </div>
        <MetricsBar :result="lastResult" />
        <VolcanoPlan :plan="lastResult.plan" :explain="lastResult.metrics?.explain" :sql="sqlText" />
      </section>

      <!-- 右下结果 -->
      <section class="panel result-panel">
        <el-tabs v-model="resultTab">
          <el-tab-pane label="📋 Results" name="table">
            <div
              v-if="lastResult.message && !lastResult.rows?.length"
              class="msg-box"
              :class="{ 'msg-error': lastResult.ok === false }"
            >
              <pre>{{ lastResult.message }}</pre>
            </div>
            <el-table
              v-if="lastResult.columns?.length"
              :data="tableRows"
              stripe
              size="small"
              max-height="280"
              class="result-grid"
            >
              <el-table-column
                v-for="col in lastResult.columns"
                :key="col"
                :prop="col"
                :label="columnHeader(col)"
                :class-name="isNumericColumn(col) ? 'col-num' : ''"
                :align="isNumericColumn(col) ? 'right' : 'left'"
                :header-align="isNumericColumn(col) ? 'right' : 'center'"
              />
            </el-table>
            <el-empty v-if="!lastResult.columns?.length && !lastResult.message" description="执行 SQL 后显示结果" />
          </el-tab-pane>

          <el-tab-pane label="📊 Engine" name="metrics">
            <VolcanoPlan :plan="lastResult.plan" :explain="lastResult.metrics?.explain" :sql="sqlText" />
            <el-descriptions :column="2" border size="small" class="engine-desc">
              <el-descriptions-item label="执行计划">{{ lastResult.plan || '-' }}</el-descriptions-item>
              <el-descriptions-item label="耗时">{{ lastResult.elapsed_ms ?? '-' }} ms</el-descriptions-item>
              <el-descriptions-item label="影响行数">{{ lastResult.row_count ?? 0 }}</el-descriptions-item>
              <el-descriptions-item label="LSN 水位">{{ lastResult.metrics?.lsn ?? '-' }}</el-descriptions-item>
              <el-descriptions-item label="置换策略">{{ metricsConfig.replacer }}</el-descriptions-item>
              <el-descriptions-item label="独占表空间">是 (.heap)</el-descriptions-item>
              <el-descriptions-item label="索引根页">逻辑页 {{ metricsConfig.index_roots_page_id }}</el-descriptions-item>
              <el-descriptions-item label="内页布局">keys/children 分离</el-descriptions-item>
              <el-descriptions-item label="Buffer Fetch">{{ lastResult.metrics?.fetch ?? '-' }}</el-descriptions-item>
              <el-descriptions-item label="Buffer Hit">{{ lastResult.metrics?.hit ?? '-' }}</el-descriptions-item>
              <el-descriptions-item label="BPM 占用帧">{{ lastResult.metrics?.bpm_used ?? '-' }}</el-descriptions-item>
              <el-descriptions-item label="EXPLAIN 模式">{{ lastResult.metrics?.explain ? '是' : '否' }}</el-descriptions-item>
            </el-descriptions>
            <div v-if="compareNote" class="compare-box">
              <el-alert :title="compareNote" type="success" show-icon :closable="false" />
            </div>
          </el-tab-pane>

          <el-tab-pane label="🌲 B+ Tree" name="bptree">
            <div class="btree-toolbar">
              <el-input v-model="btreeTable" placeholder="表名 users" size="small" style="width:120px" />
              <el-input v-model="btreeIndex" placeholder="索引名(可选)" size="small" style="width:140px" />
              <el-button size="small" type="primary" :loading="btreeLoading" @click="loadBtree">加载 B+ 树</el-button>
            </div>
            <BptreeChart :btree="btreeData" />
            <p class="btree-hint">内页 keys/children 分离布局 · 根页逻辑页 1 · 命令 <code>dump btree &lt;table&gt; [index];</code></p>
          </el-tab-pane>
        </el-tabs>
      </section>
    </div>
  </div>
</template>

<script setup>
import { computed, onMounted, ref } from 'vue'
import { ElMessage } from 'element-plus'
import { Document, FolderOpened, VideoPlay } from '@element-plus/icons-vue'
import MonacoSqlEditor from './components/MonacoSqlEditor.vue'
import BptreeChart from './components/BptreeChart.vue'
import MetricsBar from './components/MetricsBar.vue'
import VolcanoPlan from './components/VolcanoPlan.vue'
import { executeSql, explainSql, execfileSql, getBtree, getCatalog, getMetricsConfig, health } from './api/client.js'

const catalog = ref({ databases: [] })
const catalogLoading = ref(false)
const currentDb = ref('')
const sqlText = ref(`-- IndexScan vs SeqScan demo
select name, age from users where id = 1;
select name, age from users where age > 20;`)
const indexList = ref([])
const running = ref(false)
const resultTab = ref('table')
const lastResult = ref({})
const metricsConfig = ref({ replacer: 'CLOCK', buffer_pool_size: 20480 })
const healthOk = ref(false)
const uiTheme = ref(localStorage.getItem('vdb-ui-theme') || 'carbon')

function applyUiTheme(name) {
  const root = document.documentElement
  root.classList.remove('dark', 'theme-cream')
  if (name === 'cream') {
    root.classList.add('theme-cream')
  } else {
    root.classList.add('dark')
  }
  localStorage.setItem('vdb-ui-theme', name)
}

function setUiTheme(name) {
  uiTheme.value = name
  applyUiTheme(name)
}
const compareNote = ref('')
const clockHand = ref(0)
const seqTime = ref(null)
const idxTime = ref(null)
const btreeTable = ref('users')
const btreeIndex = ref('')
const btreeData = ref(null)
const btreeLoading = ref(false)

const txnStatus = computed(() => {
  if (lastResult.value.metrics?.explain) return 'EXPLAIN'
  if (running.value) return 'Running'
  return 'Active'
})

const bpmUsage = computed(() => {
  const pool = metricsConfig.value.buffer_pool_size || 20480
  const used = lastResult.value.metrics?.bpm_used
  if (used != null && pool > 0) return Math.min(99, Math.round((used / pool) * 100))
  return 15
})

const treeData = computed(() => {
  const db = catalog.value.databases?.find((d) => d.name === currentDb.value)
  if (!db) return []
  return [
    {
      icon: '📂',
      label: db.name,
      children: [
        {
          icon: '📋',
          label: 'Tables',
          children: (db.tables || []).map((t) => ({
            icon: '▪',
            label: t.name,
            badge: '[.heap]',
            sql: `select * from ${t.name};`,
          })),
        },
        {
          icon: '🌲',
          label: 'Indexes',
          children: indexChildren.value,
        },
      ],
    },
  ]
})

const indexChildren = computed(() => {
  const root = metricsConfig.value.index_roots_page_id ?? 1
  const items = (indexList.value || []).map((idx) => ({
    icon: '▪',
    label: idx.name,
    badge: `Root: ${idx.root ?? root}`,
    sql: idx.sql || 'show indexes;',
  }))
  if (!items.length) {
    items.push({ icon: '▪', label: 'show indexes', badge: `Root: ${root}`, sql: 'show indexes;' })
  }
  return items
})

const COL_TYPE_HINT = {
  id: 'INT',
  age: 'INT',
  count: 'INT',
  num: 'INT',
  payload: 'INT',
  balance: 'INT',
  name: 'CHAR',
  title: 'CHAR',
}

function columnHeader(col) {
  const key = String(col).toLowerCase()
  const t = COL_TYPE_HINT[key]
  return t ? `${col} (${t})` : col
}

function isNumericColumn(col) {
  const cols = lastResult.value.columns || []
  const rows = lastResult.value.rows || []
  const i = cols.indexOf(col)
  if (i < 0) return false
  if (/^(id|age|count|num|payload|balance)$/i.test(col)) return true
  if (!rows.length) return false
  return rows.every((r) => /^-?\d+(\.\d+)?$/.test(String(r[i] ?? '').trim()))
}

const tableRows = computed(() => {
  const cols = lastResult.value.columns || []
  const rows = lastResult.value.rows || []
  return rows.map((r) => {
    const o = {}
    cols.forEach((c, i) => { o[c] = r[i] })
    return o
  })
})

async function loadIndexes() {
  if (!currentDb.value || !healthOk.value) {
    indexList.value = []
    return
  }
  try {
    const res = await executeSql('show indexes;', currentDb.value)
    const cols = (res.columns || []).map((c) => String(c).toLowerCase())
    const nameCol = cols.findIndex((c) => /index/.test(c))
    const tableCol = cols.findIndex((c) => /table/.test(c))
    indexList.value = (res.rows || []).map((row) => {
      const name = row[nameCol >= 0 ? nameCol : 0] || 'index'
      const table = tableCol >= 0 ? row[tableCol] : ''
      return {
        name: String(name),
        root: metricsConfig.value.index_roots_page_id ?? 1,
        sql: table ? `dump btree ${table};` : 'show indexes;',
      }
    })
  } catch {
    indexList.value = []
  }
}

async function loadCatalog() {
  catalogLoading.value = true
  try {
    catalog.value = await getCatalog()
    const names = catalog.value.databases?.map((d) => d.name) || []
    if (!currentDb.value && names.length) {
      currentDb.value = names[0]
    } else if (currentDb.value && names.length && !names.includes(currentDb.value)) {
      currentDb.value = names[0]
    }
    await loadIndexes()
  } catch (e) {
    ElMessage.warning('无法加载目录: ' + e.message)
  } finally {
    catalogLoading.value = false
  }
}

function onTreeClick(node) {
  if (node.sql) sqlText.value = node.sql
}

const BTREE_DEMO_SQL = `drop table users;
create table users (id int unique, name char(32), age int, primary key(id));
insert into users values (1, "Alice", 22);
insert into users values (2, "Bob", 18);
select * from users;`

function splitStatements(text) {
  return text
    .split(';')
    .map((s) => s.trim())
    .filter((s) => s.length > 0 && !s.startsWith('--'))
}

function insertSample() {
  sqlText.value = BTREE_DEMO_SQL
}

async function runExplain() {
  if (!sqlText.value.trim()) return
  running.value = true
  try {
    lastResult.value = await explainSql(sqlText.value, currentDb.value || null)
    resultTab.value = 'metrics'
    ElMessage.success(`EXPLAIN · ${lastResult.value.plan || 'OK'}`)
  } catch (e) {
    ElMessage.error(e.response?.data?.detail || e.message)
  } finally {
    running.value = false
  }
}

async function loadBtree() {
  if (!currentDb.value || !btreeTable.value) {
    ElMessage.warning('请选择数据库并填写表名')
    return
  }
  btreeLoading.value = true
  try {
    const res = await getBtree(currentDb.value, btreeTable.value, btreeIndex.value || undefined)
    btreeData.value = res.btree
    resultTab.value = 'bptree'
    if (!res.btree) ElMessage.warning('未解析到 B+ 树 JSON，请先 CREATE INDEX')
    else ElMessage.success('B+ 树已加载')
  } catch (e) {
    ElMessage.error(e.response?.data?.detail || e.message)
  } finally {
    btreeLoading.value = false
  }
}

async function runSql() {
  if (!sqlText.value.trim()) return
  const stmts = splitStatements(sqlText.value)
  if (!stmts.length) return
  running.value = true
  try {
    let ok = 0
    for (const stmt of stmts) {
      const res = await executeSql(`${stmt};`, currentDb.value || null)
      lastResult.value = res
      if (res.plan === 'SeqScan' && res.elapsed_ms) seqTime.value = res.elapsed_ms
      if (res.plan === 'IndexScan' && res.elapsed_ms) idxTime.value = res.elapsed_ms
      if (!res.ok) {
        ElMessage.error(res.message || `失败: ${stmt}`)
        return
      }
      ok += 1
    }
    if (seqTime.value && idxTime.value) {
      const speedup = (seqTime.value / Math.max(idxTime.value, 0.001)).toFixed(1)
      compareNote.value = `索引加速对比：全表 ${seqTime.value} ms → 索引 ${idxTime.value} ms（约 ${speedup}x）`
    }
    clockHand.value = (clockHand.value + 1) % 10
    ElMessage.success(`已执行 ${ok} 条 SQL · ${lastResult.value.elapsed_ms ?? '-'} ms · ${lastResult.value.plan || 'DML'}`)
    const createdDb = stmts.map((s) => s.match(/create\s+database\s+(\w+)/i)?.[1]).find(Boolean)
    if (createdDb) currentDb.value = createdDb
    await loadCatalog()
    if (stmts.some((s) => /create\s+table\s+users/i.test(s))) {
      btreeTable.value = 'users'
      btreeIndex.value = ''
      await loadBtree()
    }
  } catch (e) {
    ElMessage.error(e.response?.data?.detail || e.message)
  } finally {
    running.value = false
  }
}

async function onExecfile(uploadFile) {
  const file = uploadFile?.raw
  if (!file) return
  if (!currentDb.value) {
    ElMessage.warning('请先在左侧 Catalog 选择数据库（如 school）')
    return
  }
  running.value = true
  const loading = ElMessage.info({
    message: `正在 execfile「${file.name}」，大批量脚本可能需要 1～5 分钟，请勿关闭页面…`,
    duration: 0,
  })
  try {
    lastResult.value = await execfileSql(file, currentDb.value || null)
    await loadCatalog()
    if (!lastResult.value.ok) {
      ElMessage.error(lastResult.value.message || 'execfile 执行失败，见结果区原始输出')
      return
    }
    if (/btree_demo/i.test(file.name)) {
      btreeTable.value = 'btree_demo'
      btreeIndex.value = ''
      await loadBtree()
    }
    ElMessage.success('execfile 执行完成')
  } catch (e) {
    const detail = e.response?.data?.detail
    const msg = e.code === 'ECONNABORTED'
      ? '请求超时：请用 demo-btree-medium.sql，或先在 VM 上 git pull 并重启 API'
      : (e.message === 'Network Error'
        ? '网络错误：API 未启动、IP 错误、或旧 API 超时崩溃。VM 执行 fuser -k 8000/tcp 后 bash backend/start-api.sh'
        : (detail || e.message))
    ElMessage.error(typeof msg === 'string' ? msg : JSON.stringify(msg))
  } finally {
    loading.close?.()
    running.value = false
  }
}

onMounted(async () => {
  applyUiTheme(uiTheme.value)
  try {
    const h = await health()
    healthOk.value = h.bin_exists
  } catch {
    healthOk.value = false
  }
  metricsConfig.value = await getMetricsConfig().catch(() => metricsConfig.value)
  await loadCatalog()
})
</script>

<style>
* { box-sizing: border-box; }
#app { height: 100vh; }
.app-root {
  display: flex;
  flex-direction: column;
  height: 100vh;
  background: var(--bg-app);
}
.top-bar {
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 14px 20px;
  background: var(--bg-panel);
  box-shadow: var(--shadow-bar);
}
.brand {
  display: flex;
  align-items: center;
  gap: 10px;
  font-weight: 600;
  font-size: 15px;
  color: var(--text-primary);
}
.brand-icon { font-size: 18px; }
.brand-text { letter-spacing: 0.02em; }
.top-meta { display: flex; gap: 8px; flex-wrap: wrap; align-items: center; }
.meta-chip {
  font-size: 11px;
  padding: 5px 10px;
  border-radius: 6px;
  background: var(--bg-panel-elevated);
  color: var(--text-secondary);
}
.meta-heap { color: #a5b4fc; }
.meta-online { background: var(--success-bg); color: #86efac; }
.meta-offline { background: var(--danger-bg); color: var(--danger); }
.workspace {
  flex: 1;
  display: grid;
  grid-template-columns: 280px 1fr;
  grid-template-rows: minmax(280px, 1fr) minmax(240px, 1fr);
  gap: 12px;
  padding: 12px 16px 16px;
  min-height: 0;
}
.panel {
  background: var(--bg-panel);
  border: none;
  border-radius: var(--radius);
  padding: 14px 16px;
  overflow: auto;
  box-shadow: var(--shadow-panel);
}
.left-panel {
  grid-row: 1 / 3;
  display: flex;
  flex-direction: column;
  gap: 4px;
}
.editor-panel {
  grid-column: 2;
  display: flex;
  flex-direction: column;
}
.result-panel {
  grid-column: 2;
  min-height: 0;
}
.panel-title {
  font-size: 12px;
  font-weight: 600;
  margin-bottom: 12px;
  color: var(--text-secondary);
  text-transform: uppercase;
  letter-spacing: 0.06em;
}
.panel-sub {
  font-weight: 400;
  text-transform: none;
  letter-spacing: 0;
  color: var(--text-muted);
  font-size: 11px;
  margin-left: 6px;
}
.editor-panel {
  min-height: 0;
}
.editor-grow {
  flex: 1;
  min-height: 0;
  display: flex;
  flex-direction: column;
}
.msg-box.msg-error {
  background: var(--danger-bg);
  border: 1px solid rgba(248, 113, 113, 0.25);
}
.msg-box.msg-error pre {
  color: var(--danger-deep);
}
.engine-desc {
  margin-top: 12px;
}
.catalog-title {
  display: flex;
  align-items: center;
  justify-content: space-between;
}
.catalog-tree {
  flex: 1;
  min-height: 120px;
  margin-bottom: 8px;
}
.tree-node {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  font-size: 13px;
  padding: 2px 0;
}
.tree-icon { opacity: 0.9; font-size: 12px; }
.tree-label { color: var(--text-primary); }
.tree-badge {
  font-size: 10px;
  padding: 2px 6px;
  border-radius: 4px;
  background: rgba(100, 116, 139, 0.25);
  color: var(--text-muted);
  font-family: var(--font-mono);
}
.engine-monitor {
  padding: 12px 0;
  border-top: 1px solid rgba(148, 163, 184, 0.12);
}
.monitor-row {
  display: flex;
  justify-content: space-between;
  font-size: 12px;
  padding: 4px 0;
  color: var(--text-secondary);
}
.monitor-row b {
  font-family: var(--font-mono);
  color: var(--accent-cyan);
  font-weight: 500;
}
.panel-subtitle {
  font-size: 11px;
  color: var(--text-muted);
  margin: 8px 0 8px;
  text-transform: uppercase;
  letter-spacing: 0.05em;
}
.toolbar {
  margin-top: 12px;
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
}
.btn-run { font-weight: 600; }
.btn-ghost {
  --el-button-bg-color: var(--bg-panel-elevated);
  --el-button-border-color: transparent;
  --el-button-text-color: var(--text-secondary);
}
.bpm-box {
  margin-top: auto;
  padding-top: 12px;
  border-top: 1px solid rgba(148, 163, 184, 0.12);
}
.bpm-row { font-size: 12px; margin-bottom: 8px; color: var(--text-secondary); }
.bpm-row b { color: var(--text-primary); font-family: var(--font-mono); }
.bpm-hint { font-size: 11px; color: var(--text-muted); margin-top: 6px; line-height: 1.5; }
.clock-disk { display: flex; gap: 5px; margin-top: 10px; flex-wrap: wrap; }
.clock-sector {
  width: 20px;
  height: 20px;
  border-radius: 50%;
  background: var(--bg-inset);
}
.clock-sector.active {
  background: var(--accent);
  box-shadow: 0 0 10px var(--accent-glow);
}
.msg-box {
  padding: 12px 14px;
  border-radius: var(--radius);
  background: var(--bg-panel-elevated);
  margin-bottom: 12px;
}
.msg-box pre {
  white-space: pre-wrap;
  font-size: 12px;
  font-family: var(--font-mono);
  color: var(--text-secondary);
  margin: 0;
}
.compare-box { margin-top: 14px; }
.btree-toolbar {
  display: flex;
  gap: 10px;
  margin-bottom: 12px;
  flex-wrap: wrap;
}
.btree-hint {
  font-size: 11px;
  color: var(--text-muted);
  margin-top: 10px;
  line-height: 1.5;
}
.btree-hint code {
  font-family: var(--font-mono);
  color: var(--accent-cyan);
  background: rgba(6, 182, 212, 0.1);
  padding: 2px 6px;
  border-radius: 4px;
}
.result-panel :deep(.el-tabs__content) {
  padding-top: 4px;
}
</style>
