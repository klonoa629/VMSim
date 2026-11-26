/* 测试两级页表的映射管理和地址转换功能 */
#include "page_table.h"

#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error "Page table tests require assertions to be enabled."
#endif // NDEBUG

/* 核对查询得到的页框号和手算的物理地址 */
static void assert_translation(const PageTable *table, uint32_t virtual_address,
                               uint32_t frame_number, uint32_t physical_address) {
    PageTableTranslation result;
    assert(page_table_translate(table, virtual_address, &result) == PAGE_TABLE_SUCCESS);

    assert(result.frame_number == frame_number);
    assert(result.physical_address == physical_address);
}

/*
 * 验证建立映射和覆盖已有映射
 * 同一页内的两个地址共享映射，覆盖后只需删除一次
 */
static void test_map_and_remap(void) {
    PageTable *table = page_table_create();
    assert(table != NULL);

    PageTableTranslation result;
    assert(page_table_translate(table, 0x12345678u, &result)
           == PAGE_TABLE_DIRECTORY_MISSING);
    assert(page_table_map(table, 0x12345000u, 0x2Au) == PAGE_TABLE_SUCCESS);
    assert_translation(table, 0x12345678u, 0x2Au, 0x0002A678u);

    assert(page_table_map(table, 0x12345678u, 0x2Bu) == PAGE_TABLE_SUCCESS);
    assert_translation(table, 0x12345000u, 0x2Bu, 0x0002B000u);
    assert_translation(table, 0x12345678u, 0x2Bu, 0x0002B678u);

    assert(page_table_unmap(table, 0x12345000u) == PAGE_TABLE_SUCCESS);
    assert(page_table_translate(table, 0x12345678u, &result)
           == PAGE_TABLE_DIRECTORY_MISSING);

    page_table_destroy(table);
}

/*
 * 验证共享同一张二级页表的映射删除顺序
 * 覆盖重复删除、页框号为 0 和最后一项删除后的回收
 */
static void test_unmap_shared_table(void) {
    PageTable *table = page_table_create();
    assert(table != NULL);

    assert(page_table_map(table, 0x12345000u, 0x2Au) == PAGE_TABLE_SUCCESS);
    assert(page_table_map(table, 0x12346000u, 0u) == PAGE_TABLE_SUCCESS);

    PageTableTranslation result;
    assert(page_table_unmap(table, 0x12345000u) == PAGE_TABLE_SUCCESS);
    assert(page_table_translate(table, 0x12345678u, &result)
           == PAGE_TABLE_ENTRY_MISSING);
    assert(page_table_unmap(table, 0x12345000u) == PAGE_TABLE_ENTRY_MISSING);
    assert_translation(table, 0x12346AAAu, 0u, 0x00000AAAu);

    assert(page_table_unmap(table, 0x12346000u) == PAGE_TABLE_SUCCESS);
    assert(page_table_translate(table, 0x12346AAAu, &result)
           == PAGE_TABLE_DIRECTORY_MISSING);

    page_table_destroy(table);
}

/*
 * 验证页框号上限和页表重置
 * 覆盖越界覆盖请求，以及不同目录项清空后重新映射
 */
static void test_frame_bounds_and_reset(void) {
    PageTable *table = page_table_create();
    assert(table != NULL);

    assert(page_table_map(table, 0u, 0u) == PAGE_TABLE_SUCCESS);
    assert(page_table_map(table, UINT32_MAX, 0xFFFFFu) == PAGE_TABLE_SUCCESS);
    assert_translation(table, UINT32_MAX, 0xFFFFFu, UINT32_MAX);

    assert(page_table_map(table, UINT32_MAX, 0x100000u) == PAGE_TABLE_INVALID_FRAME);
    assert_translation(table, UINT32_MAX, 0xFFFFFu, UINT32_MAX);

    page_table_reset(table);

    PageTableTranslation result;
    assert(page_table_translate(table, 0u, &result) == PAGE_TABLE_DIRECTORY_MISSING);
    assert(page_table_translate(table, UINT32_MAX, &result)
           == PAGE_TABLE_DIRECTORY_MISSING);
    assert(page_table_map(table, 0u, 0x2Au) == PAGE_TABLE_SUCCESS);
    assert_translation(table, 0u, 0x2Au, 0x0002A000u);

    page_table_destroy(table);
}

int main(void) {
    test_map_and_remap();
    test_unmap_shared_table();
    test_frame_bounds_and_reset();

    puts("All page table tests passed.");
    return 0;
}