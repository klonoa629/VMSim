<script setup lang="ts">
import { computed } from 'vue'
import type { BatchAccessResult } from '../api/vmsim'
import { accessLabels, hex } from '../utils/address-format'

const props = defineProps<{
  result: BatchAccessResult | null
}>()

const lookupSteps = computed(() => {
  const status = props.result?.status
  if (status === undefined || status === 'invalid_address') return []

  const hit = status === 'tlb_hit'
  const directoryMissing = status === 'directory_missing'
  const entryMissing = status === 'entry_missing'
  return [
    { label: 'TLB', value: hit ? '命中' : '未命中', tone: hit ? 'hit' : 'miss' },
    {
      label: '一级页目录',
      value: hit ? '跳过' : directoryMissing ? '目录项缺失' : '找到二级页表',
      tone: hit ? 'skipped' : directoryMissing ? 'missing' : 'found',
    },
    {
      label: '二级页表',
      value: hit || directoryMissing ? '跳过' : entryMissing ? '页表项缺失' : '取得物理页框',
      tone: hit || directoryMissing ? 'skipped' : entryMissing ? 'missing' : 'found',
    },
  ]
})
</script>

<template>
  <section class="trace" aria-label="转换轨迹" aria-live="polite">
    <header class="trace-heading">
      <h2>转换轨迹</h2>
      <p v-if="result" class="status" :data-status="result.status">
        {{ accessLabels[result.status] }}
      </p>
    </header>

    <p v-if="result === null" class="empty">
      输入虚拟地址并执行转换，查看查询路径和物理地址。
    </p>

    <template v-else-if="result.status !== 'invalid_address'">
      <dl class="addresses address-result">
        <div class="virtual-address">
          <dt>虚拟地址</dt>
          <dd><strong>{{ hex(result.virtual_address, 8) }}</strong></dd>
        </div>
        <div v-if="result.physical_address !== undefined" class="physical">
          <dt>物理地址</dt>
          <dd>{{ hex(result.physical_address, 8) }}</dd>
        </div>
      </dl>

      <dl class="bit-fields">
        <div>
          <dt>目录索引 · 10 位</dt>
          <dd>{{ hex(result.directory_index, 3) }}</dd>
        </div>
        <div>
          <dt>页表索引 · 10 位</dt>
          <dd>{{ hex(result.table_index, 3) }}</dd>
        </div>
        <div>
          <dt>页内偏移 · 12 位</dt>
          <dd>{{ hex(result.page_offset, 3) }}</dd>
        </div>
      </dl>

      <ol class="lookup-path" aria-label="地址转换的查询顺序">
        <li v-for="step in lookupSteps" :key="step.label" :data-tone="step.tone">
          <span>{{ step.label }}</span>
          <strong>{{ step.value }}</strong>
        </li>
      </ol>

      <dl class="addresses">
        <div>
          <dt>虚拟页号</dt>
          <dd>{{ hex(result.virtual_page_number, 5) }}</dd>
        </div>
        <div v-if="result.frame_number !== undefined">
          <dt>物理页框号</dt>
          <dd>{{ hex(result.frame_number, 5) }}</dd>
        </div>
        <div v-if="result.eviction" class="eviction">
          <dt>TLB 淘汰 · 虚拟页号 → 物理页框号</dt>
          <dd>{{ hex(result.eviction.virtual_page_number, 5) }} → {{ hex(result.eviction.frame_number, 5) }}</dd>
        </div>
      </dl>
    </template>
  </section>
</template>

<style scoped>
.trace {
  display: grid;
  min-width: 0;
  gap: 12px;
  border: 1px solid var(--vm-line);
  border-radius: 6px;
  padding: 16px;
  background: var(--vm-panel);
}

.trace-heading {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  justify-content: space-between;
  gap: 8px 12px;
}

h2 {
  margin: 0;
  font-size: 18px;
  font-weight: 700;
}

.status {
  border: 1px solid currentColor;
  border-radius: 4px;
  padding: 4px 9px;
  color: var(--vm-error);
  background: var(--vm-error-tint);
  font-size: clamp(16px, 1.6vw, 22px);
  font-weight: 700;
  line-height: 1.35;
}

.status[data-status='page_table_hit'] {
  color: var(--vm-amber);
  background: var(--vm-amber-tint);
}

.status[data-status='tlb_hit'] {
  color: var(--vm-cyan);
  background: var(--vm-green-tint);
}

.empty {
  display: grid;
  place-items: center;
  min-height: 172px;
  border: 1px dashed var(--vm-line);
  padding: 16px;
  color: var(--vm-muted);
  text-align: center;
}

dt, .lookup-path span {
  color: var(--vm-muted);
  font-size: 13px;
}

dd {
  margin: 2px 0 0;
  font: 650 18px/1.3 var(--vm-mono);
  overflow-wrap: anywhere;
}

.addresses, .bit-fields {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 8px;
  margin: 0;
}

.addresses > div, .bit-fields > div {
  min-width: 0;
  border: 1px solid var(--vm-line);
  border-radius: 4px;
  padding: 7px 10px;
  background: var(--vm-inset);
}

.addresses > div:only-child, .addresses .eviction {
  grid-column: 1 / -1;
}

.address-result dd {
  font-size: clamp(19px, 2.6vw, 34px);
  letter-spacing: -0.035em;
}

.addresses .physical {
  border-left: 4px solid var(--vm-blue);
  background: var(--vm-blue-tint);
}

.physical dt, .physical dd {
  color: var(--vm-blue);
}

.bit-fields {
  grid-template-columns: minmax(0, 10fr) minmax(0, 10fr) minmax(0, 12fr);
}

.bit-fields > div {
  border-top: 2px solid var(--vm-blue);
}

.bit-fields > div:nth-child(2) {
  border-top-color: var(--vm-cyan);
}

.bit-fields > div:nth-child(3) {
  border-top-color: var(--vm-amber);
}

.lookup-path {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 12px;
  margin: 0;
  padding: 0;
  list-style: none;
}

.lookup-path li {
  position: relative;
  display: grid;
  min-width: 0;
  border: 1px solid var(--vm-line);
  border-radius: 4px;
  padding: 6px 9px;
  background: var(--vm-inset);
  font-size: 14px;
}

.lookup-path li + li::before {
  position: absolute;
  top: 50%;
  left: -11px;
  color: var(--vm-muted);
  content: '›';
  transform: translateY(-50%);
}

.lookup-path :is([data-tone='hit'], [data-tone='found']) strong {
  color: var(--vm-cyan);
}

.lookup-path [data-tone='miss'] strong {
  color: var(--vm-amber);
}

.lookup-path [data-tone='missing'] strong {
  color: var(--vm-error);
}

.lookup-path [data-tone='skipped'] strong {
  color: var(--vm-muted);
}

.addresses .eviction {
  border-left: 4px solid var(--vm-amber);
  background: var(--vm-amber-tint);
}

.eviction dd {
  color: var(--vm-amber);
}

@media (max-width: 420px) {
  .trace {
    padding: 12px;
  }

  .address-result {
    grid-template-columns: 1fr;
  }
}
</style>
