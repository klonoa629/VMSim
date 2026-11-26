/* 解析并拆分两级页表的 32 位虚拟地址 */
#include "address.h"

#include <errno.h>
#include <inttypes.h>
#include <stddef.h>

/*
 * address_parse 解析虚拟地址字符串
 * 支持十进制和带 0x/0X 前缀的十六进制
 * 成功时返回 true 并写入 *address，失败时返回 false
 */
bool address_parse(const char *text, uint32_t *address) {
    if (text == NULL || address == NULL || text[0] < '0' || text[0] > '9') {
        return false;
    }

    /* 地址进制转换*/
    int base = 10;
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
    }

    char *end;
    errno = 0;
    uintmax_t value = strtoumax(text, &end, base);

    if (end == text || *end != '\0' || errno == ERANGE || value > UINT32_MAX) {
        return false;
    }

    *address = (uint32_t)value;
    return true;
}

/* address_split 将 32 位虚拟地址拆分为目录索引、表索引和页内偏移*/
AddressParts address_split(uint32_t address) {
    return (AddressParts){
        .directory_index = (uint16_t)((address >> 22) & 0x3FFu), // 第 31-22 位
        .table_index = (uint16_t)((address >> 12) & 0x3FFu),     // 第 21-12 位
        .page_offset = (uint16_t)(address & 0xFFFu),             // 第 11-0 位
    };
}
