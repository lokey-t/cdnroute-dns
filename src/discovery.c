#include "optimizer.h"
#include "cdn_policy.h"

#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>

static int add_host(char (*hosts)[HOST_SIZE], int count, int cap, const char *name)
{
    if (count == cap || (!cdn_host(name) && !github_cdn_domain(name))) return count;
    for (int i = 0; i < count; ++i) if (!strcmp(hosts[i], name)) return count;
    strcpy(hosts[count], name);
    return count + 1;
}

int directory_hosts(const cJSON *root, char (*hosts)[HOST_SIZE], int capacity)
{
    const cJSON *response = cJSON_GetObjectItemCaseSensitive(root, "response");
    const cJSON *servers = cJSON_GetObjectItemCaseSensitive(response, "servers");
    if (!cJSON_IsArray(servers)) return 0;
    int count = 0;
    const cJSON *item;
    cJSON_ArrayForEach(item, servers) {
        const cJSON *kind = cJSON_GetObjectItemCaseSensitive(item, "type");
        const cJSON *tls = cJSON_GetObjectItemCaseSensitive(item, "https_support");
        const cJSON *host = cJSON_GetObjectItemCaseSensitive(item, "vhost");
        if (!cJSON_IsString(host)) host = cJSON_GetObjectItemCaseSensitive(item, "host");
        if (cJSON_IsString(kind) && cJSON_IsString(host) && cdn_host(host->valuestring) &&
            (!strcmp(kind->valuestring, "SteamCache") || !strcmp(kind->valuestring, "CDN")) &&
            cJSON_IsString(tls) && (!strcmp(tls->valuestring, "optional") ||
                                    !strcmp(tls->valuestring, "mandatory")))
            count = add_host(hosts, count, capacity, host->valuestring);
    }
    return count;
}

#define IPS_PER_HOST 6

typedef struct {
    char hosts[MAX_HOSTS][HOST_SIZE];
    char ips[MAX_HOSTS][IPS_PER_HOST][IP_SIZE];
    int found[MAX_HOSTS], order[MAX_HOSTS], total;
    cJSON *directories[8];
    atomic_int next;
    const Config *cfg;
    const atomic_bool *cancel;
} Discovery;

static void *request_directories(void *arg)
{
    Discovery *d = arg;
    for (;;) {
        int i = atomic_fetch_add(&d->next, 1);
        if (i >= d->cfg->cell_count || atomic_load(d->cancel)) break;
        d->directories[i] = fetch_directory(d->cfg, d->cfg->cells[i], d->cancel);
    }
    return NULL;
}

static void run_workers(Discovery *d, void *(*job)(void *), int tasks)
{
    pthread_t workers[8];
    int started = 0;
    atomic_store(&d->next, 0);
    while (started + 1 < d->cfg->workers && started + 1 < tasks &&
           pthread_create(&workers[started], NULL, job, d) == 0) ++started;
    job(d);
    for (int i = 0; i < started; ++i) pthread_join(workers[i], NULL);
}

static void *resolve_hosts(void *arg)
{
    Discovery *d = arg;
    for (;;) {
        int task = atomic_fetch_add(&d->next, 1);
        if (task >= d->total || atomic_load(d->cancel)) break;
        int i = d->order[task];
        int n = dns_lookup(d->cfg, d->hosts[i], AF_INET, d->ips[i],
                           d->cfg->ipv6 ? 4 : IPS_PER_HOST, d->cancel);
        if (d->cfg->ipv6)
            n += dns_lookup(d->cfg, d->hosts[i], AF_INET6, d->ips[i] + n,
                            IPS_PER_HOST - n, d->cancel);
        d->found[i] = n;
    }
    return NULL;
}

int discover(const Config *cfg, Node *nodes, const atomic_bool *cancel)
{
    Discovery *d = calloc(1, sizeof(*d));
    if (!d) return -1;
    d->cfg = cfg;
    d->cancel = cancel;
    atomic_init(&d->next, 0);
    if (cfg->github) {
        d->total = add_host(d->hosts, d->total, MAX_HOSTS, GITHUB_RAW);
        d->total = add_host(d->hosts, d->total, MAX_HOSTS, GITHUB_ARCHIVE);
        if (cfg->github_release_path[0])
            d->total = add_host(d->hosts, d->total, MAX_HOSTS, GITHUB_RELEASE);
    }
    if (cfg->steam) {
        run_workers(d, request_directories, cfg->cell_count);
        d->total = add_host(d->hosts, d->total, MAX_HOSTS, "steampipe.akamaized.net");
        d->total = add_host(d->hosts, d->total, MAX_HOSTS, "fastly.cdn.steampipe.steamcontent.com");
        d->total = add_host(d->hosts, d->total, MAX_HOSTS, "cache3-sea1.steamcontent.com");
        for (int i = 0; i < cfg->cell_count; ++i) {
            char current[8][HOST_SIZE];
            int count = directory_hosts(d->directories[i], current, 8);
            for (int j = 0; j < count; ++j)
                d->total = add_host(d->hosts, d->total, MAX_HOSTS, current[j]);
            cJSON_Delete(d->directories[i]);
        }
    }
    int ordered = 0;
    for (int priority = 0; priority < 2; ++priority)
        for (int i = 0; i < d->total; ++i)
            if ((!github_cdn_domain(d->hosts[i]) && !strcmp(region_for(d->hosts[i]), "Unknown")) == priority) d->order[ordered++] = i;

    run_workers(d, resolve_hosts, d->total);

    int count = 0;
    for (int index = 0; index < IPS_PER_HOST && count < cfg->candidates; ++index) {
        for (int j = 0; j < d->total && count < cfg->candidates; ++j) {
            int i = d->order[j];
            if (index >= d->found[i]) continue;
            Node *node = &nodes[count++];
            strcpy(node->host, d->hosts[i]);
            strcpy(node->ip, d->ips[i][index]);
            node->family = strchr(node->ip, ':') ? AF_INET6 : AF_INET;
            node->region = region_for(node->host);
        }
    }
    free(d);
    return count;
}
