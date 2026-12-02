# CDNRoute DNS v1.1

CDNRoute DNS 的首次发行。它是运行在 PS5 本机的 DNS 代理，单个 ELF 内置 DNS 服务、Steam 和 GitHub CDN 优选、Web 管理页与 TLS 信任根。

## 功能

- 将普通 DNS 查询按配置转发到上游。支持自定义域名地址、域名屏蔽、例外放行和 DNS 查询日志。
- 默认在本机 IPv4 和 IPv6 的 53 端口监听。预置部分 PlayStation 和更新相关域名的屏蔽规则，并支持调整。
- 使用真实 HTTPS 下载测试 Steam 游戏内容和 GitHub Raw、源码归档及公开 Release 附件的 CDN 节点。按域名和地址族选择地址，定期复测，并在故障时尝试备用节点或恢复普通解析。
- Web 管理页可查看节点排行、测速历史和日志，以及手动测速、开关优选和恢复常规 DNS。

## 下载与安装

| 附件 | 用途 |
| --- | --- |
| `cdnroute-dns.elf` | 通过已运行的 `elfldr-ps5.elf` 发送到 PS5 的 TCP 9021 |
| `cdnroute-dns.zip` | 同一个 ELF、中文说明、测试报告和许可证 |
| `SHA256SUMS` | 核对 ELF 和 ZIP 的 SHA-256 |

已有 DNS 服务使用 53 端口时，先停止该服务。CDNRoute DNS 默认将配置和日志保存在 `/data/cdnroute-dns/`。需要管理时，在可信局域网浏览器打开 `http://PS5_IP:8765`，从 `/data/cdnroute-dns/optimizer/access-token.txt` 读取令牌。

[中文安装说明](https://github.com/lokey-t/cdnroute-dns/blob/cdnroute-v1.1/README.md) · [必需的上游 elfldr](https://github.com/ps5-payload-dev/elfldr/releases/tag/v0.28)

## 兼容性和许可证

用户报告 **PS5 Slim 13.6** 实机运行正常。已完成 PS5 SDK 交叉编译、宿主机回归测试和发布包校验。其他固件待验证。

项目沿用 nanoDNS 的 GPL-3.0。[许可证](https://github.com/lokey-t/cdnroute-dns/blob/cdnroute-v1.1/LICENSE)
