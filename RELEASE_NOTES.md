# CDNRoute DNS v1.2

CDNRoute DNS 是运行在 PS5 本机的 DNS 代理，内置 nanoDNS 域名规则、CDN 优选和 Web 管理页。

## 功能改进

- 新增 **Steam 加密 DNS（DoH）**。Steam API、登录和已识别的下载域名优先使用加密解析。DNSPod 失败后尝试阿里公共 DNS，两者都不可用时回退到已配置的上游。可在 Web 管理页单独开关。
- 改善 Steam 下载的 DNS 兼容性。目录测速使用 Playden 实际调用的 SteamPipe 接口。优选只调整上游已返回的地址顺序，并保留 CNAME、TTL 和其他候选地址。SteamPipe 候选发现不再限制每个区域只取八个域名。
- 修复首选 DNS 不响应时备用 DNS 来不及应答的问题。新版允许备用 DNS 在总时限内开始查询，并继续接收先前上游的应答。
- 扩大 Playden 服务的优选范围，包含 Steam 商品详情与图片、Playden 社区和兼容性资料、GitHub 页面和 API、GOG 资料与图片，以及微软运行库下载。
- 新建配置默认关闭节点发现、测速和切换弹窗。升级保留已有的通知设置。

## 下载与安装

| 附件 | 用途 |
| --- | --- |
| `cdnroute-dns.elf` | 通过已运行的 `elfldr-ps5.elf` 加载到 PS5 的 TCP 9021 |
| `cdnroute-dns.zip` | ELF、中文说明、测试报告和许可证 |
| `SHA256SUMS` | 推荐核对 ELF 和 ZIP 的 SHA-256 |

升级时先停止占用 DNS 53 端口的旧服务，再加载新版。启用 Steam 加密 DNS 后，彻底退出并重开 Playden，让它重新解析节点。

截至本次发布，v1.2 已通过宿主机测试和 PS5 Payload SDK 交叉编译。v1.1 曾在 PS5 Slim 13.6 上运行正常，v1.2 的新增功能及 Playden 下载结果仍待实机复测。

[中文安装与卸载说明](https://github.com/lokey-t/cdnroute-dns/blob/cdnroute-v1.2/README.md#安装与卸载) · [必需的上游 elfldr](https://github.com/ps5-payload-dev/elfldr/releases/tag/v0.28) · [测试报告](https://github.com/lokey-t/cdnroute-dns/blob/cdnroute-v1.2/TEST_REPORT.md)

项目沿用 nanoDNS 的 GPL-3.0。 [许可证](https://github.com/lokey-t/cdnroute-dns/blob/cdnroute-v1.2/LICENSE)
