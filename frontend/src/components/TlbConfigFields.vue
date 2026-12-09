<script setup lang="ts">
import type { TlbConfig } from '../api/vmsim'
import { maxSeed } from '../utils/tlb-experiment'

const capacity = defineModel<number>('capacity', { required: true })
const policy = defineModel<TlbConfig['policy']>('policy', { required: true })
const seed = defineModel<number>('seed', { required: true })
</script>

<template>
  <div class="config-fields">
    <label>
      容量（条）
      <input v-model.number="capacity" type="number" min="1" max="256" step="1" required>
    </label>
    <label>
      替换策略
      <select v-model="policy">
        <option value="lru">LRU</option>
        <option value="random">随机替换</option>
      </select>
    </label>
    <label v-if="policy === 'random'">
      替换种子
      <input v-model.number="seed" type="number" min="1" :max="maxSeed" step="1" required>
    </label>
  </div>
</template>

<style scoped>
.config-fields {
  display: grid;
  grid-template-columns: repeat(auto-fit, minmax(min(100%, 118px), 1fr));
  gap: 8px;
}

label {
  display: grid;
  gap: 4px;
  font-size: 13px;
}

input, select {
  width: 100%;
  min-width: 0;
  min-height: 38px;
  border: 1px solid var(--vm-control-line);
  border-radius: 4px;
  padding: 5px 8px;
  color: var(--vm-text);
  background: var(--vm-inset);
  font: 14px var(--vm-mono);
}

:is(input, select):focus-visible {
  outline: 2px solid var(--vm-blue);
  outline-offset: 2px;
}
</style>
