<script setup lang="ts">
import type { BatchAccessResult } from '../api/vmsim'
import { accessLabels, hex } from '../utils/address-format'

defineProps<{
  result: BatchAccessResult | null
}>()
</script>

<template>
  <section class="trace" aria-label="转换轨迹" aria-live="polite">
    <h2>转换轨迹</h2>

    <p v-if="result === null" class="empty">
      执行一次转换后，这里会显示地址拆分和查询结果。
    </p>

    <p v-else-if="result.status === 'invalid_address'" class="status missing">
      {{ accessLabels[result.status] }}
    </p>

    <template v-else>
      <p class="status" :class="{ missing: result.physical_address === undefined }">
        {{ accessLabels[result.status] }}
      </p>
      <p class="virtual-address">
        虚拟地址 <strong>{{ hex(result.virtual_address, 8) }}</strong>
      </p>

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
        <div v-if="result.physical_address !== undefined" class="physical">
          <dt>物理地址</dt>
          <dd>{{ hex(result.physical_address, 8) }}</dd>
        </div>
      </dl>
    </template>
  </section>
</template>

<style scoped>
.trace {
  --trace-mono: Consolas, 'Liberation Mono', monospace;
  border: 1px solid #c6d2c6;
  border-radius: 12px;
  padding: clamp(14px, 2.4vw, 24px);
  color: #17332e;
  background: #fcfcf4;
}

h2 {
  margin: 0 0 8px;
  color: inherit;
  font-size: 20px;
  font-weight: 700;
}

.empty, dt {
  color: #4c655e;
  font-size: 14px;
}

.status {
  margin: 10px 0 16px;
  color: #206049;
  font-weight: 700;
}

.status.missing {
  color: #963b22;
}

.virtual-address strong, dd {
  font-family: var(--trace-mono);
}

.bit-fields, .addresses {
  display: grid;
  margin: 12px 0 0;
}

.bit-fields {
  /* 三列宽度与 32 位虚拟地址的字段位数对应 */
  grid-template-columns: 10fr 10fr 12fr;
  background: #e5eee4;
}

.bit-fields > div, .addresses > div {
  padding: 10px 8px;
}

.bit-fields > div + div {
  border-left: 1px solid #c6d2c6;
}

dd {
  margin: 4px 0 0;
  font-size: 18px;
  font-weight: 700;
}

.addresses {
  grid-template-columns: 1fr 1fr;
  gap: 8px;
}

.physical {
  grid-column: 1 / -1;
  border-radius: 8px;
  color: #f0fff4;
  background: #173b31;
}

.physical dt {
  color: #c3e3ce;
}

.eviction {
  grid-column: 1 / -1;
  grid-row: 3;
  border-top: 1px solid var(--vm-line);
}

#app .trace .eviction dd {
  color: var(--vm-amber);
  font-size: clamp(16px, 2vw, 22px);
}

.physical dd {
  font-size: clamp(24px, 4vw, 36px);
}
</style>
