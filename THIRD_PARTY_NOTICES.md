# Third-party notices

- nanoDNS by Drakmor is the upstream project. This branch retains its license and history. [nanoDNS main baseline](https://github.com/drakmor/nanoDNS/commit/fc48a51c26e8faa3bb386f912c7c96a9d1f1745e)
- cJSON v1.7.19 is vendored under the MIT license. [cJSON source](https://github.com/DaveGamble/cJSON/tree/v1.7.19)
- The PS5 build uses curl 8.22.0 and Mbed TLS 3.6.7 with Playden's published PS5 patch series at the v0.12.0 release commit. [Playden network build](https://github.com/leolobato/playden-ps5/tree/v0.12.0/scripts/network-deps) · [curl](https://github.com/curl/curl/tree/curl-8_22_0) · [Mbed TLS](https://github.com/Mbed-TLS/mbedtls/tree/mbedtls-3.6.7)
- The Mozilla CA extract maintained by curl supplies HTTPS trust roots. [CA extract](https://curl.se/docs/caextract.html)
- PS5 Payload SDK v0.50 supplies target headers, runtime objects and library import stubs. [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk/tree/v0.50)
- Discovery uses Valve's SteamPipe directory. The test sample URL was found in a public log and verified with an HTTPS partial transfer. The sample is fetched directly from the CDN at runtime. [Valve SteamPipe](https://partner.steamgames.com/doc/sdk/uploading) · [Public chunk URL](https://github.com/lancachenet/monolithic/issues/207)
