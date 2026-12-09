<script setup lang="ts">
import { reactive, watch } from 'vue'
import type { TlbConfig, TlbState } from '../api/vmsim'
import { hex } from '../utils/address-format'
import TlbConfigFields from './TlbConfigFields.vue'

const props = defineProps<{
  state: TlbState | null
  error: string
  configMessage: string
  configError: string
  disabled: boolean
  saving: boolean
}>()

const emit = defineEmits<{ configure: [config: TlbConfig] }>()
const draft = reactive<TlbConfig>({ capacity: 4, policy: 'lru', seed: 1 })

// 缓存快照会随访问刷新，只在实际生效的配置变化后同步表单。
watch([() => props.state?.capacity, () => props.state?.policy, () => props.state?.seed],
  ([capacity, policy, seed]) => {
    if (capacity !== undefined && policy !== undefined && seed !== undefined) {
      Object.assign(draft, { capacity, policy, seed })
    }
  }, { immediate: true })

function submitConfig() {
  emit('configure', { ...draft, seed: draft.policy === 'lru' ? 1 : draft.seed })
}
</script>

<template>
  <section class="tlb-panel" aria-labelledby="tlb-state-title">
    <h2 id="tlb-state-title">TLB 内容</h2>
    <p v-if="error" class="tlb-error" role="alert">{{ error }}</p>
    <p v-else-if="state === null" class="tlb-details">尚未读取缓存。</p>

    <template v-else>
      <p class="tlb-details">
        {{ state.policy === 'lru' ? 'LRU' : '随机替换 · 种子 ' + state.seed }}
        · <strong>{{ state.entries.length }} / {{ state.capacity }} 条</strong>
      </p>
      <p v-if="state.entries.length === 0" class="tlb-details">
        当前缓存为空。访问已映射的地址后会填充 TLB。
      </p>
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

    <form class="tlb-config" @submit.prevent="submitConfig">
      <fieldset :disabled="disabled || state === null">
        <legend>手动会话配置</legend>
        <TlbConfigFields v-model:capacity="draft.capacity" v-model:policy="draft.policy" v-model:seed="draft.seed" />
        <p class="config-note">应用后保留页表映射，清空 TLB、访问统计和轨迹。</p>
        <button type="submit">{{ saving ? '正在应用…' : '应用 TLB 配置' }}</button>
      </fieldset>
      <p v-if="configError" class="tlb-error" role="alert">{{ configError }}</p>
      <p v-else-if="configMessage" class="config-message" role="status">{{ configMessage }}</p>
    </form>
  </section>
</template>

<style scoped>
.tlb-panel {
  min-width: 0;
  border: 1px solid var(--vm-line);
  border-radius: 6px;
  padding: 16px;
  background: var(--vm-panel);
}

h2 {
  margin: 0;
  font: 700 18px/1.4 var(--vm-ui);
}

.tlb-details, .tlb-error {
  margin-top: 8px;
  color: var(--vm-muted);
}

.tlb-error {
  color: var(--vm-error);
}

.tlb-details strong {
  color: var(--vm-text);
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

.tlb-config {
  margin-top: 12px;
  border-top: 1px solid var(--vm-line);
  padding-top: 10px;
}

fieldset {
  display: grid;
  min-width: 0;
  gap: 8px;
  margin: 0;
  padding: 0;
  border: 0;
}

legend {
  margin-bottom: 8px;
  padding: 0;
  font-weight: 650;
}

.config-note, .config-message {
  color: var(--vm-muted);
  font-size: 13px;
}

.config-message {
  margin-top: 8px;
  color: var(--vm-cyan);
}

button {
  justify-self: start;
  min-height: 38px;
  border: 1px solid var(--vm-control-line);
  border-radius: 4px;
  padding: 5px 12px;
  color: var(--vm-cyan);
  background: var(--vm-inset);
  font: inherit;
  cursor: pointer;
}

button:disabled {
  opacity: 0.55;
  cursor: default;
}

button:focus-visible {
  outline: 2px solid var(--vm-blue);
  outline-offset: 2px;
}
</style>
