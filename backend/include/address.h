/* 提供虚拟地址解析与拆分接口，供两级页表查询使用 */
#ifndef VMSIM_ADDRESS_H
#define VMSIM_ADDRESS_H

#include <stdbool.h>
#include <stdint.h>

/* 32 位虚拟地址在 4 KB 分页、两级页表下的拆分结果 */
typedef struct {
    uint16_t directory_index; // 第 31-22 位，一级页表
    uint16_t table_index;     // 第 21-12 位，二级页表
    uint16_t page_offset;     // 第 11-0 位，页内偏移
} AddressParts;

/*
 * 解析虚拟地址字符串
 * 支持十进制和带 0x/0X 前缀的十六进制
 * 成功时返回 true 并写入 *address，失败时返回 false
 */
bool address_parse(const char *text, uint32_t *address);

/* 将 32 位虚拟地址拆分为目录索引、表索引和页内偏移*/
AddressParts address_split(uint32_t address);

#endif  // VMSIM_ADDRESS_H