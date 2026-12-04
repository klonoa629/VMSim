<script setup lang="ts">
import { computed, ref, watch } from 'vue'
import type { AccessRecord, StepProgress } from '../composables/useAccessSequence'
import { accessLabels } from '../utils/address-format'
import AddressTrace from './AddressTrace.vue'

const input = defineModel<string>({ required: true })

const props = defineProps<{
  history: readonly AccessRecord[]
  selectedIndex: number | null
  progress: StepProgress | null
  busy: 'batch' | 'step' | null
  disabled: boolean
  error: string
}>()

defineEmits<{
  execute: []
  step: []
  togglePause: []
  stop: []
  select: [index: number]
}>()

const selected = computed(() => props.selectedIndex === null
  ? null
  : props.history[props.selectedIndex]?.result ?? null)

const historyList = ref<HTMLOListElement | null>(null)

/* 逐条执行选中新结果时，只滚动历史列表，避免页面跳离控制按钮。 */
watch(() => props.selectedIndex, (index) => {
  const list = historyList.value
  if (list === null || index === null) return

  const row = list.children.item(index)?.getBoundingClientRect()
  if (row === undefined) return

  const bounds = list.getBoundingClientRect()
  if (row.top < bounds.top) list.scrollTop += row.top - bounds.top
  else if (row.bottom > bounds.bottom) list.scrollTop += row.bottom - bounds.bottom
}, { flush: 'post' })
</script>

<template>
  <section class="sequence" aria-labelledby="sequence-title">
    <div class="sequence-controls">
      <h2 id="sequence-title">地址序列</h2>
      <label for="sequence-input">访问地址，每行一个</label>
      <textarea
        id="sequence-input"
        v-model="input"
        rows="4"
        spellcheck="false"
        :disabled="disabled || progress !== null"
      />

      <div class="sequence-actions">
        <button type="button" :disabled="disabled || progress !== null" @click="$emit('execute')">
          {{ busy === 'batch' ? '正在执行…' : '批量执行' }}
        </button>
        <button type="button" :disabled="disabled || progress?.paused" @click="$emit('step')">
          {{ busy === 'step' ? '正在执行…' : progress ? '执行下一条' : '开始逐条执行' }}
        </button>
      </div>

      <template v-if="progress">
        <p class="sequence-progress" role="status">
          {{ progress.paused ? '已暂停' : '逐条执行' }} · {{ progress.completed }} / {{ progress.total }}
        </p>
        <div class="sequence-actions secondary">
          <button type="button" :disabled="disabled" @click="$emit('togglePause')">
            {{ progress.paused ? '继续' : '暂停' }}
          </button>
          <button type="button" :disabled="disabled" @click="$emit('stop')">结束逐条</button>
        </div>
      </template>

      <p v-if="error" class="sequence-error" role="alert">{{ error }}</p>

      <div v-if="history.length > 0" class="history">
        <h3>历史轨迹 · {{ history.length }} 条</h3>
        <ol ref="historyList">
          <li v-for="(entry, index) in history" :key="index">
            <button
              type="button"
              class="history-entry"
              :aria-pressed="selectedIndex === index"
              @click="$emit('select', index)"
            >
              <span class="step-number">{{ index + 1 }}</span>
              <span class="step-address">{{ entry.address }}</span>
              <span class="step-status">{{ accessLabels[entry.result.status] }}</span>
            </button>
          </li>
        </ol>
      </div>
    </div>

    <AddressTrace :result="selected" />
  </section>
</template>

<style scoped>
.sequence {
  display: grid;
  grid-template-columns: minmax(260px, 1fr) minmax(0, 1.6fr);
  border: 1px solid var(--vm-line);
  background: var(--vm-panel);
}

.sequence-controls {
  min-width: 0;
  padding: clamp(16px, 2.5vw, 32px);
  border-right: 1px solid var(--vm-line);
}

h2, h3 {
  margin: 0 0 12px;
  font: 650 17px/1.4 var(--vm-ui);
}

label, .sequence-progress, .step-status {
  color: var(--vm-muted);
  font-size: 13px;
}

textarea {
  display: block;
  width: 100%;
  min-height: 108px;
  margin: 6px 0 10px;
  padding: 10px;
  resize: vertical;
  border: 1px solid var(--vm-line);
  border-radius: 4px;
  color: var(--vm-text);
  background: var(--vm-inset);
  font: 15px/1.5 var(--vm-mono);
}

.sequence-actions {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 8px;
}

button {
  min-height: 40px;
  padding: 7px 10px;
  border: 1px solid var(--vm-line);
  border-radius: 4px;
  color: var(--vm-text);
  background: var(--vm-inset);
  font: inherit;
  cursor: pointer;
}

.sequence-actions:not(.secondary) > button:first-child {
  border-color: var(--vm-cyan);
  color: #09242c;
  background: var(--vm-cyan);
  font-weight: 650;
}

button:disabled {
  opacity: 0.55;
  cursor: default;
}

:is(button, textarea):focus-visible {
  outline: 2px solid var(--vm-cyan);
  outline-offset: 2px;
}

.sequence-progress, .sequence-error, .history {
  margin-top: 12px;
}

.sequence-progress {
  margin-bottom: 8px;
}

.sequence-error {
  color: var(--vm-error);
}

.history ol {
  display: grid;
  max-height: 238px;
  gap: 4px;
  margin: 0;
  padding: 3px;
  overflow: auto;
  list-style: none;
}

.history-entry {
  display: grid;
  grid-template-columns: 25px minmax(0, 1fr);
  width: 100%;
  gap: 1px 8px;
  text-align: left;
}

.history-entry[aria-pressed='true'] {
  border-color: var(--vm-cyan);
  background: #142832;
}

.step-number, .step-address {
  font-family: var(--vm-mono);
}

.step-number {
  grid-row: span 2;
  color: var(--vm-cyan);
}

.step-address {
  overflow-wrap: anywhere;
}

.step-status {
  grid-column: 2;
}

@media (max-width: 860px) {
  .sequence {
    grid-template-columns: 1fr;
  }

  .sequence-controls {
    border-right: 0;
    border-bottom: 1px solid var(--vm-line);
  }
}
</style>
