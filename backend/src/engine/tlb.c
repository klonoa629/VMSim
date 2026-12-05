/* TLB 实现 */
#include "tlb.h"

#include <stdlib.h>
#include <string.h>

/* TLB 常量 */
enum {
    TLB_MAX_PAGE_NUMBER = UINT32_MAX >> 12 // 32 位地址去掉页内偏移后剩余 20 位
};

/* TLB 缓存 */
struct Tlb {
    TlbEntry *entries;     // 有效条目连续存放在数组的前 entry_count 项
    size_t capacity;       // 创建时分配的槽位总数
    size_t entry_count;    // 当前有效条数，也是有空位时的下一个插入下标
    TlbPolicy policy;      // 容量用满后采用的替换策略
    uint32_t initial_seed; // 重置时用于复现同一条随机序列
    uint32_t random_state; // 每次随机选择淘汰项时推进
};

/* 查找失败时返回有效区末尾，有空位时可直接用作插入下标 */
static size_t find_entry(const Tlb *tlb, uint32_t virtual_page_number) {
    for (size_t i = 0; i < tlb->entry_count; ++i) {
        if (tlb->entries[i].virtual_page_number == virtual_page_number) {
            return i;
        }
    }

    return tlb->entry_count;
}

/* 将后续条目前移，保持有效区连续和条目之间的相对顺序 */
static void remove_entry(Tlb *tlb, size_t index) {
    size_t following = tlb->entry_count - index - 1;
    if (following > 0) {
        /* 源和目标区域在同一个数组中，前移时可能重叠 */
        memmove(&tlb->entries[index], &tlb->entries[index + 1],
                following * sizeof(TlbEntry));
    }

    --tlb->entry_count;
}

/* 将最近使用的条目移到末尾，使 LRU 可直接淘汰首项 */
static void touch_entry(Tlb *tlb, size_t index) {
    if (tlb->policy != TLB_POLICY_LRU || index + 1 == tlb->entry_count) {
        return;
    }

    TlbEntry entry = tlb->entries[index];
    remove_entry(tlb, index);
    tlb->entries[tlb->entry_count] = entry;
    ++tlb->entry_count;
}

/*
 * 缓存已满时用 xorshift32 选择淘汰下标
 * 跳过末尾不足一组的随机值，使各下标有同样多的候选值
 */
static size_t random_index(Tlb *tlb) {
    uint32_t bound = (uint32_t)tlb->entry_count;
    uint32_t limit = UINT32_MAX - UINT32_MAX % bound;
    uint32_t sample;

    do {
        uint32_t state = tlb->random_state;
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        tlb->random_state = state;

        /* xorshift32 的输出范围为 1 到 UINT32_MAX，减一后从 0 开始取样 */
        sample = state - 1u;
    } while (sample >= limit);

    return (size_t)(sample % bound);
}

/*
 * tlb_create 创建 TLB 并分配条目数组
 * 一次性分配全部槽位，供后续查找和填充复用
 */
Tlb *tlb_create(size_t capacity, TlbPolicy policy, uint32_t seed) {
    if (capacity == 0 || capacity > TLB_MAX_CAPACITY
        || (policy != TLB_POLICY_LRU && policy != TLB_POLICY_RANDOM)) {
        return NULL;
    }

    Tlb *tlb = malloc(sizeof(Tlb));
    if (tlb == NULL) {
        return NULL;
    }

    TlbEntry *entries = malloc(capacity * sizeof(TlbEntry));
    if (entries == NULL) {
        free(tlb);
        return NULL;
    }

    *tlb = (Tlb){
        .entries = entries,
        .capacity = capacity,
        .policy = policy,
        /* xorshift32 的零状态会一直停在零，种子为 0 时从 1 开始 */
        .initial_seed = seed == 0u ? 1u : seed,
    };
    tlb_reset(tlb);
    return tlb;
}

/*
 * tlb_reset 重置 TLB
 * 将有效条数归零，并恢复随机序列起点，便于复现实验
 */
void tlb_reset(Tlb *tlb) {
    if (tlb == NULL) {
        return;
    }

    tlb->entry_count = 0;
    tlb->random_state = tlb->initial_seed;
}

/*
 * tlb_destroy 销毁 TLB
 * 先释放 TLB 持有的条目数组，再释放 TLB 对象
 */
void tlb_destroy(Tlb *tlb) {
    if (tlb == NULL) {
        return;
    }

    free(tlb->entries);
    free(tlb);
}

/*
 * tlb_lookup 查询虚拟页对应的物理页框
 * 命中也算一次使用，因此需要刷新条目在 LRU 中的顺序
 */
bool tlb_lookup(Tlb *tlb, uint32_t virtual_page_number, uint32_t *frame_number) {
    if (tlb == NULL || frame_number == NULL) {
        return false;
    }

    size_t index = find_entry(tlb, virtual_page_number);
    if (index == tlb->entry_count) {
        return false;
    }

    *frame_number = tlb->entries[index].frame_number;
    touch_entry(tlb, index);
    return true;
}

/*
 * tlb_insert 填充或更新虚拟页到物理页框的映射
 * 已缓存的虚拟页直接更新，避免同一个页占用两个槽位
 * 发生淘汰时先保存旧映射，供转换轨迹使用
 */
bool tlb_insert(Tlb *tlb, uint32_t virtual_page_number, uint32_t frame_number,
                TlbEviction *eviction) {
    if (tlb == NULL || virtual_page_number > TLB_MAX_PAGE_NUMBER
        || frame_number > TLB_MAX_PAGE_NUMBER) {
        return false;
    }

    if (eviction != NULL) {
        *eviction = (TlbEviction){0};
    }

    size_t index = find_entry(tlb, virtual_page_number);

    /* 下标等于有效条数表示该页尚未缓存，新页才会占用空槽或触发淘汰 */
    if (index == tlb->entry_count) {
        if (tlb->entry_count < tlb->capacity) {
            ++tlb->entry_count;
        } else {
            index = tlb->policy == TLB_POLICY_LRU ? 0 : random_index(tlb);
            if (eviction != NULL) {
                *eviction = (TlbEviction){
                    .occurred = true,
                    .virtual_page_number = tlb->entries[index].virtual_page_number,
                    .frame_number = tlb->entries[index].frame_number,
                };
            }
        }
    }

    tlb->entries[index] = (TlbEntry){
        .virtual_page_number = virtual_page_number,
        .frame_number = frame_number,
    };
    touch_entry(tlb, index);
    return true;
}

/*
 * tlb_invalidate 移除指定虚拟页的缓存
 * 页表映射变化后移除旧缓存，让下次访问重新查表
 */
bool tlb_invalidate(Tlb *tlb, uint32_t virtual_page_number) {
    if (tlb == NULL) {
        return false;
    }

    size_t index = find_entry(tlb, virtual_page_number);
    if (index == tlb->entry_count) {
        return false;
    }

    remove_entry(tlb, index);
    return true;
}

TlbSnapshot tlb_snapshot(const Tlb *tlb, TlbEntry *entries, size_t capacity) {
    if (tlb == NULL) {
        return (TlbSnapshot){0};
    }

    /* 调用者可以用较短的数组读取快照，避免越过输出缓冲区。 */
    size_t count = tlb->entry_count < capacity ? tlb->entry_count : capacity;
    if (entries != NULL && count > 0) {
        memcpy(entries, tlb->entries, count * sizeof *entries);
    }

    return (TlbSnapshot){
        .capacity = tlb->capacity,
        .entry_count = tlb->entry_count,
        .policy = tlb->policy,
        .seed = tlb->initial_seed,
    };
}
