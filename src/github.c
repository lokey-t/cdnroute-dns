#include "optimizer.h"
#include "cdn_policy.h"

#include <arpa/inet.h>
#include <string.h>

const char *github_asset_path(const char *url)
{
    static const char origin[] = "https://" GITHUB_RELEASE;
    static const char asset[] = "/github-production-release-asset/";
    if (strncmp(url, origin, sizeof(origin) - 1)) return NULL;
    const char *path = url + sizeof(origin) - 1;
    if (strncmp(path, asset, sizeof(asset) - 1) ||
        strlen(path) >= sizeof(((Config *)0)->github_release_path)) return NULL;
    for (const unsigned char *p = (const unsigned char *)path; *p; ++p)
        if (*p <= 32 || *p >= 127 || *p == '#') return NULL;
    return path;
}

void github_resolve_asset(Config *cfg, const atomic_bool *cancel)
{
    static const char host[] = "github.com";
    static const char url[] = "https://github.com/ps5-payload-dev/sdk/releases/download/v0.50/ps5-payload-sdk.zip";
    cfg->github_release_path[0] = 0;
    if (!cfg->github) return;
    char addresses[6][IP_SIZE];
    int count = dns_lookup(cfg, host, AF_INET, addresses, 3, cancel);
    if (cfg->ipv6) count += dns_lookup(cfg, host, AF_INET6, addresses + count, 3, cancel);
    for (int i = 0; i < count && !atomic_load(cancel); ++i) {
        struct curl_slist *resolve;
        CURL *curl = http_open(cfg, url, host, addresses[i], 443, &resolve, cancel);
        if (!curl) break;
        curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, (long)cfg->tcp_ms);
        if (curl_easy_perform(curl) == CURLE_OK) {
            long status = 0;
            char *location = NULL;
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
            curl_easy_getinfo(curl, CURLINFO_REDIRECT_URL, &location);
            const char *path = location ? github_asset_path(location) : NULL;
            if (status >= 300 && status < 400 && path) strcpy(cfg->github_release_path, path);
        }
        curl_easy_cleanup(curl);
        curl_slist_free_all(resolve);
        if (cfg->github_release_path[0]) break;
    }
}
