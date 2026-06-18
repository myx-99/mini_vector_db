<template>
  <v-chart v-if="option" class="chart" :option="option" autoresize />
  <el-empty v-else description="选择表与索引后点击「加载 B+ 树」" />
</template>

<script setup>
import { computed } from 'vue'
import { use } from 'echarts/core'
import { TreeChart } from 'echarts/charts'
import { TooltipComponent } from 'echarts/components'
import { CanvasRenderer } from 'echarts/renderers'
import VChart from 'vue-echarts'

use([CanvasRenderer, TreeChart, TooltipComponent])

const props = defineProps({
  btree: { type: Object, default: null },
})

function formatKeys(keys) {
  if (!keys?.length) return ''
  if (keys[0]?.startsWith?.('k')) return `keys × ${keys.length}`
  return `[ ${keys.join(' | ')} ]`
}

function toEchartsNode(node) {
  if (!node || node.empty) return { name: '(empty)' }
  const isLeaf = node.type === 'leaf'
  const keysStr = formatKeys(node.keys)
  const kind = isLeaf ? 'Leaf' : 'Internal'
  const name = `${kind} · Page ${node.page_id}\n${keysStr || `entries: ${node.size}`}`
  const children = (node.children || []).map((c) => toEchartsNode(c)).filter(Boolean)

  return {
    name,
    symbol: 'roundRect',
    symbolSize: isLeaf ? [118, 52] : [128, 56],
    itemStyle: {
      color: isLeaf ? '#134e4a' : '#1e3a5f',
      borderColor: isLeaf ? '#06b6d4' : '#3b82f6',
      borderWidth: 2,
      shadowBlur: 10,
      shadowColor: isLeaf ? 'rgba(6, 182, 212, 0.3)' : 'rgba(59, 130, 246, 0.3)',
    },
    label: {
      color: '#f1f5f9',
      fontSize: 11,
      fontFamily: 'JetBrains Mono, Consolas, monospace',
      lineHeight: 17,
    },
    ...(children.length ? { children } : {}),
  }
}

const option = computed(() => {
  if (!props.btree || props.btree.empty) return null
  const root = toEchartsNode(props.btree.root)
  if (!root) return null
  return {
    backgroundColor: 'transparent',
    tooltip: {
      trigger: 'item',
      backgroundColor: 'transparent',
      borderColor: '#3b82f6',
      borderWidth: 1,
      textStyle: { color: '#f1f5f9', fontSize: 12, fontFamily: 'JetBrains Mono, monospace' },
    },
    series: [
      {
        type: 'tree',
        data: [root],
        top: '6%',
        left: '6%',
        bottom: '6%',
        right: '10%',
        orient: 'LR',
        edgeShape: 'polyline',
        edgeForkPosition: '63%',
        initialTreeDepth: 5,
        expandAndCollapse: true,
        symbol: 'roundRect',
        lineStyle: {
          color: 'rgba(59, 130, 246, 0.4)',
          width: 1.5,
          curveness: 0.15,
        },
        label: {
          position: 'inside',
          verticalAlign: 'middle',
          align: 'center',
        },
        leaves: {
          label: { position: 'inside' },
        },
        animationDuration: 500,
        animationDurationUpdate: 380,
      },
    ],
  }
})
</script>

<style scoped>
.chart {
  height: 320px;
  width: 100%;
  border-radius: var(--radius-lg);
  background: var(--bg-inset);
  padding: 12px;
}
</style>
