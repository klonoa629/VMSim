/* 模拟器的访问、映射管理和统计接口 */
#ifndef VMSIM_SIMULATOR_H
#define VMSIM_SIMULATOR_H

#include "address.h"
#include "page_table.h"
#include "tlb.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* 模拟器结构，统一持有页表、TLB 和访问统计 */
typedef struct Simulator Simulator;

/* 访问状态枚举 */
typedef enum {
    SIMULATOR_ACCESS_INVALID_ARGUMENT = 0, // 模拟器指针为空
    SIMULATOR_ACCESS_INVALID_ADDRESS,     // 输入文本未通过地址解析
    SIMULATOR_ACCESS_TLB_HIT,             // 从 TLB 取得页框号
    SIMULATOR_ACCESS_PAGE_TABLE_HIT,      // TLB 未命中，随后查表成功
    SIMULATOR_ACCESS_DIRECTORY_MISSING,   // 查表停在一级目录
    SIMULATOR_ACCESS_ENTRY_MISSING        // 查表停在二级页表项
} SimulatorAccessStatus;

/* 单次访问结果，调用者根据状态读取对应字段 */
typedef struct {
    SimulatorAccessStatus status;
    uint32_t virtual_address;         // 地址解析成功后可读
    AddressParts address_parts;       // 用于展示两级索引和页内偏移
    uint32_t virtual_page_number;     // 用于匹配 TLB 条目
    PageTableTranslation translation; // 命中 TLB 或查表成功后可读
    TlbEviction eviction;             // occurred 为 true 时记录被淘汰的映射
} SimulatorAccessResult;

/* 访问统计，供界面展示和实验计算使用 */
typedef struct {
    uint64_t request_count;           // 对有效模拟器发起的访问请求数
    uint64_t invalid_address_count;   // 输入解析失败的请求数
    uint64_t tlb_lookup_count;        // 用作整体 TLB 命中率的分母
    uint64_t tlb_hit_count;           // 命中后可直接完成地址转换
    uint64_t tlb_miss_count;          // 包括随后查表成功和查表缺失两种情况
    uint64_t successful_access_count; // 用作 EAT 的成功样本数
    uint64_t unmapped_access_count;   // 一级目录缺失与二级页表项缺失之和
} SimulatorStats;

/*
 * 创建模拟器并初始化页表和 TLB
 * seed 用于复现随机替换，配置无效或分配失败时返回 NULL
 */
Simulator *simulator_create(size_t tlb_capacity, TlbPolicy policy, uint32_t seed);

/*
 * 保留页表映射，按新配置清空 TLB 和访问统计
 * 配置无效或分配失败时返回 false，保留原模拟状态
 */
bool simulator_configure_tlb(Simulator *simulator, size_t tlb_capacity,
                             TlbPolicy policy, uint32_t seed);

/* 清空映射、TLB 和统计，并恢复随机替换的起始状态 */
void simulator_reset(Simulator *simulator);

/* 释放模拟器及其持有的页表和 TLB */
void simulator_destroy(Simulator *simulator);

/*
 * 建立或覆盖虚拟页映射
 * 映射成功后使该页的 TLB 条目失效，避免下次访问使用旧页框
 */
PageTableStatus simulator_map(Simulator *simulator, uint32_t virtual_address,
                              uint32_t frame_number);

/* 删除页表映射，成功后使该页的 TLB 条目失效 */
PageTableStatus simulator_unmap(Simulator *simulator, uint32_t virtual_address);

/* 直接读取页表中的映射，不触发一次模拟访问 */
PageTableStatus simulator_lookup_mapping(const Simulator *simulator, uint32_t virtual_address,
                                         PageTableTranslation *translation);

/* 复制当前缓存，供界面查看槽位和替换顺序 */
TlbSnapshot simulator_tlb_snapshot(const Simulator *simulator, TlbEntry *entries,
                                   size_t capacity);

/*
 * 解析地址文本并执行一次访问
 * 返回访问轨迹，同时更新 TLB 和统计
 */
SimulatorAccessResult simulator_access(Simulator *simulator, const char *address_text);

/* 返回统计副本，供界面读取和实验计算 */
SimulatorStats simulator_get_stats(const Simulator *simulator);

/*
 * 按成功访问估算 EAT，两个耗时参数使用相同单位
 * 有成功样本且参数有效时返回 true，并写入 *eat
 */
bool simulator_estimate_eat(const Simulator *simulator, double tlb_time,
                            double memory_time, double *eat);

#endif //VMSIM_SIMULATOR_H
