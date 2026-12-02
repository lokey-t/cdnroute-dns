#include "optimizer.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef OPT_PS5
#include <unistd.h>
#include "ca_bundle.h"
#endif

static int progress(void *arg, curl_off_t total, curl_off_t now,
                    curl_off_t up_total, curl_off_t up_now)
{
    (void)total; (void)now; (void)up_total; (void)up_now;
    return atomic_load((const atomic_bool *)arg);
}

CURL *http_open(const Config *cfg, const char *url, const char *host, const char *ip, unsigned port,
                struct curl_slist **resolve, const atomic_bool *cancel)
{
    bool v6 = strchr(ip, ':') != NULL;
    char entry[HOST_SIZE + IP_SIZE + 12];
    snprintf(entry, sizeof(entry), v6 ? "%s:%u:[%s]" : "%s:%u:%s", host, port, ip);
    *resolve = curl_slist_append(NULL, entry);
    if (!*resolve) return NULL;
    CURL *curl = curl_easy_init();
    if (!curl) goto fail;
#define SET(option, value) if (curl_easy_setopt(curl, option, value) != CURLE_OK) goto fail
    SET(CURLOPT_URL, url);
    SET(CURLOPT_RESOLVE, *resolve);
    SET(CURLOPT_PROXY, "");
    SET(CURLOPT_PROTOCOLS_STR, "https");
    SET(CURLOPT_FOLLOWLOCATION, 0L);
    SET(CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    SET(CURLOPT_SSL_VERIFYPEER, 1L);
    SET(CURLOPT_SSL_VERIFYHOST, 2L);
    SET(CURLOPT_SSLVERSION, (long)CURL_SSLVERSION_TLSv1_2);
    SET(CURLOPT_NOSIGNAL, 1L);
    SET(CURLOPT_CONNECTTIMEOUT_MS, (long)cfg->http_ms);
    SET(CURLOPT_TIMEOUT_MS, (long)cfg->http_ms);
    SET(CURLOPT_XFERINFOFUNCTION, progress);
    SET(CURLOPT_XFERINFODATA, (void *)cancel);
    SET(CURLOPT_NOPROGRESS, 0L);
    SET(CURLOPT_USERAGENT, CDNROUTE_ID "/" CDNROUTE_VERSION);
    bool custom_ca = cfg->ca[0] != 0;
#ifdef OPT_PS5
    if (custom_ca && !strcmp(cfg->ca, DEFAULT_DATA "/cacert.pem") &&
        access(cfg->ca, F_OK) != 0) custom_ca = false;
    struct curl_blob ca = { trusted_ca, sizeof(trusted_ca), CURL_BLOB_NOCOPY };
    if (!custom_ca) { SET(CURLOPT_CAINFO_BLOB, &ca); }
#endif
    if (custom_ca) { SET(CURLOPT_CAINFO, cfg->ca); }
#undef SET
    return curl;
fail:
    curl_easy_cleanup(curl);
    curl_slist_free_all(*resolve);
    *resolve = NULL;
    return NULL;
}

typedef struct { char *data; size_t size; } Body;

static size_t append(char *ptr, size_t size, size_t count, void *arg)
{
    Body *body = arg;
    size_t n = size * count;
    if (n > DIRECTORY_LIMIT - body->size) return 0;
    memcpy(body->data + body->size, ptr, n);
    body->size += n;
    return n;
}

cJSON *fetch_directory(const Config *cfg, int cell, const atomic_bool *cancel)
{
    const char *host = "api.steampowered.com";
    char url[256], addresses[8][IP_SIZE];
    snprintf(url, sizeof(url), "https://%s/IContentServerDirectoryService/GetServersForSteamPipe/v1/"
             "?cell_id=%d&max_servers=16&format=json", host, cell);
    int count = dns_lookup(cfg, host, AF_INET, addresses, 4, cancel);
    if (cfg->ipv6) count += dns_lookup(cfg, host, AF_INET6, addresses + count, 4, cancel);
    Body body = { .data = malloc(DIRECTORY_LIMIT + 1) };
    if (!body.data) return NULL;
    cJSON *root = NULL;
    for (int i = 0; i < count && i < 3 && !root && !atomic_load(cancel); ++i) {
        struct curl_slist *addresses_for_curl;
        CURL *curl = http_open(cfg, url, host, addresses[i], 443, &addresses_for_curl, cancel);
        if (!curl) break;
        body.size = 0;
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, (long)cfg->tcp_ms);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
        CURLcode rc = curl_easy_perform(curl);
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        if (rc == CURLE_OK && status == 200 && !memchr(body.data, 0, body.size)) {
            body.data[body.size] = 0;
            root = cJSON_ParseWithLengthOpts(body.data, body.size + 1, NULL, 1);
        }
        curl_easy_cleanup(curl);
        curl_slist_free_all(addresses_for_curl);
    }
    free(body.data);
    return root;
}
