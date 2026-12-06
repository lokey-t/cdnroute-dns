#ifndef OPTIMIZER_H
#define OPTIMIZER_H

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include <curl/curl.h>
#include "cJSON.h"

#include "cdnroute_identity.h"

#define DEFAULT_DATA CDNROUTE_OPTIMIZER_DIR
#define HOST_SIZE 254
#define IP_SIZE 46
#define MAX_NODES 64
#define MAX_HOSTS 64
#define MAX_GROUPS 64
#define MAX_RESOLVERS 4
#define DIRECTORY_LIMIT (512 * 1024)
#define SAMPLE_MIN 32768
#define TRIALS 3
#define KEEP_NODES 5
#define RECENT_STEAM_HOSTS 8

typedef struct {
    int workers, candidates, tcp_ms, http_ms, interval_s, cooldown_s;
    int sample_bytes, budget_bytes, web_port, health_s;
    bool automatic, ipv6, notifications, overlay, steam, github, playden, steam_doh;
    char web_bind[IP_SIZE];
    char dns[MAX_RESOLVERS][IP_SIZE];
    char steam_primary_dns[IP_SIZE];
    int dns_count;
    char path[192];
    char ca[512];
    char github_release_path[4096];
    int cells[8], cell_count;
} Config;

typedef enum { CDN_STEAM, CDN_GITHUB, CDN_PLAYDEN, CDN_GOG, CDN_MICROSOFT } CdnProvider;

typedef struct {
    const char *host, *path;
    CdnProvider provider;
    const char *mime, *prefix, *json_key;
    size_t full_limit;
} ServiceProbe;

extern const ServiceProbe service_probes[];
const ServiceProbe *service_probe(const char *host);
bool cdn_supported(const char *host);
const char *cdn_provider_name(const char *host);

typedef struct {
    char host[HOST_SIZE], ip[IP_SIZE];
    const char *region;
    int family, successes, attempts, error;
    double tcp, tls, ttfb, http, rate, stability, score, screening;
} Node;

typedef struct {
    char host[HOST_SIZE];
    int family, count, selected, slow_count;
    bool manual, unavailable;
    int64_t switched, expires;
    unsigned revision;
    double health_rate;
    Node nodes[KEEP_NODES];
} Group;

typedef struct {
    char hosts[RECENT_STEAM_HOSTS][HOST_SIZE];
    unsigned next;
} SteamRequests;

typedef struct {
    pthread_mutex_t mutex, log_mutex;
    atomic_bool cancel, stopping, steam_doh_enabled;
    Config config;
    char data[512], token[65];
    bool running, requested, paused, publish_error, web_failed, network_busy, traffic_known;
    int64_t next_scan, next_health;
    int node_count, group_count, health_cursor;
    Node nodes[MAX_NODES];
    Group groups[MAX_GROUPS];
    SteamRequests steam_requests;
    char phase[40];
} App;

typedef struct {
    double tcp, tls, ttfb, http, rate;
    int error;
} Trial;

bool valid_host(const char *host);
bool cdn_host(const char *host);
bool cdn_enabled(const Config *cfg, const char *host);
bool public_address(int family, const void *raw);
const char *region_for(const char *host);
int64_t monotonic_ms(void);
int64_t unix_s(void);
int random_bytes(void *out, size_t length);
int platform_start(void);
bool network_received(uint64_t *bytes);
void platform_notify(const char *message);
int net_nonblock(int fd);
void log_event(App *app, const char *format, ...);
void state_path(const App *app, const char *name, char *out, size_t size);
int state_open(App *app);
int atomic_write(const char *path, const void *data, size_t size);
char *read_file(const char *path, size_t max, size_t *length);
cJSON *json_read(const char *path, size_t max);
int json_write(const App *app, const char *name, const cJSON *value);
void config_defaults(Config *cfg);
int config_load(App *app);
int config_save(App *app, const Config *cfg, bool backup);
bool valid_sample_path(const char *path);
int dns_lookup(const Config *cfg, const char *host, int family,
               char (*ips)[IP_SIZE], int capacity, const atomic_bool *cancel);
int dns_answers(const unsigned char *packet, size_t length, unsigned id,
                const char *host, unsigned type, char (*ips)[IP_SIZE], int capacity);
size_t dns_query_packet(unsigned char *data, const char *host, unsigned id, unsigned type);
bool dns_doh_matches(const unsigned char *packet, size_t length, const char *host, unsigned type);
size_t doh_exchange(const Config *cfg, const char *server, const char *ip, unsigned port,
                    const char *host, unsigned type, unsigned id, uint8_t *reply,
                    size_t capacity, const atomic_bool *cancel);
size_t steam_doh_query(const Config *cfg, const char *host, unsigned type, unsigned id, uint8_t *reply,
                       size_t capacity, const atomic_bool *cancel, const char **via);
CURL *http_open(const Config *cfg, const char *url, const char *host, const char *ip, unsigned port,
                struct curl_slist **resolve, const atomic_bool *cancel);
cJSON *fetch_directory(const Config *cfg, int cell, const atomic_bool *cancel);
int directory_hosts(const cJSON *root, char (*hosts)[HOST_SIZE], int capacity);
const char *github_asset_path(const char *url);
void github_resolve_asset(Config *cfg, const atomic_bool *cancel);
int discover(const Config *cfg, const SteamRequests *requests, Node *nodes, const atomic_bool *cancel);
bool probe_endpoint(const Config *cfg, const Node *node, unsigned port, size_t bytes,
                    bool screening, const atomic_bool *cancel, Trial *out);
bool probe(const Config *cfg, const Node *node, size_t bytes, bool screening,
           const atomic_bool *cancel, Trial *out);
void benchmark(const Config *cfg, Node *nodes, int count, const atomic_bool *cancel);
void score_nodes(Node *nodes, int count);
bool choose_group(Group *out, const Group *old, const Node *nodes, int count,
                  int64_t now, int cooldown);
cJSON *node_json(const Node *node);
int overlay_publish(App *app);
bool optimizer_rule_address(App *app, const char *host, unsigned type,
                            unsigned char *raw, unsigned *ttl);
void persist_results(App *app);
void optimizer_scan(App *app, const Config *cfg);
typedef bool (*NodeProbe)(const Config *, const Node *, size_t, bool, const atomic_bool *, Trial *);
void optimizer_health(App *app, const Config *cfg, NodeProbe measure);
void *web_run(void *arg);
#endif
