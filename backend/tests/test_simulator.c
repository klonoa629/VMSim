/* 测试模拟器的访问流程、缓存一致性和统计口径 */
#include "simulator.h"

#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error "Simulator tests require assertions to be enabled."
#endif // NDEBUG

/*
 * 验证首次查表、同页命中和淘汰记录
 * 单槽 TLB 便于核对新页挤出的具体映射
 */
static void test_access_and_eviction(void) {
    Simulator *simulator = simulator_create(1, TLB_POLICY_LRU, 0u);
    assert(simulator != NULL);

    assert(simulator_map(simulator, 0x12345000u, 0x2Au) == PAGE_TABLE_SUCCESS);
    assert(simulator_map(simulator, 0x12346000u, 0x2Bu) == PAGE_TABLE_SUCCESS);

    SimulatorAccessResult result = simulator_access(simulator, "0x12345678");
    assert(result.status == SIMULATOR_ACCESS_PAGE_TABLE_HIT);
    assert(result.virtual_address == 0x12345678u);
    assert(result.virtual_page_number == 0x12345u);
    assert(result.address_parts.directory_index == 0x048u);
    assert(result.address_parts.table_index == 0x345u);
    assert(result.address_parts.page_offset == 0x678u);
    assert(result.translation.frame_number == 0x2Au);
    assert(result.translation.physical_address == 0x0002A678u);
    assert(!result.eviction.occurred);

    result = simulator_access(simulator, "0x12345ABC");
    assert(result.status == SIMULATOR_ACCESS_TLB_HIT);
    assert(result.translation.physical_address == 0x0002AABCu);
    assert(!result.eviction.occurred);

    result = simulator_access(simulator, "0x12346000");
    assert(result.status == SIMULATOR_ACCESS_PAGE_TABLE_HIT);
    assert(result.translation.physical_address == 0x0002B000u);
    assert(result.eviction.occurred);
    assert(result.eviction.virtual_page_number == 0x12345u);
    assert(result.eviction.frame_number == 0x2Au);

    simulator_destroy(simulator);
}

/*
 * 验证映射变更与 TLB 失效的联动
 * 越界覆盖应保留已有缓存，成功覆盖和删除应使旧缓存失效
 */
static void test_mapping_invalidation(void) {
    Simulator *simulator = simulator_create(2, TLB_POLICY_LRU, 0u);
    assert(simulator != NULL);

    assert(simulator_map(simulator, 0x12345000u, 0x2Au) == PAGE_TABLE_SUCCESS);
    SimulatorAccessResult result = simulator_access(simulator, "0x12345678");
    assert(result.status == SIMULATOR_ACCESS_PAGE_TABLE_HIT);

    assert(simulator_map(simulator, 0x12345000u, 0x100000u) == PAGE_TABLE_INVALID_FRAME);
    result = simulator_access(simulator, "0x12345678");
    assert(result.status == SIMULATOR_ACCESS_TLB_HIT);
    assert(result.translation.physical_address == 0x0002A678u);

    assert(simulator_map(simulator, 0x12345000u, 0x2Bu) == PAGE_TABLE_SUCCESS);
    result = simulator_access(simulator, "0x12345678");
    assert(result.status == SIMULATOR_ACCESS_PAGE_TABLE_HIT);
    assert(result.translation.physical_address == 0x0002B678u);

    assert(simulator_unmap(simulator, 0x12345678u) == PAGE_TABLE_SUCCESS);
    result = simulator_access(simulator, "0x12345678");
    assert(result.status == SIMULATOR_ACCESS_DIRECTORY_MISSING);

    simulator_destroy(simulator);
}

/*
 * 验证混合请求的计数和 EAT
 * 将无映射和输入错误掺入序列，检查 EAT 只使用成功样本
 */
static void test_stats_and_eat(void) {
    Simulator *simulator = simulator_create(2, TLB_POLICY_LRU, 0u);
    assert(simulator != NULL);

    double eat;
    assert(!simulator_estimate_eat(simulator, 10.0, 100.0, &eat));

    assert(simulator_map(simulator, 0x12345000u, 0x2Au) == PAGE_TABLE_SUCCESS);
    assert(simulator_access(simulator, "-1").status == SIMULATOR_ACCESS_INVALID_ADDRESS);
    assert(simulator_access(simulator, "0x12345678").status == SIMULATOR_ACCESS_PAGE_TABLE_HIT);
    assert(simulator_access(simulator, "0x12345ABC").status == SIMULATOR_ACCESS_TLB_HIT);
    assert(simulator_access(simulator, "0x12346000").status == SIMULATOR_ACCESS_ENTRY_MISSING);
    assert(simulator_access(simulator, "0x00400000").status == SIMULATOR_ACCESS_DIRECTORY_MISSING);

    SimulatorStats stats = simulator_get_stats(simulator);
    assert(stats.request_count == 5u);
    assert(stats.invalid_address_count == 1u);
    assert(stats.tlb_lookup_count == 4u);
    assert(stats.tlb_hit_count == 1u);
    assert(stats.tlb_miss_count == 3u);
    assert(stats.successful_access_count == 2u);
    assert(stats.unmapped_access_count == 2u);

    assert(simulator_estimate_eat(simulator, 10.0, 100.0, &eat));
    assert(eat == 210.0);
    assert(!simulator_estimate_eat(simulator, -1.0, 100.0, &eat));

    simulator_destroy(simulator);
}

/* 先填充映射和缓存，再验证重置后的统计和首次访问 */
static void test_reset(void) {
    Simulator *simulator = simulator_create(1, TLB_POLICY_LRU, 0u);
    assert(simulator != NULL);

    assert(simulator_map(simulator, 0u, 0x2Au) == PAGE_TABLE_SUCCESS);
    assert(simulator_access(simulator, "0").status == SIMULATOR_ACCESS_PAGE_TABLE_HIT);
    assert(simulator_access(simulator, "0").status == SIMULATOR_ACCESS_TLB_HIT);

    assert(simulator_access(simulator, "-1").status == SIMULATOR_ACCESS_INVALID_ADDRESS);
    assert(simulator_access(simulator, "0x00400000").status == SIMULATOR_ACCESS_DIRECTORY_MISSING);

    simulator_reset(simulator);

    SimulatorStats stats = simulator_get_stats(simulator);
    assert(stats.request_count == 0u);
    assert(stats.invalid_address_count == 0u);
    assert(stats.tlb_lookup_count == 0u);
    assert(stats.tlb_hit_count == 0u);
    assert(stats.tlb_miss_count == 0u);
    assert(stats.successful_access_count == 0u);
    assert(stats.unmapped_access_count == 0u);
    assert(simulator_access(simulator, "0").status == SIMULATOR_ACCESS_DIRECTORY_MISSING);

    assert(simulator_map(simulator, 0u, 0x2Bu) == PAGE_TABLE_SUCCESS);
    SimulatorAccessResult result = simulator_access(simulator, "0");
    assert(result.status == SIMULATOR_ACCESS_PAGE_TABLE_HIT);
    assert(result.translation.physical_address == 0x0002B000u);

    simulator_destroy(simulator);
}

/* 浏览映射和缓存之后，下一次替换仍应遵循原来的 LRU 顺序。 */
static void test_read_only_inspection(void) {
    Simulator *simulator = simulator_create(2, TLB_POLICY_LRU, 0u);
    assert(simulator != NULL);

    assert(simulator_map(simulator, 0x1000u, 0xAu) == PAGE_TABLE_SUCCESS);
    assert(simulator_map(simulator, 0x2000u, 0xBu) == PAGE_TABLE_SUCCESS);
    assert(simulator_map(simulator, 0x3000u, 0xCu) == PAGE_TABLE_SUCCESS);
    assert(simulator_access(simulator, "0x1000").status == SIMULATOR_ACCESS_PAGE_TABLE_HIT);
    assert(simulator_access(simulator, "0x2000").status == SIMULATOR_ACCESS_PAGE_TABLE_HIT);

    PageTableTranslation mapping;
    assert(simulator_lookup_mapping(simulator, 0x1003u, &mapping) == PAGE_TABLE_SUCCESS);
    assert(mapping.frame_number == 0xAu);

    TlbEntry entry;
    TlbSnapshot snapshot = simulator_tlb_snapshot(simulator, &entry, 1);
    assert(snapshot.policy == TLB_POLICY_LRU);
    assert(snapshot.capacity == 2u && snapshot.entry_count == 2u);
    assert(entry.virtual_page_number == 1u && entry.frame_number == 0xAu);
    assert(simulator_get_stats(simulator).request_count == 2u);

    SimulatorAccessResult result = simulator_access(simulator, "0x3000");
    assert(result.eviction.occurred);
    assert(result.eviction.virtual_page_number == 1u);

    simulator_destroy(simulator);
}

/* 切换失败可继续旧会话，成功后用原映射从空 TLB 开始。 */
static void test_configure_tlb(void) {
    Simulator *simulator = simulator_create(1, TLB_POLICY_LRU, 1u);
    assert(simulator != NULL);
    assert(simulator_map(simulator, 0x1000u, 0xAu) == PAGE_TABLE_SUCCESS);
    assert(simulator_access(simulator, "0x1000").status == SIMULATOR_ACCESS_PAGE_TABLE_HIT);

    assert(!simulator_configure_tlb(simulator, 0, TLB_POLICY_RANDOM, 7u));
    assert(simulator_get_stats(simulator).request_count == 1u);
    assert(simulator_access(simulator, "0x1000").status == SIMULATOR_ACCESS_TLB_HIT);

    assert(simulator_configure_tlb(simulator, 2, TLB_POLICY_RANDOM, 7u));
    TlbSnapshot snapshot = simulator_tlb_snapshot(simulator, NULL, 0);
    assert(snapshot.capacity == 2u && snapshot.entry_count == 0u);
    assert(snapshot.policy == TLB_POLICY_RANDOM && snapshot.seed == 7u);
    assert(simulator_get_stats(simulator).request_count == 0u);

    SimulatorAccessResult result = simulator_access(simulator, "0x1000");
    assert(result.status == SIMULATOR_ACCESS_PAGE_TABLE_HIT);
    assert(result.translation.frame_number == 0xAu);

    simulator_destroy(simulator);
}

int main(void) {
    test_access_and_eviction();
    test_mapping_invalidation();
    test_stats_and_eat();
    test_reset();
    test_read_only_inspection();
    test_configure_tlb();

    puts("All simulator tests passed.");
    return 0;
}
