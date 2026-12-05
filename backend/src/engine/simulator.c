/* 模拟器的访问流程、映射管理和统计实现 */
#include "simulator.h"

#include <math.h>
#include <stdlib.h>

/* 4 KiB 页的低 12 位用于记录页内偏移 */
enum { PAGE_OFFSET_BITS = 12 };

/* 模拟器负责协调页表和 TLB 的生命周期 */
struct Simulator {
    PageTable *page_table;
    Tlb *tlb;
    SimulatorStats stats;
};

/*
 * simulator_create 创建空页表和 TLB
 * 任一步失败时释放已经分配的对象
 */
Simulator *simulator_create(size_t tlb_capacity, TlbPolicy policy, uint32_t seed) {
    Simulator *simulator = malloc(sizeof(Simulator));
    if (simulator == NULL) {
        return NULL;
    }

    *simulator = (Simulator){.page_table = page_table_create()};
    if (simulator->page_table == NULL) {
        free(simulator);
        return NULL;
    }

    simulator->tlb = tlb_create(tlb_capacity, policy, seed);
    if (simulator->tlb == NULL) {
        simulator_destroy(simulator);
        return NULL;
    }

    return simulator;
}

/* simulator_configure_tlb 先分配新缓存，确保失败时原会话仍可继续 */
bool simulator_configure_tlb(Simulator *simulator, size_t tlb_capacity,
                             TlbPolicy policy, uint32_t seed) {
    if (simulator == NULL) {
        return false;
    }

    Tlb *replacement = tlb_create(tlb_capacity, policy, seed);
    if (replacement == NULL) {
        return false;
    }

    tlb_destroy(simulator->tlb);
    simulator->tlb = replacement;
    simulator->stats = (SimulatorStats){0};
    return true;
}

/* 恢复到空映射、冷缓存和零计数，供下一轮实验使用 */
void simulator_reset(Simulator *simulator) {
    if (simulator == NULL) {
        return;
    }

    page_table_reset(simulator->page_table);
    tlb_reset(simulator->tlb);
    simulator->stats = (SimulatorStats){0};
}

/* 先释放模拟器持有的两个模块，再释放模拟器对象 */
void simulator_destroy(Simulator *simulator) {
    if (simulator == NULL) {
        return;
    }

    tlb_destroy(simulator->tlb);
    page_table_destroy(simulator->page_table);
    free(simulator);
}

/*
 * simulator_map 建立或覆盖页表映射
 * 页表变更成功后再清理缓存，避免使用旧页框
 */
PageTableStatus simulator_map(Simulator *simulator, uint32_t virtual_address,
                              uint32_t frame_number) {
    if (simulator == NULL) {
        return PAGE_TABLE_INVALID_ARGUMENT;
    }

    PageTableStatus status = page_table_map(simulator->page_table, virtual_address,
                                            frame_number);
    if (status == PAGE_TABLE_SUCCESS) {
        (void)tlb_invalidate(simulator->tlb, virtual_address >> PAGE_OFFSET_BITS);
    }

    return status;
}

/* 删除映射后同步清除缓存，避免命中已经删除的映射 */
PageTableStatus simulator_unmap(Simulator *simulator, uint32_t virtual_address) {
    if (simulator == NULL) {
        return PAGE_TABLE_INVALID_ARGUMENT;
    }

    PageTableStatus status = page_table_unmap(simulator->page_table, virtual_address);
    if (status == PAGE_TABLE_SUCCESS) {
        (void)tlb_invalidate(simulator->tlb, virtual_address >> PAGE_OFFSET_BITS);
    }

    return status;
}

PageTableStatus simulator_lookup_mapping(const Simulator *simulator, uint32_t virtual_address,
                                         PageTableTranslation *translation) {
    if (simulator == NULL) {
        return PAGE_TABLE_INVALID_ARGUMENT;
    }

    return page_table_translate(simulator->page_table, virtual_address, translation);
}

TlbSnapshot simulator_tlb_snapshot(const Simulator *simulator, TlbEntry *entries,
                                   size_t capacity) {
    if (simulator == NULL) {
        return (TlbSnapshot){0};
    }

    return tlb_snapshot(simulator->tlb, entries, capacity);
}

/*
 * simulator_access 执行一次地址转换
 * 按请求进入的阶段更新计数，便于区分输入错误、缓存未命中和未映射
 */
SimulatorAccessResult simulator_access(Simulator *simulator, const char *address_text) {
    SimulatorAccessResult result = {.status = SIMULATOR_ACCESS_INVALID_ARGUMENT};
    if (simulator == NULL) {
        return result;
    }

    SimulatorStats *stats = &simulator->stats;
    ++stats->request_count;

    if (!address_parse(address_text, &result.virtual_address)) {
        ++stats->invalid_address_count;
        result.status = SIMULATOR_ACCESS_INVALID_ADDRESS;
        return result;
    }

    result.address_parts = address_split(result.virtual_address);
    result.virtual_page_number = result.virtual_address >> PAGE_OFFSET_BITS;

    uint32_t frame_number;
    ++stats->tlb_lookup_count;
    if (tlb_lookup(simulator->tlb, result.virtual_page_number, &frame_number)) {
        ++stats->tlb_hit_count;
        ++stats->successful_access_count;
        result.status = SIMULATOR_ACCESS_TLB_HIT;
        result.translation = (PageTableTranslation){
            .frame_number = frame_number,
            .physical_address = (frame_number << PAGE_OFFSET_BITS)
                                | result.address_parts.page_offset,
        };
        return result;
    }

    ++stats->tlb_miss_count;
    PageTableStatus status = page_table_translate(simulator->page_table,
                                                  result.virtual_address,
                                                  &result.translation);
    if (status == PAGE_TABLE_SUCCESS) {
        ++stats->successful_access_count;
        result.status = SIMULATOR_ACCESS_PAGE_TABLE_HIT;

        /* 只缓存查表成功的映射，填充时顺便采集本次淘汰信息 */
        (void)tlb_insert(simulator->tlb, result.virtual_page_number,
                         result.translation.frame_number, &result.eviction);
    } else if (status == PAGE_TABLE_DIRECTORY_MISSING
               || status == PAGE_TABLE_ENTRY_MISSING) {
        ++stats->unmapped_access_count;
        result.status = status == PAGE_TABLE_DIRECTORY_MISSING
                        ? SIMULATOR_ACCESS_DIRECTORY_MISSING
                        : SIMULATOR_ACCESS_ENTRY_MISSING;
    }

    return result;
}

/* 返回统计副本，避免读取统计时触发一次新的访问 */
SimulatorStats simulator_get_stats(const Simulator *simulator) {
    if (simulator == NULL) {
        return (SimulatorStats){0};
    }

    return simulator->stats;
}

/*
 * simulator_estimate_eat 按成功访问估算有效访问时间
 * 每次成功访问包含一次数据访问，查表成功的请求再加两次页表访问
 */
bool simulator_estimate_eat(const Simulator *simulator, double tlb_time,
                            double memory_time, double *eat) {
    if (simulator == NULL || eat == NULL || !isfinite(tlb_time) || !isfinite(memory_time)
        || tlb_time < 0.0 || memory_time < 0.0) {
        return false;
    }

    const SimulatorStats *stats = &simulator->stats;
    if (stats->successful_access_count == 0) {
        return false;
    }

    uint64_t successful_misses = stats->successful_access_count - stats->tlb_hit_count;
    double miss_fraction = (double)successful_misses / (double)stats->successful_access_count;
    double estimate = tlb_time + (1.0 + 2.0 * miss_fraction) * memory_time;
    if (!isfinite(estimate)) {
        return false;
    }

    *eat = estimate;
    return true;
}
