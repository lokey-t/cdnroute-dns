# 单文件版测试报告

交叉编译、宿主机验证与用户实机反馈更新于 2026 年 12 月 3 日。

## 宿主机测试

在 Windows 使用 LLVM 21.1.4、MSYS POSIX 运行时和 OpenSSL 版 libcurl 编译并执行 C 单测和 HTTP/TLS 集成测试。

- 8 路并发传输，校验 Steam 测试内容、GitHub Raw 文本、归档 ZIP 和 Release ZIP、HTTPS Host 和 SNI、证书域名错误与 TLS 超时。
- 测试 GitHub Release URL 仅允许预期的 HTTPS CDN 源，拒绝子串匹配、额外端口及 HTTP。
- 测试 DNS A/AAAA、异常响应、候选排序、同域故障切换与回退、域名白名单、关闭 GitHub 优选后回退、配置损坏与备份。
- 测试 Web 页面资源、安全令牌、来源校验、配置修改、暂停、恢复与重复启动。

## 公开资源验证

- SteamPipe 默认分块收到通过证书校验的 `206` 响应，前缀一致。
- GitHub Raw 返回 `200` 且内容为预期的 UnicodeData 文本，下载到的前缀与程序校验一致。
- GitHub codeload 返回 `200` 和 `application/zip`。固定提交 URL 可访问。
- 公开 SDK Release 下载通过 HTTPS 重定向到 `release-assets.githubusercontent.com`，后者返回 `206`，接收了 1 MiB 的 ZIP 内容。

## PS5 交叉编译

使用 PS5 Payload SDK v0.50、LLVM 21.1.4、curl 8.22.0 和 Mbed TLS 3.6.7 生成一个 `cdnroute-dns.elf`。核验 ELF64、x86-64 PIE、16 KiB LOAD 段对齐和三个 PS5 SPRX 导入。打包前检查了 ELF 中的独立配置、日志和优化器目录。产物包含 nanoDNS、Steam/GitHub 优选、内置 Web 静态文件和固定 SHA-256 的 Mozilla CA 数据。

## PS5 实机验证

用户报告 v1.1 在 **PS5 Slim 13.6** 实机运行正常。v1.1.1 更新了说明文档与版本标识，DNS 和测速实现沿用 v1.1。v1.1.1 尚未单独在 PS5 上复测。加载器版本、逐项功能测试和测速样本尚未记录。其他机型或固件、PSN 规则逐项验证、实际下载提速幅度和长时间运行仍待验证。
