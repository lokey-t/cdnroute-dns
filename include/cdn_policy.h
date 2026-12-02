#ifndef STEAM_CDN_POLICY_H
#define STEAM_CDN_POLICY_H

#include <stdbool.h>
#include <string.h>

static inline bool steam_cdn_suffix(const char *host, const char *suffix)
{
    size_t len = strlen(host), tail = strlen(suffix);
    return len > tail && !strcmp(host + len - tail, suffix);
}

static inline bool steam_cdn_domain(const char *host)
{
    return !strcmp(host, "steampipe.akamaized.net") ||
           steam_cdn_suffix(host, ".cdn.steampipe.steamcontent.com") ||
           (!strncmp(host, "cache", 5) && steam_cdn_suffix(host, ".steamcontent.com"));
}

#define GITHUB_RAW "raw.githubusercontent.com"
#define GITHUB_ARCHIVE "codeload.github.com"
#define GITHUB_RELEASE "release-assets.githubusercontent.com"

static inline bool github_cdn_domain(const char *host)
{
    return !strcmp(host, GITHUB_RAW) || !strcmp(host, GITHUB_ARCHIVE) ||
           !strcmp(host, GITHUB_RELEASE);
}

#endif
