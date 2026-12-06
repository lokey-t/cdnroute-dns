#include "optimizer.h"
#include "cdn_policy.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void remember_steam_request(SteamRequests *requests, const char *host)
{
    if (!valid_host(host)) return;
    for (int i = 0; i < RECENT_STEAM_HOSTS; ++i)
        if (!strcmp(requests->hosts[i], host)) return;
    strcpy(requests->hosts[requests->next], host);
    requests->next = (requests->next + 1) % RECENT_STEAM_HOSTS;
}

bool optimizer_rule_address(App *app, const char *host, unsigned type,
                            unsigned char *raw, unsigned *ttl)
{
    if ((type != 1 && type != 28) || !cdn_supported(host) ||
        pthread_mutex_trylock(&app->mutex) != 0) return false;
    int family = type == 1 ? AF_INET : AF_INET6;
    int64_t now = unix_s();
    bool found = false;
    if (now > 1600000000 && app->config.overlay && cdn_enabled(&app->config, host) &&
        !atomic_load(&app->stopping)) {
        for (int i = 0; i < app->group_count; ++i) {
            const Group *g = &app->groups[i];
            if (!g->count || g->unavailable || g->family != family ||
                g->expires <= now || strcmp(g->host, host)) continue;
            found = inet_pton(family, g->nodes[g->selected].ip, raw) == 1 &&
                    public_address(family, raw);
            if (found) *ttl = g->expires - now < 15 ? (unsigned)(g->expires - now) : 15;
            break;
        }
        if (!found && steam_cdn_domain(host)) remember_steam_request(&app->steam_requests, host);
    }
    pthread_mutex_unlock(&app->mutex);
    return found;
}

int overlay_publish(App *app)
{
    char path[600], previous_path[600];
    state_path(app, "active.rules", path, sizeof(path));
    state_path(app, "backup/active.previous.rules", previous_path, sizeof(previous_path));
    size_t cap = (HOST_SIZE + IP_SIZE + 24) * MAX_GROUPS + 1;
    char *rules = calloc(1, cap);
    if (!rules) return -1;
    size_t used = 0;
    int64_t now = unix_s();
    if (app->config.overlay && !atomic_load(&app->stopping) && now > 1600000000) {
        for (int i = 0; i < app->group_count; ++i) {
            const Group *g = &app->groups[i];
            if (g->unavailable || !g->count || !cdn_enabled(&app->config, g->host)) continue;
            const Node *n = &g->nodes[g->selected];
            if (g->expires <= now) continue;
            int length = snprintf(rules + used, cap - used, "%lld %s %s\n",
                                  (long long)g->expires, n->host, n->ip);
            if (length < 0 || (size_t)length >= cap - used) { free(rules); return -1; }
            used += (size_t)length;
        }
    }
    size_t old_size = 0;
    char *old = read_file(path, cap, &old_size);
    int rc = 0;
    if (!old || used != old_size || memcmp(old, rules, used)) {
        if (old && old_size && atomic_write(previous_path, old, old_size))
            log_event(app, "Could not archive previous overlay.");
        rc = atomic_write(path, rules, used);
        if (rc && !used) rc = unlink(path);
    }
    free(old);
    free(rules);
    return rc;
}

static void write_history(App *app)
{
    char path[600];
    state_path(app, "history.json", path, sizeof(path));
    cJSON *history = json_read(path, 262144);
    if (!cJSON_IsArray(history)) {
        cJSON_Delete(history);
        history = cJSON_CreateArray();
    }
    if (!history) return;
    while (cJSON_GetArraySize(history) >= 32) cJSON_DeleteItemFromArray(history, 0);
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddNumberToObject(entry, "time", (double)unix_s());
    cJSON_AddNumberToObject(entry, "candidates", app->node_count);
    cJSON *best = cJSON_AddArrayToObject(entry, "best");
    for (int i = 0; i < app->group_count && i < 12; ++i) {
        Group *group = &app->groups[i];
        if (group->count && !group->unavailable)
            cJSON_AddItemToArray(best, node_json(&group->nodes[group->selected]));
    }
    cJSON_AddItemToArray(history, entry);
    if (json_write(app, "history.json", history)) log_event(app, "Could not persist history.");
    cJSON_Delete(history);
}

void persist_results(App *app)
{
    cJSON *best = cJSON_CreateArray();
    for (int i = 0; i < app->group_count; ++i) {
        Group *group = &app->groups[i];
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "host", group->host);
        cJSON_AddNumberToObject(item, "family", group->family == AF_INET ? 4 : 6);
        cJSON_AddBoolToObject(item, "manual", group->manual);
        cJSON_AddNumberToObject(item, "selected", group->unavailable ? -1 : group->selected);
        cJSON *ranked = cJSON_AddArrayToObject(item, "nodes");
        for (int j = 0; j < group->count; ++j) cJSON_AddItemToArray(ranked, node_json(&group->nodes[j]));
        cJSON_AddItemToArray(best, item);
    }
    if (json_write(app, "best_ips.json", best)) log_event(app, "Could not persist selected nodes.");
    cJSON_Delete(best);
}

void optimizer_scan(App *app, const Config *cfg)
{
    Node *nodes = calloc(MAX_NODES, sizeof(*nodes));
    Group *fresh = calloc(MAX_GROUPS, sizeof(*fresh));
    if (!nodes || !fresh) {
        free(nodes);
        free(fresh);
        log_event(app, "Could not allocate scan results.");
        return;
    }
    log_event(app, "Discovering enabled CDN and Playden service endpoints.");
    if (cfg->notifications) platform_notify("Discovering CDN Servers");
    Config targets = *cfg;
    github_resolve_asset(&targets, &app->cancel);
    pthread_mutex_lock(&app->mutex);
    SteamRequests requests = app->steam_requests;
    pthread_mutex_unlock(&app->mutex);
    int count = discover(&targets, &requests, nodes, &app->cancel);
    if (count < 0 || atomic_load(&app->cancel)) goto done;
    pthread_mutex_lock(&app->mutex);
    strcpy(app->phase, "benchmarking");
    pthread_mutex_unlock(&app->mutex);
    log_event(app, "Testing %d CDN nodes.", count);
    if (cfg->notifications && count) {
        char message[96];
        snprintf(message, sizeof(message), "Testing %d CDN Nodes", count);
        platform_notify(message);
    }
    benchmark(&targets, nodes, count, &app->cancel);

    pthread_mutex_lock(&app->mutex);
    if (!atomic_load(&app->cancel) && !atomic_load(&app->stopping)) {
        int groups = 0;
        int64_t now = monotonic_ms() / 1000;
        for (int i = 0; i < count; ++i) {
            const Node *node = &nodes[i];
            if (node->score <= 0) continue;
            bool duplicate = false;
            for (int j = 0; j < groups; ++j)
                if (fresh[j].family == node->family && !strcmp(fresh[j].host, node->host)) duplicate = true;
            if (duplicate) continue;
            const Group *old = NULL;
            for (int j = 0; j < app->group_count; ++j)
                if (app->groups[j].family == node->family && !strcmp(app->groups[j].host, node->host))
                    old = &app->groups[j];
            Group *g = &fresh[groups];
            strcpy(g->host, node->host);
            g->family = node->family;
            if (choose_group(g, old, nodes, count, now, cfg->cooldown_s)) {
                g->expires = unix_s() + cfg->interval_s + 1200;
                ++groups;
            }
        }
        memcpy(app->nodes, nodes, (size_t)count * sizeof(*nodes));
        memcpy(app->groups, fresh, (size_t)groups * sizeof(*fresh));
        app->node_count = count;
        app->group_count = groups;
        app->health_cursor = 0;
        cJSON *list = cJSON_CreateArray();
        for (int i = 0; i < count; ++i) cJSON_AddItemToArray(list, node_json(&nodes[i]));
        if (json_write(app, "servers.json", list)) log_event(app, "Could not persist candidates.");
        cJSON_Delete(list);
        int rc = overlay_publish(app);
        app->publish_error = rc != 0;
        persist_results(app);
        write_history(app);
        if (rc) {
            log_event(app, "Could not update overlay.");
        } else if (!groups) {
            log_event(app, "No eligible nodes. Normal DNS resolution restored.");
        } else {
            const Node *best = &fresh[0].nodes[fresh[0].selected];
            for (int i = 1; i < groups; ++i) {
                const Node *n = &fresh[i].nodes[fresh[i].selected];
                if (n->rate > best->rate) best = n;
            }
            log_event(app, "%d domain/address-family groups. Best measured: %s %s %.2f MB/s.",
                      groups, best->host, best->ip, best->rate);
            if (cfg->notifications) {
                char message[224];
                snprintf(message, sizeof(message), "Best CDN: %s\nBest IP: %s\nDownload Speed: %.1f MB/s%s",
                         best->region, best->ip, best->rate,
                         app->config.overlay ? "\nDNS Rules Updated" : "");
                platform_notify(message);
            }
        }
    }
    pthread_mutex_unlock(&app->mutex);
done:
    free(fresh);
    free(nodes);
}

void optimizer_health(App *app, const Config *cfg, NodeProbe measure)
{
    Config github_targets = *cfg;
    bool resolved_asset = false;
    for (int check = 0; check < 4 && !atomic_load(&app->cancel); ++check) {
        pthread_mutex_lock(&app->mutex);
        if (check >= app->group_count || app->paused || !app->config.overlay) {
            pthread_mutex_unlock(&app->mutex);
            return;
        }
        int index = app->health_cursor++ % app->group_count;
        Group saved = app->groups[index];
        pthread_mutex_unlock(&app->mutex);
        if (!cdn_enabled(cfg, saved.host)) continue;
        const Config *target = cfg;
        if (!strcmp(saved.host, GITHUB_RELEASE)) {
            if (!resolved_asset) github_resolve_asset(&github_targets, &app->cancel);
            resolved_asset = true;
            if (!github_targets.github_release_path[0]) continue;
            target = &github_targets;
        }
        Trial trial;
        size_t bytes = 65536;
        int chosen = saved.selected;
        bool usable = measure(target, &saved.nodes[chosen], bytes, false, &app->cancel, &trial);
        double health_rate = usable ? trial.rate : 0;
        if (!usable) {
            for (int i = 0; i < saved.count && !atomic_load(&app->cancel); ++i) {
                if (i == chosen) continue;
                if (measure(target, &saved.nodes[i], bytes, false, &app->cancel, &trial)) {
                    usable = true;
                    chosen = i;
                    health_rate = trial.rate;
                    break;
                }
            }
        }
        pthread_mutex_lock(&app->mutex);
        Group *current = &app->groups[index];
        if (atomic_load(&app->cancel) || current->revision != saved.revision) {
            pthread_mutex_unlock(&app->mutex);
            continue;
        }
        bool changed = current->unavailable == usable || chosen != current->selected;
        current->unavailable = !usable;
        if (usable) {
            if (chosen != current->selected) {
                current->selected = chosen;
                current->manual = false;
                current->switched = monotonic_ms() / 1000;
                current->health_rate = 0;
                log_event(app, "Failover: %s -> %s", current->host, current->nodes[chosen].ip);
                if (cfg->notifications) platform_notify("Automatic Failover Completed");
            }
            if (current->health_rate > 0 && health_rate < 0.55 * current->health_rate) {
                if (++current->slow_count >= 3) {
                    if (app->config.automatic)
                        if (app->next_scan > monotonic_ms() + (int64_t)cfg->cooldown_s * 1000)
                            app->next_scan = monotonic_ms() + (int64_t)cfg->cooldown_s * 1000;
                    current->slow_count = 0;
                    current->health_rate = health_rate;
                    log_event(app, "Sustained slowdown detected for %s.", current->host);
                }
            } else {
                current->health_rate = current->health_rate ? 0.8 * current->health_rate + 0.2 * health_rate : health_rate;
                current->slow_count = 0;
            }
        } else if (changed) {
            log_event(app, "No healthy backup for %s. Using normal DNS.", current->host);
            if (app->config.automatic) {
                int64_t soon = monotonic_ms() + 60000;
                if (app->next_scan > soon) app->next_scan = soon;
            }
        }
        bool renewed = usable && current->expires - unix_s() < 2 * cfg->health_s;
        if (renewed) current->expires = unix_s() + 1200;
        if (changed || renewed || app->publish_error) {
            app->publish_error = overlay_publish(app) != 0;
            persist_results(app);
        }
        pthread_mutex_unlock(&app->mutex);
    }
}
