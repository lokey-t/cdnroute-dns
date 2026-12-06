#ifndef STEAM_CDN_POLICY_H
#define STEAM_CDN_POLICY_H

#include <stdbool.h>
#include <string.h>

#define STEAM_DIRECTORY_HOST "api.steampowered.com"
#define STEAM_DIRECTORY_PATH "/IContentServerDirectoryService/GetServersForSteamPipe/v1/"

static inline bool steam_cdn_suffix(const char *host, const char *suffix)
{
    size_t len = strlen(host), tail = strlen(suffix);
    return len > tail && !strcmp(host + len - tail, suffix);
}

static inline bool steam_cdn_domain(const char *host)
{
    return !strcmp(host, "steampipe.akamaized.net") ||
           steam_cdn_suffix(host, ".steamcontent.com");
}

static inline bool steam_download_dns(const char *host)
{
    return !strcmp(host, STEAM_DIRECTORY_HOST) || steam_cdn_domain(host);
}

static inline bool steam_protected_dns(const char *host)
{
    return steam_download_dns(host) || steam_cdn_suffix(host, ".steampowered.com") ||
           steam_cdn_suffix(host, ".steamstatic.com") || steam_cdn_suffix(host, ".steamserver.net") ||
           steam_cdn_suffix(host, ".steamusercontent.com") || steam_cdn_suffix(host, ".steamcommunity.com") ||
           !strcmp(host, "steamcommunity.com") || !strcmp(host, "steampowered.com") ||
           !strcmp(host, "st.dl.eccdnx.com") || !strcmp(host, "dl.steam.clngaa.com") ||
           !strcmp(host, "xz.pphimalayanrt.com");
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
