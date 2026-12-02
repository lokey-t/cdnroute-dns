# CDNRoute DNS

CDNRoute DNS 源自 nanoDNS，是 PS5 单文件改版，内置 Steam 和 GitHub CDN 发现、HTTPS 测速、IP 优选、Web 管理及 TLS 信任根。运行时只加载 `cdnroute-dns.elf`。

## 安装与升级

1. 下载 `cdnroute-dns.zip`，用 `SHA256SUMS` 校验并解压。发送包内的 `cdnroute-dns.elf` 即可，页面和 CA 都已内置。
2. 如果主机已运行旧 nanoDNS 或上一版独立优化器，先停止它们。最简单的方式是移除旧自动加载项后重启，然后只加载此版 `cdnroute-dns.elf`。PS5 原有的环回 DNS 设置可以继续使用。新版会创建独立的 `/data/cdnroute-dns/dns.ini`。
3. 确认 elfldr 已运行，将 `cdnroute-dns.elf` 发送到 PS5 的 TCP 9021。通过 PS5 Payload SDK 部署时可以运行：

   ~~~sh
   "$PS5_PAYLOAD_SDK/bin/prospero-deploy" -h "$PS5_IP" -p 9021 dist/cdnroute-dns.elf
   ~~~

4. 如果 PS5 原本就使用 nanoDNS 的环回地址，沿用即可。首次使用 nanoDNS 时，先在 PS5 网络设置中确认解析请求会发给 nanoDNS（默认监听 `127.0.0.1` 和 `::1`）。改版不会自动改写 PS5 网络设置。
5. 用有权限的文件管理器读取 `/data/cdnroute-dns/optimizer/access-token.txt`，从可信局域网打开 `http://PS5_IP:8765` 后输入令牌。令牌每次启动更新，文件权限为 `0600`。管理页使用 HTTP，端口 8765 应留在可信局域网内。

## 支持范围

| 服务 | 使用的测速资源与覆盖范围 |
| --- | --- |
| Steam | Valve SteamPipe 目录发现的 SteamCache 和 HTTPS CDN，以及已知供应商域名。使用无登录要求的公开 SteamPipe 分块测量真实下载 |
| GitHub Raw | `raw.githubusercontent.com` 的固定版本 UnicodeData 文件 |
| GitHub 源码归档 | `codeload.github.com` 的固定 PS5 SDK 源码 ZIP |
| GitHub Release | 通过公开 PS5 SDK Release 动态获取重定向，在 `release-assets.githubusercontent.com` 测量下载 |

每条覆盖绑定到通过验证的原始域名和地址族。保持 HTTP Host、TLS SNI、证书检查与内容检查。GitHub 网页、API 和登录相关域名使用原有解析。Playden 和主机上的其他应用必须查询此次测试匹配的域名，并使用 nanoDNS，才能收到优选地址。已有连接与应用缓存需等到重新解析才会更新。

## 管理与恢复

- 在 8765 页面查看每个服务的排名、速度、延迟、TLS 时间、成功率、历史与日志。Steam 和 GitHub 可分别禁用。
- 「恢复原 DNS」关闭覆盖并清除优化规则。nanoDNS 此后按原有 INI 和上游处理。原有覆盖规则和例外始终优先，包含已有 PSN 屏蔽规则。已缓存的回答可能要等 TTL 或应用缓存到期。
- 「停止优化器」关闭优化服务与管理页，nanoDNS 继续提供常规 DNS。重新加载改版后可再次使用管理页。
- 「暂停测速」取消当前测速和定时健康检查，「开始测速」立即请求一轮。默认启动并定期测速。
- 自动测速在活跃接口接收速率高于约 256 KiB/s 时延后 15 秒。是否能读取流量计数取决于固件。手动测速可用页面暂停。

## 配置与数据

所有默认运行数据位于 `/data/cdnroute-dns/`。配置缺失时自动生成。

| 路径 | 用途 |
| --- | --- |
| `/data/cdnroute-dns/dns.ini` | DNS 监听地址、上游、PSN 覆盖与例外规则 |
| `/data/cdnroute-dns/dns.log` | DNS 查询和转发日志 |
| `/data/cdnroute-dns/optimizer/` | 测速配置、优选结果、历史、日志、备份和管理令牌 |

如果想沿用原版 nanoDNS 的自定义规则，可在加载前将旧 `nanodns.ini` 复制为新版目录的 `dns.ini`。复制来的旧日志路径会回到新版默认日志文件。自定义日志可使用新版目录内的 `.log` 文件名。内置 CA 无需单独安装。

| 字段 | 默认值 | 用途 |
| --- | --- | --- |
| `steam`、`github`、`overlay` | `true` | 启用 Steam、GitHub、发布优选地址 |
| `workers`、`candidates` | `8`、`64` | 工作线程数与候选域名/IP 对上限 |
| `tcp_ms`、`http_ms` | `3000`、`10000` | 连接预算与单次请求总预算 |
| `sample_bytes`、`budget_bytes` | `524288`、`67108864` | 单次样本大小与每轮应用层样本预算 |
| `interval_s`、`health_s`、`cooldown_s` | `1800`、`60`、`300` | 定时复测、健康检查与主动切换间隔 |
| `upstream_dns` | `["1.1.1.1","8.8.8.8"]` | 发现专用数字 DNS 地址。PS5 和 nanoDNS 原有上游配置独立保留 |
| `cell_ids` | `[9,33,32,8,35,34,0]` | SteamPipe 亚洲区域优先与默认区域查询 |
| `automatic`、`notifications` | `true` | 自动复测、通知。nanoDNS 的安静模式优先 |
| `ipv6` | `false` | 可选候选 AAAA 查询、测速和覆盖 |
| `web_bind`、`web_port` | `"0.0.0.0"`、`8765` | Web 管理绑定地址和端口 |
| `ca_file` | 空字符串 | 使用内置的 Mozilla CA 包，可指定自定义文件 |
| `sample_path` | `/depot/228983/chunk/664e2e318c697aa4f47e4bf517c0b9d682fb43d8` | SteamPipe 样本，独立于 GitHub 样本 |

`active.rules` 是部分运行状态的诊断快照。实际 DNS 查询直接读取进程中经过校验的选择。`servers.json`、`best_ips.json`、`history.json` 和 `optimizer.log` 用于诊断。`history.json` 保留 32 轮，日志约 128 KiB 轮转。`backup/` 保留配置与规则快照。

## 构建与验证

在 Linux 安装 LLVM/Clang/LLD 18、Make、CMake、Ninja、Python 3、OpenSSL 和 libcurl 开发包，安装 PS5 Payload SDK v0.50。运行：

~~~sh
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
export LLVM_CONFIG=llvm-config-18
make -f optimizer.mk host-test
python3 scripts/build_network.py --sdk "$PS5_PAYLOAD_SDK"
make
python3 scripts/package.py
(cd dist && sha256sum -c SHA256SUMS)
~~~

Windows 可用 `scripts/build_ps5_windows.ps1`，配合 PS5 Payload SDK v0.50、CMake、Ninja 和 LLVM 21。GitHub Actions 会执行宿主机测试、ELF 验证和打包。`cdnroute-v*` 标签用于发布。基础 PS5 nanoDNS 构建使用 `make basic`，PS4 构建继续使用 `Makefile.ps4`。

[测试报告](TEST_REPORT.md) · [第三方说明](THIRD_PARTY_NOTICES.md)
