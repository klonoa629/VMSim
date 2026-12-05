/* TLB 接口 */
#ifndef VMSIM_TLB_H
#define VMSIM_TLB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* TLB 结构 */
typedef struct Tlb Tlb;

/* TLB 状态枚举 */
typedef enum {
    TLB_POLICY_LRU = 0, // 最近最少使用
    TLB_POLICY_RANDOM,  // 随机替换
} TlbPolicy;

enum { TLB_MAX_CAPACITY = 256 };

typedef struct {
    uint32_t virtual_page_number;
    uint32_t frame_number;
} TlbEntry;

typedef struct {
    size_t capacity;
    size_t entry_count;
    TlbPolicy policy;
    uint32_t seed; // 重放时使用的初始种子
} TlbSnapshot;

/* TLB 淘汰信息结构 */
typedef struct {
    bool occurred;                // 记录本次 TLB 表是否有被移除的映射
    uint32_t virtual_page_number; // 记录被被移除的虚拟页
    uint32_t frame_number;        // 记录该虚拟页原来缓存的物理页框
} TlbEviction;

/*
 * 创建一个 TLB 缓存
 * capacity 为缓存容量(1～256 条)，policy 为缓存替换策略
 * seed 用于复现随机替换，配置无效或分配失败时返回 NULL
 */
Tlb *tlb_create(size_t capacity, TlbPolicy policy, uint32_t seed);

/* 清空缓存并恢复初始随机种子，以便重复同一组实验 */
void tlb_reset(Tlb *tlb);

/* 释放缓存及其条目数组 */
void tlb_destroy(Tlb *tlb);

/* 
 * 在 TLB 缓存中查找虚拟页号对应的物理页框号
 * 如果找到，则将物理页框号写入 *frame_number，返回 true
 * 如果未找到，则返回 false
 */
bool tlb_lookup(Tlb *tlb, uint32_t virtual_page_number, uint32_t *frame_number);

/* 
 * 在 TLB 缓存中插入虚拟页号到物理页框号的映射
 * 更新已有条目时直接更新，插入新条目且缓存已满时才移除
 * 如果缓存已满，则根据替换策略移除一个条目，并将其信息写入 eviction
 * 如果插入成功，则返回 true；如果插入失败，则返回 false
 */
bool tlb_insert(Tlb *tlb, uint32_t virtual_page_number, uint32_t frame_number,
                TlbEviction *eviction);

/* 
 * 从 TLB 缓存中移除指定的虚拟页号
 * 如果成功移除，则返回 true；如果未找到该虚拟页号，则返回 false
 */
bool tlb_invalidate(Tlb *tlb, uint32_t virtual_page_number);

/* 复制当前条目及配置，快照顺序反映 LRU 的淘汰优先级 */
TlbSnapshot tlb_snapshot(const Tlb *tlb, TlbEntry *entries, size_t capacity);

#endif //VMSIM_TLB_H
