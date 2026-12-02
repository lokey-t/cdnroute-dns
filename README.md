# CDNRoute DNS

CDNRoute DNS 是基于 nanoDNS 的 PS5 单 ELF DNS 代理，针对 Steam 游戏内容和 GitHub 下载进行 CDN 节点优选。它使用真实 HTTPS 下载测速，在能够获得更好结果时为相应域名返回经过验证的 IP。实际速度取决于运营商、地区、候选节点和应用的 DNS 缓存。

[下载 v1.1](https://github.com/lokey-t/cdnroute-dns/releases/tag/cdnroute-v1.1) · [全部版本](https://github.com/lokey-t/cdnroute-dns/releases) · [测试报告](TEST_REPORT.md)

## 软件功能与用途

- 在 PS5 本机保留 nanoDNS 的上游转发、域名覆盖、例外规则、默认 PSN 屏蔽规则和日志。
- Steam 侧查询 SteamPipe 目录并使用公开游戏内容分块测速，可用于通过本机 DNS 下载 Steam 内容的 Playden 等应用。
- GitHub 侧覆盖 Raw、源码归档和公开 Release 附件，对应 `raw.githubusercontent.com`、`codeload.github.com` 和 `release-assets.githubusercontent.com`。
- 根据下载速率、成功率、首字节时间和稳定性评分，保留同域备用节点。自动复测、冷却和故障回退用于降低连到慢节点或失效节点的概率。
- Web 管理页支持查看排行、测速历史和日志，以及手动测速、停用优选和恢复常规解析。Web 文件及 TLS 信任根都已内置，日常运行由 PS5 自行完成。

## 支持版本

| 项目 | 版本或验证范围 |
| --- | --- |
| CDNRoute DNS | v1.1，发布资产为 PS5 x86-64 ELF |
| PS5 固件 | PS5 Slim 13.6 已由用户实机验证正常。其他机型或固件待验证 |
| ELF 加载器 | 按 ps5-payload-dev elfldr 的 TCP 9021 协议部署，上游参考版本 v0.28。实机使用的加载器版本暂未记录 |
| PS5 Payload SDK | v0.50，已成功交叉编译 |
| Playden for PS5 | v0.12.0 为源码核对基线。实际下载提速待实机验证 |
| PS4 | 本发布资产面向 PS5。仓库保留上游基础 PS4 构建入口 |

已运行宿主机 DNS、并发 HTTPS、证书拒绝、故障回退和 Web 鉴权测试，并检查了 PS5 ELF 的格式与导入库。详情见 [测试报告](TEST_REPORT.md)。

## 上游 ELF 与所需工具

| 项目 | 用途 | 下载 |
| --- | --- | --- |
| `elfldr-ps5.elf` | 所需上游 ELF，负责接收 TCP 9021 的 PS5 payload。环境已启动 elfldr 时可直接使用 | [elfldr v0.28 发布页](https://github.com/ps5-payload-dev/elfldr/releases/tag/v0.28) · [ELF 下载](https://github.com/ps5-payload-dev/elfldr/releases/download/v0.28/elfldr-ps5.elf) |
| `ftpsrv-ps5.elf` | 可选的文件读取工具，用于读取管理令牌、检查日志或复制自定义 DNS 规则 | [ftpsrv 发布页](https://github.com/ps5-payload-dev/ftpsrv/releases) · [ELF 下载](https://github.com/ps5-payload-dev/ftpsrv/releases/latest/download/ftpsrv-ps5.elf) |
| PS5 Payload SDK | 提供 `prospero-deploy` 发送工具和源码交叉构建环境 | [SDK v0.50](https://github.com/ps5-payload-dev/sdk/releases/tag/v0.50) |
| 同一局域网内的电脑或手机 | 安装时由能向 TCP 9021 发送 ELF 的工具部署。浏览器可用于管理，SHA-256 工具可用于校验发布文件 | [elfldr 上游发送示例](https://github.com/ps5-payload-dev/elfldr#usage-examples) |

原版 nanoDNS 的 DNS 功能已集成到 `cdnroute-dns.elf`。Playden 和 FTP 服务均为按需使用的应用或工具。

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
