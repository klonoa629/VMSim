const traceFields = [
  'virtual_address',
  'virtual_page_number',
  'directory_index',
  'table_index',
  'page_offset',
] as const

const countFields = [
  'request_count',
  'invalid_address_count',
  'tlb_lookup_count',
  'tlb_hit_count',
  'tlb_miss_count',
  'successful_access_count',
  'unmapped_access_count',
] as const

type AddressTrace = Record<(typeof traceFields)[number], number>

export type TlbEntry = { virtual_page_number: number; frame_number: number }

export type TranslationResult = AddressTrace & { eviction?: TlbEntry } & (
  | {
    status: 'tlb_hit' | 'page_table_hit'
    frame_number: number
    physical_address: number
  }
  | {
    status: 'directory_missing' | 'entry_missing'
    frame_number?: never
    physical_address?: never
  }
)

export type BatchAccessResult = TranslationResult | { status: 'invalid_address' }

export type MappingLookup = { virtual_page_number: number } & (
  | { status: 'mapped'; frame_number: number }
  | { status: 'directory_missing' | 'entry_missing'; frame_number?: never }
)

export type TlbConfig = {
  policy: 'lru' | 'random'
  capacity: number
  seed: number
}

export type TlbState = TlbConfig & {
  entries: TlbEntry[]
}

export type SimulatorStats = Record<(typeof countFields)[number], string> & {
  status: 'ok'
  tlb_hit_rate: number | null
  eat_ns: number | null
  tlb_time_ns: number
  memory_time_ns: number
}

export type TlbExperimentStats = SimulatorStats & { tlb_hit_rate: number; eat_ns: number }

type ApiReply = Record<string, unknown> & { status: string }

const apiErrors: Record<string, string> = {
  invalid_address: '请输入合法的 32 位十进制或十六进制地址。',
  invalid_frame: '物理页框号应在 0 到 0xFFFFF 之间。',
  invalid_request: '请求格式有误，请检查输入。',
  invalid_batch: '请提交 1 到 64 个地址，每项都应是字符串。',
  invalid_tlb_config: '请设置 1 到 256 条的容量，并输入 1 到 4294967295 之间的整数种子。',
  invalid_experiment: '实验序列应包含 1 到 1024 个地址。',
  body_too_large: '请求正文超过 1024 字节，请缩短地址序列。',
  directory_missing: '该地址所在的一级目录还没有映射。',
  entry_missing: '该虚拟页还没有映射。',
}

function isApiReply(value: unknown): value is ApiReply {
  return typeof value === 'object' && value !== null
    && 'status' in value && typeof value.status === 'string'
}

/* 读取和提交共用响应检查，确保页面收到一致的错误提示 */
async function requestJson(path: string, options?: RequestInit): Promise<ApiReply> {
  const response = await fetch(path, options).catch(() => {
    throw new Error('连接失败，请确认 Vite 和 C 后端都已启动。')
  })

  // Vite 代理出错时可能返回纯文本，解析失败后仍可提示 HTTP 状态。
  const data: unknown = await response.json().catch(() => null)
  if (!isApiReply(data)) {
    throw new Error(
      response.ok ? '后端返回了无法读取的结果。' : '请求失败（HTTP ' + response.status + '）。',
    )
  }

  if (!response.ok) {
    throw new Error(apiErrors[data.status] ?? '请求失败（HTTP ' + response.status + '）。')
  }

  return data
}

function postJson(path: string, fields: Record<string, string | number | readonly string[]>): Promise<ApiReply> {
  return requestJson(path, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(fields),
  })
}

function isUint32(value: unknown): value is number {
  return typeof value === 'number' && Number.isInteger(value) && value >= 0 && value <= 0xFFFFFFFF
}

function isTlbEntry(value: unknown): value is TlbEntry {
  return typeof value === 'object' && value !== null
    && 'virtual_page_number' in value && isUint32(value.virtual_page_number)
    && 'frame_number' in value && isUint32(value.frame_number)
}

/* 通过状态判断哪些字段必须存在，避免界面读取缺失的物理地址 */
function isTranslation(data: ApiReply): data is ApiReply & TranslationResult {
  if (!traceFields.every((field) => isUint32(data[field]))
    || (data.eviction !== undefined && !isTlbEntry(data.eviction))) {
    return false
  }

  switch (data.status) {
    case 'tlb_hit':
    case 'page_table_hit':
      return isUint32(data.frame_number) && isUint32(data.physical_address)
    case 'directory_missing':
    case 'entry_missing':
      return data.frame_number === undefined && data.physical_address === undefined
    default:
      return false
  }
}

function isBatchResult(value: unknown): value is BatchAccessResult {
  return isApiReply(value) && (value.status === 'invalid_address' || isTranslation(value))
}

function isNonNegativeNumber(value: unknown): value is number {
  return typeof value === 'number' && Number.isFinite(value) && value >= 0
}

/* 保留十进制计数字符串，并区分样本不足与有效的零值 */
function isSimulatorStats(data: ApiReply): data is ApiReply & SimulatorStats {
  const { tlb_hit_rate, eat_ns, tlb_time_ns, memory_time_ns } = data
  return data.status === 'ok'
    && countFields.every((field) => {
      const count = data[field]
      return typeof count === 'string' && /^(0|[1-9]\d*)$/.test(count)
    })
    && (tlb_hit_rate === null || (isNonNegativeNumber(tlb_hit_rate) && tlb_hit_rate <= 1))
    && (eat_ns === null || isNonNegativeNumber(eat_ns))
    && isNonNegativeNumber(tlb_time_ns)
    && isNonNegativeNumber(memory_time_ns)
}

export async function mapPage(address: string, frameNumber: string): Promise<void> {
  const reply = await postJson('/api/map', {
    address,
    frame_number: frameNumber,
  })
  if (reply.status !== 'mapped') {
    throw new Error('未收到映射成功的响应。')
  }
}

export async function translateAddress(address: string): Promise<TranslationResult> {
  const reply = await postJson('/api/translate', { address })
  if (!isTranslation(reply)) {
    throw new Error('后端返回的地址字段不完整。')
  }

  return reply
}

export async function unmapPage(address: string): Promise<void> {
  const reply = await postJson('/api/unmap', { address })
  if (reply.status !== 'unmapped') {
    throw new Error('未收到删除映射成功的响应。')
  }
}

export async function resetSimulator(): Promise<void> {
  const reply = await postJson('/api/reset', {})
  if (reply.status !== 'reset') {
    throw new Error('未收到重置成功的响应。')
  }
}

export async function getStats(): Promise<SimulatorStats> {
  const reply = await requestJson('/api/stats')
  if (!isSimulatorStats(reply)) {
    throw new Error('后端返回的统计数据格式有误。')
  }

  return reply
}

export async function runBatch(addresses: readonly string[]): Promise<BatchAccessResult[]> {
  const reply = await postJson('/api/batch', { addresses })
  if (reply.status !== 'ok' || !Array.isArray(reply.results)
    || reply.results.length !== addresses.length || !reply.results.every(isBatchResult)) {
    throw new Error('后端返回的批量结果格式有误。')
  }

  return reply.results
}

export async function getPageMapping(address: string): Promise<MappingLookup> {
  const query = new URLSearchParams({ address })
  const data = await requestJson('/api/mapping?' + query.toString())
  if (isUint32(data.virtual_page_number)) {
    const virtual_page_number = data.virtual_page_number
    if (data.status === 'mapped' && isUint32(data.frame_number)) {
      return { status: data.status, virtual_page_number, frame_number: data.frame_number }
    }
    if (data.status === 'directory_missing' || data.status === 'entry_missing') {
      return { status: data.status, virtual_page_number }
    }
  }

  throw new Error('后端返回的映射数据格式有误。')
}

export async function getTlbState(): Promise<TlbState> {
  const data = await requestJson('/api/tlb')
  const { capacity, policy, seed, entries } = data
  if (data.status !== 'ok' || !isUint32(capacity) || capacity === 0 || capacity > 256
    || !isUint32(seed) || seed === 0
    || (policy !== 'lru' && policy !== 'random')
    || !Array.isArray(entries) || entries.length > capacity || !entries.every(isTlbEntry)) {
    throw new Error('后端返回的 TLB 数据格式有误。')
  }

  return { capacity, policy, seed, entries }
}

export async function configureTlb(config: TlbConfig): Promise<void> {
  const reply = await postJson('/api/tlb/config', config)
  if (reply.status !== 'configured') {
    throw new Error('未收到 TLB 配置成功的响应。')
  }
}

export async function runTlbExperiment(config: TlbConfig, addresses: readonly string[]): Promise<TlbExperimentStats> {
  const reply = await postJson('/api/experiment', { ...config, addresses })
  if (!isSimulatorStats(reply) || reply.successful_access_count !== String(addresses.length)
    || reply.tlb_hit_rate === null || reply.eat_ns === null) {
    throw new Error('实验结果与输入序列不一致。')
  }

  return { ...reply, tlb_hit_rate: reply.tlb_hit_rate, eat_ns: reply.eat_ns }
}
