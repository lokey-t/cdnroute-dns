# 单文件版测试报告

交叉编译和宿主机验证更新于 2026 年 12 月 7 日。

## 宿主机测试

在 Windows 使用 LLVM 21.1.4、MSYS POSIX 运行时和 OpenSSL 版 libcurl 编译并执行 C 单测和 HTTP/TLS 集成测试。

- 8 路并发传输，校验 Steam 测试内容、GitHub Raw 文本、归档 ZIP 和 Release ZIP、HTTPS Host 和 SNI、证书域名错误与 TLS 超时。
- 测试 GitHub Release URL 仅允许预期的 HTTPS CDN 源，拒绝子串匹配、额外端口及 HTTP。
- 测试 DNS A/AAAA、异常响应、候选排序、同域故障切换与回退、域名白名单、关闭 GitHub 优选后回退、配置损坏与备份。
- 测试 Web 页面资源、安全令牌、来源校验、配置修改、暂停、恢复与重复启动。
- 新增覆盖超过八个 SteamPipe 域名的目录、实际查询域名的去重、GitHub 和 Playden 服务开关，以及商品资料 JSON、图片和未知总长度的 HTTP 分段响应。证书错误或字段不符合的响应进入回退流程。
- 回归测试验证 Steam 下载优选只调整上游原有地址的顺序，保留 CNAME 和 TTL。外部优选 IP、私网地址集、不同 TTL 或截断响应保持原样。SteamPipe 目录探针拒绝空服务器列表。
- 使用本机 UDP 上游复现首选 DNS 不响应的情况。在 600 ms 查询预算内，原版超时，新版约 312 ms 收到备用 DNS 的应答。备用无响应且首选约 431 ms 才回答时，新版仍接受首选应答。所有上游无响应时仍按原总时限结束。
- 本机 HTTPS 测试验证 Steam 加密 DNS 按 RFC 8484 发送二进制查询，保留客户端查询编号，拒绝问题字段不匹配的返回。管理接口验证加密 DNS 的开关和值校验，以及恢复原 DNS 时关闭该开关。
- 本机 UDP 模拟客户端验证后台线程能送回加密 DNS 的应答，也能在加密解析失败时送回常规上游的应答，并在退出时回收线程和监听套接字副本。
- 新建配置默认关闭优选弹窗。验证手动开启通知后，重新读取配置仍保持开启。

## 公开资源验证

- SteamPipe 默认分块收到通过证书校验的 `206` 响应，前缀一致。
- GitHub Raw 返回 `200` 且内容为预期的 UnicodeData 文本，下载到的前缀与程序校验一致。
- GitHub codeload 返回 `200` 和 `application/zip`。固定提交 URL 可访问。
- 公开 SDK Release 下载通过 HTTPS 重定向到 `release-assets.githubusercontent.com`，后者返回 `206`，接收了 1 MiB 的 ZIP 内容。
- 宿主机用优化器的实际 HTTPS 校验逻辑，每个新增服务域名请求三次。15 个域名均通过至少两次，14 个通过三次。GOG 的 `embed.gog.com` 有一次请求失败。
- 用 Playden 请求格式抽样默认七个 SteamPipe 区域。34 个支持 HTTPS 的不同域名均进入 DNS 查询前的候选列表，包括先前因每区八个域名限制而遗漏的七个节点。
- 12 月 5 日用同一公开目录抽样大陆区域编号 46、47、48 和 159。测试网络收到的前列均为东京 SteamCache 节点。默认区域查询有返回阿里云节点并标记为 `https_support=unavailable` 的样本。结果以实际请求时 Valve 的返回为准。

- 优化器用 Playden 的 SteamPipe 目录接口实际验证三次，均返回有效的非空列表。
- 12 月 6 日用新实现分别向 DNSPod 和阿里公共 DNS 查询 `api.steampowered.com`、`st.dl.eccdnx.com`、`dl.steam.clngaa.com` 和 `xz.pphimalayanrt.com`。两家均通过 HTTPS 证书校验，并为全部四个域名返回公开 IPv4 地址。

### Playden v0.12.0 域名核对

| Playden 用途 | 进入优选的域名 |
| --- | --- |
| Steam 安装、更新和现代 Workshop 内容 | `steampipe.akamaized.net`、Valve 的 `*.steamcontent.com` SteamPipe 域名。HTTPS 分块验证通过后才能应用 |
| Steam 商品详情、封面、头像和运行环境 | `store.steampowered.com`、`cdn.cloudflare.steamstatic.com`、`avatars.steamstatic.com`、`api.steampowered.com`、`client-update.akamai.steamstatic.com` |
| Playden 版本、社区和兼容性 | `api.playden.club`、`builds.playden.club`、`github.com`、`api.github.com`、`raw.githubusercontent.com`、`codeload.github.com`、`release-assets.githubusercontent.com` |
| GOG 游戏库页面、资料、构建列表和图片 | `embed.gog.com`、`gamesdb.gog.com`、`content-system.gog.com`、`images.gog.com` |
| Playden 运行库 | `download.microsoft.com`、`download.visualstudio.microsoft.com` |

HTTPS 优选需要能在同一域名验证公开资源。Steam AppInfo 的 `clientconfig.akamai.steamstatic.com` 及 Steam 返回的其他主机、旧版 Workshop 的 `*.steamusercontent.com`、Steam Cloud 临时地址、GOG 私有内容 CDN 和 `auth.gog.com` 使用常规 DNS。Steam CM 的连接地址由服务端目录提供。手机打开的账号页面由手机所在网络解析。应用运行后由第三方游戏或启动器自行发出的请求超出 Playden 原生客户端源码的核对范围。

## PS5 交叉编译

使用 PS5 Payload SDK v0.50、LLVM 21.1.4、curl 8.22.0 和 Mbed TLS 3.6.7 生成 `cdnroute-dns.elf`。核验 ELF64、x86-64 PIE、16 KiB LOAD 段对齐、独立动态表、重定位以及三个 PS5 SPRX 导入。打包时验证独立数据目录和 Mozilla CA 数据。

加密 DNS 版通过 `llvm-readelf` 与构建脚本检查。先前构建出现过 `PT_DYNAMIC` 覆盖范围警告，两个版本均通过独立动态节和重定位节检查。elfldr v0.28 通过 `PT_LOAD` 和重定位节加载 payload。 [elfldr v0.28 加载逻辑](https://github.com/ps5-payload-dev/elfldr/blob/v0.28/elfldr.c#L183-L205)

## PS5 实机验证

用户报告已发布的 v1.1 在 **PS5 Slim 13.6** 实机运行正常。Playden 实机日志中曾出现 SteamPipe 目录超时和 HTTP 游戏清单返回 403。加密 DNS 版已通过宿主机测试和交叉编译，游戏下载仍待在该主机和网络中复测。
