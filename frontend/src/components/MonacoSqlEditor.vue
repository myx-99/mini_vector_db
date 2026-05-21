<template>
  <div class="monaco-wrap" :class="{ focused: isFocused }">
    <div ref="host" class="monaco-host" />
  </div>
</template>

<script setup>
import { onBeforeUnmount, onMounted, ref, watch } from 'vue'
import * as monaco from 'monaco-editor'

const props = defineProps({
  modelValue: { type: String, default: '' },
})
const emit = defineEmits(['update:modelValue'])

const host = ref(null)
const isFocused = ref(false)
let editor = null

onMounted(() => {
  editor = monaco.editor.create(host.value, {
    value: props.modelValue,
    language: 'sql',
    theme: 'vs-dark',
    minimap: { enabled: false },
    fontSize: 13,
    fontFamily: "'JetBrains Mono', 'Fira Code', Consolas, monospace",
    fontLigatures: true,
    lineNumbers: 'on',
    padding: { top: 12, bottom: 12 },
    automaticLayout: true,
    scrollBeyondLastLine: false,
    renderLineHighlight: 'line',
    cursorBlinking: 'smooth',
    smoothScrolling: true,
  })
  editor.onDidChangeModelContent(() => {
    emit('update:modelValue', editor.getValue())
  })
  editor.onDidFocusEditorText(() => { isFocused.value = true })
  editor.onDidBlurEditorText(() => { isFocused.value = false })
})

watch(() => props.modelValue, (v) => {
  if (editor && editor.getValue() !== v) editor.setValue(v || '')
})

onBeforeUnmount(() => editor?.dispose())
</script>

<style scoped>
.monaco-wrap {
  border-radius: var(--radius);
  padding: 2px;
  background: var(--bg-input);
  transition: box-shadow 0.2s ease;
}
.monaco-wrap.focused {
  box-shadow: 0 0 0 2px var(--accent-glow), 0 0 20px rgba(59, 130, 246, 0.15);
}
.monaco-host {
  height: 200px;
  border-radius: 6px;
  overflow: hidden;
}
</style>
