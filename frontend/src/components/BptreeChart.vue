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

function toEchartsNode(node) {
  if (!node || node.empty) return { name: '(empty)' }
  const label = `${node.type} #${node.page_id} (${node.size})`
  const children = (node.children || []).map((c) => toEchartsNode(c)).filter(Boolean)
  return children.length ? { name: label, children } : { name: label }
}

const option = computed(() => {
  if (!props.btree || props.btree.empty) return null
  const root = toEchartsNode(props.btree.root)
  if (!root) return null
  return {
    tooltip: { trigger: 'item' },
    series: [
      {
        type: 'tree',
        data: [root],
        top: '5%',
        left: '10%',
        bottom: '5%',
        right: '15%',
        symbolSize: 10,
        label: { fontSize: 11, color: '#e6edf3' },
        lineStyle: { color: '#58a6ff' },
        expandAndCollapse: true,
        initialTreeDepth: 3,
      },
    ],
  }
})
</script>

<style scoped>
.chart {
  height: 280px;
  width: 100%;
}
</style>
