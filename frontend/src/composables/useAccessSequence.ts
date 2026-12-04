import { computed, ref } from 'vue'
import { runBatch } from '../api/vmsim'
import type { BatchAccessResult } from '../api/vmsim'

export type AccessRecord = {
  address: string
  result: BatchAccessResult
}

export type StepProgress = {
  completed: number
  total: number
  paused: boolean
}

const maxAddresses = 64
const maxBodyBytes = 1024

function readAddresses(input: string): string[] {
  const addresses = input.split(/\r?\n/).map((line) => line.trim()).filter(Boolean)
  if (addresses.length === 0 || addresses.length > maxAddresses) {
    throw new Error('请输入 1 到 64 个地址，每行一个。')
  }
  if (new TextEncoder().encode(JSON.stringify({ addresses })).length > maxBodyBytes) {
    throw new Error('请求正文超过 1024 字节，请缩短地址序列。')
  }
  return addresses
}

export function useAccessSequence() {
  const input = ref('0x12345678\n0x12345ABC')
  const history = ref<AccessRecord[]>([])
  const selectedIndex = ref<number | null>(null)

  /* 锁定已开始的输入，编辑文本时不会改写逐条执行的队列。 */
  const queue = ref<{ addresses: string[]; completed: number; paused: boolean } | null>(null)
  const progress = computed<StepProgress | null>(() => {
    const step = queue.value
    return step === null ? null : {
      completed: step.completed,
      total: step.addresses.length,
      paused: step.paused,
    }
  })

  function select(index: number) {
    if (history.value[index] !== undefined) selectedIndex.value = index
  }

  async function executeBatch() {
    const addresses = readAddresses(input.value)
    const results = await runBatch(addresses)
    history.value = results.map((result, index) => ({
      // 请求层已核对结果与输入长度一致。
      address: addresses[index]!,
      result,
    }))
    selectedIndex.value = 0
  }

  async function executeNext() {
    if (queue.value === null) {
      queue.value = { addresses: readAddresses(input.value), completed: 0, paused: false }
      history.value = []
      selectedIndex.value = null
    }

    const step = queue.value
    const address = step.addresses[step.completed]
    if (step.paused || address === undefined) return

    const [result] = await runBatch([address])
    if (result === undefined) throw new Error('未收到本次逐条访问的结果。')

    history.value.push({ address, result })
    selectedIndex.value = history.value.length - 1
    ++step.completed
    if (step.completed === step.addresses.length) queue.value = null
  }

  function togglePause() {
    if (queue.value !== null) queue.value.paused = !queue.value.paused
  }

  function stop() {
    queue.value = null
  }

  function clear() {
    stop()
    history.value = []
    selectedIndex.value = null
  }

  return { input, history, selectedIndex, progress, select, executeBatch, executeNext, togglePause, stop, clear }
}
