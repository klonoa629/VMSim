/* 两级页表的映射管理和虚拟地址转换接口 */
#ifndef VMSIM_PAGE_TABLE_H
#define VMSIM_PAGE_TABLE_H

#include <stdint.h>

/* 
 * 页表结构
 * 页表由本模块创建和释放，目录与二级页表的布局由实现文件管理
 */
typedef struct PageTable PageTable;

/* 页表状态枚举 */
typedef enum {
    PAGE_TABLE_SUCCESS = 0,       // 成功
    PAGE_TABLE_DIRECTORY_MISSING, // 一级目录项没有对应的二级页表
    PAGE_TABLE_ENTRY_MISSING,     // 二级页表存在，但目标页表项无有效映射
    PAGE_TABLE_INVALID_ARGUMENT,  // 页表指针为空，或转换结果指针为空
    PAGE_TABLE_INVALID_FRAME,     // 页框号超过 32 位物理地址可表示的范围
    PAGE_TABLE_OUT_OF_MEMORY      // 分配二级页表失败
} PageTableStatus;

/* 页表项结构 */
typedef struct {
    uint32_t frame_number;    // 页框号
    uint32_t physical_address; // 物理地址(页框起始地址 + 页内偏移)
} PageTableTranslation;

/* 
 * 创建空页表
 * 返回新创建的页表指针，失败时返回 NULL
 */
PageTable *page_table_create(void);

/* 
 * 释放二级页表
 * 保留一级页表，供后继续使用
 */
void page_table_reset(PageTable *table);

/* 
 * 释放整个页表
 * 包括一级页表和所有二级页表
 */
void page_table_destroy(PageTable *table);

/* 
 * 映射虚拟地址到物理地址
 * 该页已有映射时，覆盖原有映射
 * 返回映射状态
 */
PageTableStatus page_table_map(PageTable *table, uint32_t virtual_address,
                               uint32_t frame_number);

/*
 * 删除虚拟地址的映射
 * 二级页表为空时，释放二级页表
 * 返回取消映射状态
 */
PageTableStatus page_table_unmap(PageTable *table, uint32_t virtual_address);

/*
 * 查询虚拟地址映射并拼出物理地址
 * 仅在成功时将物理地址写入 *translation
 * 返回查询状态
 */
PageTableStatus page_table_translate(const PageTable *table, uint32_t virtual_address,
                                     PageTableTranslation *translation);

#endif //VMSIM_PAGE_TABLE_H