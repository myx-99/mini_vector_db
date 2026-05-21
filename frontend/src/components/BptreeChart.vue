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
  const title = isLeaf ? 'Leaf Page' : 'Internal Page'
  const name = `${title} · #${node.page_id}\n${keysStr || `entries: ${node.size}`}`

  const children = (node.children || []).map((c) => toEchartsNode(c)).filter(Boolean)

  return {
    name,
    symbol: 'roundRect',
    symbolSize: isLeaf ? [100, 44] : [110, 48],
    itemStyle: {
      color: isLeaf ? '#134e4a' : '#1e3a5f',
      borderColor: isLeaf ? '#06b6d4' : '#3b82f6',
      borderWidth: 2,
      shadowBlur: 8,
      shadowColor: isLeaf ? 'rgba(6, 182, 212, 0.25)' : 'rgba(59, 130, 246, 0.25)',
    },
    label: {
      color: '#f1f5f9',
      fontSize: 11,
      fontFamily: 'JetBrains Mono, Consolas, monospace',
      lineHeight: 16,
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
      backgroundColor: '#1e293b',
      borderColor: '#3b82f6',
      textStyle: { color: '#f1f5f9', fontSize: 12 },
    },
    series: [
      {
        type: 'tree',
        data: [root],
        top: '4%',
        left: '8%',
        bottom: '4%',
        right: '12%',
        orient: 'LR',
        edgeShape: 'polyline',
        edgeForkPosition: '63%',
        initialTreeDepth: 4,
        expandAndCollapse: true,
        symbol: 'roundRect',
        lineStyle: {
          color: 'rgba(59, 130, 246, 0.45)',
          width: 2,
          curveness: 0.2,
        },
        label: {
          position: 'inside',
          verticalAlign: 'middle',
          align: 'center',
        },
        leaves: {
          label: { position: 'inside' },
        },
        animationDuration: 450,
        animationDurationUpdate: 350,
      },
    ],
  }
})
</script>

<style scoped>
.chart {
  height: 300px;
  width: 100%;
  border-radius: var(--radius);
  background: rgba(15, 23, 42, 0.5);
  padding: 8px;
}
</style>
