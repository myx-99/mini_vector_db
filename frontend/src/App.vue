<template>
  <div class="app-root">
    <header class="top-bar">
      <div class="brand">
        <el-icon><Monitor /></el-icon>
        <span>MiniSQL 可视化管理控制台</span>
      </div>
      <div class="top-meta">
        <el-tag type="success" size="small">CLOCK 置换</el-tag>
        <el-tag type="warning" size="small">独占 .heap</el-tag>
        <el-tag size="small">B+ 根页 #1</el-tag>
        <el-tag :type="healthOk ? 'success' : 'danger'" size="small">
          API {{ healthOk ? '在线' : '离线' }}
        </el-tag>
      </div>
    </header>

    <div class="workspace">
      <!-- 左侧 Catalog -->
      <aside class="panel left-panel">
        <div class="panel-title catalog-title">
          <span>数据库架构 (Catalog)</span>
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
          @node-click="onTreeClick"
        />
        <div class="bpm-box">
          <div class="panel-subtitle">缓冲池 BPM</div>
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
        <div class="panel-title">SQL 编辑器 (Monaco)</div>
        <MonacoSqlEditor v-model="sqlText" />
        <div class="toolbar">
          <el-button type="primary" :icon="VideoPlay" :loading="running" @click="runSql">运行</el-button>
          <el-button :icon="Document" :loading="running" @click="runExplain">EXPLAIN</el-button>
          <el-upload :show-file-list="false" :auto-upload="false" accept=".sql,.txt" @change="onExecfile">
            <el-button :icon="FolderOpened">execfile</el-button>
          </el-upload>
          <el-button @click="sqlText = ''">清空</el-button>
          <el-button @click="insertSample">示例 SQL</el-button>
        </div>
      </section>

      <!-- 右下结果 -->
      <section class="panel result-panel">
        <el-tabs v-model="resultTab">
          <el-tab-pane label="数据表格" name="table">
            <div v-if="lastResult.plan" class="perf-banner" :class="lastResult.plan">
              <span class="perf-ms">{{ lastResult.elapsed_ms }} ms</span>
              <span>{{ lastResult.scan_hint || lastResult.plan }}</span>
            </div>
            <div v-if="lastResult.message && !lastResult.rows?.length" class="msg-box">
              <pre>{{ lastResult.message }}</pre>
            </div>
            <el-table v-if="lastResult.columns?.length" :data="tableRows" border stripe size="small" max-height="280">
              <el-table-column v-for="col in lastResult.columns" :key="col" :prop="col" :label="col" />
            </el-table>
            <el-empty v-if="!lastResult.columns?.length && !lastResult.message" description="执行 SQL 后显示结果" />
          </el-tab-pane>

          <el-tab-pane label="引擎状态" name="metrics">
            <el-descriptions :column="2" border size="small">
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

          <el-tab-pane label="B+ 树可视化" name="bptree">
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
import { Document, FolderOpened, Monitor, VideoPlay } from '@element-plus/icons-vue'
import MonacoSqlEditor from './components/MonacoSqlEditor.vue'
import BptreeChart from './components/BptreeChart.vue'
import { executeSql, explainSql, execfileSql, getBtree, getCatalog, getMetricsConfig, health } from './api/client.js'

const catalog = ref({ databases: [] })
const catalogLoading = ref(false)
const currentDb = ref('')
const sqlText = ref('show tables;')
const running = ref(false)
const resultTab = ref('table')
const lastResult = ref({})
const metricsConfig = ref({ replacer: 'CLOCK', buffer_pool_size: 20480 })
const healthOk = ref(false)
const compareNote = ref('')
const clockHand = ref(0)
const seqTime = ref(null)
const idxTime = ref(null)
const btreeTable = ref('users')
const btreeIndex = ref('')
const btreeData = ref(null)
const btreeLoading = ref(false)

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
      label: `DB: ${db.name}`,
      children: [
        {
          label: 'Tables (堆表空间)',
          children: (db.tables || []).map((t) => ({
            label: t.label || `${t.name} (.heap)`,
            sql: `select * from ${t.name};`,
          })),
        },
        {
          label: 'Indexes (B+ 根页 1)',
          children: [{ label: '执行 show indexes from <table>;', sql: 'show tables;' }],
        },
      ],
    },
  ]
})

const tableRows = computed(() => {
  const cols = lastResult.value.columns || []
  const rows = lastResult.value.rows || []
  return rows.map((r) => {
    const o = {}
    cols.forEach((c, i) => { o[c] = r[i] })
    return o
  })
})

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
body { margin: 0; font-family: 'Segoe UI', system-ui, sans-serif; background: #0f1419; color: #e6edf3; }
#app { height: 100vh; }
.app-root { display: flex; flex-direction: column; height: 100vh; }
.top-bar {
  display: flex; align-items: center; justify-content: space-between;
  padding: 10px 16px; background: #161b22; border-bottom: 1px solid #30363d;
}
.brand { display: flex; align-items: center; gap: 8px; font-weight: 600; font-size: 15px; }
.top-meta { display: flex; gap: 8px; flex-wrap: wrap; }
.workspace {
  flex: 1; display: grid;
  grid-template-columns: 260px 1fr;
  grid-template-rows: 1fr 1fr;
  gap: 8px; padding: 8px; min-height: 0;
}
.panel { background: #161b22; border: 1px solid #30363d; border-radius: 8px; padding: 10px; overflow: auto; }
.left-panel { grid-row: 1 / 3; display: flex; flex-direction: column; }
.editor-panel { grid-column: 2; }
.result-panel { grid-column: 2; min-height: 0; }
.panel-title { font-size: 13px; font-weight: 600; margin-bottom: 8px; color: #8b949e; }
.catalog-title { display: flex; align-items: center; justify-content: space-between; }
.panel-subtitle { font-size: 12px; color: #8b949e; margin: 12px 0 6px; }
.sql-editor textarea { font-family: 'Consolas', 'Monaco', monospace; font-size: 13px; }
.toolbar { margin-top: 8px; display: flex; flex-wrap: wrap; gap: 8px; }
.bpm-box { margin-top: auto; padding-top: 12px; border-top: 1px solid #30363d; }
.bpm-row { font-size: 12px; margin-bottom: 6px; }
.bpm-hint { font-size: 11px; color: #8b949e; margin-top: 4px; }
.clock-disk { display: flex; gap: 4px; margin-top: 8px; flex-wrap: wrap; }
.clock-sector {
  width: 18px; height: 18px; border-radius: 50%; background: #21262d; border: 1px solid #30363d;
}
.clock-sector.active { background: #388bfd; box-shadow: 0 0 6px #388bfd; }
.perf-banner {
  display: flex; align-items: baseline; gap: 12px; padding: 10px 12px; margin-bottom: 8px;
  border-radius: 6px; font-size: 14px;
}
.perf-banner.IndexScan { background: #12261e; border: 1px solid #238636; }
.perf-banner.SeqScan { background: #2d1f12; border: 1px solid #d29922; }
.perf-ms { font-size: 22px; font-weight: 700; }
.msg-box pre { white-space: pre-wrap; font-size: 12px; color: #8b949e; }
.raw-out { font-size: 11px; color: #8b949e; max-height: 240px; overflow: auto; }
.compare-box { margin-top: 12px; }
.btree-toolbar { display: flex; gap: 8px; margin-bottom: 8px; flex-wrap: wrap; }
.btree-hint { font-size: 11px; color: #8b949e; margin-top: 8px; }
</style>
