<script setup lang="ts">
import { ref } from 'vue'
import { mapPage, translateAddress } from '../api/vmsim'
import type { TranslationResult } from '../api/vmsim'
import AddressTrace from '../components/AddressTrace.vue'

const mappingAddress = ref('0x12345000')
const frameNumber = ref('0x2A')
const accessAddress = ref('0x12345678')

/* 两个操作共享同一个模拟器，等待响应时防止重复提交 */
const pending = ref<'map' | 'translate' | null>(null)
const mappingSaved = ref(false)
const mappingError = ref('')
const accessError = ref('')
const result = ref<TranslationResult | null>(null)

async function saveMapping() {
  if (pending.value !== null) return

  pending.value = 'map'
  mappingSaved.value = false
  mappingError.value = ''

  try {
    await mapPage(mappingAddress.value, frameNumber.value)
    mappingSaved.value = true

    /* 映射修改后重新访问，防止把旧轨迹当成新映射的结果 */
    result.value = null
    accessError.value = ''
  } catch (error) {
    mappingError.value = error instanceof Error ? error.message : '保存映射失败。'
  } finally {
    pending.value = null
  }
}

async function runTranslation() {
  if (pending.value !== null) return

  pending.value = 'translate'
  accessError.value = ''
  result.value = null

  try {
    result.value = await translateAddress(accessAddress.value)
  } catch (error) {
    accessError.value = error instanceof Error ? error.message : '地址转换失败。'
  } finally {
    pending.value = null
  }
}
</script>

<template>
  <main class="workspace" lang="zh-CN">
    <header class="intro">
      <p class="wordmark">VMSim</p>
      <h1>虚拟地址转换</h1>
    </header>

    <div class="workbench">
      <section class="controls" aria-label="模拟操作">
        <form class="task" @submit.prevent="saveMapping">
          <h2>页表映射</h2>

          <label for="mapping-address">虚拟页地址</label>
          <input id="mapping-address" v-model="mappingAddress" spellcheck="false" required>

          <label for="frame-number">物理页框号</label>
          <input id="frame-number" v-model="frameNumber" spellcheck="false" required>

          <button type="submit" :disabled="pending !== null">
            {{ pending === 'map' ? '正在保存…' : '保存映射' }}
          </button>
          <p v-if="mappingError" class="error" role="alert">{{ mappingError }}</p>
          <p v-else-if="mappingSaved" class="saved" role="status">映射已保存</p>
        </form>

        <form class="task" @submit.prevent="runTranslation">
          <h2>单次访问</h2>

          <label for="access-address">虚拟地址</label>
          <input id="access-address" v-model="accessAddress" spellcheck="false" required>

          <button type="submit" :disabled="pending !== null">
            {{ pending === 'translate' ? '正在转换…' : '执行转换' }}
          </button>
          <p v-if="accessError" class="error" role="alert">{{ accessError }}</p>
        </form>
      </section>

      <AddressTrace :result="result" />
    </div>
  </main>
</template>

<style scoped>
.workspace {
  --ink: #17332e;
  --muted: #4c655e;
  --line: #c6d2c6;
  --action: #206049;
  min-height: 100svh;
  box-sizing: border-box;
  padding: clamp(20px, 5vw, 52px);
  color: var(--ink);
  color-scheme: light;
  background: #f5f3e9;
  text-align: left;
  font: 16px/1.5 'Microsoft YaHei', 'Noto Sans CJK SC', sans-serif;
}

.intro {
  border-top: 3px solid var(--ink);
  padding: 16px 0 24px;
}

.wordmark {
  color: var(--action);
  font: 700 15px/1.2 Consolas, 'Liberation Mono', monospace;
}

.intro h1 {
  margin: 8px 0;
  color: var(--ink);
  font-family: inherit;
  font-size: clamp(30px, 5vw, 54px);
  font-weight: 700;
  line-height: 1.2;
  letter-spacing: 0;
}

label {
  color: var(--muted);
}

.workbench {
  display: grid;
  grid-template-columns: minmax(230px, 1fr) minmax(0, 1.6fr);
  align-items: start;
  gap: 20px;
}

.controls {
  border: 1px solid var(--line);
  border-radius: 12px;
  background: #fcfcf4;
}

.task {
  display: grid;
  gap: 8px;
  padding: clamp(14px, 2.4vw, 24px);
}

.task + .task {
  border-top: 1px solid var(--line);
}

.task h2 {
  margin: 0 0 6px;
  color: var(--ink);
  font-family: inherit;
  font-size: 20px;
  font-weight: 700;
}

label, .error, .saved {
  font-size: 14px;
}

input, button {
  min-height: 42px;
  box-sizing: border-box;
  border-radius: 6px;
  font-size: 15px;
}

input {
  width: 100%;
  border: 1px solid #9eafa4;
  padding: 8px 10px;
  color: var(--ink);
  background: #fff;
  font-family: Consolas, 'Liberation Mono', monospace;
}

button {
  justify-self: start;
  margin-top: 4px;
  border: 0;
  padding: 8px 16px;
  color: #fff;
  background: var(--action);
  cursor: pointer;
}

button:disabled {
  opacity: 0.65;
  cursor: wait;
}

input:focus-visible, button:focus-visible {
  outline: 2px solid var(--action);
  outline-offset: 2px;
}

.error {
  color: #963b22;
}

.saved {
  color: var(--action);
}

@media (max-width: 760px) {
  .workbench {
    grid-template-columns: 1fr;
  }
}
</style>
