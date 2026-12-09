<script setup lang="ts">
import type { SimulatorStats } from '../api/vmsim'

defineProps<{
  stats: SimulatorStats | null
}>()

const counters = [
  { key: 'request_count', label: '访问请求' },
  { key: 'successful_access_count', label: '成功转换' },
  { key: 'invalid_address_count', label: '无效地址' },
  { key: 'unmapped_access_count', label: '未映射访问' },
  { key: 'tlb_lookup_count', label: 'TLB 查询' },
  { key: 'tlb_hit_count', label: 'TLB 命中' },
  { key: 'tlb_miss_count', label: 'TLB 未命中' },
] as const

const countFormat = new Intl.NumberFormat('zh-CN')
const percentFormat = new Intl.NumberFormat('zh-CN', { style: 'percent', maximumFractionDigits: 1 })
const timeFormat = new Intl.NumberFormat('zh-CN', { maximumFractionDigits: 2 })

/* 用 BigInt 添加千位分隔符，保留后端计数的每一位 */
function formatCount(count: string): string {
  return countFormat.format(BigInt(count))
}
</script>

<template>
  <section class="stats-panel" aria-label="访问统计">
    <h2>访问统计</h2>

    <p v-if="stats === null" class="empty">尚未读取统计。</p>

    <template v-else>
      <dl class="readouts">
        <div>
          <dt>TLB 命中率</dt>
          <dd v-if="stats.tlb_hit_rate !== null">{{ percentFormat.format(stats.tlb_hit_rate) }}</dd>
          <dd v-else class="no-sample">暂无样本</dd>
        </div>
        <div>
          <dt>估算有效访问时间（EAT）</dt>
          <dd v-if="stats.eat_ns !== null">{{ timeFormat.format(stats.eat_ns) }} ns</dd>
          <dd v-else class="no-sample">暂无样本</dd>
          <dd class="assumptions">
            模型耗时　TLB {{ stats.tlb_time_ns }} ns · 内存 {{ stats.memory_time_ns }} ns
          </dd>
        </div>
      </dl>

      <dl class="counters">
        <div v-for="counter in counters" :key="counter.key">
          <dt>{{ counter.label }}</dt>
          <dd>{{ formatCount(stats[counter.key]) }}</dd>
        </div>
      </dl>
    </template>
  </section>
</template>

<style scoped>
.stats-panel {
  min-width: 0;
  border: 1px solid var(--vm-line);
  border-radius: 6px;
  padding: 16px;
  color: var(--vm-text);
  background: var(--vm-panel);
}

h2 {
  margin: 0;
  font-size: 18px;
  font-weight: 700;
}

.empty, dt, .assumptions, .no-sample {
  color: var(--vm-muted);
}

.empty {
  margin-top: 12px;
}

.readouts, .counters {
  display: grid;
  margin: 14px 0 0;
}

.readouts {
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 10px;
}

.readouts > div {
  border: 1px solid var(--vm-line);
  border-top: 3px solid var(--vm-cyan);
  border-radius: 4px;
  padding: 9px 11px;
  background: var(--vm-green-tint);
}

.readouts > div + div {
  border-top-color: var(--vm-blue);
  background: var(--vm-blue-tint);
}

dt, .assumptions {
  font-size: 13px;
}

dd {
  margin: 6px 0 0;
  overflow-wrap: anywhere;
}

.readouts dd:not(.assumptions, .no-sample) {
  color: var(--vm-cyan);
  font: 650 clamp(22px, 3vw, 36px)/1.15 var(--vm-mono);
}

.readouts > div + div dd:not(.assumptions, .no-sample) {
  color: var(--vm-blue);
}

.counters {
  grid-template-columns: repeat(7, minmax(0, 1fr));
  gap: 1px;
  border: 1px solid var(--vm-line);
  background: var(--vm-line);
}

.counters > div {
  min-width: 0;
  padding: 8px 6px;
  background: var(--vm-inset);
}

.counters dd {
  font: 650 18px/1.2 var(--vm-mono);
}

@media (max-width: 1020px) {
  .counters {
    grid-template-columns: repeat(4, minmax(0, 1fr));
  }
}

@media (max-width: 500px) {
  .readouts {
    grid-template-columns: 1fr;
  }
}
</style>
