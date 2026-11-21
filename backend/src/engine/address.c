/* 解析并拆分两级页表的 32 位虚拟地址 */
#include "address.h"

#include <errno.h>
#include <inttypes.h>
#include <stddef.h>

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

AddressParts address_split(uint32_t address) {
    return (AddressParts){
        .directory_index = (uint16_t)((address >> 22) & 0x3FFu), // 第 31-22 位
        .table_index = (uint16_t)((address >> 12) & 0x3FFu),     // 第 21-12 位
        .page_offset = (uint16_t)(address & 0xFFFu),             // 第 11-0 位
    };
}
