<template>
  <div v-if="operators.length" class="volcano-flow">
    <span class="volcano-title">火山模型 · 算子链</span>
    <div class="volcano-track">
      <template v-for="(op, i) in operators" :key="op.id">
        <div class="op-node" :class="op.kind">
          <span class="op-icon">{{ op.icon }}</span>
          <span class="op-name">{{ op.label }}</span>
          <span v-if="op.hint" class="op-hint">{{ op.hint }}</span>
        </div>
        <span v-if="i < operators.length - 1" class="op-arrow">→</span>
      </template>
    </div>
  </div>
</template>

<script setup>
import { computed } from 'vue'

const props = defineProps({
  plan: { type: String, default: '' },
  explain: { type: Boolean, default: false },
  sql: { type: String, default: '' },
})

const operators = computed(() => {
  const plan = props.plan || ''
  const sql = (props.sql || '').toLowerCase()
  const ops = []

  if (plan === 'IndexScan') {
    ops.push({
      id: 'scan',
      kind: 'scan-index',
      icon: '◆',
      label: 'IndexScan',
      hint: 'B+ 树点查 / 范围',
    })
  } else if (plan === 'SeqScan') {
    ops.push({
      id: 'scan',
      kind: 'scan-seq',
      icon: '◇',
      label: 'SeqScan',
      hint: '.heap 全表',
    })
  } else if (plan) {
    ops.push({ id: 'scan', kind: 'scan-dml', icon: '⚙', label: plan, hint: 'DML' })
  } else if (props.explain) {
    ops.push({ id: 'scan', kind: 'scan-seq', icon: '◇', label: 'Scan', hint: 'EXPLAIN' })
  }

  if (/select\s/i.test(sql) && ops.length) {
    if (/where\s/i.test(sql)) {
      ops.unshift({
        id: 'filter',
        kind: 'filter',
        icon: '⊗',
        label: 'Filter',
        hint: '谓词下推',
      })
    }
    ops.push({
      id: 'project',
      kind: 'project',
      icon: 'π',
      label: 'Project',
      hint: '列投影',
    })
  }

  if (ops.length) {
    ops.push({ id: 'out', kind: 'output', icon: '▣', label: 'Output', hint: '客户端' })
  }
  return ops
})
</script>

<style scoped>
.volcano-flow {
  margin: 12px 0 4px;
  padding: 12px 14px;
  border-radius: var(--radius);
  background: var(--bg-inset);
}
.volcano-title {
  display: block;
  font-size: 10px;
  text-transform: uppercase;
  letter-spacing: 0.08em;
  color: var(--text-muted);
  margin-bottom: 10px;
}
.volcano-track {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 8px;
}
.op-node {
  display: inline-flex;
  flex-direction: column;
  align-items: flex-start;
  gap: 2px;
  padding: 8px 12px;
  border-radius: var(--radius);
  background: var(--bg-panel-elevated);
  min-width: 88px;
}
.op-node.scan-index {
  background: var(--success-bg);
  border: 1px solid rgba(34, 197, 94, 0.3);
}
.op-node.scan-seq {
  background: var(--warn-bg);
  border: 1px solid rgba(245, 158, 11, 0.3);
}
.op-node.filter {
  border: 1px solid rgba(59, 130, 246, 0.35);
}
.op-node.output {
  border: 1px dashed rgba(148, 163, 184, 0.35);
}
.op-icon {
  font-size: 14px;
  line-height: 1;
}
.op-name {
  font-size: 12px;
  font-weight: 600;
  font-family: var(--font-mono);
  color: var(--text-primary);
}
.op-hint {
  font-size: 10px;
  color: var(--text-muted);
}
.op-arrow {
  color: var(--accent-cyan);
  font-size: 16px;
  font-weight: 600;
  opacity: 0.85;
}
</style>
