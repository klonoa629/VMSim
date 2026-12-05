<script setup lang="ts">
import { computed, defineAsyncComponent, reactive, ref } from 'vue'
import type { TlbConfig } from '../api/vmsim'
import { compareTlb, experimentCsv, maxSeed, policyName, workloads } from '../utils/tlb-experiment'
import type { ExperimentInput, ExperimentResult } from '../utils/tlb-experiment'
import TlbConfigFields from './TlbConfigFields.vue'

const TlbExperimentChart = defineAsyncComponent(() => import('./TlbExperimentChart.vue'))
const input = reactive<ExperimentInput>({ workload: 'pair', workingSet: 8, sequenceSeed: 1, repetitions: 5 })
const first = reactive<TlbConfig>({ capacity: 1, policy: 'lru', seed: 1 })
const second = reactive<TlbConfig>({ capacity: 2, policy: 'lru', seed: 1 })
const usesRandom = computed(() => first.policy === 'random' || second.policy === 'random')
const running = ref(false)
const error = ref('')
const result = ref<ExperimentResult | null>(null)

function percent(rate: number): string {
  return (rate * 100).toFixed(2) + '%'
}

async function runExperiment() {
  if (running.value) return
  running.value = true
  error.value = ''
  result.value = null
  try {
    result.value = await compareTlb(
      { ...input, repetitions: usesRandom.value ? input.repetitions : 1 },
      { ...first, seed: first.policy === 'lru' ? 1 : first.seed },
      { ...second, seed: second.policy === 'lru' ? 1 : second.seed },
    )
  } catch (failure) {
    error.value = failure instanceof Error ? failure.message : '运行对比实验失败。'
  } finally {
    running.value = false
  }
}

function downloadCsv() {
  if (result.value === null) return
  const blob = new Blob([experimentCsv(result.value)], { type: 'text/csv;charset=utf-8' })
  const url = URL.createObjectURL(blob)
  const link = document.createElement('a')
  link.href = url
  link.download = 'vmsim-tlb-' + result.value.input.workload + '.csv'
  link.click()
  // 等浏览器读取下载地址后再释放对象 URL。
  window.setTimeout(() => URL.revokeObjectURL(url), 1000)
}
</script>

<template>
  <section class="experiment" aria-labelledby="experiment-title">
    <div class="heading">
      <h2 id="experiment-title">TLB 对比实验</h2>
      <p>两组共用地址序列和页表映射，每轮从空 TLB 开始。</p>
    </div>

    <form @submit.prevent="runExperiment">
      <fieldset :disabled="running" class="experiment-inputs">
        <legend class="visually-hidden">实验设置</legend>
        <div class="sequence-settings">
          <label>
            地址序列
            <select v-model="input.workload">
              <option v-for="(label, value) in workloads" :key="value" :value="value">{{ label }}</option>
            </select>
          </label>
          <label v-if="input.workload !== 'pair'">
            {{ input.workload === 'repeat' ? '访问次数' : '虚拟页数' }}
            <input
              v-model.number="input.workingSet"
              type="number"
              :min="input.workload === 'hot' ? 3 : 2"
              max="257"
              step="1"
              required
            >
          </label>
          <label v-if="input.workload === 'random'">
            序列种子
            <input v-model.number="input.sequenceSeed" type="number" min="1" :max="maxSeed" step="1" required>
          </label>
          <label v-if="usesRandom">
            随机替换重复轮数
            <input v-model.number="input.repetitions" type="number" min="1" max="8" step="1" required>
          </label>
        </div>
        <p v-if="input.workload === 'cycle'" class="hint">页数超过 TLB 容量时，可观察循环访问下的替换。</p>

        <div class="groups">
          <fieldset>
            <legend>A 组</legend>
            <TlbConfigFields v-model:capacity="first.capacity" v-model:policy="first.policy" v-model:seed="first.seed" />
          </fieldset>
          <fieldset>
            <legend>B 组</legend>
            <TlbConfigFields v-model:capacity="second.capacity" v-model:policy="second.policy" v-model:seed="second.seed" />
          </fieldset>
        </div>
        <div class="actions">
          <button type="submit">{{ running ? '正在运行…' : '运行对比' }}</button>
          <button type="button" :disabled="result === null" @click="downloadCsv">导出 CSV</button>
        </div>
      </fieldset>
      <p v-if="error" class="experiment-error" role="alert">{{ error }}</p>
    </form>

    <div v-if="result" class="results">
      <p class="result-note" role="status">
        {{ workloads[result.input.workload] }} · 每轮 {{ result.addresses.length }} 次访问
      </p>
      <TlbExperimentChart :groups="result.groups" />
      <div class="table-scroll" tabindex="0" aria-label="两组实验结果">
        <table>
          <thead>
            <tr>
              <th scope="col">组别</th>
              <th scope="col">策略</th>
              <th scope="col">容量</th>
              <th scope="col">轮数</th>
              <th scope="col">平均命中率</th>
              <th scope="col">命中率范围</th>
              <th scope="col">平均 EAT（ns）</th>
            </tr>
          </thead>
          <tbody>
            <tr v-for="group in result.groups" :key="group.name">
              <th scope="row">{{ group.name }}</th>
              <td>{{ policyName(group.config.policy) }}</td>
              <td>{{ group.config.capacity }}</td>
              <td>{{ group.trials.length }}</td>
              <td>{{ percent(group.meanHitRate) }}</td>
              <td>{{ percent(group.minHitRate) }}–{{ percent(group.maxHitRate) }}</td>
              <td>{{ group.meanEat.toFixed(2) }}</td>
            </tr>
          </tbody>
        </table>
      </div>
      <details>
        <summary>查看原始地址序列</summary>
        <p class="addresses">{{ result.addresses.join(' ') }}</p>
      </details>
    </div>
  </section>
</template>

<style scoped>
.experiment {
  display: grid;
  min-width: 0;
  gap: 16px;
  border: 1px solid var(--vm-line);
  padding: clamp(16px, 2.4vw, 32px);
  background: var(--vm-panel);
}

.heading h2 {
  margin: 0 0 4px;
  font: 650 17px/1.4 var(--vm-ui);
}

.heading p, .hint, .result-note {
  color: var(--vm-muted);
  font-size: 14px;
}

fieldset {
  min-width: 0;
  margin: 0;
  border: 1px solid var(--vm-line);
  padding: 10px;
}

.experiment-inputs {
  display: grid;
  gap: 12px;
  border: 0;
  padding: 0;
}

legend {
  padding: 0 6px;
  color: var(--vm-text);
  font-weight: 650;
}

.visually-hidden {
  position: absolute;
  width: 1px;
  height: 1px;
  overflow: hidden;
  clip-path: inset(50%);
  white-space: nowrap;
}

.sequence-settings, .groups {
  display: grid;
  gap: 10px;
}

.sequence-settings {
  grid-template-columns: repeat(auto-fit, minmax(min(100%, 190px), 1fr));
}

.groups {
  grid-template-columns: repeat(auto-fit, minmax(min(100%, 360px), 1fr));
}

label {
  display: grid;
  gap: 4px;
  font-size: 13px;
}

input, select, button {
  min-height: 38px;
  border: 1px solid var(--vm-line);
  border-radius: 4px;
  padding: 6px 10px;
  color: var(--vm-text);
  background: var(--vm-inset);
  font: inherit;
}

input, select {
  width: 100%;
  min-width: 0;
}

button {
  color: var(--vm-cyan);
  cursor: pointer;
}

button[type='submit'] {
  border-color: var(--vm-cyan);
  color: var(--vm-inset);
  background: var(--vm-cyan);
  font-weight: 650;
}

button:disabled {
  opacity: 0.55;
  cursor: default;
}

.actions {
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
}

.experiment-error {
  margin-top: 8px;
  color: var(--vm-error);
}

.results {
  display: grid;
  min-width: 0;
  gap: 10px;
  border-top: 1px solid var(--vm-line);
  padding-top: 12px;
}

.table-scroll {
  overflow-x: auto;
}

table {
  width: 100%;
  border-collapse: collapse;
  background: var(--vm-inset);
  text-align: left;
  white-space: nowrap;
}

th, td {
  border-bottom: 1px solid var(--vm-line);
  padding: 8px 10px;
}

thead {
  color: var(--vm-muted);
}

td {
  font-variant-numeric: tabular-nums;
}

summary {
  color: var(--vm-cyan);
  cursor: pointer;
}

.addresses {
  max-height: 180px;
  margin-top: 6px;
  overflow: auto;
  color: var(--vm-muted);
  font: 13px/1.5 var(--vm-mono);
  overflow-wrap: anywhere;
}

:is(button, input, select, summary, .table-scroll):focus-visible {
  outline: 2px solid var(--vm-cyan);
  outline-offset: 2px;
}
</style>
