# PS5 Steam CDN Optimizer

这是 nanoDNS 的 PS5 功能分支。优化器在主机内完成 SteamPipe 节点发现、HTTPS 测速、IP 优选和复测。nanoDNS 在已有覆盖与例外规则之后使用同域名的新鲜结果。

## 安装

1. 用 `SHA256SUMS` 核对 `steam-cdn-optimizer.zip`，然后解压。包内包含 `nanodns.elf`、`steam-cdn-optimizer.elf` 和 `cacert.pem`。
2. 在 PS5 上创建 `/data/steam-cdn-optimizer/`，将 `cacert.pem` 传到该目录。保留 PS5 当前 DNS 设置和 `/data/nanodns/nanodns.ini`。如果 PS5 已使用 nanoDNS 的环回地址（通常为 `127.0.0.1`），沿用即可。其余环境可按 nanoDNS 的上游说明部署，或者使用独立测速功能。
3. 使用现有加载器启用 elfldr。如果旧版 nanoDNS 正在监听 53，重启后停用旧版 nanoDNS 自动加载项，再加载本分支的 `nanodns.elf`。每次引导只加载一个 nanoDNS 实例。
4. 通过 ELF 发送器将 `steam-cdn-optimizer.elf` 发到 PS5 TCP 9021。也可以从安装了 SDK 的终端发送两个文件。

   ~~~sh
   "$PS5_PAYLOAD_SDK/bin/prospero-deploy" -h "$PS5_IP" -p 9021 dist/nanodns.elf
   "$PS5_PAYLOAD_SDK/bin/prospero-deploy" -h "$PS5_IP" -p 9021 dist/steam-cdn-optimizer.elf
   ~~~

5. 用有权限的 PS5 文件管理器读取 `/data/steam-cdn-optimizer/access-token.txt`，然后在同一可信局域网的浏览器打开 `http://PS5_IP:8765` 并粘贴令牌。每次加载会生成新令牌，文件权限为 `0600`。管理服务使用 HTTP，请勿将 8765 转发到互联网。
6. 首轮测速结束后，在「已选节点」查看各域名的结果。Playden 通过该 PS5 使用 nanoDNS 且重新解析相同 CDN 域名时即可收到优选地址。Playden 0.12 自带「下载服务器」选项负责选择 CDN 域名。选择 `Fastest` 时，它还会用实际游戏分块比较下载源。

## 运行与恢复

- 「恢复原 DNS」会持久关闭优选覆盖，并清空优化器的 `active.rules`。nanoDNS 随后的查询按原 INI 和上游处理。覆盖 TTL 最长 15 秒，客户端自己的解析缓存可能保留更久。
- 「安全退出」会停止测速、关闭 Web 服务并清除优选规则。异常退出后，已写入的规则在租约到期时失效。请保持 PS5 系统时钟准确。
- 「暂停测速」取消当前测速并暂停自动测速与健康检查。「开始测速」解除暂停并请求一轮测试。关闭自动复测后仍可手动测试。
- 自动测速采样活跃接口的接收字节数。高于约 256 KiB/s 时延后自动测速和健康检查 15 秒。这是整机流量指标，依赖固件返回接口计数。对测速开始后的新下载，可用 Web 手动暂停。
- 覆盖优先级低于 nanoDNS 的既有覆盖和例外，只用于已验证的 Steam 内容 CDN 域名及地址族。原有 PSN 规则及登录域名继续走原有逻辑。

## 配置

缺少 `config.json` 时自动生成。Web 更新前写 `backup/config.previous.json`。损坏的普通配置会备份到 `backup/config.invalid.json`，然后生成禁用覆盖的默认配置。手工编辑时请先停止优化器。

| 字段 | 默认值 | 用途 |
| --- | --- | --- |
| `workers`、`candidates` | `8`、`64` | 工作线程数与域名/IP 对上限 |
| `tcp_ms`、`http_ms` | `3000`、`10000` | 连接预算与单次请求总预算 |
| `sample_bytes`、`budget_bytes` | `524288`、`67108864` | 单次样本大小与每轮样本总预算 |
| `interval_s`、`health_s`、`cooldown_s` | `1800`、`60`、`300` | 自动复测、健康检查与主动切换间隔 |
| `upstream_dns` | `["1.1.1.1","8.8.8.8"]` | 优化器发现专用的数字 DNS 地址 |
| `cell_ids` | `[9,33,32,8,35,34,0]` | 查询台湾、香港、日本、韩国、新加坡、泰国和默认区域。Valve 可能返回其他地区的节点 |
| `automatic`、`overlay`、`notifications` | `true` | 自动复测、发布规则、通知 |
| `ipv6` | `false` | 可选 AAAA 发现、测速和覆盖 |
| `web_bind`、`web_port` | `"0.0.0.0"`、`8765` | 管理服务地址和端口 |
| `ca_file` | `/data/steam-cdn-optimizer/cacert.pem` | HTTPS 信任根 |
| `sample_path` | `/depot/228983/chunk/664e2e318c697aa4f47e4bf517c0b9d682fb43d8` | 可替换为公开、足够长且返回匹配 `x-content-sha` 的 SteamPipe 分块 |

`servers.json` 和 `best_ips.json` 记录最近一轮候选、各组排名和当前索引。`history.json` 保留最近 32 轮。`optimizer.log` 在约 128 KiB 时轮转。`backup/active.previous.rules` 保存上一次非空覆盖。Web 静态文件嵌入 ELF。样本预算针对应用层下载内容，实际网络流量还包括请求头、TLS、传输开销及中止前已进入缓冲区的数据。

## 实现与适用范围

- 从 Valve 的 `GetServersForSteamPipe` 获取候选主机，使用 `vhost` 作为实际内容域名。多个上游独立查 A/AAAA，去重并过滤非公网地址。优先选择目录中带可识别亚洲机房代码的节点。缓存机房代码表示推断地区，供应商的 Anycast 节点通常显示未知。
- 初筛后进行 3 次较大样本下载。固定目标 IP 时，libcurl 保留 Host、SNI 和完整证书校验。样本须满足响应类型、长度及摘要头或已验证的固定前缀。
- 在同域名、同地址族内归一化，综合下载速度 60%、成功率 20%、TTFB 10%、稳定性 10%。每组保留至多 5 个。主动切换要求提高至少 5 分且经过冷却期。健康检查失败时尝试同组备用，全部失效时停止发布该组覆盖。
- DNS 更新要等应用重新解析才影响新连接。同一域名只有一个实测 IP 时，故障后会回到普通 DNS。样本验证 CDN 的通用内容服务能力，实际游戏下载表现需用真实 PS5 验证。

## 构建

在 Linux 安装 LLVM/Clang/LLD 18、CMake、Ninja、Make、libcurl 开发包、OpenSSL 和 Python 3。GitHub Actions 固定使用 PS5 Payload SDK v0.50。

~~~sh
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
export LLVM_CONFIG=llvm-config-18
make -f optimizer.mk host-test
python3 scripts/build_network.py --sdk "$PS5_PAYLOAD_SDK"
make optimizer
make
cp nanodns.elf dist/
python3 scripts/package.py
(cd dist && sha256sum -c SHA256SUMS)
~~~

构建时使用 Playden 的 curl/Mbed TLS 移植补丁。运行时依赖和许可见 [第三方说明](THIRD_PARTY_NOTICES.md)，验证范围见 [测试报告](TEST_REPORT.md)。
