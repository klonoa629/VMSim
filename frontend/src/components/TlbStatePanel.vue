<script setup lang="ts">
import type { TlbState } from '../api/vmsim'
import { hex } from '../utils/address-format'

defineProps<{
  state: TlbState | null
  error: string
}>()
</script>

<template>
  <section class="tlb-panel" aria-labelledby="tlb-state-title">
    <h2 id="tlb-state-title">TLB 内容</h2>
    <p v-if="error" class="tlb-error" role="alert">{{ error }}</p>
    <p v-else-if="state === null" class="tlb-details">尚未读取缓存。</p>

    <template v-else>
      <p class="tlb-details">
        {{ state.policy === 'lru' ? 'LRU' : '随机替换' }} · {{ state.entries.length }} / {{ state.capacity }} 条
      </p>
      <p v-if="state.entries.length === 0" class="tlb-details">当前缓存为空。</p>
      <div v-else class="tlb-entries" tabindex="0" aria-label="TLB 条目列表">
        <table>
          <caption>{{ state.policy === 'lru' ? '从最久未用到最近使用' : '按当前槽位顺序' }}</caption>
          <thead>
            <tr>
              <th scope="col">虚拟页号</th>
              <th scope="col">物理页框号</th>
            </tr>
          </thead>
          <tbody>
            <tr v-for="entry in state.entries" :key="entry.virtual_page_number">
              <td>{{ hex(entry.virtual_page_number, 5) }}</td>
              <td>{{ hex(entry.frame_number, 5) }}</td>
            </tr>
          </tbody>
        </table>
      </div>
    </template>
  </section>
</template>

<style scoped>
.tlb-panel {
  min-width: 0;
  border: 1px solid var(--vm-line);
  padding: clamp(16px, 2.4vw, 32px);
  background: var(--vm-panel);
}

h2 {
  margin: 0;
  font: 650 17px/1.4 var(--vm-ui);
}

.tlb-details, .tlb-error {
  margin-top: 8px;
  color: var(--vm-muted);
}

.tlb-error {
  color: var(--vm-error);
}

.tlb-entries {
  max-height: 230px;
  margin-top: 10px;
  overflow: auto;
}

.tlb-entries:focus-visible {
  outline: 2px solid var(--vm-cyan);
  outline-offset: 2px;
}

table {
  width: 100%;
  border-collapse: collapse;
  background: var(--vm-inset);
}

caption, th {
  color: var(--vm-muted);
  text-align: left;
}

caption {
  padding-bottom: 8px;
  font-size: 13px;
}

th, td {
  padding: 7px 8px;
  border-bottom: 1px solid var(--vm-line);
}

td {
  color: var(--vm-cyan);
  font-family: var(--vm-mono);
}
</style>
