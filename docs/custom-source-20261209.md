# source3 网络解析、回退与隔离验证（2026-12-09）

## 范围与结果

在已有未提交实现上审阅并补全，未重写网络模块。源文件修改限于 `src/Network.cpp`、`src/NetworkApi.h`、`tools/custom_source_test.cpp`、`tools/custom_source_test.cmd` 和本文。保留共享工作区全部现有未提交改动，未提交、推送；未修改 Backend、Platform、UI，也未运行产品主程序。测试程序只链接 Network/WinHTTP/Winsock，文件全部落在 `build/tests/custom-source-20261209/` 下的独立 `run-<pid>-<tick>` 目录，不操作真实桌面壁纸或 Run 注册表项。

最终 MSVC x86 C++17 `/W4 /WX /MT` 独立编译通过；隔离回归和真实响应回放 **274 项检查通过**；生产 `SWN_FetchLatest` 单次真实 GET 专项 **55 项检查通过**。这些检查不代表完整应用构建、实际图片 CDN 下载或 Win7 真机验收。

## 行为审阅

- `SWN_FetchLatest` 根据调用者传入的来源选择一个端点；source1/source2 元数据失败时不请求 source3。source3 需要上层显式选择，本次不改上层来源设置或调度。
- source3 使用根对象，提取日期、标题、说明、作者、版权链接、`wp`、官方 `urlbase`。日期经过实际日历校验。
- 五种官方图片地址始终复用同一 `urlbase`，包括 source3。只在当前尺寸官方 GET 连续失败三次后，才允许使用 API 明确提供并通过校验的当前尺寸图床地址。第一、第二、第三次官方成功都立即结束。
- 图床仅允许 HTTPS、精确域名 `bingpics.ybjun.com` 和根目录对应尺寸的 JPEG 文件名；拒绝替代域名、用户信息、端口、路径穿越、转义、查询参数和片段。source1/source2 即使带入图床尾部数据也不会使用。
- **1024×768 没有图床回退**。API 未提供的尺寸、未知的 `pic_url_768` 字段、调用者伪造的 `fallbackUrls[3]` 均不能生成或启用该尺寸的回退。
- 下载所有尝试共用一次 `timeoutMs` 总预算；按剩余尝试分配剩余时间，为最后的合法回退预留时间。取消、参数和句柄等不可重试错误立即返回。元数据 GET 和图片下载是各自独立的 API 调用预算。
- 取得目标尺寸的 JPEG 头与结束标记后才写同目录临时文件，完整写入、刷新后原子替换目标；失败、取消、总预算耗尽、无法写入或无法替换时保留原目标，并清除本次临时文件。
- 原 packed metadata 前缀仍为 **11292 字节**；扩展结构为 **31776 字节**。旧前缀调用者不读写扩展尾部，也不能启用回退；更大未来结构的未知尾部不覆盖。已用不可访问保护页和尾部哨兵验证。

| 尺寸 | 官方构造后缀 | source3 图床字段 | 官方失败后的最大尝试数 |
| --- | --- | --- | --- |
| UHD | `_UHD.jpg` | `pic_url_uhd` | 3 次官方 + 1 次对应回退 |
| 1920×1200 | `_1920x1200.jpg` | `pic_url_1200` | 3 次官方 + 1 次对应回退 |
| 1920×1080 | `_1920x1080.jpg` | `pic_url_1080` | 3 次官方 + 1 次对应回退 |
| 1024×768 | `_1024x768.jpg` | 无 | 仅 3 次官方 |
| 1080×1920 | `_1080x1920.jpg` | `pic_url_1920` | 3 次官方 + 1 次对应回退 |

## 本次补全

1. 修正原 JSON 数字分支只检查首字符的问题：`1garbage`、`-`、`01`、`1.`、`1e`、`1e+` 等非法 token 现在被拒绝；保留合法小数、负数、指数。JSON 空白只接受空格、Tab、CR、LF。增加非法输入保持原输出不变、重复键及非法空白检查。
2. 将原有图床禁止重定向规则扩展至自有元数据端点，单次真实 GET 不跟随到其他地址。
3. 补充第三次官方成功、确切重试 URL 一致性、两个官方来源隔离、缺失回退不合成、伪造 1024 回退、替换被锁目标失败、缺失父目录、原目标不存在、响应成功同时到达取消、响应超过总预算、未终止字符串等测试。失败时比较完整 `SWN_ImageInfo`，检查原文件内容及临时文件清理。
4. 保留默认隔离测试及原 `--live` 专项；新增 `--metadata-file FILE` 真实响应离线回放，以及 **仅 GET 自有元数据端点** 的 `--live-metadata`。后者不执行图片下载或本地代理测试。未知参数直接报错。

## 274 项回归证据

复现命令（工程根目录，PowerShell）：

```powershell
& './tools/custom_source_test.cmd' --metadata-file 'build/tests/custom-source-20261209/api-latest.json'
```

日志：`build/tests/custom-source-20261209/review-test.log`。

保留目录：`build/tests/custom-source-20261209/run-19416-1188961781/`；真实响应的文字字段、五种完整官方 URL 和四种回退 URL 见该目录的 `metadata-urls.txt`。

```text
EVIDENCE: shared budget 240 ms, elapsed 250 ms, attempts 4, request budgets 60 59 57 53 ms
EVIDENCE: native stalled CONNECT deadline 900 ms, elapsed 906 ms, accepted 4
EVIDENCE: native connected cancellation, error 1223, elapsed 16 ms
PASS: 274 checks; metadata v1=11292, v2=31776.
```

真实 WinHTTP 专项在 `127.0.0.1` 的一次性挂起代理上验证异步 CONNECT、截止时间、在途取消及回调释放。计时包含回调销毁；240 ms 计时实测 250 ms，900 ms 实测 906 ms。原目标文件均保留，无 `.tmp` 泄漏。

图片故障矩阵使用最小 SOF/EOI 字节夹具，验证现有 JPEG 头、尺寸、尾标记和文件替换规则。没有把这些夹具描述成真实 CDN 图片或完整解码测试。

## 真实 GET 证据

唯一外部请求端点：`https://api.bingpics.ybjun.com/api/latest`，方法 GET，未跟随重定向。没有执行原 `--live` 的官方图片/图床图片请求。

沙箱内 curl 先因代理 `127.0.0.1` 不可连接失败；生产网络入口在沙箱内返回 DNS 错误 **12007 / HTTP 0**，见 `native-live-sandbox.log`。随后按授权仅对该端点使用 `require_escalated` GET，成功取得以下证据：

| 项目 | 实测值/文件 |
| --- | --- |
| curl HTTP 状态 | 200 |
| 响应字节数 | 780 |
| 服务端 Date | `Wed, 09 Dec 2026 11:44:39 GMT` |
| 原始响应 | `build/tests/custom-source-20261209/api-latest.json` |
| 原始响应头 | `build/tests/custom-source-20261209/api-latest.headers.txt` |
| 响应 SHA-256 | `6FB674EF16CED93E53168A33E20A28A804BA56AF4BB7A71E7ABA6362F9228CE8` |
| `enddate` | `20261209` |
| `urlbase` | `/th?id=OHR.TempleApollo_ZH-CN4760088491` |
| 标题 | 历史的金色光芒 |
| 说明 | 阿波罗神庙，锡德古城，安塔利亚，土耳其 |
| 作者 | `ozgurdonmaz/Getty Images` |
| 图床字段 | UHD、1920×1200、1920×1080、1080×1920 四项；没有 1024×768 |

生产入口复核命令（已构建测试程序）：

```powershell
& './build/tests/custom-source-20261209/custom_source_test.exe' 'build/tests/custom-source-20261209' --live-metadata
```

该命令调用真实 `SWN_FetchLatest(SWN_CUSTOM)`，未注入传输函数。日志 `build/tests/custom-source-20261209/native-live-GET.log`：

```text
LIVE: SWN_FetchLatest GET error 0, HTTP 200
LIVE: metadata HTTP 200, date 20261209
PASS: actual metadata date 20261209, five official URLs reuse urlbase; four explicit fallbacks and no 1024 fallback.
PASS: 55 checks; metadata v1=11292, v2=31776.
```

保留目录：`build/tests/custom-source-20261209/run-4272-1189087890/`。其中 `metadata-urls.txt` 列出该次生产 GET 的实际字段与 URL，`live-metadata.txt` 记录 HTTP 200 和来源 3；其中的 `bytes=31776` 是 metadata 结构大小，原始 HTTP 响应长度以 curl 保存的 780 字节为准。
