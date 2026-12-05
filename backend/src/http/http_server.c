/* VMSim 的 HTTP 服务入口，供本地网页联调 */
#include "address.h"
#include "simulator.h"

#include <civetweb.h>
#include <cjson/cJSON.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HTTP_LISTEN_ADDRESS "127.0.0.1:8080"

enum {
    MAX_REQUEST_BODY = 1024,
    MAX_BATCH_ADDRESSES = 64,
    MAX_EXPERIMENT_BODY = 16 * 1024,
    MAX_EXPERIMENT_ADDRESSES = 1024,
    PAGE_OFFSET_BITS = 12,
    TLB_TIME_NS = 10,
    MEMORY_TIME_NS = 100
};

/* 统一发送 JSON 响应，方法错误时可附带 Allow 响应头 */
static int send_json(struct mg_connection *connection, int status,
                     const char *body, const char *allow) {
    size_t body_size = strlen(body);
    char content_length[32];
    (void)snprintf(content_length, sizeof content_length, "%zu", body_size);

    if (mg_response_header_start(connection, status) < 0
        || mg_response_header_add(connection, "Content-Type", "application/json", -1) < 0
        || mg_response_header_add(connection, "Cache-Control", "no-store", -1) < 0
        || mg_response_header_add(connection, "Content-Length", content_length, -1) < 0) {
        return status;
    }

    if (allow != NULL && mg_response_header_add(connection, "Allow", allow, -1) < 0) {
        return status;
    }

    if (mg_response_header_send(connection) == 0) {
        (void)mg_write(connection, body, body_size);
    }

    return status;
}

/* 响应对象由此处统一释放，序列化失败时仍返回 JSON 错误 */
static int send_json_object(struct mg_connection *connection, int status,
                            cJSON *object, bool encoded) {
    char *body = encoded ? cJSON_PrintUnformatted(object) : NULL;
    cJSON_Delete(object);
    if (body == NULL) {
        return send_json(connection, 500, "{\"status\":\"internal_error\"}", NULL);
    }

    int result = send_json(connection, status, body, NULL);
    cJSON_free(body);
    return result;
}

/* 固定响应便于单独检查监听和路由 */
static int health_handler(struct mg_connection *connection, void *callback_data) {
    (void)callback_data;
    const struct mg_request_info *request = mg_get_request_info(connection);

    if (strcmp(request->request_method, "GET") != 0) {
        return send_json(connection, 405, "{\"status\":\"method_not_allowed\"}", "GET");
    }

    return send_json(connection, 200, "{\"status\":\"ok\"}", NULL);
}

/* 一次 mg_read 可能只读到部分正文，循环读满后再解析 */
static bool read_request_body(struct mg_connection *connection, char *body, size_t size) {
    size_t received = 0;
    while (received < size) {
        int count = mg_read(connection, body + received, size - received);
        if (count <= 0) {
            return false;
        }
        received += (size_t)count;
    }

    body[size] = '\0';

    /* 拒绝会截断 C 字符串的空字符及其 JSON 转义形式 */
    return memchr(body, '\0', size) == NULL && strstr(body, "\\u0000") == NULL;
}

/* 统一校验 POST 正文，让实验接口能单独使用更长的输入序列 */
static int read_post_object_with_buffer(struct mg_connection *connection, int field_count,
                                        char *body, size_t capacity, cJSON **payload) {
    const struct mg_request_info *request = mg_get_request_info(connection);
    if (strcmp(request->request_method, "POST") != 0) {
        return send_json(connection, 405, "{\"status\":\"method_not_allowed\"}", "POST");
    }

    if (request->content_length >= (long long)capacity) {
        return send_json(connection, 413, "{\"status\":\"body_too_large\"}", NULL);
    }

    if (request->content_length <= 0
        || !read_request_body(connection, body, (size_t)request->content_length)) {
        return send_json(connection, 400, "{\"status\":\"invalid_request\"}", NULL);
    }

    cJSON *object = cJSON_ParseWithLengthOpts(body, (size_t)request->content_length + 1,
                                              NULL, true);
    if (!cJSON_IsObject(object) || cJSON_GetArraySize(object) != field_count) {
        cJSON_Delete(object);
        return send_json(connection, 400, "{\"status\":\"invalid_request\"}", NULL);
    }

    *payload = object;
    return 0;
}

static int read_post_object(struct mg_connection *connection, int field_count,
                            cJSON **payload) {
    char body[MAX_REQUEST_BODY + 1];
    return read_post_object_with_buffer(connection, field_count, body, sizeof body, payload);
}

/* 单次访问与批量访问共用结果格式，便于页面复用轨迹组件 */
static cJSON *encode_translation(const SimulatorAccessResult *result) {
    const char *status;
    bool has_address = true;
    bool translated = false;

    switch (result->status) {
        case SIMULATOR_ACCESS_TLB_HIT:
            status = "tlb_hit";
            translated = true;
            break;
        case SIMULATOR_ACCESS_PAGE_TABLE_HIT:
            status = "page_table_hit";
            translated = true;
            break;
        case SIMULATOR_ACCESS_DIRECTORY_MISSING:
            status = "directory_missing";
            break;
        case SIMULATOR_ACCESS_ENTRY_MISSING:
            status = "entry_missing";
            break;
        case SIMULATOR_ACCESS_INVALID_ADDRESS:
            status = "invalid_address";
            has_address = false;
            break;
        default:
            status = "internal_error";
            has_address = false;
            break;
    }

    cJSON *response = cJSON_CreateObject();
    bool encoded = response != NULL
        && cJSON_AddStringToObject(response, "status", status) != NULL;

    if (encoded && has_address) {
        encoded = cJSON_AddNumberToObject(response, "virtual_address", result->virtual_address) != NULL
            && cJSON_AddNumberToObject(response, "virtual_page_number", result->virtual_page_number) != NULL
            && cJSON_AddNumberToObject(response, "directory_index", result->address_parts.directory_index) != NULL
            && cJSON_AddNumberToObject(response, "table_index", result->address_parts.table_index) != NULL
            && cJSON_AddNumberToObject(response, "page_offset", result->address_parts.page_offset) != NULL;
    }

    if (encoded && translated) {
        encoded = cJSON_AddNumberToObject(response, "frame_number", result->translation.frame_number) != NULL
            && cJSON_AddNumberToObject(response, "physical_address", result->translation.physical_address) != NULL;
    }

    if (encoded && result->eviction.occurred) {
        cJSON *eviction = cJSON_AddObjectToObject(response, "eviction");
        encoded = eviction != NULL
            && cJSON_AddNumberToObject(eviction, "virtual_page_number",
                                       result->eviction.virtual_page_number) != NULL
            && cJSON_AddNumberToObject(eviction, "frame_number", result->eviction.frame_number) != NULL;
    }

    if (!encoded) {
        cJSON_Delete(response);
        return NULL;
    }

    return response;
}

/*
 * translate_handler 把 JSON 请求转成一次模拟器访问
 * 只在正文格式有效后更新缓存和计数
 */
static int translate_handler(struct mg_connection *connection, void *callback_data) {
    cJSON *payload;
    int status = read_post_object(connection, 1, &payload);
    if (status != 0) {
        return status;
    }

    const char *address = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload, "address"));
    if (address == NULL) {
        cJSON_Delete(payload);
        return send_json(connection, 400, "{\"status\":\"invalid_request\"}", NULL);
    }

    /* address 指向 JSON 对象中的字符串，访问完成后再释放 */
    Simulator *simulator = callback_data;
    SimulatorAccessResult result = simulator_access(simulator, address);
    cJSON_Delete(payload);

    int http_status = 200;
    if (result.status == SIMULATOR_ACCESS_INVALID_ADDRESS) {
        http_status = 400;
    } else if (result.status == SIMULATOR_ACCESS_INVALID_ARGUMENT) {
        http_status = 500;
    }

    cJSON *response = encode_translation(&result);
    return send_json_object(connection, http_status, response, response != NULL);
}

/* 先校验整批结构，再按原顺序执行并保存每次访问的轨迹 */
static int batch_handler(struct mg_connection *connection, void *callback_data) {
    cJSON *payload;
    int status = read_post_object(connection, 1, &payload);
    if (status != 0) {
        return status;
    }

    const cJSON *addresses = cJSON_GetObjectItemCaseSensitive(payload, "addresses");
    int count = cJSON_GetArraySize(addresses);
    if (!cJSON_IsArray(addresses) || count == 0 || count > MAX_BATCH_ADDRESSES) {
        cJSON_Delete(payload);
        return send_json(connection, 400, "{\"status\":\"invalid_batch\"}", NULL);
    }

    const cJSON *item;
    cJSON_ArrayForEach(item, addresses) {
        if (!cJSON_IsString(item)) {
            cJSON_Delete(payload);
            return send_json(connection, 400, "{\"status\":\"invalid_batch\"}", NULL);
        }
    }

    cJSON *response = cJSON_CreateObject();
    cJSON *entries = cJSON_AddArrayToObject(response, "results");
    if (entries == NULL || cJSON_AddStringToObject(response, "status", "ok") == NULL) {
        cJSON_Delete(payload);
        return send_json_object(connection, 500, response, false);
    }

    Simulator *simulator = callback_data;
    SimulatorAccessResult results[MAX_BATCH_ADDRESSES];
    size_t length = 0;
    cJSON_ArrayForEach(item, addresses) {
        results[length++] = simulator_access(simulator, cJSON_GetStringValue(item));
    }
    cJSON_Delete(payload);

    /* 只在执行结束后编码轨迹，查看结果时无需再次访问模拟器 */
    for (size_t i = 0; i < length; ++i) {
        cJSON *entry = encode_translation(&results[i]);
        if (entry == NULL || !cJSON_AddItemToArray(entries, entry)) {
            cJSON_Delete(entry);
            return send_json_object(connection, 500, response, false);
        }
    }

    return send_json_object(connection, 200, response, true);
}

/*
 * map_handler 建立或覆盖一个虚拟页的映射
 * 地址和页框号都走同一套十进制及十六进制解析规则
 */
static int map_handler(struct mg_connection *connection, void *callback_data) {
    cJSON *payload;
    int status = read_post_object(connection, 2, &payload);
    if (status != 0) {
        return status;
    }

    const char *address = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload, "address"));
    const char *frame = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload, "frame_number"));
    if (address == NULL || frame == NULL) {
        cJSON_Delete(payload);
        return send_json(connection, 400, "{\"status\":\"invalid_request\"}", NULL);
    }

    uint32_t virtual_address;
    uint32_t frame_number;
    bool address_valid = address_parse(address, &virtual_address);
    bool frame_valid = address_parse(frame, &frame_number);
    cJSON_Delete(payload);

    if (!address_valid) {
        return send_json(connection, 400, "{\"status\":\"invalid_address\"}", NULL);
    }
    if (!frame_valid) {
        return send_json(connection, 400, "{\"status\":\"invalid_frame\"}", NULL);
    }

    /* 通过模拟器修改映射，由它统一处理页框范围与旧缓存失效 */
    Simulator *simulator = callback_data;
    PageTableStatus map_status = simulator_map(simulator, virtual_address, frame_number);
    if (map_status == PAGE_TABLE_SUCCESS) {
        return send_json(connection, 200, "{\"status\":\"mapped\"}", NULL);
    }
    if (map_status == PAGE_TABLE_INVALID_FRAME) {
        return send_json(connection, 400, "{\"status\":\"invalid_frame\"}", NULL);
    }

    return send_json(connection, 500, "{\"status\":\"internal_error\"}", NULL);
}

/* 映射查询直接读取页表，避免浏览条目时预热 TLB。 */
static int mapping_handler(struct mg_connection *connection, void *callback_data) {
    const struct mg_request_info *request = mg_get_request_info(connection);
    if (strcmp(request->request_method, "GET") != 0) {
        return send_json(connection, 405, "{\"status\":\"method_not_allowed\"}", "GET");
    }

    const char *query = request->query_string;
    if (query == NULL) {
        return send_json(connection, 400, "{\"status\":\"invalid_request\"}", NULL);
    }

    char address[MAX_REQUEST_BODY + 1];
    int length = mg_get_var(query, strlen(query), "address", address, sizeof address);
    if (length < 0 || memchr(address, '\0', (size_t)length) != NULL) {
        return send_json(connection, 400, "{\"status\":\"invalid_request\"}", NULL);
    }

    uint32_t virtual_address;
    if (!address_parse(address, &virtual_address)) {
        return send_json(connection, 400, "{\"status\":\"invalid_address\"}", NULL);
    }

    const Simulator *simulator = callback_data;
    PageTableTranslation translation;
    PageTableStatus found = simulator_lookup_mapping(simulator, virtual_address, &translation);
    const char *status;
    switch (found) {
        case PAGE_TABLE_SUCCESS:
            status = "mapped";
            break;
        case PAGE_TABLE_DIRECTORY_MISSING:
            status = "directory_missing";
            break;
        case PAGE_TABLE_ENTRY_MISSING:
            status = "entry_missing";
            break;
        default:
            return send_json(connection, 500, "{\"status\":\"internal_error\"}", NULL);
    }

    cJSON *response = cJSON_CreateObject();
    bool encoded = response != NULL
        && cJSON_AddStringToObject(response, "status", status) != NULL
        && cJSON_AddNumberToObject(response, "virtual_page_number", virtual_address >> PAGE_OFFSET_BITS) != NULL;
    if (encoded && found == PAGE_TABLE_SUCCESS) {
        encoded = cJSON_AddNumberToObject(response, "frame_number", translation.frame_number) != NULL;
    }

    return send_json_object(connection, 200, response, encoded);
}

/* 通过模拟器删除映射，使同一虚拟页的 TLB 条目同步失效 */
static int unmap_handler(struct mg_connection *connection, void *callback_data) {
    cJSON *payload;
    int status = read_post_object(connection, 1, &payload);
    if (status != 0) {
        return status;
    }

    const char *address = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload, "address"));
    if (address == NULL) {
        cJSON_Delete(payload);
        return send_json(connection, 400, "{\"status\":\"invalid_request\"}", NULL);
    }

    uint32_t virtual_address;
    bool address_valid = address_parse(address, &virtual_address);
    cJSON_Delete(payload);
    if (!address_valid) {
        return send_json(connection, 400, "{\"status\":\"invalid_address\"}", NULL);
    }

    Simulator *simulator = callback_data;
    switch (simulator_unmap(simulator, virtual_address)) {
        case PAGE_TABLE_SUCCESS:
            return send_json(connection, 200, "{\"status\":\"unmapped\"}", NULL);
        case PAGE_TABLE_DIRECTORY_MISSING:
            return send_json(connection, 404, "{\"status\":\"directory_missing\"}", NULL);
        case PAGE_TABLE_ENTRY_MISSING:
            return send_json(connection, 404, "{\"status\":\"entry_missing\"}", NULL);
        default:
            return send_json(connection, 500, "{\"status\":\"internal_error\"}", NULL);
    }
}

/* 重置会清空模拟状态，验证请求正文后再执行 */
static int reset_handler(struct mg_connection *connection, void *callback_data) {
    cJSON *payload;
    int status = read_post_object(connection, 0, &payload);
    if (status != 0) {
        return status;
    }

    cJSON_Delete(payload);
    Simulator *simulator = callback_data;
    simulator_reset(simulator);
    return send_json(connection, 200, "{\"status\":\"reset\"}", NULL);
}

/* 十进制字符串能保留 JavaScript 数字无法精确表示的 64 位计数 */
static bool add_count(cJSON *response, const char *name, uint64_t count) {
    char text[sizeof "18446744073709551615"];
    (void)snprintf(text, sizeof text, "%" PRIu64, count);
    return cJSON_AddStringToObject(response, name, text) != NULL;
}

/* 用 null 表示样本不足，区别于观测到的数值零 */
static bool add_measurement(cJSON *response, const char *name, bool available, double value) {
    return (available ? cJSON_AddNumberToObject(response, name, value)
                      : cJSON_AddNullToObject(response, name)) != NULL;
}

/* 会话与独立实验共用模型和计数格式，避免两处统计口径漂移 */
static int send_stats(struct mg_connection *connection, const Simulator *simulator) {
    SimulatorStats stats = simulator_get_stats(simulator);
    bool has_lookups = stats.tlb_lookup_count != 0;
    double hit_rate = has_lookups ? (double)stats.tlb_hit_count / (double)stats.tlb_lookup_count
                                  : 0.0;
    double eat = 0.0;
    bool has_eat = simulator_estimate_eat(simulator, TLB_TIME_NS, MEMORY_TIME_NS, &eat);

    cJSON *response = cJSON_CreateObject();
    bool encoded = response != NULL
        && cJSON_AddStringToObject(response, "status", "ok") != NULL
        && add_count(response, "request_count", stats.request_count)
        && add_count(response, "invalid_address_count", stats.invalid_address_count)
        && add_count(response, "tlb_lookup_count", stats.tlb_lookup_count)
        && add_count(response, "tlb_hit_count", stats.tlb_hit_count)
        && add_count(response, "tlb_miss_count", stats.tlb_miss_count)
        && add_count(response, "successful_access_count", stats.successful_access_count)
        && add_count(response, "unmapped_access_count", stats.unmapped_access_count)
        && add_measurement(response, "tlb_hit_rate", has_lookups, hit_rate)
        && add_measurement(response, "eat_ns", has_eat, eat)
        && cJSON_AddNumberToObject(response, "tlb_time_ns", TLB_TIME_NS) != NULL
        && cJSON_AddNumberToObject(response, "memory_time_ns", MEMORY_TIME_NS) != NULL;

    return send_json_object(connection, 200, response, encoded);
}

static int stats_handler(struct mg_connection *connection, void *callback_data) {
    const struct mg_request_info *request = mg_get_request_info(connection);
    if (strcmp(request->request_method, "GET") != 0) {
        return send_json(connection, 405, "{\"status\":\"method_not_allowed\"}", "GET");
    }

    return send_stats(connection, callback_data);
}

/* 先检查范围，再转换为整数，避免截断小数或溢出 */
static bool read_uint32(const cJSON *object, const char *name, uint32_t *value) {
    const cJSON *field = cJSON_GetObjectItemCaseSensitive(object, name);
    if (!cJSON_IsNumber(field) || !(field->valuedouble >= 0.0 && field->valuedouble <= UINT32_MAX)) {
        return false;
    }

    uint32_t number = (uint32_t)field->valuedouble;
    if ((double)number != field->valuedouble) {
        return false;
    }

    *value = number;
    return true;
}

static bool read_tlb_config(const cJSON *payload, uint32_t *capacity,
                            TlbPolicy *policy, uint32_t *seed) {
    const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(payload, "policy"));
    if (name == NULL || !read_uint32(payload, "capacity", capacity)
        || *capacity == 0u || *capacity > TLB_MAX_CAPACITY
        || !read_uint32(payload, "seed", seed) || *seed == 0u) {
        return false;
    }

    if (strcmp(name, "lru") == 0) {
        *policy = TLB_POLICY_LRU;
    } else if (strcmp(name, "random") == 0) {
        *policy = TLB_POLICY_RANDOM;
    } else {
        return false;
    }
    return true;
}

/* 网页应用配置后从冷缓存开始，已有页表映射仍可访问 */
static int tlb_config_handler(struct mg_connection *connection, void *callback_data) {
    cJSON *payload;
    int status = read_post_object(connection, 3, &payload);
    if (status != 0) {
        return status;
    }

    uint32_t capacity;
    TlbPolicy policy;
    uint32_t seed;
    bool valid = read_tlb_config(payload, &capacity, &policy, &seed);
    cJSON_Delete(payload);
    if (!valid) {
        return send_json(connection, 400, "{\"status\":\"invalid_tlb_config\"}", NULL);
    }
    if (!simulator_configure_tlb(callback_data, capacity, policy, seed)) {
        return send_json(connection, 500, "{\"status\":\"internal_error\"}", NULL);
    }

    return send_json(connection, 200, "{\"status\":\"configured\"}", NULL);
}

/*
 * experiment_handler 每轮新建模拟器，防止手动会话和实验相互预热
 * 测量前把输入中的虚拟页全部映射到同编号的物理页框
 */
static int experiment_handler(struct mg_connection *connection, void *callback_data) {
    (void)callback_data;
    char body[MAX_EXPERIMENT_BODY + 1];
    cJSON *payload;
    int status = read_post_object_with_buffer(connection, 4, body, sizeof body, &payload);
    if (status != 0) {
        return status;
    }

    uint32_t capacity;
    TlbPolicy policy;
    uint32_t seed;
    if (!read_tlb_config(payload, &capacity, &policy, &seed)) {
        cJSON_Delete(payload);
        return send_json(connection, 400, "{\"status\":\"invalid_tlb_config\"}", NULL);
    }

    const cJSON *addresses = cJSON_GetObjectItemCaseSensitive(payload, "addresses");
    int count = cJSON_GetArraySize(addresses);
    if (!cJSON_IsArray(addresses) || count < 1 || count > MAX_EXPERIMENT_ADDRESSES) {
        cJSON_Delete(payload);
        return send_json(connection, 400, "{\"status\":\"invalid_experiment\"}", NULL);
    }

    Simulator *simulator = simulator_create(capacity, policy, seed);
    if (simulator == NULL) {
        cJSON_Delete(payload);
        return send_json(connection, 500, "{\"status\":\"internal_error\"}", NULL);
    }

    const cJSON *item;
    cJSON_ArrayForEach(item, addresses) {
        uint32_t address;
        if (!address_parse(cJSON_GetStringValue(item), &address)) {
            status = send_json(connection, 400, "{\"status\":\"invalid_address\"}", NULL);
            break;
        }
        if (simulator_map(simulator, address, address >> PAGE_OFFSET_BITS) != PAGE_TABLE_SUCCESS) {
            status = send_json(connection, 500, "{\"status\":\"internal_error\"}", NULL);
            break;
        }
    }

    if (status == 0) {
        cJSON_ArrayForEach(item, addresses) {
            (void)simulator_access(simulator, cJSON_GetStringValue(item));
        }
        status = send_stats(connection, simulator);
    }
    simulator_destroy(simulator);
    cJSON_Delete(payload);
    return status;
}

/* 读取缓存副本，让页面能显示顺序而不触发一次命中。 */
static int tlb_handler(struct mg_connection *connection, void *callback_data) {
    const struct mg_request_info *request = mg_get_request_info(connection);
    if (strcmp(request->request_method, "GET") != 0) {
        return send_json(connection, 405, "{\"status\":\"method_not_allowed\"}", "GET");
    }

    const Simulator *simulator = callback_data;
    TlbEntry entries[TLB_MAX_CAPACITY];
    TlbSnapshot snapshot = simulator_tlb_snapshot(simulator, entries, TLB_MAX_CAPACITY);
    const char *policy = snapshot.policy == TLB_POLICY_LRU ? "lru" : "random";

    cJSON *response = cJSON_CreateObject();
    bool encoded = response != NULL
        && cJSON_AddStringToObject(response, "status", "ok") != NULL
        && cJSON_AddStringToObject(response, "policy", policy) != NULL
        && cJSON_AddNumberToObject(response, "capacity", (double)snapshot.capacity) != NULL
        && cJSON_AddNumberToObject(response, "seed", snapshot.seed) != NULL;
    cJSON *items = encoded ? cJSON_AddArrayToObject(response, "entries") : NULL;
    if (items == NULL) {
        return send_json_object(connection, 500, response, false);
    }

    for (size_t i = 0; i < snapshot.entry_count; ++i) {
        cJSON *entry = cJSON_CreateObject();
        bool added = entry != NULL
            && cJSON_AddNumberToObject(entry, "virtual_page_number", entries[i].virtual_page_number) != NULL
            && cJSON_AddNumberToObject(entry, "frame_number", entries[i].frame_number) != NULL
            && cJSON_AddItemToArray(items, entry);
        if (!added) {
            cJSON_Delete(entry);
            return send_json_object(connection, 500, response, false);
        }
    }

    return send_json_object(connection, 200, response, true);
}

int main(void) {
    Simulator *simulator = simulator_create(4, TLB_POLICY_LRU, 1u);
    if (simulator == NULL) {
        fputs("Failed to create simulator.\n", stderr);
        return EXIT_FAILURE;
    }

    const char *options[] = {
        "listening_ports", HTTP_LISTEN_ADDRESS,
        /* 同一个模拟器会被多次请求使用，先串行处理状态更新 */
        "num_threads", "1",
        NULL,
    };

    (void)mg_init_library(0);
    struct mg_context *server = mg_start(NULL, NULL, options);
    if (server == NULL) {
        fputs("Failed to start HTTP server on " HTTP_LISTEN_ADDRESS ".\n", stderr);
        (void)mg_exit_library();
        simulator_destroy(simulator);
        return EXIT_FAILURE;
    }

    mg_set_request_handler(server, "/api/health$", health_handler, NULL);
    mg_set_request_handler(server, "/api/translate$", translate_handler, simulator);
    mg_set_request_handler(server, "/api/batch$", batch_handler, simulator);
    mg_set_request_handler(server, "/api/map$", map_handler, simulator);
    mg_set_request_handler(server, "/api/mapping$", mapping_handler, simulator);
    mg_set_request_handler(server, "/api/unmap$", unmap_handler, simulator);
    mg_set_request_handler(server, "/api/reset$", reset_handler, simulator);
    mg_set_request_handler(server, "/api/stats$", stats_handler, simulator);
    mg_set_request_handler(server, "/api/tlb$", tlb_handler, simulator);
    mg_set_request_handler(server, "/api/tlb/config$", tlb_config_handler, simulator);
    mg_set_request_handler(server, "/api/experiment$", experiment_handler, NULL);
    puts("VMSim HTTP server listening on http://" HTTP_LISTEN_ADDRESS);
    puts("Press Enter to stop.");

    (void)getchar();

    /* 先等请求处理线程退出，再释放回调使用的模拟器 */
    mg_stop(server);
    (void)mg_exit_library();
    simulator_destroy(simulator);
    return EXIT_SUCCESS;
}
