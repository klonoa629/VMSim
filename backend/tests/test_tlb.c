/* 测试 TLB 查询、替换和失效行为 */
#include "tlb.h"

#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error "TLB tests require assertions to be enabled."
#endif // NDEBUG

enum { RANDOM_EVICTION_COUNT = 5 };

/* 先确认命中，再检查写回的页框号 */
static void assert_hit(Tlb *tlb, uint32_t virtual_page_number, uint32_t frame_number) {
    uint32_t actual_frame;
    assert(tlb_lookup(tlb, virtual_page_number, &actual_frame));
    assert(actual_frame == frame_number);
}

/*
 * 验证满容量时的 LRU 淘汰顺序
 * 再次命中最早填入的页后，应淘汰另一页
 */
static void test_lru_replacement(void) {
    Tlb *tlb = tlb_create(2, TLB_POLICY_LRU, 0u);
    assert(tlb != NULL);

    uint32_t frame_number;
    TlbEviction eviction;
    assert(!tlb_lookup(tlb, 1u, &frame_number));
    assert(tlb_insert(tlb, 1u, 10u, &eviction) && !eviction.occurred);
    assert(tlb_insert(tlb, 2u, 20u, &eviction) && !eviction.occurred);
    assert_hit(tlb, 1u, 10u);

    assert(tlb_insert(tlb, 3u, 30u, &eviction) && eviction.occurred);
    assert(eviction.virtual_page_number == 2u);
    assert(eviction.frame_number == 20u);
    assert(!tlb_lookup(tlb, 2u, &frame_number));
    assert_hit(tlb, 1u, 10u);
    assert_hit(tlb, 3u, 30u);

    tlb_destroy(tlb);
}

/*
 * 验证更新已有映射和显式失效
 * 失效腾出的槽位应能直接填充新页
 */
static void test_update_and_invalidate(void) {
    Tlb *tlb = tlb_create(2, TLB_POLICY_LRU, 0u);
    assert(tlb != NULL);

    TlbEviction eviction;
    assert(tlb_insert(tlb, 1u, 10u, NULL));
    assert(tlb_insert(tlb, 2u, 20u, NULL));
    assert(tlb_insert(tlb, 1u, 11u, &eviction) && !eviction.occurred);
    assert_hit(tlb, 1u, 11u);
    assert_hit(tlb, 2u, 20u);

    uint32_t frame_number;
    assert(tlb_invalidate(tlb, 1u));
    assert(!tlb_invalidate(tlb, 1u));
    assert(!tlb_lookup(tlb, 1u, &frame_number));
    assert(tlb_insert(tlb, 3u, 30u, &eviction) && !eviction.occurred);
    assert_hit(tlb, 2u, 20u);
    assert_hit(tlb, 3u, 30u);

    tlb_destroy(tlb);
}

/*
 * 验证容量和页号边界
 * 单槽缓存便于直接核对合法上限和页框号 0
 */
static void test_bounds(void) {
    assert(tlb_create(0, TLB_POLICY_LRU, 0u) == NULL);
    assert(tlb_create(257, TLB_POLICY_LRU, 0u) == NULL);

    Tlb *tlb = tlb_create(256, TLB_POLICY_LRU, 0u);
    assert(tlb != NULL);
    tlb_destroy(tlb);

    tlb = tlb_create(1, TLB_POLICY_LRU, 0u);
    assert(tlb != NULL);

    TlbEviction eviction;
    assert(tlb_insert(tlb, 0xFFFFFu, 0xFFFFFu, NULL));
    assert(!tlb_insert(tlb, 0x100000u, 0u, NULL));
    assert(!tlb_insert(tlb, 0u, 0x100000u, NULL));
    assert_hit(tlb, 0xFFFFFu, 0xFFFFFu);
    assert(tlb_insert(tlb, 0u, 0u, &eviction) && eviction.occurred);
    assert(eviction.virtual_page_number == 0xFFFFFu);
    assert_hit(tlb, 0u, 0u);

    tlb_destroy(tlb);
}

/* 重放同一组填充请求，记录每次被淘汰的虚拟页号 */
static void record_random_victims(Tlb *tlb, uint32_t victims[RANDOM_EVICTION_COUNT]) {
    for (uint32_t page = 1u; page <= 3u; ++page) {
        assert(tlb_insert(tlb, page, page + 100u, NULL));
    }

    for (uint32_t i = 0; i < RANDOM_EVICTION_COUNT; ++i) {
        uint32_t page = i + 4u;
        TlbEviction eviction;
        assert(tlb_insert(tlb, page, page + 100u, &eviction) && eviction.occurred);
        victims[i] = eviction.virtual_page_number;
        assert(eviction.frame_number == victims[i] + 100u);

        uint32_t frame_number;
        assert(!tlb_lookup(tlb, victims[i], &frame_number));
        assert_hit(tlb, page, page + 100u);
    }
}

/* 验证重置同时清空条目和恢复随机序列的起点 */
static void test_random_reproducibility(void) {
    Tlb *tlb = tlb_create(3, TLB_POLICY_RANDOM, 1u);
    assert(tlb != NULL);

    uint32_t first[RANDOM_EVICTION_COUNT];
    uint32_t second[RANDOM_EVICTION_COUNT];
    record_random_victims(tlb, first);
    assert(first[0] == 3u);

    tlb_reset(tlb);

    uint32_t frame_number;
    assert(!tlb_lookup(tlb, 8u, &frame_number));
    record_random_victims(tlb, second);

    for (size_t i = 0; i < RANDOM_EVICTION_COUNT; ++i) {
        assert(first[i] == second[i]);
    }

    tlb_destroy(tlb);
}

int main(void) {
    test_lru_replacement();
    test_update_and_invalidate();
    test_bounds();
    test_random_reproducibility();

    puts("All TLB tests passed.");
    return 0;
}