# CDNRoute DNS v1.1

首个公开版本。一个 PS5 ELF 集成 nanoDNS、Steam 和 GitHub CDN 优选、Web 管理和 TLS 信任根。默认运行目录为 `/data/cdnroute-dns/`。

## 主要功能

- 在 PS5 本机发现并实际下载测试 SteamPipe 和 GitHub Raw、源码归档、公开 Release CDN 节点。
- 按域名、地址族和实测结果选取地址，并支持自动复测、备用候选和故障回退。
- 延续 nanoDNS 的常规转发、覆盖与例外规则。管理页支持查看结果、手动测速、开关优选和恢复常规解析。

## 下载和安装

| 文件 | 内容 |
| --- | --- |
| `cdnroute-dns.elf` | 通过已运行的 PS5 elfldr TCP 9021 发送的单一 payload |
| `cdnroute-dns.zip` | 同一个 ELF、中文说明、测试报告及许可证 |
| `SHA256SUMS` | ELF 和 ZIP 的 SHA-256 校验值 |

升级时先停止旧 DNS 服务或旧优化器，再加载此版。PS5 原先已使用本机环回 DNS 时，可沿用现有设置。需使用管理页时，从 `/data/cdnroute-dns/optimizer/access-token.txt` 读取令牌，打开 `http://PS5_IP:8765`。

[中文安装说明](https://github.com/lokey-t/cdnroute-dns/blob/cdnroute-v1.1/README.md) · [上游 elfldr v0.28](https://github.com/ps5-payload-dev/elfldr/releases/tag/v0.28)

## 验证范围与许可

已完成 PS5 Payload SDK v0.50 交叉编译、ELF 格式与导入检查、宿主机回归测试和 SHA-256 校验。**PS5 Slim 13.6 已由用户实机验证正常。** 其他机型、固件和下载提速幅度尚无实测数据。

项目与上游 nanoDNS 一致，使用 GPL-3.0 许可证。[许可证](https://github.com/lokey-t/cdnroute-dns/blob/cdnroute-v1.1/LICENSE)
