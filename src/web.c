#include "optimizer.h"
#include "web_assets.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#define REQUEST_CAP 8192
#define BODY_CAP 1024

static bool ready(int fd, short events, int64_t deadline)
{
    struct pollfd p = { .fd = fd, .events = events };
    for (;;) {
        int64_t left = deadline - monotonic_ms();
        if (left <= 0) return false;
        int rc = poll(&p, 1, (int)left);
        if (rc < 0 && errno == EINTR) continue;
        return rc > 0 && (p.revents & events);
    }
}

static void send_all(int fd, const char *data, size_t size, int64_t deadline)
{
    while (size && ready(fd, POLLOUT, deadline)) {
        ssize_t n = send(fd, data, size, 0);
        if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
        if (n <= 0) break;
        size -= (size_t)n;
        data += n;
    }
}

static void respond(int fd, const char *status, const char *type, const char *body, size_t n)
{
    char header[700];
    int count = snprintf(header, sizeof(header),
        "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Connection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
        "X-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
        "Content-Security-Policy: default-src 'none'; connect-src 'self'; script-src 'self'; "
        "style-src 'self'; base-uri 'none'; frame-ancestors 'none'; form-action 'none'\r\n\r\n",
        status, type, n);
    int64_t limit = monotonic_ms() + 1500;
    send_all(fd, header, (size_t)count, limit);
    send_all(fd, body, n, limit);
}

static void answer(int fd, const char *status, const char *message)
{
    respond(fd, status, "text/plain; charset=utf-8", message, strlen(message));
}

static void status_json(int fd, App *app)
{
    cJSON *obj = cJSON_CreateObject(), *nodes = cJSON_AddArrayToObject(obj, "nodes");
    cJSON *active = cJSON_AddArrayToObject(obj, "active");
    pthread_mutex_lock(&app->mutex);
    cJSON_AddStringToObject(obj, "phase", app->phase);
    cJSON_AddBoolToObject(obj, "automatic", app->config.automatic);
    cJSON_AddBoolToObject(obj, "paused", app->paused);
    cJSON_AddBoolToObject(obj, "overlay", app->config.overlay);
    cJSON_AddBoolToObject(obj, "steam", app->config.steam);
    cJSON_AddBoolToObject(obj, "steam_doh", app->config.steam_doh);
    cJSON_AddBoolToObject(obj, "github", app->config.github);
    cJSON_AddBoolToObject(obj, "playden", app->config.playden);
    cJSON_AddBoolToObject(obj, "publish_error", app->publish_error);
    cJSON_AddBoolToObject(obj, "network_busy", app->network_busy);
    cJSON_AddBoolToObject(obj, "traffic_known", app->traffic_known);
    cJSON_AddNumberToObject(obj, "interval_s", app->config.interval_s);
    for (int i = 0; i < app->node_count; ++i) cJSON_AddItemToArray(nodes, node_json(&app->nodes[i]));
    int64_t now = unix_s();
    for (int i = 0; i < app->group_count; ++i) {
        const Group *g = &app->groups[i];
        if (!g->unavailable && g->expires > now && g->count && cdn_enabled(&app->config, g->host)) {
            cJSON *item = node_json(&g->nodes[g->selected]);
            cJSON_AddBoolToObject(item, "manual", g->manual);
            cJSON_AddItemToArray(active, item);
        }
    }
    pthread_mutex_unlock(&app->mutex);
    char *result = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (result) {
        respond(fd, "200 OK", "application/json", result, strlen(result));
        cJSON_free(result);
    } else answer(fd, "500 Internal Server Error", "Could not encode status");
}

static int change_config(App *app, const cJSON *request, bool restore)
{
    Config cfg = app->config;
    const cJSON *automatic = cJSON_GetObjectItemCaseSensitive(request, "automatic");
    const cJSON *overlay = cJSON_GetObjectItemCaseSensitive(request, "overlay");
    const cJSON *interval = cJSON_GetObjectItemCaseSensitive(request, "interval_s");
    const cJSON *steam = cJSON_GetObjectItemCaseSensitive(request, "steam");
    const cJSON *steam_doh = cJSON_GetObjectItemCaseSensitive(request, "steam_doh");
    const cJSON *github = cJSON_GetObjectItemCaseSensitive(request, "github");
    const cJSON *playden = cJSON_GetObjectItemCaseSensitive(request, "playden");
    if (steam) {
        if (!cJSON_IsBool(steam)) return 1;
        cfg.steam = cJSON_IsTrue(steam);
    }
    if (steam_doh) {
        if (!cJSON_IsBool(steam_doh)) return 1;
        cfg.steam_doh = cJSON_IsTrue(steam_doh);
    }
    if (github) {
        if (!cJSON_IsBool(github)) return 1;
        cfg.github = cJSON_IsTrue(github);
    }
    if (playden) {
        if (!cJSON_IsBool(playden)) return 1;
        cfg.playden = cJSON_IsTrue(playden);
    }
    if (restore) cfg.overlay = cfg.steam_doh = false;
    if (automatic) {
        if (!cJSON_IsBool(automatic)) return 1;
        cfg.automatic = cJSON_IsTrue(automatic);
    }
    if (overlay && !restore) {
        if (!cJSON_IsBool(overlay)) return 1;
        cfg.overlay = cJSON_IsTrue(overlay);
    }
    if (interval) {
        if (!cJSON_IsNumber(interval) || interval->valueint != interval->valuedouble ||
            interval->valueint < 60 || interval->valueint > 86400) return 1;
        cfg.interval_s = interval->valueint;
    }
    if (config_save(app, &cfg, true)) return -1;
    if (cfg.interval_s != app->config.interval_s || (cfg.automatic && !app->config.automatic))
        app->next_scan = monotonic_ms() + (int64_t)cfg.interval_s * 1000;
    bool providers_changed = cfg.steam != app->config.steam || cfg.steam_doh != app->config.steam_doh ||
                             cfg.github != app->config.github ||
                             cfg.playden != app->config.playden;
    app->config = cfg;
    atomic_store(&app->steam_doh_enabled, cfg.steam_doh);
    if (providers_changed) {
        app->requested = true;
        atomic_store(&app->cancel, true);
    }
    if (!cfg.overlay) atomic_store(&app->cancel, true);
    app->publish_error = overlay_publish(app) != 0;
    return app->publish_error ? -1 : 0;
}

static int select_node(App *app, const cJSON *request)
{
    const cJSON *host = cJSON_GetObjectItemCaseSensitive(request, "host");
    const cJSON *ip = cJSON_GetObjectItemCaseSensitive(request, "ip");
    if (!cJSON_IsString(host) || !cJSON_IsString(ip) || !app->config.overlay) return 1;
    for (int i = 0; i < app->group_count; ++i) {
        Group *g = &app->groups[i];
        if (g->expires <= unix_s() || g->unavailable || !cdn_enabled(&app->config, g->host) ||
            strcmp(g->host, host->valuestring)) continue;
        for (int j = 0; j < g->count; ++j) {
            if (strcmp(g->nodes[j].ip, ip->valuestring)) continue;
            Group old = *g;
            g->selected = j;
            g->manual = true;
            g->switched = monotonic_ms() / 1000;
            g->slow_count = 0;
            g->health_rate = 0;
            ++g->revision;
            if (overlay_publish(app)) {
                *g = old;
                app->publish_error = true;
                return -1;
            }
            app->publish_error = false;
            persist_results(app);
            return 0;
        }
    }
    return 1;
}

static void command(int fd, App *app, const char *path, const char *data, size_t length)
{
    if (memchr(data, 0, length)) { answer(fd, "400 Bad Request", "Invalid JSON"); return; }
    cJSON *request = cJSON_ParseWithLengthOpts(data, length + 1, NULL, 1);
    if (!cJSON_IsObject(request)) {
        cJSON_Delete(request);
        answer(fd, "400 Bad Request", "JSON object required");
        return;
    }
    int rc = 0;
    pthread_mutex_lock(&app->mutex);
    if (!strcmp(path, "/api/start")) {
        app->paused = false;
        app->requested = true;
    } else if (!strcmp(path, "/api/stop")) {
        app->paused = true;
        app->requested = false;
        atomic_store(&app->cancel, true);
    } else if (!strcmp(path, "/api/shutdown")) {
        atomic_store(&app->stopping, true);
        atomic_store(&app->cancel, true);
    } else if (!strcmp(path, "/api/config")) {
        rc = change_config(app, request, false);
    } else if (!strcmp(path, "/api/restore")) {
        rc = change_config(app, NULL, true);
    } else if (!strcmp(path, "/api/select")) {
        rc = select_node(app, request);
    } else rc = 2;
    pthread_mutex_unlock(&app->mutex);
    cJSON_Delete(request);
    if (!rc) log_event(app, "Management action %s", path);
    if (rc < 0) answer(fd, "500 Internal Server Error", "Could not persist the change");
    else if (rc == 1) answer(fd, "400 Bad Request", "Invalid settings or node is unavailable");
    else if (rc == 2) answer(fd, "404 Not Found", "Unknown action");
    else respond(fd, "200 OK", "application/json", "{}", 2);
}

static bool token_ok(const char *header, const char *token)
{
    if (!header || strlen(header) != 71 || memcmp(header, "Bearer ", 7)) return false;
    unsigned difference = 0;
    for (size_t i = 0; i < 64; ++i)
        difference |= (unsigned char)header[i + 7] ^ (unsigned char)token[i];
    return difference == 0;
}

static void serve(int fd, App *app)
{
    char req[REQUEST_CAP + 1];
    size_t used = 0, content = 0;
    int64_t limit = monotonic_ms() + 2000;
    char *end = NULL;
    while (used < REQUEST_CAP && ready(fd, POLLIN, limit)) {
        ssize_t n = recv(fd, req + used, REQUEST_CAP - used, 0);
        if (n <= 0) return;
        if (memchr(req + used, 0, (size_t)n)) goto invalid;
        used += (size_t)n;
        req[used] = 0;
        end = strstr(req, "\r\n\r\n");
        if (end) break;
    }
    if (!end) goto invalid;
    char *body = end + 4;
    size_t header_len = (size_t)(body - req);
    char *first = strstr(req, "\r\n");
    if (!first || first > end) goto invalid;
    *first = 0;
    char method[8], path[100], version[16], extra;
    if (sscanf(req, "%7s %99s %15s %c", method, path, version, &extra) != 3 ||
        (strcmp(version, "HTTP/1.1") && strcmp(version, "HTTP/1.0")) || path[0] != '/') goto invalid;
    bool get = !strcmp(method, "GET"), post = !strcmp(method, "POST");
    const char *auth = NULL, *origin = NULL, *host = NULL;
    bool has_length = false, json = false;
    for (char *line = first + 2; line < end; ) {
        char *next = strstr(line, "\r\n"), *value = strchr(line, ':');
        if (!next || !value || value >= next || *line == '\t' || *line == ' ') goto invalid;
        *next = 0;
        *value++ = 0;
        while (*value == ' ' || *value == '\t') ++value;
        if (!strcasecmp(line, "Authorization")) {
            if (auth) goto invalid;
            auth = value;
        } else if (!strcasecmp(line, "Host")) {
            if (host || !*value || strpbrk(value, " /\\\t@?#,")) goto invalid;
            host = value;
        } else if (!strcasecmp(line, "Origin")) {
            if (origin) goto invalid;
            origin = value;
        } else if (!strcasecmp(line, "Transfer-Encoding") || !strcasecmp(line, "Expect")) {
            goto invalid;
        } else if (!strcasecmp(line, "Content-Type")) {
            json = !strcasecmp(value, "application/json");
        } else if (!strcasecmp(line, "Content-Length")) {
            if (has_length || !*value) goto invalid;
            for (const char *p = value; *p; ++p) {
                if (*p < '0' || *p > '9' || content > BODY_CAP) goto invalid;
                content = content * 10 + (size_t)(*p - '0');
            }
            has_length = true;
        }
        line = next + 2;
    }

    if ((!host && !strcmp(version, "HTTP/1.1")) || content > BODY_CAP || header_len + content > REQUEST_CAP) goto invalid;
    if (!strncmp(path, "/api/", 5)) {
        /* Consume the bounded body before closing a rejected POST, so the
         * client can read the response instead of seeing a TCP reset. */
        if (post) {
            if (!json || !content || used > header_len + content) goto invalid;
            while (used < header_len + content && ready(fd, POLLIN, limit)) {
                ssize_t n = recv(fd, req + used, header_len + content - used, 0);
                if (n <= 0) return;
                used += (size_t)n;
            }
            if (used != header_len + content) goto invalid;
            req[used] = 0;
        }
        bool same_origin = !origin || (host && !strncmp(origin, "http://", 7) && !strcasecmp(origin + 7, host));
        if (!same_origin || !token_ok(auth, app->token)) {
            answer(fd, "403 Forbidden", "Valid access token required");
            return;
        }
        if (post) {
            command(fd, app, path, body, content);
            return;
        }
        if (get && !content && used == header_len) {
            if (!strcmp(path, "/api/status")) { status_json(fd, app); return; }
            const char *name = NULL, *type = NULL;
            if (!strcmp(path, "/api/history")) { name = "history.json"; type = "application/json"; }
            if (!strcmp(path, "/api/log")) { name = "optimizer.log"; type = "text/plain; charset=utf-8"; }
            if (name) {
                char target[600]; size_t size = 0;
                state_path(app, name, target, sizeof(target));
                char *data = read_file(target, 262144, &size);
                const char *empty = !strcmp(name, "history.json") ? "[]" : "";
                respond(fd, "200 OK", type, data ? data : empty, data ? size : strlen(empty));
                free(data);
                return;
            }
        }
    } else if (get && !content && used == header_len) {
        for (size_t i = 0; i < sizeof(web_assets) / sizeof(*web_assets); ++i) {
            if (!strcmp(path, web_assets[i].path)) {
                respond(fd, "200 OK", web_assets[i].type, (const char *)web_assets[i].data, web_assets[i].size);
                return;
            }
        }
    }
    answer(fd, "404 Not Found", "Unknown path or method");
    return;
invalid:
    answer(fd, "400 Bad Request", "Invalid HTTP request");
}

void *web_run(void *arg)
{
    App *app = arg;
    pthread_mutex_lock(&app->mutex);
    Config cfg = app->config;
    pthread_mutex_unlock(&app->mutex);
    struct sockaddr_in address = { .sin_family = AF_INET, .sin_port = htons((uint16_t)cfg.web_port) };
#ifdef OPT_PS5
    address.sin_len = sizeof(address);
#endif
    inet_pton(AF_INET, cfg.web_bind, &address.sin_addr);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    int reuse = 1;
    if (fd >= 0) (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    if (fd < 0 || net_nonblock(fd) || bind(fd, (struct sockaddr *)&address, sizeof(address)) || listen(fd, 8)) {
        log_event(app, "Web listener could not start on %s:%d: %s", cfg.web_bind, cfg.web_port, strerror(errno));
        if (fd >= 0) close(fd);
        app->web_failed = true;
        atomic_store(&app->stopping, true);
        return NULL;
    }
    log_event(app, "Web listening on %s:%d.", cfg.web_bind, cfg.web_port);
    while (!atomic_load(&app->stopping)) {
        if (!ready(fd, POLLIN, monotonic_ms() + 250)) continue;
        int peer = accept(fd, NULL, NULL);
        if (peer < 0) continue;
        if (!net_nonblock(peer)) serve(peer, app);
        close(peer);
    }
    close(fd);
    return NULL;
}
