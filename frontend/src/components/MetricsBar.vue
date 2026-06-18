<template>
  <div class="metrics-wrap">
    <div v-if="visible" class="metrics-bar">
      <div class="metrics-label">📊 Status &amp; Metrics</div>
      <div class="metrics-pills">
        <div v-if="plan" class="pill" :class="plan === 'IndexScan' ? 'pill-scan' : plan === 'SeqScan' ? 'pill-seq' : 'pill-neutral'">
          <span class="pill-icon">{{ plan === 'IndexScan' ? '🟩' : plan === 'SeqScan' ? '🟧' : '⚙' }}</span>
          <span class="pill-label">{{ plan }}</span>
        </div>
        <div v-if="elapsedMs != null" class="pill pill-time">
          <span class="pill-icon">⏱</span>
          <span class="pill-value">{{ formatMs(elapsedMs) }}</span>
          <span class="pill-unit">ms</span>
        </div>
        <div v-if="rowCount != null" class="pill pill-rows">
          <span class="pill-icon">📖</span>
          <span class="pill-value">{{ rowCount }}</span>
          <span class="pill-unit">{{ rowCount === 1 ? 'row' : 'rows' }}</span>
        </div>
        <div v-if="fetch != null" class="pill pill-bpm">
          <span class="pill-icon">📥</span>
          <span class="pill-label">BPM</span>
          <span class="pill-value">Hit {{ hitPct }}%</span>
          <span class="pill-unit">{{ hit ?? 0 }}/{{ fetch }}</span>
        </div>
        <div v-if="lsn != null" class="pill pill-lsn">
          <span class="pill-icon">🪵</span>
          <span class="pill-label">LSN</span>
          <span class="pill-value">#{{ lsn }}</span>
        </div>
      </div>
    </div>
    <el-alert
      v-if="errorMessage"
      class="error-alert"
      type="error"
      :title="errorMessage"
      show-icon
      :closable="false"
    />
  </div>
</template>

<script setup>
import { computed } from 'vue'

const props = defineProps({
  result: { type: Object, default: () => ({}) },
})

const plan = computed(() => props.result?.plan)
const elapsedMs = computed(() => props.result?.elapsed_ms)
const rowCount = computed(() => props.result?.row_count)
const fetch = computed(() => props.result?.metrics?.fetch)
const hit = computed(() => props.result?.metrics?.hit)
const lsn = computed(() => props.result?.metrics?.lsn)

const hitPct = computed(() => {
  const f = fetch.value
  const h = hit.value ?? 0
  if (f == null || f === 0) return h > 0 ? 100 : 0
  return Math.min(100, Math.round((h / f) * 100))
})

const errorMessage = computed(() => {
  if (props.result?.ok === false && props.result?.message) return props.result.message
  return ''
})

const visible = computed(
  () => plan.value || elapsedMs.value != null || rowCount.value != null || fetch.value != null || lsn.value != null,
)

function formatMs(v) {
  const n = Number(v)
  if (Number.isNaN(n)) return v
  return n < 1 ? n.toFixed(3) : n < 10 ? n.toFixed(2) : String(Math.round(n * 100) / 100)
}
</script>

<style scoped>
.metrics-wrap {
  margin-top: 12px;
}
.metrics-bar {
  padding: 12px 14px;
  border-radius: var(--radius);
  background: var(--bg-inset);
}
.metrics-label {
  font-size: 10px;
  font-weight: 600;
  text-transform: uppercase;
  letter-spacing: 0.07em;
  color: var(--text-muted);
  margin-bottom: 10px;
}
.metrics-pills {
  display: flex;
  flex-wrap: wrap;
  gap: 10px;
}
.pill {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  padding: 8px 14px;
  border-radius: 999px;
  font-size: 12px;
  background: var(--bg-panel-elevated);
  color: var(--text-secondary);
}
.pill-scan {
  background: var(--success-bg);
  color: #86efac;
  border: 1px solid rgba(34, 197, 94, 0.35);
}
.pill-seq {
  background: var(--warn-bg);
  color: #fcd34d;
  border: 1px solid rgba(245, 158, 11, 0.35);
}
.pill-neutral {
  border: 1px solid rgba(148, 163, 184, 0.2);
}
.pill-time .pill-value,
.pill-rows .pill-value,
.pill-bpm .pill-value,
.pill-lsn .pill-value {
  font-family: var(--font-mono);
  font-weight: 600;
  color: var(--accent-cyan);
  font-size: 14px;
}
.pill-icon {
  font-size: 13px;
}
.pill-label {
  font-size: 11px;
  text-transform: uppercase;
  letter-spacing: 0.04em;
}
.pill-unit {
  font-size: 11px;
  color: var(--text-muted);
}
.error-alert {
  margin-top: 10px;
  border-radius: var(--radius);
}
</style>
