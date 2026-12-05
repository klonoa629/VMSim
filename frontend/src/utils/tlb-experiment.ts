import { runTlbExperiment } from '../api/vmsim'
import type { TlbConfig, TlbExperimentStats } from '../api/vmsim'
import { hex } from './address-format'

export const workloads = {
  pair: '双页手算',
  sequential: '顺序访问',
  repeat: '同页重复',
  hot: '局部热点',
  cycle: '跨页循环',
  random: '随机访问',
} as const

export const maxSeed = 0xFFFFFFFF

type Workload = keyof typeof workloads

export type ExperimentInput = {
  workload: Workload
  workingSet: number
  sequenceSeed: number
  repetitions: number
}

type Trial = {
  seed: number
  stats: TlbExperimentStats
}

export type ExperimentGroup = {
  name: 'A' | 'B'
  config: TlbConfig
  trials: Trial[]
  meanHitRate: number
  meanEat: number
  minHitRate: number
  maxHitRate: number
}

export type ExperimentResult = {
  input: ExperimentInput
  addresses: string[]
  groups: ExperimentGroup[]
}

export function policyName(policy: TlbConfig['policy']): string {
  return policy === 'lru' ? 'LRU' : '随机替换'
}

function validInteger(value: number, min: number, max: number): boolean {
  return Number.isInteger(value) && value >= min && value <= max
}

function makeAddresses(input: ExperimentInput): string[] {
  const workload = input.workload
  if (workload === 'pair') {
    return ['0x00001000', '0x00002000', '0x00001000', '0x00002000']
  }

  // 单独保存输入序列的种子，替换策略不同也能拿到完全相同的地址。
  let state = input.sequenceSeed
  const pages = input.workingSet
  const accessCount = workload === 'sequential' || workload === 'repeat' ? pages : pages * 3
  return Array.from({ length: accessCount }, (_, index) => {
    let page: number
    switch (workload) {
      case 'sequential':
        page = index
        break
      case 'repeat':
        page = 0
        break
      case 'hot':
        page = index % 5 === 4 ? 2 + Math.floor(index / 5) % (pages - 2) : index % 2
        break
      case 'cycle':
        page = index % pages
        break
      case 'random':
        state ^= state << 13
        state ^= state >>> 17
        state ^= state << 5
        page = (state >>> 0) % pages
        break
    }
    return hex((page + 1) * 4096 + index, 8)
  })
}

async function runGroup(name: ExperimentGroup['name'], config: TlbConfig,
                        addresses: readonly string[], repetitions: number): Promise<ExperimentGroup> {
  const trials: Trial[] = []
  const count = config.policy === 'random' ? repetitions : 1
  for (let round = 0; round < count; ++round) {
    const seed = (config.seed - 1 + round) % maxSeed + 1
    const stats = await runTlbExperiment({ ...config, seed }, addresses)
    trials.push({ seed, stats })
  }

  const hitRates = trials.map(({ stats }) => stats.tlb_hit_rate)
  const eatSum = trials.reduce((sum, { stats }) => sum + stats.eat_ns, 0)
  return {
    name,
    config,
    trials,
    meanHitRate: hitRates.reduce((sum, rate) => sum + rate, 0) / count,
    meanEat: eatSum / count,
    minHitRate: Math.min(...hitRates),
    maxHitRate: Math.max(...hitRates),
  }
}

export async function compareTlb(input: ExperimentInput, first: TlbConfig,
                                 second: TlbConfig): Promise<ExperimentResult> {
  if (input.workload !== 'pair' && !validInteger(input.workingSet, input.workload === 'hot' ? 3 : 2, 257)) {
    throw new Error(input.workload === 'hot' ? '热点实验需要 3 到 257 页。' : '页数或访问次数应在 2 到 257 之间。')
  }
  if ((input.workload === 'random' && !validInteger(input.sequenceSeed, 1, maxSeed))
    || !validInteger(input.repetitions, 1, 8)) {
    throw new Error('请检查序列种子和随机替换重复轮数。')
  }

  const addresses = makeAddresses(input)
  const a = await runGroup('A', first, addresses, input.repetitions)
  const b = await runGroup('B', second, addresses, input.repetitions)
  return { input, addresses, groups: [a, b] }
}

/* 保存逐轮结果及原始地址，便于从 CSV 重放任意一轮。 */
export function experimentCsv(result: ExperimentResult): string {
  const { input, groups } = result
  const rows: (string | number)[][] = [[
    'workload', 'sequence_seed', 'group', 'trial', 'capacity', 'policy', 'replacement_seed',
    'initial_tlb', 'page_mapping', 'accesses', 'hits', 'misses', 'hit_rate',
    'eat_ns', 'tlb_time_ns', 'memory_time_ns', 'addresses',
  ]]
  const addresses = result.addresses.join(' ')
  for (const group of groups) {
    group.trials.forEach(({ seed, stats }, index) => {
      rows.push([
        input.workload, input.workload === 'random' ? input.sequenceSeed : '',
        group.name, index + 1, group.config.capacity, group.config.policy, seed,
        'empty', 'identity', stats.request_count, stats.tlb_hit_count, stats.tlb_miss_count,
        stats.tlb_hit_rate, stats.eat_ns, stats.tlb_time_ns, stats.memory_time_ns, addresses,
      ])
    })
  }
  return rows.map((row) =>
    row.map((value) => '"' + String(value).replaceAll('"', '""') + '"').join(','),
  ).join('\r\n') + '\r\n'
}
