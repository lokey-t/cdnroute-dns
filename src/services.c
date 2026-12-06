#include "optimizer.h"
#include "cdn_policy.h"

#include <string.h>

#define JSON(host, path, provider, key, limit) \
    {host, path, provider, "application/json", NULL, key, limit}
#define JPEG(host, path, provider, limit) \
    {host, path, provider, "image/jpeg", "\xff\xd8\xff", NULL, limit}

/* Public resources used by Playden's native client, or public samples on the same origin. */
const ServiceProbe service_probes[] = {
    JSON("store.steampowered.com", "/api/appdetails?appids=620&l=english", CDN_STEAM, "620", 128 * 1024),
    JPEG("cdn.cloudflare.steamstatic.com", "/steam/apps/620/library_hero.jpg", CDN_STEAM, 0),
    JSON(STEAM_DIRECTORY_HOST, STEAM_DIRECTORY_PATH "?cell_id=0&format=json",
         CDN_STEAM, "response", 128 * 1024),
    JPEG("avatars.steamstatic.com", "/fef49e7fa7e1997310d705b2a6158ff8dc1cdfeb_medium.jpg", CDN_STEAM, 16384),
    {"client-update.akamai.steamstatic.com", "/steam_client_win64", CDN_STEAM,
     "application/octet-stream", "\"win64\"", NULL, 65536},
    JSON("api.playden.club", "/v1/summary.json", CDN_PLAYDEN, "recipes", 512 * 1024),
    JSON("builds.playden.club", "/updates.json", CDN_PLAYDEN, "nightlies", 128 * 1024),
    JSON("gamesdb.gog.com", "/platforms/gog/external_releases/1351891846", CDN_GOG, "external_id", 65536),
    {"embed.gog.com", "/en/games", CDN_GOG, "text/html", "<!DOCTYPE html>", NULL, 0},
    JPEG("images.gog.com", "/b7a15f25e89b130f3d5772d7a37909457cb4beed5d5472ac203131bcd40049f2.jpg"
         "?namespace=gamesdb", CDN_GOG, 0),
    JSON("content-system.gog.com", "/products/1351891846/os/windows/builds?generation=2&_version=2",
         CDN_GOG, "items", 65536),
    {"download.microsoft.com", "/download/8/B/4/8B42259F-5D70-43F4-AC2E-4B208FD8D66A/vcredist_x86.EXE",
     CDN_MICROSOFT, "application/octet-stream", "MZ", NULL, 0},
    {"download.visualstudio.microsoft.com", "/download/pr/990c720a-46ce-4dc7-87b9-c2eb615d34b9/"
     "0C09F2611660441084CE0DF425C51C11E147E6447963C3690F97E0B25C55ED64/VC_redist.x86.exe",
     CDN_MICROSOFT, "application/octet-stream", "MZ", NULL, 0},
    JSON("api.github.com", "/repos/leolobato/playden-ps5/releases/latest", CDN_GITHUB, "tag_name", 128 * 1024),
    {"github.com", "/leolobato/playden-ps5", CDN_GITHUB, "text/html", "<!DOCTYPE html>", NULL, 0},
    {0}
};

const ServiceProbe *service_probe(const char *host)
{
    for (const ServiceProbe *probe = service_probes; probe->host; ++probe)
        if (!strcmp(host, probe->host)) return probe;
    return NULL;
}

bool cdn_supported(const char *host)
{
    return steam_cdn_domain(host) || github_cdn_domain(host) || service_probe(host);
}

bool cdn_enabled(const Config *cfg, const char *host)
{
    const ServiceProbe *service = service_probe(host);
    if (service) {
        if (service->provider == CDN_STEAM) return cfg->steam;
        if (service->provider == CDN_GITHUB) return cfg->github;
        return cfg->playden;
    }
    return (cfg->steam && steam_cdn_domain(host)) || (cfg->github && github_cdn_domain(host));
}

const char *cdn_provider_name(const char *host)
{
    static const char *const names[] = {"Steam", "GitHub", "Playden", "GOG", "Microsoft"};
    const ServiceProbe *service = service_probe(host);
    if (service) return names[service->provider];
    return github_cdn_domain(host) ? "GitHub" : "Steam";
}
