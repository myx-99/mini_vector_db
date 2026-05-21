<template>
  <div ref="host" class="monaco-host" />
</template>

<script setup>
import { onBeforeUnmount, onMounted, ref, watch } from 'vue'
import * as monaco from 'monaco-editor'

const props = defineProps({
  modelValue: { type: String, default: '' },
})
const emit = defineEmits(['update:modelValue'])

const host = ref(null)
let editor = null

onMounted(() => {
  editor = monaco.editor.create(host.value, {
    value: props.modelValue,
    language: 'sql',
    theme: 'vs-dark',
    minimap: { enabled: false },
    fontSize: 13,
    lineNumbers: 'on',
    automaticLayout: true,
    scrollBeyondLastLine: false,
  })
  editor.onDidChangeModelContent(() => {
    emit('update:modelValue', editor.getValue())
  })
})

watch(() => props.modelValue, (v) => {
  if (editor && editor.getValue() !== v) editor.setValue(v || '')
})

onBeforeUnmount(() => editor?.dispose())
</script>

<style scoped>
.monaco-host {
  height: 220px;
  border: 1px solid #30363d;
  border-radius: 6px;
  overflow: hidden;
}
</style>
