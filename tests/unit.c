#include "optimizer.h"
#include <arpa/inet.h>
#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "embedded_optimizer.h"
#include "cdn_policy.h"

static void test_directory(void)
{
    const char *data = "{\"response\":{\"servers\":["
        "{\"type\":\"SteamCache\",\"host\":\"cache1-tyo3.steamcontent.com\",\"https_support\":\"mandatory\"},"
        "{\"type\":\"CDN\",\"vhost\":\"steampipe.akamaized.net\",\"host\":\"different.example\",\"https_support\":\"optional\"},"
        "{\"type\":\"CDN\",\"host\":\"steamcommunity.com\",\"https_support\":\"mandatory\"},"
        "{\"type\":\"CDN\",\"host\":\"fastly.cdn.steampipe.steamcontent.com\",\"https_support\":\"unavailable\"},"
        "{\"type\":\"SteamCache\",\"host\":\"cache1-tyo3.steamcontent.com\",\"https_support\":\"mandatory\"}]}}";
    cJSON *root = cJSON_Parse(data);
    char hosts[8][HOST_SIZE];
    assert(directory_hosts(root, hosts, 8) == 2);
    assert(!strcmp(hosts[1], "steampipe.akamaized.net"));
    assert(!strcmp(region_for(hosts[0]), "Japan"));
    assert(!strcmp(region_for(hosts[1]), "Unknown"));
    assert(!cdn_host("steampipe.akamaized.net.evil.test"));
    assert(!cdn_host("cache../../../playstation.com"));
    assert(cdn_host("new-edge.steamcontent.com"));
    assert(!cdn_host("new-edge.steamcontent.com.evil.test"));
    cJSON_Delete(root);

    root = cJSON_CreateObject();
    cJSON *response = cJSON_AddObjectToObject(root, "response");
    cJSON *servers = cJSON_AddArrayToObject(response, "servers");
    for (int i = 0; i < 10; ++i) {
        char name[HOST_SIZE];
        snprintf(name, sizeof(name), "cache%d-hkg1.steamcontent.com", i + 1);
        cJSON *entry = cJSON_CreateObject();
        cJSON_AddItemToArray(servers, entry);
        cJSON_AddStringToObject(entry, "type", "SteamCache");
        cJSON_AddStringToObject(entry, "host", name);
        cJSON_AddStringToObject(entry, "vhost", "");
        cJSON_AddStringToObject(entry, "https_support", "mandatory");
    }
    char all[MAX_HOSTS][HOST_SIZE];
    assert(directory_hosts(root, all, MAX_HOSTS) == 10);
    assert(!strcmp(all[9], "cache10-hkg1.steamcontent.com"));
    cJSON_Delete(root);
}

static void test_dns(void)
{
    unsigned char response[] = {
        0x12,0x34,0x81,0x80,0,1,0,3,0,0,0,0,
        3,'c','d','n',4,'t','e','s','t',0, 0,1,0,1,
        0xc0,0x0c,0,1,0,1,0,0,0,60,0,4,203,0,113,12,
        0xc0,0x0c,0,1,0,1,0,0,0,60,0,4,1,2,3,4,
        0xc0,0x0c,0,1,0,1,0,0,0,60,0,4,1,2,3,4,
    };
    char addresses[8][IP_SIZE];
    assert(dns_answers(response, sizeof(response), 0x1234, "cdn.test", 1, addresses, 8) == 1);
    assert(!strcmp(addresses[0], "1.2.3.4"));
    assert(dns_answers(response, sizeof(response), 0x1254, "cdn.test", 1, addresses, 8) < 0);
    assert(dns_answers(response, sizeof(response) - 1, 0x1234, "cdn.test", 1, addresses, 8) < 0);
    response[3] = 0x82;
    assert(dns_answers(response, sizeof(response), 0x1234, "cdn.test", 1, addresses, 8) < 0);
    response[2] = 0x83;
    response[3] = 0x80;
    assert(dns_answers(response, sizeof(response), 0x1234, "cdn.test", 1, addresses, 8) < 0);
    unsigned char v6[] = {
        0x12,0x34,0x81,0x80,0,1,0,1,0,0,0,0,
        3,'c','d','n',4,'t','e','s','t',0, 0,28,0,1,
        0xc0,0x0c,0,28,0,1,0,0,0,60,0,16,
        0x26,0x06,0x47,0,0,0,0,0,0,0,0,0,0,0,0,1
    };
    assert(dns_answers(v6, sizeof(v6), 0x1234, "cdn.test", 28, addresses, 8) == 1);
    assert(!strcmp(addresses[0], "2606:4700::1"));
}

static void test_steam_dns_priority(void)
{
    unsigned char upstream[] = {
        0x12,0x34,0x81,0x80,0,1,0,3,0,0,0,0,
        3,'c','d','n',4,'t','e','s','t',0, 0,1,0,1,
        0xc0,0x0c,0,5,0,1,0,0,0,60,0,7,4,'e','d','g','e',0xc0,0x10,
        0xc0,0x26,0,1,0,1,0,0,0,60,0,4,1,2,3,4,
        0xc0,0x26,0,1,0,1,0,0,0,60,0,4,8,8,4,4,
    };
    unsigned char reply[sizeof(upstream)];
    memcpy(reply, upstream, sizeof(reply));
    const unsigned char foreign[] = { 9,9,9,9 };
    assert(!optimizer_prioritize_answer(reply, sizeof(reply), 0x1234, "cdn.test", 1, foreign));
    assert(!memcmp(reply, upstream, sizeof(reply)));

    const unsigned char local[] = { 8,8,4,4 };
    assert(optimizer_prioritize_answer(reply, sizeof(reply), 0x1234, "cdn.test", 1, local));
    char addresses[2][IP_SIZE];
    assert(dns_answers(reply, sizeof(reply), 0x1234, "cdn.test", 1, addresses, 2) == 2);
    assert(!strcmp(addresses[0], "8.8.4.4") && !strcmp(addresses[1], "1.2.3.4"));
    assert(!memcmp(reply, upstream, sizeof(reply) - 20));
    assert(!memcmp(reply + sizeof(reply) - 16, upstream + sizeof(reply) - 16, 12));

    memcpy(reply, upstream, sizeof(reply));
    assert(!optimizer_prioritize_answer(reply, sizeof(reply) - 1, 0x1234, "cdn.test", 1, local));
    reply[sizeof(reply) - 20] = 192;
    reply[sizeof(reply) - 19] = 168;
    assert(!optimizer_prioritize_answer(reply, sizeof(reply), 0x1234, "cdn.test", 1, local));
    memcpy(reply, upstream, sizeof(reply));
    reply[sizeof(reply) - 7] = 30;
    assert(!optimizer_prioritize_answer(reply, sizeof(reply), 0x1234, "cdn.test", 1, local));
    assert(steam_download_dns("api.steampowered.com"));
    assert(steam_download_dns("cache1-hkg1.steamcontent.com"));
    assert(!steam_download_dns("store.steampowered.com"));
    assert(steam_protected_dns("st.dl.eccdnx.com"));
    assert(steam_protected_dns("dl.steam.clngaa.com"));
    assert(steam_protected_dns("xz.pphimalayanrt.com"));
    assert(steam_protected_dns("cmp2-tyo3.steamserver.net"));
    assert(!steam_protected_dns("ps5.np.playstation.net"));
    assert(!steam_protected_dns("api.steampowered.com.example.test"));
}

static Node node(const char *ip, double rate, double ttfb)
{
    Node n = { .family = AF_INET, .rate = rate, .ttfb = ttfb,
               .successes = 3, .attempts = 3, .stability = 1, .region = "Unknown" };
    strcpy(n.host, "steampipe.akamaized.net");
    strcpy(n.ip, ip);
    return n;
}

static void test_score(void)
{
    Node nodes[] = {
        node("1.1.1.1", 40, 100), node("8.8.8.8", 80, 100),
        node("9.9.9.9", 200, 10), node("5.5.5.5", 400, 10)
    };
    nodes[2].error = CURLE_PEER_FAILED_VERIFICATION;
    strcpy(nodes[3].host, "cache1-tyo3.steamcontent.com");
    score_nodes(nodes, 4);
    assert(fabs(nodes[0].score - 70) < .001 && fabs(nodes[1].score - 100) < .001);
    assert(nodes[2].score == 0 && fabs(nodes[3].score - 100) < .001);
    Group group = { .host = "steampipe.akamaized.net", .family = AF_INET };
    assert(choose_group(&group, NULL, nodes, 4, 100, 30));
    assert(!strcmp(group.nodes[group.selected].ip, "8.8.8.8"));
    Group current = group;
    current.selected = 1;
    current.switched = 95;
    assert(choose_group(&group, &current, nodes, 4, 100, 30) && group.selected == 1);
    assert(choose_group(&group, &current, nodes, 4, 200, 30) && group.selected == 0);
    current.manual = true;
    assert(choose_group(&group, &current, nodes, 4, 200, 30) && group.selected == 1);
}

static const char *available_ip;
static bool health_probe(const Config *cfg, const Node *n, size_t bytes, bool screening,
                         const atomic_bool *cancel, Trial *trial)
{
    (void)cfg; (void)bytes; (void)screening; (void)cancel;
    trial->rate = 10;
    return available_ip && !strcmp(n->ip, available_ip);
}

static void test_state(void)
{
    char temp[] = "/tmp/steam-opt-test-XXXXXX";
    assert(mkdtemp(temp));
    char cwd[1024];
    assert(getcwd(cwd, sizeof(cwd)));
    assert(chdir(temp) == 0);
    static App app = { .mutex = PTHREAD_MUTEX_INITIALIZER, .log_mutex = PTHREAD_MUTEX_INITIALIZER };
    strcpy(app.data, ".");
    int lock = state_open(&app);
    assert(lock >= 0 && state_open(&app) < 0);
    assert(config_load(&app) == 0 && app.config.automatic && !app.config.notifications);
    Config changed = app.config;
    changed.interval_s = 600;
    changed.notifications = true;
    assert(config_save(&app, &changed, true) == 0);
    assert(config_load(&app) == 0 && app.config.interval_s == 600 && app.config.notifications);
    app.config.notifications = false;
    cJSON *old = json_read("backup/config.previous.json", 32768);
    assert(cJSON_GetObjectItem(old, "interval_s")->valueint == 1800);
    cJSON_Delete(old);

    const char *host = "steampipe.akamaized.net";
    Group *g = &app.groups[0];
    app.group_count = 1;
    strcpy(g->host, host);
    g->family = AF_INET;
    g->nodes[0] = node("1.1.1.1", 12, 14);
    g->count = 1;
    g->expires = unix_s() + 100;
    assert(overlay_publish(&app) == 0);
    unsigned char ip[16];
    unsigned ttl;
    assert(optimizer_rule_address(&app, host, 1, ip, &ttl) && ip[0] == 1 && ttl == 15);
    assert(!optimizer_rule_address(&app, "www.playstation.net", 1, ip, &ttl));
    const char *unseen = "cache99-new.steamcontent.com";
    assert(!optimizer_rule_address(&app, unseen, 1, ip, &ttl));
    assert(!optimizer_rule_address(&app, unseen, 1, ip, &ttl));
    assert(app.steam_requests.next == 1 && !strcmp(app.steam_requests.hosts[0], unseen));
    assert(!optimizer_rule_address(&app, host, 28, ip, &ttl));
    assert(!optimizer_rule_address(&app, host, 255, ip, &ttl));
    g->nodes[1] = node("8.8.8.8", 10, 15);
    g->count = 2;
    available_ip = "8.8.8.8";
    optimizer_health(&app, &app.config, health_probe);
    assert(g->selected == 1 && optimizer_rule_address(&app, host, 1, ip, &ttl) && ip[0] == 8);
    available_ip = NULL;
    optimizer_health(&app, &app.config, health_probe);
    assert(g->unavailable && !optimizer_rule_address(&app, host, 1, ip, &ttl));
    available_ip = "1.1.1.1";
    optimizer_health(&app, &app.config, health_probe);
    assert(!g->unavailable && optimizer_rule_address(&app, host, 1, ip, &ttl) && ip[0] == 1);
    g->expires = unix_s() - 1;
    assert(overlay_publish(&app) == 0 && !optimizer_rule_address(&app, host, 1, ip, &ttl));
    assert(access("backup/active.previous.rules", R_OK) == 0);
    strcpy(g->host, GITHUB_ARCHIVE);
    strcpy(g->nodes[g->selected].host, GITHUB_ARCHIVE);
    g->expires = unix_s() + 100;
    assert(optimizer_rule_address(&app, GITHUB_ARCHIVE, 1, ip, &ttl));
    assert(!optimizer_rule_address(&app, "api.github.com", 1, ip, &ttl));
    strcpy(g->host, "api.github.com");
    assert(optimizer_rule_address(&app, "api.github.com", 1, ip, &ttl));
    assert(!optimizer_rule_address(&app, "api.github.com.evil.test", 1, ip, &ttl));
    app.config.github = false;
    assert(!optimizer_rule_address(&app, "api.github.com", 1, ip, &ttl));
    strcpy(g->host, "gamesdb.gog.com");
    assert(optimizer_rule_address(&app, "gamesdb.gog.com", 1, ip, &ttl));
    app.config.playden = false;
    assert(!optimizer_rule_address(&app, "gamesdb.gog.com", 1, ip, &ttl));
    assert(!cdn_supported("auth.gog.com") && !cdn_supported("clientconfig.akamai.steamstatic.com"));
    assert(github_asset_path("https://release-assets.githubusercontent.com/github-production-release-asset/test?sig=x"));
    assert(!github_asset_path("https://release-assets.githubusercontent.com.evil.test/github-production-release-asset/test"));
    assert(!github_asset_path("http://release-assets.githubusercontent.com/github-production-release-asset/test"));
    assert(!github_asset_path("https://release-assets.githubusercontent.com:443/github-production-release-asset/test"));
    const char legacy_disabled[] = "{\"steam\":false,\"github\":false}";
    assert(atomic_write("config.json", legacy_disabled, sizeof(legacy_disabled) - 1) == 0);
    assert(config_load(&app) == 0 && app.config.overlay && !app.config.playden);
    assert(atomic_write("config.json", "{broken", 7) == 0);
    assert(config_load(&app) == 0 && !app.config.overlay && app.config.interval_s == 1800);
    assert(access("backup/config.invalid.json", R_OK) == 0);
    close(lock);
    const char *files[] = {"config.json", "optimizer.log", "active.rules", "instance.lock",
                           "backup/config.previous.json", "backup/config.invalid.json", "backup/active.previous.rules", "best_ips.json"};
    for (size_t i = 0; i < sizeof(files) / sizeof(*files); ++i) assert(!unlink(files[i]));
    assert(!rmdir("backup") && !chdir(cwd) && !rmdir(temp));
}

static void *parallel_probe(void *data)
{
    unsigned port = *(unsigned *)data;
    Config cfg;
    config_defaults(&cfg);
    const char *ca = getenv("OPT_TEST_CA");
    assert(ca && strlen(ca) < sizeof(cfg.ca));
    strcpy(cfg.ca, ca);
    cfg.tcp_ms = 500;
    cfg.http_ms = 3000;
    Node n = node("127.0.0.1", 0, 0);
    strcpy(n.host, "localhost");
    atomic_bool cancel = false;
    Trial t;
    assert(probe_endpoint(&cfg, &n, port, SAMPLE_MIN, false, &cancel, &t));
    assert(t.error == 0 && t.rate > 0 && t.ttfb >= t.tls);
    strcpy(n.host, "wrong.example");
    assert(!probe_endpoint(&cfg, &n, port, SAMPLE_MIN, false, &cancel, &t));
    assert(t.error == CURLE_PEER_FAILED_VERIFICATION);
    strcpy(n.host, GITHUB_RAW);
    assert(probe_endpoint(&cfg, &n, port, SAMPLE_MIN, false, &cancel, &t));
    strcpy(n.host, GITHUB_ARCHIVE);
    assert(probe_endpoint(&cfg, &n, port, SAMPLE_MIN, false, &cancel, &t));
    strcpy(n.host, GITHUB_RELEASE);
    strcpy(cfg.github_release_path, "/github-production-release-asset/test?sig=fixture");
    assert(probe_endpoint(&cfg, &n, port, SAMPLE_MIN, false, &cancel, &t));
    strcpy(n.host, "store.steampowered.com");
    assert(probe_endpoint(&cfg, &n, port, SAMPLE_MIN, false, &cancel, &t));
    assert(t.rate > 0);
    strcpy(n.host, "api.steampowered.com");
    assert(!probe_endpoint(&cfg, &n, port, SAMPLE_MIN, false, &cancel, &t));
    strcpy(n.host, "cdn.cloudflare.steamstatic.com");
    assert(probe_endpoint(&cfg, &n, port, SAMPLE_MIN, false, &cancel, &t));
    strcpy(n.host, "github.com");
    assert(probe_endpoint(&cfg, &n, port, SAMPLE_MIN, false, &cancel, &t));
    return NULL;
}

int main(int argc, char **argv)
{
    if (argc == 3) {
        assert(curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK);
        unsigned port = (unsigned)strtoul(argv[1], NULL, 10);
        unsigned stalled = (unsigned)strtoul(argv[2], NULL, 10);
        pthread_t workers[8];
        for (int i = 0; i < 8; ++i) assert(!pthread_create(&workers[i], NULL, parallel_probe, &port));
        for (int i = 0; i < 8; ++i) assert(!pthread_join(workers[i], NULL));
        Config cfg;
        config_defaults(&cfg);
        strcpy(cfg.ca, getenv("OPT_TEST_CA"));
        cfg.tcp_ms = 250;
        cfg.http_ms = 700;
        Node n = node("127.0.0.1", 0, 0);
        strcpy(n.host, "localhost");
        atomic_bool cancel = false;
        Trial t;
        assert(!probe_endpoint(&cfg, &n, stalled, SAMPLE_MIN, false, &cancel, &t));
        assert(t.error == CURLE_OPERATION_TIMEDOUT);
        unsigned char reply[512];
        size_t length = doh_exchange(&cfg, "localhost", "127.0.0.1", port, STEAM_DIRECTORY_HOST, 1,
                                     0x1234, reply, sizeof(reply), &cancel);
        char addresses[1][IP_SIZE];
        assert(dns_answers(reply, length, 0x1234, STEAM_DIRECTORY_HOST, 1, addresses, 1) == 1);
        assert(!strcmp(addresses[0], "1.2.3.4"));
        assert(!doh_exchange(&cfg, "localhost", "127.0.0.1", port, STEAM_DIRECTORY_HOST, 28,
                             0x1234, reply, sizeof(reply), &cancel));
        curl_global_cleanup();
        puts("Concurrent HTTPS, real bytes, timeout, and certificate mismatch passed.");
        return 0;
    }
    test_directory();
    test_dns();
    test_steam_dns_priority();
    test_score();
    test_state();
    unsigned char wire[32] = {0};
    wire[12] = 3;
    memcpy(wire + 13, "cdn", 3);
    assert(optimizer_wire_question(wire, 21));
    wire[12] = 0xc0;
    assert(!optimizer_wire_question(wire, 21));
    puts("Discovery, DNS parser, scoring, overlay, and config recovery passed.");
    return 0;
}
