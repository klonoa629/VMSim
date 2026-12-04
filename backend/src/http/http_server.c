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
static int send_json_object(struct mg_connection *connection, cJSON *object, bool encoded) {
    char *body = encoded ? cJSON_PrintUnformatted(object) : NULL;
    cJSON_Delete(object);
    if (body == NULL) {
        return send_json(connection, 500, "{\"status\":\"internal_error\"}", NULL);
    }

    int status = send_json(connection, 200, body, NULL);
    cJSON_free(body);
    return status;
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

/* 统一校验 POST 正文，成功时将 JSON 对象交给处理函数释放 */
static int read_post_object(struct mg_connection *connection, int field_count,
                            cJSON **payload) {
    const struct mg_request_info *request = mg_get_request_info(connection);
    if (strcmp(request->request_method, "POST") != 0) {
        return send_json(connection, 405, "{\"status\":\"method_not_allowed\"}", "POST");
    }

    if (request->content_length > MAX_REQUEST_BODY) {
        return send_json(connection, 413, "{\"status\":\"body_too_large\"}", NULL);
    }

    char body[MAX_REQUEST_BODY + 1];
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

/* 用稳定的状态文本表示访问结果，网页无需依赖 C 枚举值 */
static int send_translation(struct mg_connection *connection,
                            const SimulatorAccessResult *result) {
    const char *status;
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
            return send_json(connection, 400, "{\"status\":\"invalid_address\"}", NULL);
        default:
            return send_json(connection, 500, "{\"status\":\"internal_error\"}", NULL);
    }

    cJSON *response = cJSON_CreateObject();
    bool encoded = response != NULL
        && cJSON_AddStringToObject(response, "status", status) != NULL
        && cJSON_AddNumberToObject(response, "virtual_address", result->virtual_address) != NULL
        && cJSON_AddNumberToObject(response, "virtual_page_number", result->virtual_page_number) != NULL
        && cJSON_AddNumberToObject(response, "directory_index", result->address_parts.directory_index) != NULL
        && cJSON_AddNumberToObject(response, "table_index", result->address_parts.table_index) != NULL
        && cJSON_AddNumberToObject(response, "page_offset", result->address_parts.page_offset) != NULL;

    if (encoded && translated) {
        encoded = cJSON_AddNumberToObject(response, "frame_number", result->translation.frame_number) != NULL
            && cJSON_AddNumberToObject(response, "physical_address", result->translation.physical_address) != NULL;
    }

    return send_json_object(connection, response, encoded);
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

    return send_translation(connection, &result);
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

/* 读取当前统计与模型耗时，避免通过访问接口读取状态时改变计数 */
static int stats_handler(struct mg_connection *connection, void *callback_data) {
    const struct mg_request_info *request = mg_get_request_info(connection);
    if (strcmp(request->request_method, "GET") != 0) {
        return send_json(connection, 405, "{\"status\":\"method_not_allowed\"}", "GET");
    }

    const Simulator *simulator = callback_data;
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

    return send_json_object(connection, response, encoded);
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
    mg_set_request_handler(server, "/api/map$", map_handler, simulator);
    mg_set_request_handler(server, "/api/unmap$", unmap_handler, simulator);
    mg_set_request_handler(server, "/api/reset$", reset_handler, simulator);
    mg_set_request_handler(server, "/api/stats$", stats_handler, simulator);
    puts("VMSim HTTP server listening on http://" HTTP_LISTEN_ADDRESS);
    puts("Press Enter to stop.");

    (void)getchar();

    /* 先等请求处理线程退出，再释放回调使用的模拟器 */
    mg_stop(server);
    (void)mg_exit_library();
    simulator_destroy(simulator);
    return EXIT_SUCCESS;
}
