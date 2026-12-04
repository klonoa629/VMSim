const traceFields = [
  'virtual_address',
  'virtual_page_number',
  'directory_index',
  'table_index',
  'page_offset',
] as const

type AddressTrace = Record<(typeof traceFields)[number], number>

export type TranslationResult = AddressTrace & (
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

type ApiReply = Record<string, unknown> & { status: string }

const apiErrors: Record<string, string> = {
  invalid_address: '请输入合法的 32 位十进制或十六进制地址。',
  invalid_frame: '物理页框号应在 0 到 0xFFFFF 之间。',
  invalid_request: '请求格式有误，请检查输入。',
}

/* 统一处理两个接口的 JSON 正文和 HTTP 错误 */
async function postJson(path: string, fields: Record<string, string>): Promise<ApiReply> {
  const response = await fetch(path, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(fields),
  }).catch(() => {
    throw new Error('连接失败，请确认 Vite 和 C 后端都已启动。')
  })

  // Vite 代理出错时可能返回纯文本，解析失败后仍可提示 HTTP 状态。
  const data: unknown = await response.json().catch(() => null)
  if (typeof data !== 'object' || data === null
    || !('status' in data) || typeof data.status !== 'string') {
    throw new Error(
      response.ok ? '后端返回了无法读取的结果。' : '请求失败（HTTP ' + response.status + '）。',
    )
  }

  if (!response.ok) {
    throw new Error(apiErrors[data.status] ?? '请求失败（HTTP ' + response.status + '）。')
  }

  return data as ApiReply
}

/* 通过状态判断哪些字段必须存在，避免界面读取缺失的物理地址 */
function isTranslation(data: ApiReply): data is ApiReply & TranslationResult {
  if (!traceFields.every((field) => typeof data[field] === 'number')) {
    return false
  }

  switch (data.status) {
    case 'tlb_hit':
    case 'page_table_hit':
      return typeof data.frame_number === 'number' && typeof data.physical_address === 'number'
    case 'directory_missing':
    case 'entry_missing':
      return data.frame_number === undefined && data.physical_address === undefined
    default:
      return false
  }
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