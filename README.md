# CDNRoute DNS

CDNRoute DNS 是运行在 PS5 本机的 DNS 代理。PS5 和应用访问域名前，会先向 DNS 查询连接地址。将 DNS 指向本软件后，可以统一选择解析服务器、为指定域名设定地址、按规则拦截域名，并对 Steam 和 GitHub 下载使用实测优选的 CDN 节点。

[下载 v1.1.1](https://github.com/lokey-t/cdnroute-dns/releases/tag/cdnroute-v1.1.1) · [全部版本](https://github.com/lokey-t/cdnroute-dns/releases) · [测试报告](TEST_REPORT.md)

## 软件功能与用途

### 本机 DNS 服务

| 功能 | 实际用途 |
| --- | --- |
| 上游 DNS 转发 | PS5 查询普通网站或服务时，由本机代理依次询问 `dns.ini` 中配置的上游 DNS，并将响应返回给应用。可通过更换上游处理解析失败或慢响应。 |
| 自定义域名地址 | 用 `[overrides]` 为指定域名或通配规则设置 IPv4 地址，例如把 `nas.home.arpa` 指向自家局域网服务器 `192.168.1.10`。 |
| 域名屏蔽 | 可将匹配域名的 IPv4 查询指向 `0.0.0.0`。默认带有 nanoDNS 的部分 PlayStation 和更新相关域名屏蔽规则。命中规则的 PSN 功能可能不可用，规则可自行调整。 |
| 例外放行 | 用 `[exceptions]` 为宽泛的屏蔽规则放行特定域名。命中例外的查询直接交给上游解析。 |
| 本机监听和日志 | 默认在 IPv4 `127.0.0.1` 和 IPv6 `::1` 的 DNS 53 端口监听，可改绑定地址。`dns.log` 记录查询、命中规则及转发结果，用于排查访问故障。 |

这些 DNS 功能包含在同一个 `cdnroute-dns.elf` 中。在管理页关闭 Steam 和 GitHub 优选后，本机 DNS 仍会按配置提供服务。

### Steam 和 GitHub 下载节点优选

- **Steam 游戏内容**。查询 SteamPipe 目录，使用公开游戏内容分块测试下载速度。通过本机 DNS 下载 Steam 内容的 Playden 等应用，可以在重新解析匹配域名后使用优选地址。
- **GitHub 下载**。覆盖 Raw、源码归档和公开 Release 附件，分别测试 `raw.githubusercontent.com`、`codeload.github.com` 和 `release-assets.githubusercontent.com`。
- **自动切换与回退**。下载速度、成功率、首字节时间和稳定性共同决定评分。程序定期复测，保留同域备用节点，必要时回到常规 DNS。
- **Web 管理**。可查看节点排行、测速历史和日志，并手动测速、分别开关两个服务的优选，或恢复常规解析。页面和 TLS 信任根已内置。

实际下载速度取决于运营商、地区、候选节点和应用自身的 DNS 缓存。

## 支持版本

| 项目 | 版本或验证范围 |
| --- | --- |
| CDNRoute DNS | v1.1.1，发布资产为 PS5 x86-64 ELF |
| PS5 固件 | 用户报告 v1.1 在 PS5 Slim 13.6 上运行正常。v1.1.1 保持同一 DNS 和测速实现，尚未单独实机复测 |
| ELF 加载器 | 按 ps5-payload-dev elfldr 的 TCP 9021 协议部署，上游参考版本 v0.28。实机使用的加载器版本暂未记录 |
| PS5 Payload SDK | v0.50，已成功交叉编译 |
| Playden for PS5 | v0.12.0 为源码核对基线。实际下载提速待实机验证 |
| PS4 | 本发布资产面向 PS5。仓库保留上游基础 PS4 构建入口 |

已运行宿主机 DNS、并发 HTTPS、证书拒绝、故障回退和 Web 鉴权测试，并检查了 PS5 ELF 的格式与导入库。详情见 [测试报告](TEST_REPORT.md)。

## 运行必需的上游 ELF

`elfldr-ps5.elf` 接收 TCP 9021 的 PS5 payload。若当前环境已启动可用的 elfldr，沿用现有加载器即可。[elfldr v0.28 发布页](https://github.com/ps5-payload-dev/elfldr/releases/tag/v0.28) · [ELF 下载](https://github.com/ps5-payload-dev/elfldr/releases/download/v0.28/elfldr-ps5.elf)

## 安装所需工具

使用处于同一局域网的电脑和能向 TCP 9021 发送 ELF 的工具。例如 Windows PowerShell，或 PS5 Payload SDK 提供的 `prospero-deploy`。SHA-256 工具用于核对下载，浏览器用于按需打开管理页。[SDK v0.50](https://github.com/ps5-payload-dev/sdk/releases/tag/v0.50) · [elfldr 上游发送示例](https://github.com/ps5-payload-dev/elfldr#usage-examples)

## 安装与升级

1. 下载 `cdnroute-dns.zip`、`SHA256SUMS`。解压前可用 `sha256sum -c SHA256SUMS --ignore-missing` 校验已下载的文件。Windows 可用 `Get-FileHash .\cdnroute-dns.zip -Algorithm SHA256` 核对。
2. 如果主机正运行旧 nanoDNS、上一版独立优化器或旧版改版，先停止对应程序或移除自动加载项后重启。避免同时启动两个监听 53 端口的 DNS 服务。
3. 确认 PS5 的 elfldr 已在 TCP 9021 运行，将 `cdnroute-dns.elf` 发给 PS5。使用 SDK 的例子如下。将 `PS5_IP` 设为主机的局域网地址。

   ~~~sh
   "$PS5_PAYLOAD_SDK/bin/prospero-deploy" -h "$PS5_IP" -p 9021 cdnroute-dns.elf
   ~~~

   Windows PowerShell 也可以从解压目录直接发送 ELF。将示例 IP 替换为 PS5 地址。

   ~~~powershell
   $ps5Ip = "192.168.1.120"
   $elf = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath ".\cdnroute-dns.elf").Path)
   $client = [Net.Sockets.TcpClient]::new($ps5Ip, 9021)
   try { $client.GetStream().Write($elf, 0, $elf.Length) }
   finally { $client.Dispose() }
   ~~~

4. PS5 已使用本机环回 DNS 时，可沿用原设置。首次使用时，确认 PS5 的 DNS 指向 CDNRoute DNS 的监听地址，默认 IPv4 为 `127.0.0.1`。程序启动后会自动创建配置并开始优选。
5. 需要管理时，从 PS5 读取 `/data/cdnroute-dns/optimizer/access-token.txt`，用同一可信局域网内的浏览器访问 `http://PS5_IP:8765`，输入令牌。令牌每次加载 ELF 时刷新。此步骤可跳过，自动优选会继续运行。

Web 管理服务使用 HTTP。将 8765 留在可信局域网内。如果要保留原版的自定义规则，可在首次启动前创建 `/data/cdnroute-dns/`，把旧版的 `nanodns.ini` 复制到该目录并命名为 `dns.ini`。来自旧目录的日志路径会使用新版默认日志设置。

## 推荐 ELF

需要读取管理令牌、检查日志或复制自定义 DNS 规则时，可按需加载 `ftpsrv-ps5.elf`，用 FTP 客户端连接 PS5 的 TCP 2121。[ftpsrv 发布页](https://github.com/ps5-payload-dev/ftpsrv/releases) · [ELF 下载](https://github.com/ps5-payload-dev/ftpsrv/releases/latest/download/ftpsrv-ps5.elf)

## 实现原理

1. **候选发现**。后台线程从 Valve SteamPipe 目录、指定 CDN 域名和配置的上游 DNS 获取候选 A/AAAA 地址。GitHub Release 测速只接受来自公开 SDK 发布下载页且指向指定 HTTPS CDN 的重定向。
2. **验证和测速**。小样本初筛后对入选地址重复下载三次。固定连接 IP 时保留原域名、HTTP Host、TLS SNI 和完整证书验证。程序检查 HTTP 状态、内容类型和预期内容片段。线程数、样本大小和流量预算均可配置。
3. **评分和切换**。同一域名、同一地址族内按下载速率 60%、成功率 20%、首字节延迟 10%、稳定性 10% 评分，保留至多五个候选。主动切换受优势阈值和冷却时间限制，检测到故障时尝试备用或恢复上游解析。
4. **DNS 回答**。nanoDNS 原有覆盖和例外优先。白名单域名有仍有效的优选地址时，从内存回答。无优选、锁繁忙或覆盖关闭时按原有流程向上游转发。DNS 请求无需等待后台测速。自动测速会根据可用的接口流量统计避开繁忙时段。

优选影响经本服务解析的匹配 CDN 域名。已有连接和应用缓存要等到重新解析才会切换。GitHub 网页、API、登录域名及其他普通域名继续按常规规则解析。

## 配置和恢复

| 路径 | 用途 |
| --- | --- |
| `/data/cdnroute-dns/dns.ini` | DNS 监听地址、上游、覆盖及例外 |
| `/data/cdnroute-dns/dns.log` | DNS 查询日志 |
| `/data/cdnroute-dns/optimizer/config.json` | CDN 开关、测速预算、发现专用 DNS 和管理地址 |
| `/data/cdnroute-dns/optimizer/` | 节点信息、历史、备份、测速日志和管理令牌 |

默认使用 8 个工作线程、最多 64 个域名/IP 对、每轮 64 MiB 应用层样本预算和 30 分钟复测间隔。IPv6 候选默认关闭。配置文件缺失时自动生成。自定义 DNS 日志可指定新版目录中的 `.log` 文件名。

- **恢复原 DNS**会关闭优选覆盖，让查询按 `dns.ini` 和常规上游处理。
- **暂停测速**会取消测速和定时健康检查。**开始测速**可恢复并立即请求一轮测试。
- **停止优化器**会关闭测速及 Web 管理，基础 DNS 继续运行。重新加载 ELF 可恢复管理页。

## 源码构建

Linux 构建使用 Clang/LLD/LLVM 18、Make、CMake、Ninja、Python 3、OpenSSL 和 libcurl 开发包。Windows 可使用 [构建脚本](scripts/build_ps5_windows.ps1)、LLVM 21、CMake、Ninja 和 SDK v0.50。

~~~sh
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
export LLVM_CONFIG="$(command -v llvm-config-18)"
make -f optimizer.mk host-test
python3 scripts/build_network.py --sdk "$PS5_PAYLOAD_SDK"
make
python3 scripts/package.py
(cd dist && sha256sum -c SHA256SUMS)
~~~

## 上游软件与许可证

- **nanoDNS** 提供 DNS 代理基础。CDNRoute DNS 基于主线提交 `fc48a51`，该提交以 nanoDNS 0.4 为基础。[上游仓库](https://github.com/drakmor/nanoDNS) · [基线提交](https://github.com/drakmor/nanoDNS/commit/fc48a51c26e8faa3bb386f912c7c96a9d1f1745e)
- **PS5 Payload SDK / elfldr** 提供目标 SDK 和 ELF 部署接口。[SDK](https://github.com/ps5-payload-dev/sdk) · [elfldr](https://github.com/ps5-payload-dev/elfldr)
- **Playden for PS5** 提供 PS5 Steam 下载实现与网络库适配参考。项目复用其 PS5 curl 补丁，HTTPS 库使用 curl、Mbed TLS 和 Mozilla CA。[Playden 0.12.0](https://github.com/leolobato/playden-ps5/releases/tag/v0.12.0) · [第三方声明](THIRD_PARTY_NOTICES.md)

项目沿用 nanoDNS 的 **GNU General Public License v3.0（GPL-3.0）**，保留上游 [LICENSE](LICENSE)。第三方组件的许可及声明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
