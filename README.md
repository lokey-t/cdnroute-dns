# CDNRoute DNS for PS5

CDNRoute DNS builds on nanoDNS and adds local Steam and GitHub CDN benchmarks, a Web UI, and embedded TLS trust roots. Load `dist/cdnroute-dns.elf`. It uses `/data/cdnroute-dns/` for all default runtime data.

## nanoDNS base build

**Repository:** https://github.com/drakmor/nanoDNS

**Discord:** https://discord.gg/x2Ppvzwjhm

Minimal PS4/PS5 payload DNS proxy that:

- listens on configurable local IPv4 and IPv6 addresses on port `53`
- applies local IPv4 overrides for domains matching shell-style masks
- forwards all other DNS queries to upstream resolvers from `/data/nanodns/nanodns.ini`
- stores runtime files under `/data/nanodns`
- writes DNS queries and responses to a log file
- can additionally mirror logs to `stdout`/`klog` when `debug=1`
- supports an exceptions block to bypass local overrides for selected domains
- can bind the listening sockets to specific local IPv4 and IPv6 addresses

Upstream resolvers are tried in the order listed in the config. The payload
stops on the first valid response within the configured timeout budget.

## 💜 Support Development

 If you want to support this project, you can donate
 - USDT (TRC-20):  **`TKaUGEwMm9KBXzEoiaaKYBX2yCHAKASW3p`**
 - USDT (ERC-20):  **`0x313dD245dBA957A5560618eA882d08e66aaFb430`**
 - USDC (Solana):  **`5kv7j2RbUGaSP1kU1cZWj9jHH7d6rfvxmK6YXTYbH4um`**

## Build

```sh
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
make basic
```

PS4 build:

```sh
export PS4_PAYLOAD_SDK=/opt/ps4-payload-sdk
make -f Makefile.ps4
```

## Deploy

```sh
"$PS5_PAYLOAD_SDK/bin/prospero-deploy" -h <ps5-ip-or-hostname> -p 9021 nanodns.elf
```

PS4 deploy:

```sh
make -f Makefile.ps4 test PS4_HOST=<ps4-ip-or-hostname>
```

## Config

At startup the payload uses the directory `/data/nanodns`.
The config file path is `/data/nanodns/nanodns.ini`.
If the file does not exist, it creates one with defaults:

```ini
[general]
log=/data/nanodns/nanodns.log
debug=0
quiet=0
bind=127.0.0.1
bind6=::1

[upstream]
server=1.1.1.1
server=8.8.8.8
server=77.88.8.8
timeout_ms=1500

[overrides]
*.playstation.com=0.0.0.0
*.playstation.com.*=0.0.0.0
playstation.com=0.0.0.0
*.playstation.net=0.0.0.0
*.playstation.net.*=0.0.0.0
*.psndl.net=0.0.0.0
playstation.net=0.0.0.0
psndl.net=0.0.0.0
# *.example.com=192.168.0.10
# exact.host.local=10.0.0.42

[exceptions]
feature.api.playstation.com
*.stun.playstation.net
stun.*.playstation.net
ena.net.playstation.net
post.net.playstation.net
gst.prod.dl.playstation.net
# auth.api.playstation.net
# *.allowed.playstation.net
```

Override masks use shell-style wildcard matching with `*`, `?`, bracket classes
like `[abc]`, ranges like `[a-z]`, and negated classes like `[!0-9]`, for example:

- `*.example.com`
- `api??.test.local`
- `exact.host.local`

`debug=0` disables mirrored output to console and `klog`, but the file specified by
`log=` still receives all requests and responses. The log file is overwritten on
each startup.

`quiet=1` disables popup notifications. The default is `quiet=0`, so startup
notifications are shown.

`bind=` sets the local IPv4 address used by the IPv4 listening socket. The default is `127.0.0.1`.
Use `bind=0.0.0.0` to listen on all local IPv4 interfaces.

`bind6=` sets the local IPv6 address used by the IPv6 listening socket. The default is `::1`.
Use `bind6=::` to listen on all local IPv6 interfaces.
Use `bind6=off` to disable the IPv6 listener entirely.

Entries in `[upstream]` are attempted in order. `timeout_ms` is the total time budget
for trying the configured upstream servers for a single query.

Entries in `[exceptions]` are also shell-style masks, one per line. If a query
matches an exception, it is forwarded to upstream DNS and bypasses all local
override rules.

## CDNRoute DNS configuration and deployment

The enhanced PS5 build delivers one `cdnroute-dns.elf` with built-in Steam and GitHub CDN benchmarks, the Web UI, and a Mozilla CA bundle. Existing nanoDNS overrides and exceptions take precedence. GitHub coverage includes Raw, source archives, and public release assets.

Run python3 scripts/build_network.py --sdk "$PS5_PAYLOAD_SDK" and make to build `dist/cdnroute-dns.elf`. The upstream-style build is available with make basic. Load the enhanced ELF via elfldr on TCP 9021 and open the management page at http://PS5_IP:8765. DNS reads `/data/cdnroute-dns/dns.ini` and writes its log under the same directory. Find the local access token in `/data/cdnroute-dns/optimizer/access-token.txt`.

- [中文安装、配置与恢复指南](README_CN.md)
- [Test results](TEST_REPORT.md)
- [Third-party notices](THIRD_PARTY_NOTICES.md)
