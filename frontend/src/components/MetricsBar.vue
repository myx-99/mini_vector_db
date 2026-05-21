<template>
  <div v-if="visible" class="metrics-bar">
    <div v-if="plan" class="pill" :class="plan === 'IndexScan' ? 'pill-scan' : 'pill-seq'">
      <span class="pill-icon">{{ plan === 'IndexScan' ? '◆' : '◇' }}</span>
      <span class="pill-label">{{ plan === 'IndexScan' ? 'IndexScan' : 'SeqScan' }}</span>
    </div>
    <div v-if="elapsedMs != null" class="pill pill-time">
      <span class="pill-icon">⏱</span>
      <span class="pill-value">{{ elapsedMs }}</span>
      <span class="pill-unit">ms</span>
    </div>
    <div v-if="rowCount != null" class="pill pill-rows">
      <span class="pill-icon">📖</span>
      <span class="pill-value">{{ rowCount }}</span>
      <span class="pill-unit">rows</span>
    </div>
    <div v-if="fetch != null" class="pill pill-bpm">
      <span class="pill-icon">📥</span>
      <span class="pill-label">Hit/Fetch</span>
      <span class="pill-value">{{ hit ?? 0 }}/{{ fetch }}</span>
    </div>
    <div v-if="lsn != null" class="pill pill-lsn">
      <span class="pill-icon">🪵</span>
      <span class="pill-label">LSN</span>
      <span class="pill-value">#{{ lsn }}</span>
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
const errorMessage = computed(() => {
  if (props.result?.ok === false && props.result?.message) return props.result.message
  return ''
})
const visible = computed(
  () => plan.value || elapsedMs.value != null || rowCount.value != null || fetch.value != null,
)
</script>

<style scoped>
.metrics-bar {
  display: flex;
  flex-wrap: wrap;
  gap: 10px;
  margin-bottom: 14px;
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
.pill-time .pill-value,
.pill-rows .pill-value,
.pill-bpm .pill-value {
  font-family: var(--font-mono);
  font-weight: 600;
  color: var(--accent-cyan);
  font-size: 14px;
}
.pill-icon {
  opacity: 0.85;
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
  margin-bottom: 12px;
  border-radius: var(--radius);
}
</style>
