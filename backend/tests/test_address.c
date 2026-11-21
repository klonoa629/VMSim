/* 测试地址解析和拆分功能 */
#include "address.h"

#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error "Address tests require assertions to be enabled."
#endif // NDEBUG

/*
 * 验证十进制和十六进制地址的解析结果
 * 覆盖前导零和 32 位边界
 */
static void test_parse_valid() {
    uint32_t address;

    assert(address_parse("0x12345678", &address) && address == 0x12345678u);
    assert(address_parse("305419896", &address) && address == 0x12345678u);
    assert(address_parse("010", &address) && address == 10u);
    assert(address_parse("0", &address) && address == 0u);
    assert(address_parse("0XFFFFFFFF", &address) && address == UINT32_MAX);
    assert(address_parse("4294967295", &address) && address == UINT32_MAX);
}

/*
 * 验证格式错误和数值越界的地址输入检测结果
 * 覆盖 32 位地址上限与转换溢出
 */
static void test_parse_invalid() {
    uint32_t address;

    assert(!address_parse("", &address));
    assert(!address_parse("-1", &address));
    assert(!address_parse("+1", &address));
    assert(!address_parse(" 42", &address));
    assert(!address_parse("42 ", &address));
    assert(!address_parse("0x", &address));
    assert(!address_parse("123abc", &address));
    assert(!address_parse("4294967296", &address));
    assert(!address_parse("0x100000000", &address));
    assert(!address_parse("184467440737095516160", &address));
}

/* 验证地址拆分功能 */
static void assert_parts(uint32_t address, uint16_t directory_index,
                         uint16_t table_index, uint16_t page_offset) {
    AddressParts parts = address_split(address);

    assert(parts.directory_index == directory_index);
    assert(parts.table_index == table_index);
    assert(parts.page_offset == page_offset);
}

/*
 * 验证地址拆分结果
 * 覆盖目录索引、表索引和页内偏移的边界值
 */
static void test_split() {
    assert_parts(0x00000000u, 0u, 0u, 0u);
    assert_parts(0x12345678u, 0x048u, 0x345u, 0x678u);
    assert_parts(0x003FFFFFu, 0u, 1023u, 4095u);
    assert_parts(0x00400000u, 1u, 0u, 0u);
    assert_parts(UINT32_MAX, 1023u, 1023u, 4095u);
}

int main() {
    test_parse_valid();
    test_parse_invalid();
    test_split();

    puts("All address tests passed.");
    return 0;
}