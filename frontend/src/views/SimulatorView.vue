<script setup lang="ts">
import { onMounted, ref } from 'vue'
import { getStats, mapPage, resetSimulator, translateAddress, unmapPage } from '../api/vmsim'
import type { SimulatorStats, TranslationResult } from '../api/vmsim'
import AddressTrace from '../components/AddressTrace.vue'
import SimulatorStatsPanel from '../components/SimulatorStatsPanel.vue'

const mappingAddress = ref('0x12345000')
const frameNumber = ref('0x2A')
const accessAddress = ref('0x12345678')

type Operation = 'map' | 'unmap' | 'translate' | 'reset' | 'stats'

const pending = ref<Operation | null>(null)
const mappingMessage = ref('')
const mappingError = ref('')
const accessError = ref('')
const resetMessage = ref('')
const resetError = ref('')
const statsError = ref('')
const result = ref<TranslationResult | null>(null)
const stats = ref<SimulatorStats | null>(null)

/* 一个操作结束并更新界面后，再接受下一次提交 */
async function runOperation(operation: Operation, action: () => Promise<void>) {
  if (pending.value !== null) return

  pending.value = operation
  try {
    await action()
  } finally {
    pending.value = null
  }
}

async function refreshStats() {
  statsError.value = ''
  try {
    stats.value = await getStats()
  } catch (error) {
    stats.value = null
    statsError.value = error instanceof Error ? error.message : '读取统计失败。'
  }
}

function updateMapping(operation: 'map' | 'unmap') {
  return runOperation(operation, async () => {
    mappingMessage.value = ''
    mappingError.value = ''

    try {
      if (operation === 'map') {
        await mapPage(mappingAddress.value, frameNumber.value)
        mappingMessage.value = '映射已保存'
      } else {
        await unmapPage(mappingAddress.value)
        mappingMessage.value = '映射已删除'
      }

      /* 映射变化后清除旧轨迹，以便下次访问显示当前结果 */
      result.value = null
      accessError.value = ''
      if (stats.value === null) await refreshStats()
    } catch (error) {
      mappingError.value = error instanceof Error ? error.message : '映射操作失败。'
    }
  })
}

function runTranslation() {
  return runOperation('translate', async () => {
    accessError.value = ''
    result.value = null

    try {
      result.value = await translateAddress(accessAddress.value)
    } catch (error) {
      accessError.value = error instanceof Error ? error.message : '地址转换失败。'
    } finally {
      /* 输入错误也可能被后端计数，因此失败时同样读取统计 */
      await refreshStats()
    }
  })
}

function resetSession() {
  return runOperation('reset', async () => {
    resetMessage.value = ''
    resetError.value = ''

    try {
      await resetSimulator()
      mappingMessage.value = ''
      mappingError.value = ''
      accessError.value = ''
      result.value = null
      resetMessage.value = '模拟器已重置'
      await refreshStats()
    } catch (error) {
      resetError.value = error instanceof Error ? error.message : '重置模拟器失败。'
    }
  })
}

onMounted(() => runOperation('stats', refreshStats))
</script>

<template>
  <main class="workspace" lang="zh-CN">
    <header class="intro">
      <p class="wordmark">VMSim</p>
      <h1>虚拟地址转换</h1>
    </header>

    <div class="workbench">
      <section class="controls" aria-label="模拟操作">
        <form class="task" @submit.prevent="updateMapping('map')">
          <h2>页表映射</h2>

          <label for="mapping-address">虚拟页地址</label>
          <input id="mapping-address" v-model="mappingAddress" spellcheck="false" required>

          <label for="frame-number">物理页框号</label>
          <input id="frame-number" v-model="frameNumber" spellcheck="false" required>

          <div class="mapping-actions">
            <button type="submit" :disabled="pending !== null">
              {{ pending === 'map' ? '正在保存…' : '保存映射' }}
            </button>
            <button
              type="button"
              class="delete-mapping"
              :disabled="pending !== null"
              @click="updateMapping('unmap')"
            >
              {{ pending === 'unmap' ? '正在删除…' : '删除映射' }}
            </button>
          </div>
          <p v-if="mappingError" class="error" role="alert">{{ mappingError }}</p>
          <p v-else-if="mappingMessage" class="saved" role="status">{{ mappingMessage }}</p>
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

        <div class="session-controls">
          <button type="button" :disabled="pending !== null" @click="resetSession">
            {{ pending === 'reset' ? '正在重置…' : '重置模拟' }}
          </button>
          <p v-if="resetError" class="error" role="alert">{{ resetError }}</p>
          <p v-else-if="resetMessage" class="saved" role="status">{{ resetMessage }}</p>
        </div>
      </section>

      <AddressTrace :result="result" />
    </div>

    <div class="stats-region">
      <p v-if="statsError" class="stats-error" role="alert">{{ statsError }}</p>
      <SimulatorStatsPanel :stats="stats" />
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

.mapping-actions {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 8px;
}

#app .task .delete-mapping {
  border-color: #574538;
  color: var(--vm-amber);
  background: var(--vm-inset);
}

.session-controls {
  display: grid;
  gap: 8px;
  border-top: 1px solid var(--vm-line);
  padding: 10px clamp(16px, 2.2vw, 32px) 16px;
}

.session-controls button {
  justify-self: stretch;
  border: 1px solid var(--vm-line);
  border-radius: 4px;
  color: var(--vm-text);
  background: var(--vm-inset);
  text-align: left;
}

.session-controls button:focus-visible {
  outline-color: var(--vm-cyan);
}

.session-controls .error, .stats-error {
  color: var(--vm-error);
}

.session-controls .saved {
  color: var(--vm-cyan);
}

.stats-error {
  margin-bottom: 8px;
}

@media (max-width: 760px) {
  .workbench {
    grid-template-columns: 1fr;
  }
}
</style>
