import type { BatchAccessResult } from '../api/vmsim'

export const accessLabels: Record<BatchAccessResult['status'], string> = {
  page_table_hit: 'TLB 未命中，页表查询成功',
  tlb_hit: 'TLB 命中',
  directory_missing: '一级目录缺失',
  entry_missing: '二级页表项缺失',
  invalid_address: '无效地址',
}

/* 固定十六进制宽度便于对照地址字段和缓存记录。 */
export function hex(value: number, width: number): string {
  return '0x' + value.toString(16).toUpperCase().padStart(width, '0')
}
