<template>
  <div class="monaco-wrap" :class="{ focused: isFocused, light: light }">
    <div ref="host" class="monaco-host" />
  </div>
</template>

<script setup>
import { onBeforeUnmount, onMounted, ref, watch } from 'vue'
import * as monaco from 'monaco-editor'

const props = defineProps({
  modelValue: { type: String, default: '' },
  light: { type: Boolean, default: false },
})
const emit = defineEmits(['update:modelValue'])

const host = ref(null)
const isFocused = ref(false)
let editor = null

function monacoTheme() {
  return props.light ? 'vs' : 'vs-dark'
}

onMounted(() => {
  editor = monaco.editor.create(host.value, {
    value: props.modelValue,
    language: 'sql',
    theme: monacoTheme(),
    minimap: { enabled: false },
    fontSize: 13,
    fontFamily: "'JetBrains Mono', 'Fira Code', Consolas, monospace",
    fontLigatures: true,
    lineNumbers: 'on',
    padding: { top: 14, bottom: 14 },
    automaticLayout: true,
    scrollBeyondLastLine: false,
    renderLineHighlight: 'line',
    cursorBlinking: 'smooth',
    smoothScrolling: true,
    roundedSelection: true,
    bracketPairColorization: { enabled: true },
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

watch(() => props.light, (v) => {
  monaco.editor.setTheme(v ? 'vs' : 'vs-dark')
})

onBeforeUnmount(() => editor?.dispose())
</script>

<style scoped>
.monaco-wrap {
  flex: 1;
  min-height: 180px;
  border-radius: var(--radius);
  padding: 3px;
  background: var(--bg-input);
  transition: box-shadow 0.25s ease, background 0.2s ease;
}
.monaco-wrap.focused {
  background: var(--bg-panel-elevated);
  box-shadow:
    0 0 0 2px var(--accent-glow),
    0 0 20px rgba(59, 130, 246, 0.15);
}
.monaco-wrap.light.focused {
  box-shadow:
    0 0 0 2px var(--accent-glow),
    0 0 16px rgba(37, 99, 235, 0.12);
}
.monaco-host {
  height: 100%;
  min-height: 176px;
  border-radius: 6px;
  overflow: hidden;
}
</style>
