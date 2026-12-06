# CDNRoute DNS

CDNRoute DNS 是运行在 PS5 本机的 DNS 代理。PS5 和应用访问域名前，会先向 DNS 查询连接地址。将 DNS 指向本软件后，可以统一选择解析服务器、为指定域名设定地址、按规则拦截域名，并为 Steam 下载、GitHub 和 Playden 的部分应用服务使用实测优选的地址。

软件预置部分 Sony 官方 PlayStation 服务和系统更新相关域名的屏蔽规则，帮助降低主机意外连接官方服务或获取系统更新的风险。

[下载 v1.2](https://github.com/lokey-t/cdnroute-dns/releases/tag/cdnroute-v1.2) · [全部版本](https://github.com/lokey-t/cdnroute-dns/releases) · [测试报告](TEST_REPORT.md)

## 软件功能与用途

### 本机 DNS 服务

| 功能 | 实际用途 |
| --- | --- |
| 上游 DNS 转发 | PS5 查询普通网站或服务时，由本机代理依次询问 `dns.ini` 中配置的上游 DNS，并将响应返回给应用。可通过更换上游处理解析失败或慢响应。 |
| 自定义域名地址 | 用 `[overrides]` 为指定域名或通配规则设置 IPv4 地址，例如把 `nas.home.arpa` 指向自家局域网服务器 `192.168.1.10`。 |
| 域名屏蔽 | 可将匹配域名的 IPv4 查询指向 `0.0.0.0`。默认带有 nanoDNS 的部分 PlayStation 和更新相关域名屏蔽规则。命中规则的 PSN 功能可能不可用，规则可自行调整。 |
| 例外放行 | 用 `[exceptions]` 为宽泛的屏蔽规则放行特定域名。命中例外的查询直接交给上游解析。 |
| 本机监听和日志 | 默认在 IPv4 `127.0.0.1` 和 IPv6 `::1` 的 DNS 53 端口监听，可改绑定地址。`dns.log` 记录查询、命中规则及转发结果，用于排查访问故障。 |

这些 DNS 功能包含在同一个 `cdnroute-dns.elf` 中。关闭优选后，本机 DNS 仍会按配置提供服务。

### Steam、GitHub 与 Playden 节点优选

- **Steam 游戏内容**。查询 SteamPipe 目录，使用公开游戏内容分块测试下载速度。通过本机 DNS 下载 Steam 内容的 Playden 等应用，可以在重新解析匹配域名后使用优选地址。
- **Steam 加密 DNS**。Steam API、下载节点及相关域名的地址查询优先通过 HTTPS 发送给公共 DNS，减少普通 DNS 查询在传输中被篡改的机会。Web 管理页可单独控制此功能。
- **Steam 商店与图片**。分别验证商品资料、Steam Web API、封面和背景图、头像，以及 Steam 客户端安装清单。
- **GitHub 与公开下载**。覆盖 Raw、源码归档、公开 Release 附件，同时验证 Playden 仓库页面和 Release API。
- **Playden 应用服务**。验证社区配置和兼容性摘要、Playden 构建列表、GOG 游戏资料与图片、GOG 构建列表以及微软 Visual C++ 安装包。此组可在管理页单独开关。
- **自动切换与回退**。下载速度、成功率、首字节时间和稳定性共同决定评分。程序定期复测，保留同域备用节点，必要时回到常规 DNS。
- **Web 管理**。可查看节点排行、测速历史和日志，并手动测速、分别开关三组服务的优选，或恢复常规解析。页面和 TLS 信任根已内置。

实际下载速度取决于运营商、地区、候选节点和应用自身的 DNS 缓存。

## 支持版本

| 项目 | 版本或验证范围 |
| --- | --- |
| CDNRoute DNS | v1.2，发布资产为 PS5 x86-64 ELF |
| PS5 固件 | 用户报告 v1.1 在 PS5 Slim 13.6 上运行正常。v1.2 的新增功能待实机复测 |
| ELF 加载器 | 按 ps5-payload-dev elfldr 的 TCP 9021 协议部署，上游参考版本 v0.28。实机使用的加载器版本暂未记录 |
| PS5 Payload SDK | v0.50，已成功交叉编译 |
| Playden for PS5 | v0.12.0 为源码核对基线。实际下载提速待实机验证 |
| PS4 | 本发布资产面向 PS5。仓库保留上游基础 PS4 构建入口 |

已运行宿主机 DNS、并发 HTTPS、证书拒绝、故障回退和 Web 鉴权测试，并检查了 PS5 ELF 的格式与导入库。详情见 [测试报告](TEST_REPORT.md)。

## 运行必需的上游 ELF

`elfldr-ps5.elf` 接收 TCP 9021 的 PS5 payload。若当前环境已启动可用的 elfldr，沿用现有加载器即可。[elfldr v0.28 发布页](https://github.com/ps5-payload-dev/elfldr/releases/tag/v0.28) · [ELF 下载](https://github.com/ps5-payload-dev/elfldr/releases/download/v0.28/elfldr-ps5.elf)

## 安装所需工具

准备一台与 PS5 处于同一局域网的设备，以及能向 TCP 9021 发送 ELF 的工具。

## 适合这些使用场景

- 希望 PS5 正常访问其他网络服务，同时屏蔽命中规则的 Sony 官方 PlayStation 和系统更新相关域名，减少误连官方服务或触发系统更新。
- PS5 上下载 Steam 游戏或 GitHub 文件时速度不稳定，希望按实际下载表现优选 CDN 节点。
- 已经在用 nanoDNS，希望继续使用本机 DNS，并把 CDN 优选集成进同一个 ELF。
- 想为局域网服务指定域名地址、按规则屏蔽或放行域名，或者查看 DNS 日志排查解析问题。

安装后，你将获得 PS5 本机 DNS 转发、自定义域名规则、Steam 与 GitHub 自动优选，以及可按需使用的 Web 管理页。DNS 和优选都由 PS5 运行。

## 安装与卸载

（推荐用 `SHA256SUMS` 核对安装包的 SHA-256。）

### 原来已在使用 nanoDNS

#### 安装 CDNRoute DNS

1. **下载并解压 `cdnroute-dns.zip`。**
2. **停止原版 nanoDNS，确认 53 端口空闲。** 如果它随主机启动，先关闭对应的自动加载项，再重启 PS5。
3. **确认 PS5 上的 elfldr 已运行，将 `cdnroute-dns.elf` 发送到 PS5 的 TCP 9021 端口。**
4. **确认 PS5 的 DNS 指向 CDNRoute DNS 的监听地址，默认是 `127.0.0.1`。** 已使用该地址时可沿用现有设置。

#### 卸载并切回 nanoDNS

1. **关闭 CDNRoute DNS 的自动加载项（如果有），重启 PS5。**
2. **重新加载原版 nanoDNS，并确认 PS5 的 DNS 指向原版 nanoDNS 的监听地址。** 如果两者都使用默认的 `127.0.0.1`，可沿用现有设置。[原版 nanoDNS 下载](https://github.com/drakmor/nanoDNS/releases)
3. **删除 `/data/cdnroute-dns/` 和保存在 PS5 上的 `cdnroute-dns.elf`（如果有）。** 如需保留 CDNRoute DNS 的配置或日志，请先备份。原版 nanoDNS 的配置仍在 `/data/nanodns/`。

如希望停止使用本机 DNS，见[完全卸载并恢复普通 DNS](#完全卸载并恢复普通-dns)。

### 原来没有安装 nanoDNS

#### 安装 CDNRoute DNS

1. **记录 PS5 当前的 DNS 设置，下载并解压 `cdnroute-dns.zip`。**
2. **确认 PS5 上的 elfldr 已运行，将 `cdnroute-dns.elf` 发送到 PS5 的 TCP 9021 端口。**
3. **将 PS5 的 DNS 指向 CDNRoute DNS 的监听地址，默认是 `127.0.0.1`。**

#### 卸载 CDNRoute DNS

- **要恢复安装前的 DNS 设置**，按[完全卸载并恢复普通 DNS](#完全卸载并恢复普通-dns)操作。
- **要改用原版 nanoDNS**，按[卸载并切回 nanoDNS](#卸载并切回-nanodns)操作。在第二步下载并加载原版 nanoDNS。

### 完全卸载并恢复普通 DNS

1. **将 PS5 的 DNS 恢复为原先使用的自动 DNS 或手动上游 DNS。** 如果原先使用 `127.0.0.1` 等本机地址，改为自动 DNS 或填入可用的上游地址。
2. **关闭 CDNRoute DNS 的自动加载项（如果有），然后重启 PS5，停止正在运行的 payload。** 如果也打算停用原版 nanoDNS，一并关闭它的自动加载项。
3. **删除 `/data/cdnroute-dns/` 和保存在 PS5 上的 `cdnroute-dns.elf`（如果有）。** 如需保留 CDNRoute DNS 的配置或日志，请先备份。

## 推荐 ELF

需要读取管理令牌、检查日志或复制自定义 DNS 规则时，可按需加载 `ftpsrv-ps5.elf`，用 FTP 客户端连接 PS5 的 TCP 2121。[ftpsrv 发布页](https://github.com/ps5-payload-dev/ftpsrv/releases) · [ELF 下载](https://github.com/ps5-payload-dev/ftpsrv/releases/latest/download/ftpsrv-ps5.elf)

## 实现原理

1. **候选发现**。后台线程从 Valve SteamPipe 目录、指定服务域名和配置的上游 DNS 获取候选 A/AAAA 地址。SteamPipe 采用与 Playden 相同的目录请求格式，交替选取各区域节点。开启 Steam 加密 DNS 时，匹配域名的测速候选优先来自加密解析。实际查询过且尚无可用优选的 SteamPipe 域名可进入下一轮测试。GitHub Release 附件通过公开 SDK 发布页发现。
2. **验证和测速**。小样本初筛后对入选地址请求三次。固定 IP 时保留 HTTP Host、TLS SNI 和证书校验。商品资料等小型 JSON 请求需返回预期字段。图片和安装包使用限量下载，并校验状态、类型和文件头。在流量预算内优先给不同域名安排一轮完整测速。
3. **评分和切换**。同一域名、同一地址族内按下载速率 60%、成功率 20%、首字节延迟 10%、稳定性 10% 评分，保留至多五个候选。主动切换受优势阈值和冷却时间限制，检测到故障时尝试备用或恢复上游解析。
4. **DNS 回答**。nanoDNS 原有覆盖和例外优先。Steam 加密 DNS 开启时，独立线程先查询 DNSPod，失败后查询阿里公共 DNS，两者都不可用时回退 `dns.ini` 中配置的上游。优选 IP 在响应列表中时才调整顺序，并保留其余地址、CNAME 和 TTL。其他参与优选的服务可从内存直接回答。DNS 请求无需等待后台测速。自动测速会根据可用的接口流量统计避开繁忙时段。

优选影响经本服务解析且完成验证的域名。已有连接和应用缓存要等到重新解析才会切换。Steam 登录和 SteamPipe 目录共用 `api.steampowered.com`，该域名使用公开 API 样本测速，程序无需读取登录请求。Steam CM、Steam Cloud 的动态地址、Workshop 旧版 UGC、缺少稳定公开样本的 Steam AppInfo 和 GOG 验证或私有内容地址，继续使用常规 DNS。详细覆盖见 [测试报告](TEST_REPORT.md)。

### Playden 下载失败

1. **在管理页开启 Steam 加密 DNS 并保存，彻底退出再重新打开 Playden，重试同一个游戏。** Playden 可能会缓存此前的解析地址。
2. **确认 `dns.log` 中 Steam 请求的 `response via=`。** `doh:doh.pub` 或 `doh:dns.alidns.com` 表示使用了加密解析。上游 IP 地址表示查询走了常规 DNS。可单独关闭 Steam 优选，保留加密 DNS，以排查地址排序的影响。

如果一直没有下载进度，可用 Playden 的 **Settings → Web access → Logs** 导出报告，查看 `install.log` 最后停在哪一步。CDNRoute DNS 的 `/data/cdnroute-dns/dns.log` 可对照同一时间是否有上游超时。首选 DNS 一直未返回时，备用 DNS 会在查询总时限前开始工作。首选 DNS 的较慢响应仍可在总时限内使用。

项目没有中国大陆 IP 屏蔽规则。Valve 目录按请求返回候选，区域编号无法保证返回指定城市的节点。目录中声明仅支持 HTTP 的节点不参与 HTTPS 测速。加密 DNS 可以保护域名查询，Playden 发往该节点的清单请求仍使用目录指定的协议。如果日志继续出现 `https=0` 和 `manifest unavailable http=403`，还需要排查目录选出的下载节点和 HTTP 路径。

## 配置和恢复

| 路径 | 用途 |
| --- | --- |
| `/data/cdnroute-dns/dns.ini` | DNS 监听地址、上游、覆盖及例外 |
| `/data/cdnroute-dns/dns.log` | DNS 查询日志 |
| `/data/cdnroute-dns/optimizer/config.json` | CDN 开关、测速预算、发现专用 DNS 和管理地址 |
| `/data/cdnroute-dns/optimizer/` | 节点信息、历史、备份、测速日志和管理令牌 |

默认使用 8 个工作线程、最多 64 个域名/IP 对、每轮 64 MiB 应用层样本预算和 30 分钟复测间隔。IPv6 候选默认关闭。配置文件缺失时自动生成。自定义 DNS 日志可指定新版目录中的 `.log` 文件名。

节点发现、测速结果和故障切换的 PS5 弹窗默认关闭，通过 `config.json` 中的 `notifications` 控制。升级时保留该项已有设置。日志可继续在管理页查看。

- **恢复原 DNS**会关闭优选覆盖和 Steam 加密 DNS，让查询按 `dns.ini` 和常规上游处理。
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
