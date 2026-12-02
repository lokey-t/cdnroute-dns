# CDNRoute DNS v1.1.1

补充了适合首次使用 nanoDNS 的中文说明。程序只有一个 PS5 ELF，包含本机 DNS 代理、Steam 和 GitHub CDN 优选以及 Web 管理页。

## 本次更新

- 详细说明基础 DNS 功能，包括上游转发、域名覆盖、默认 PlayStation 域名屏蔽、例外放行、本机监听和查询日志。
- 分开列出运行必需的上游 ELF 和推荐工具。运行所需的上游 ELF 为 `elfldr-ps5.elf`，可沿用已启动的加载器。FTP ELF 用于按需读取令牌、日志和配置。
- 保留 v1.1 的 DNS 和测速实现。配置与运行数据继续使用 `/data/cdnroute-dns/`。

## 下载和安装

| 附件 | 用途 |
| --- | --- |
| `cdnroute-dns.elf` | 发送到已运行的 elfldr 的 TCP 9021 |
| `cdnroute-dns.zip` | 包含同一个 ELF、中文说明、测试报告和许可证 |
| `SHA256SUMS` | 核对 ELF 和 ZIP 的 SHA-256 |

升级时先停止旧的 DNS 进程，再加载此版。原先已使用 PS5 本机 DNS 的环境可沿用现有设置。[中文安装说明](https://github.com/lokey-t/cdnroute-dns/blob/cdnroute-v1.1.1/README.md) · [上游 elfldr 发布页](https://github.com/ps5-payload-dev/elfldr/releases/tag/v0.28)

## 兼容性和许可

v1.1 已由用户在 **PS5 Slim 13.6** 验证运行正常。v1.1.1 已完成 SDK 交叉编译、宿主机回归测试和产物校验，尚未单独实机复测。

项目沿用 nanoDNS 的 GPL-3.0。[许可证](https://github.com/lokey-t/cdnroute-dns/blob/cdnroute-v1.1.1/LICENSE)
