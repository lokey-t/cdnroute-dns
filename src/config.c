#include "optimizer.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SAMPLE_PATH "/depot/228983/chunk/664e2e318c697aa4f47e4bf517c0b9d682fb43d8"

static const struct { const char *name; size_t offset; int min, max, value; } numbers[] = {
#define INT(field, min, max, value) {#field, offsetof(Config, field), min, max, value}
    INT(workers, 1, 8, 8), INT(candidates, 1, MAX_NODES, 64),
    INT(tcp_ms, 250, 10000, 3000), INT(http_ms, 500, 30000, 10000),
    INT(interval_s, 60, 86400, 1800), INT(cooldown_s, 0, 3600, 300),
    INT(sample_bytes, SAMPLE_MIN, 1048576, 524288),
    INT(budget_bytes, 131072, 268435456, 67108864),
    INT(web_port, 1024, 65535, 8765), INT(health_s, 30, 300, 60)
#undef INT
};

static const struct { const char *name; size_t offset; bool value; } flags[] = {
#define BOOL(field, value) {#field, offsetof(Config, field), value}
    BOOL(automatic, true), BOOL(ipv6, false), BOOL(notifications, false), BOOL(overlay, true),
    BOOL(steam, true), BOOL(github, true), BOOL(playden, true), BOOL(steam_doh, true)
#undef BOOL
};

bool valid_sample_path(const char *path)
{
    if (strncmp(path, "/depot/", 7)) return false;
    const char *p = path + 7;
    while (*p >= '0' && *p <= '9') ++p;
    if (p == path + 7 || p - path > 17 || strncmp(p, "/chunk/", 7)) return false;
    p += 7;
    if (strlen(p) != 40) return false;
    for (; *p; ++p) if (!strchr("0123456789abcdef", *p)) return false;
    return true;
}

void config_defaults(Config *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    for (size_t i = 0; i < sizeof(numbers) / sizeof(*numbers); ++i)
        *(int *)((char *)cfg + numbers[i].offset) = numbers[i].value;
    for (size_t i = 0; i < sizeof(flags) / sizeof(*flags); ++i)
        *(bool *)((char *)cfg + flags[i].offset) = flags[i].value;
    strcpy(cfg->web_bind, "0.0.0.0");
    strcpy(cfg->dns[0], "1.1.1.1");
    strcpy(cfg->dns[1], "8.8.8.8");
    cfg->dns_count = 2;
    /* Steam client App 7: Taiwan, Hong Kong, Tokyo, Seoul, Singapore, Bangkok. */
    const int cells[] = {9, 33, 32, 8, 35, 34, 0};
    memcpy(cfg->cells, cells, sizeof(cells));
    cfg->cell_count = (int)(sizeof(cells) / sizeof(*cells));
    strcpy(cfg->path, SAMPLE_PATH);
}

static bool get_text(const cJSON *obj, const char *key, char *dst, size_t cap)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!item) return true;
    if (!cJSON_IsString(item) || strlen(item->valuestring) >= cap) return false;
    strcpy(dst, item->valuestring);
    return true;
}

static bool config_parse(const cJSON *obj, Config *cfg)
{
    if (!cJSON_IsObject(obj)) return false;
    for (size_t i = 0; i < sizeof(numbers) / sizeof(*numbers); ++i) {
        const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, numbers[i].name);
        if (!item) continue;
        if (!cJSON_IsNumber(item) || item->valuedouble != item->valueint ||
            item->valueint < numbers[i].min || item->valueint > numbers[i].max) return false;
        *(int *)((char *)cfg + numbers[i].offset) = item->valueint;
    }
    for (size_t i = 0; i < sizeof(flags) / sizeof(*flags); ++i) {
        const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, flags[i].name);
        if (!item) continue;
        if (!cJSON_IsBool(item)) return false;
        *(bool *)((char *)cfg + flags[i].offset) = cJSON_IsTrue(item);
    }
    if (!cfg->steam && !cfg->github && !cJSON_GetObjectItemCaseSensitive(obj, "playden"))
        cfg->playden = false;
    if ((!cfg->steam || !cfg->overlay) && !cJSON_GetObjectItemCaseSensitive(obj, "steam_doh"))
        cfg->steam_doh = false;
    unsigned char raw[16];
    if (!get_text(obj, "web_bind", cfg->web_bind, sizeof(cfg->web_bind)) ||
        inet_pton(AF_INET, cfg->web_bind, raw) != 1 ||
        !get_text(obj, "sample_path", cfg->path, sizeof(cfg->path)) || !valid_sample_path(cfg->path) ||
        !get_text(obj, "ca_file", cfg->ca, sizeof(cfg->ca))) return false;
#ifdef OPT_PS5
    /* The older build generated this path before the CA bundle was embedded. */
    if (!strcmp(cfg->ca, "/data/steam-cdn-optimizer/cacert.pem")) cfg->ca[0] = 0;
    if (cfg->ca[0] && cfg->ca[0] != '/') return false;
#endif
    const cJSON *dns = cJSON_GetObjectItemCaseSensitive(obj, "upstream_dns");
    if (dns) {
        int count = cJSON_GetArraySize(dns);
        if (!cJSON_IsArray(dns) || count < 1 || count > MAX_RESOLVERS) return false;
        cfg->dns_count = 0;
        const cJSON *item;
        cJSON_ArrayForEach(item, dns) {
            if (!cJSON_IsString(item) ||
                (inet_pton(AF_INET, item->valuestring, raw) != 1 &&
                 inet_pton(AF_INET6, item->valuestring, raw) != 1)) return false;
            strcpy(cfg->dns[cfg->dns_count++], item->valuestring);
        }
    }
    const cJSON *cells = cJSON_GetObjectItemCaseSensitive(obj, "cell_ids");
    if (cells) {
        int count = cJSON_GetArraySize(cells);
        if (!cJSON_IsArray(cells) || count < 1 || count > 8) return false;
        cfg->cell_count = 0;
        const cJSON *item;
        cJSON_ArrayForEach(item, cells) {
            if (!cJSON_IsNumber(item) || item->valueint < 0 ||
                item->valuedouble != item->valueint) return false;
            cfg->cells[cfg->cell_count++] = item->valueint;
        }
    }
    return cfg->http_ms >= cfg->tcp_ms && cfg->budget_bytes >= cfg->sample_bytes * TRIALS + SAMPLE_MIN;
}

int config_save(App *app, const Config *cfg, bool backup)
{
    char path[600], copy[600];
    state_path(app, "config.json", path, sizeof(path));
    if (backup) {
        size_t length;
        char *previous = read_file(path, 32768, &length);
        state_path(app, "backup/config.previous.json", copy, sizeof(copy));
        int rc = previous ? atomic_write(copy, previous, length) : -1;
        free(previous);
        if (rc) return -1;
    }
    cJSON *obj = cJSON_CreateObject();
    if (!obj) return -1;
    for (size_t i = 0; i < sizeof(numbers) / sizeof(*numbers); ++i)
        cJSON_AddNumberToObject(obj, numbers[i].name, *(const int *)((const char *)cfg + numbers[i].offset));
    for (size_t i = 0; i < sizeof(flags) / sizeof(*flags); ++i)
        cJSON_AddBoolToObject(obj, flags[i].name, *(const bool *)((const char *)cfg + flags[i].offset));
    cJSON_AddStringToObject(obj, "web_bind", cfg->web_bind);
    cJSON_AddStringToObject(obj, "sample_path", cfg->path);
    cJSON_AddStringToObject(obj, "ca_file", cfg->ca);
    cJSON *dns = cJSON_AddArrayToObject(obj, "upstream_dns");
    cJSON *cells = cJSON_AddArrayToObject(obj, "cell_ids");
    for (int i = 0; i < cfg->dns_count; ++i) cJSON_AddItemToArray(dns, cJSON_CreateString(cfg->dns[i]));
    for (int i = 0; i < cfg->cell_count; ++i) cJSON_AddItemToArray(cells, cJSON_CreateNumber(cfg->cells[i]));
    int rc = json_write(app, "config.json", obj);
    cJSON_Delete(obj);
    return rc;
}

int config_load(App *app)
{
    Config parsed;
    config_defaults(&parsed);
    char path[600], backup[600];
    state_path(app, "config.json", path, sizeof(path));
    struct stat st;
    if (lstat(path, &st) == -1) {
        if (errno != ENOENT || config_save(app, &parsed, false)) return -1;
    } else {
        cJSON *obj = json_read(path, 32768);
        bool valid = config_parse(obj, &parsed);
        cJSON_Delete(obj);
        if (!valid) {
            size_t length;
            char *bad = read_file(path, 32768, &length);
            state_path(app, "backup/config.invalid.json", backup, sizeof(backup));
            int rc = bad ? atomic_write(backup, bad, length) : -1;
            free(bad);
            if (rc) return -1;
            config_defaults(&parsed);
            log_event(app, "Invalid config archived. Safe defaults generated with overlay disabled.");
            parsed.overlay = false;
            parsed.steam_doh = false;
            if (config_save(app, &parsed, false)) return -1;
        }
    }
    app->config = parsed;
    return 0;
}
