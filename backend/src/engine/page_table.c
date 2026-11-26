/* 两级页表的实现 */
#include "page_table.h"
#include "address.h"

#include <stdbool.h>
#include <stdlib.h>

/* 页表常量 */
enum {
    PAGE_TABLE_ENTRY_COUNT = 1024, // 每个页表有 1024 个页表项
    PAGE_OFFSET_BITS = 12          // 页内偏移占 12 位
};

/* 页表项 */
typedef struct {
    uint32_t frame_number; // 页框号
    bool valid;            // 映射是否存在(页框号 0 是有效取值)
} PageTableEntry;

/* 二级页表 */
typedef struct {
    PageTableEntry entries[PAGE_TABLE_ENTRY_COUNT]; // 页表项数组
    size_t used_count; // 有效映射的页表项数量
} SecondLevelTable;

/* 一级页表 */
struct PageTable {
    SecondLevelTable *directory[PAGE_TABLE_ENTRY_COUNT]; // 一级页表目录，指向二级页表
};

/*
 * page_table_create 创建新的一级页表
 * 返回新的页表，如果创建失败则返回 NULL
 */
PageTable *page_table_create(void) {
    PageTable *table = malloc(sizeof(PageTable));
    if (table == NULL) {
        return NULL;
    }

    *table = (PageTable){0}; // 初始化为空指针，所有目录项为空
    return table;
}

/*
 * page_table_reset 重置一级页表
 * 释放所有二级页表，恢复到 create 后的状态
 */
void page_table_reset(PageTable *table) {
    if (table == NULL) {
        return;
    }

    for (size_t i = 0; i < PAGE_TABLE_ENTRY_COUNT; ++i) {
        SecondLevelTable *second_level = table->directory[i];
        if (second_level != NULL) {
            free(second_level);
            table->directory[i] = NULL;
        }
    }
}

/*
 * page_table_destroy 删除一级页表
 * 释放所有资源
 */
void page_table_destroy(PageTable *table) {
    page_table_reset(table);
    free(table);
}

/*
 * page_table_map 映射虚拟地址到物理地址
 * 该页已有映射时，覆盖原有映射
 * 返回映射状态
 */
PageTableStatus page_table_map(PageTable *table, uint32_t virtual_address,
                               uint32_t frame_number) {
    if (table == NULL) {
        return PAGE_TABLE_INVALID_ARGUMENT;
    }

    /* 检查页框号是否有效 */
    if (frame_number > (UINT32_MAX >> PAGE_OFFSET_BITS)) {
        return PAGE_TABLE_INVALID_FRAME;
    }

    AddressParts parts = address_split(virtual_address);
    SecondLevelTable *second = table->directory[parts.directory_index];
    if (second == NULL) {
        second = calloc(1, sizeof(SecondLevelTable));
        if (second == NULL) {
            return PAGE_TABLE_OUT_OF_MEMORY;
        }
        table->directory[parts.directory_index] = second;
    }

    PageTableEntry *entry = &second->entries[parts.table_index];
    /* 重新映射只替换页框号，有效项数量只在新增映射时增加 */
    if (!entry->valid) {
        ++second->used_count;
    }
    *entry = (PageTableEntry){.frame_number = frame_number, .valid = true};

    return PAGE_TABLE_SUCCESS;
}

/*
 * page_table_unmap 删除虚拟地址的映射
 * 二级页表为空时，释放二级页表
 * 返回取消映射状态
 */
PageTableStatus page_table_unmap(PageTable *table, uint32_t virtual_address) {
    if (table == NULL) {
        return PAGE_TABLE_INVALID_ARGUMENT;
    }

    AddressParts parts = address_split(virtual_address);
    SecondLevelTable *second = table->directory[parts.directory_index];
    if (second == NULL) {
        return PAGE_TABLE_DIRECTORY_MISSING;
    }

    PageTableEntry *entry = &second->entries[parts.table_index];
    if (!entry->valid) {
        return PAGE_TABLE_ENTRY_MISSING;
    }

    *entry = (PageTableEntry){0};
    --second->used_count;
    /* 如果二级页表中没有有效的映射项，则释放该页表 */
    if (second->used_count == 0) {
        free(second);
        table->directory[parts.directory_index] = NULL;
    }

    return PAGE_TABLE_SUCCESS;
}

/*
 * page_table_translate 查询虚拟地址映射并拼出物理地址
 * 仅在成功时将物理地址写入 *translation
 * 返回查询状态
 */
PageTableStatus page_table_translate(const PageTable *table, uint32_t virtual_address,
                                     PageTableTranslation *translation) {
    if (table == NULL || translation == NULL) {
        return PAGE_TABLE_INVALID_ARGUMENT;
    }

    AddressParts parts = address_split(virtual_address);
    const SecondLevelTable *second = table->directory[parts.directory_index];
    if (second == NULL) {
        return PAGE_TABLE_DIRECTORY_MISSING;
    }

    const PageTableEntry *entry = &second->entries[parts.table_index];
    if (!entry->valid) {
        return PAGE_TABLE_ENTRY_MISSING;
    }

    *translation = (PageTableTranslation){
        .frame_number = entry->frame_number,
        /* 物理地址 = 起始地址(页框号 << 页内偏移位数) | 页内偏移 */
        .physical_address = (entry->frame_number << PAGE_OFFSET_BITS) | parts.page_offset,
    };

    return PAGE_TABLE_SUCCESS;
}