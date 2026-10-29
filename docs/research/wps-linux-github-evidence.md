# Linux/Xorg 下 WPS 取词：GitHub 源码证据

检索日期：2026-10-29（Asia/Shanghai）。范围：GitHub 上实际编译到 Linux 的取词、触发和浮窗实现；不包含主线程负责的本机 WPS/UOS/Crow、WPS 官方接口调查。

**状态：只读技术调研，不是批准的实现方案，也不代表 WPS 兼容验收通过。** 未修改生产代码、配置或其他仓库文档；未安装软件、运行桌面手势、读取用户文档正文或凭据、调用模型、提交 Git 或派生子 agent。

## 1. 结论先行

1. **这三个项目的当前被检索 Linux/Xorg 取词链都依赖应用发布 PRIMARY，没有发现一个已证实能绕开 WPS 不发布 PRIMARY 的通用 Linux 通道。** selection-hook 是 XRecord 手势 + XFixes PRIMARY 通知 + XConvertSelection；Pot 经实际锁定的 `selection` crate 读取 PRIMARY；GoldenDict-ng 经 Qt 的 `QClipboard::Selection` 读取 PRIMARY。[SH 读取][sh-read]、[SH 核心][sh-core]、[Selection Linux][sel-linux]、[GD 读取][gd-read]。
2. **selection-hook 的 `wps.exe` 示例不是 Linux WPS 兼容证据。** 示例明确指向 Windows clipboard fallback；Linux 对应开关是 no-op，Linux 取词失败后不回退 Ctrl+C/CLIPBOARD。[示例][sh-windows-example]、[Linux no-op][sh-noop]、[Linux 核心][sh-core]。
3. **Pot 有真实的 Linux WPS PDF 失败报告，且不能把 issue 已关闭解释成问题已解决。** 维护者曾尝试修复，但后续仍有 WPS PDF 失败反馈；没有足够证据认证本机版本、Writer 正文或嵌入编辑窗口。[Issue #42][pot-42]、[尝试修复][pot-42-attempt]、[后续反馈][pot-42-later]。
4. **Pot 的历史 Linux 实现确实模拟过 Ctrl+C，当前实际依赖则没有。** 2023-05-12 的修复提交在 Linux PRIMARY 为空/与上次一致时模拟复制并读 CLIPBOARD；2026-10-29 检索的 Pot 依赖 `selection 1.2.0`，其 Linux 分支仅读 PRIMARY。二者必须分开，既不能抹掉历史复制行为，也不能套用 Windows 分支推断当前 Linux 行为。[历史 Linux 入口][pot-old-read]、[历史复制函数][pot-old-copy]、[当前入口][pot-select]、[当前依赖][sel-linux]。
5. **最直接的浮窗参考是 GoldenDict-ng 的 ScanFlag，不是另一个取词后端。** 它有 30×30、不接收焦点、鼠标附近显示、1 秒隐藏的小旗标；但点击时才重读当前 PRIMARY，完整词典窗口随后可主动激活，不能直接当作同源新鲜度、隐私或 WPS 稳定性的保证。[ScanFlag][gd-flag]、[点击连接][gd-delay]、[读取后显示][gd-read]、[激活][gd-popup]。

## 2. 固定版本与获取方法

以下 SHA 是本次获取的不可变源码基线；“检索时 HEAD”不等于已发布安装包，也不是用户机器上的版本。

| 项目/依赖 | 固定提交 | 提交时间（UTC）/身份 | 用途 |
| --- | --- | --- | --- |
| `0xfullex/selection-hook` | [`d8ac605db1b0a87f816f6fdfd880e054033737e5`](https://github.com/0xfullex/selection-hook/commit/d8ac605db1b0a87f816f6fdfd880e054033737e5) | 2026-10-20 15:59:25；检索时 HEAD | Linux 原生实现 |
| `pot-app/pot-desktop` | [`594d32ede96acd106b0256deaa8bb440ffcdff40`](https://github.com/pot-app/pot-desktop/commit/594d32ede96acd106b0256deaa8bb440ffcdff40) | 2026-07-04 11:01:21；检索时 HEAD | 应用调用链、窗口、锁文件 |
| `pot-app/Selection` | [`622e8f32c851daabe45c88481a1c59d11bc7256e`](https://github.com/pot-app/Selection/commit/622e8f32c851daabe45c88481a1c59d11bc7256e) | 2024-05-05 04:12:47；`selection 1.2.0` 的 crate VCS SHA | Pot 真正调用的取词依赖，不以该依赖最新 HEAD 代替 |
| `quininer/x11-clipboard` | [`2f0fafdf429c0213b8461385533080d7a0769f29`](https://github.com/quininer/x11-clipboard/commit/2f0fafdf429c0213b8461385533080d7a0769f29) | `x11-clipboard 0.9.3` 的 crate VCS SHA | Pot 锁定的 X11 传递依赖 |
| `xiaoyifang/goldendict-ng` | [`c9487928bc66380851c38a3220db6af72358e32e`](https://github.com/xiaoyifang/goldendict-ng/commit/c9487928bc66380851c38a3220db6af72358e32e) | 2026-10-28 08:32:33；检索时 HEAD，默认分支 `staged` | Linux Qt 监听、取词、小旗标和完整浮窗 |
| Pot 历史 WPS 修复 | [`5a77610fb955255df82ce5f1b9d8957ee207051f`](https://github.com/pot-app/pot-desktop/commit/5a77610fb955255df82ce5f1b9d8957ee207051f) | 2023-05-12；由 #42 issue 的 referenced 事件追到 | 仅解释历史 Linux Ctrl+C，不能替代当前实现 |

仓库身份核对：本次 `goldendict-ng/goldendict-ng` 和 `goldendict/goldendict-ng` REST 仓库请求均为 404；`xiaoyifang/goldendict-ng` 的官方 REST 元数据返回上述实际仓库和默认分支。因此本报告没有为不存在的路径编造源码链接。这仅记录本次响应，不断言其永久不存在。[实际元数据](https://api.github.com/repos/xiaoyifang/goldendict-ng)。

获取全部采用官方 GitHub REST / codeload 和 crates.io 只读下载；默认解析到的 GitHub 地址有 TLS/连接超时，使用 `curl --resolve` 指向另一个可达 GitHub 地址，仍保留官方 HTTPS 主机名与证书验证，没有使用第三方镜像。未使用不可用的 `gh`，也未安装工具或依赖。源码快照保存在 `/tmp/wps-github-evidence/`。

依赖真实性核对：Pot [Cargo.toml:25][pot-cargo] 声明 `selection = "1.2.0"`；[Cargo.lock:5497][pot-lock-selection] 实际锁为 `selection 1.2.0`；[Cargo.lock:8180][pot-lock-x11] 锁为 `x11-clipboard 0.9.3`，不是依赖清单最低声明的 0.9.2。下载发布 crate，读取包内 `.cargo_vcs_info.json` 得到上表 SHA；其关键源码分别与对应 GitHub 固定提交归档的 `src/linux.rs`、`src/lib.rs` 逐字节比较一致。

| 发布包 | 下载与 SHA-256（与 Pot Cargo.lock 校验和一致） |
| --- | --- |
| `selection 1.2.0` | [官方发布包](https://crates.io/api/v1/crates/selection/1.2.0/download)；`c56bdfb3cbb220dd9ae541e7a50318f6073cc7920949684c9788c54ba78edd64` |
| `x11-clipboard 0.9.3` | [官方发布包](https://crates.io/api/v1/crates/x11-clipboard/0.9.3/download)；`662d74b3d77e396b8e5beb00b9cad6a9eccf40b2ef68cc858784b14c41d535a3` |

## 3. selection-hook：手势与 PRIMARY 通知汇合

### 实际 Linux/Xorg 调用链

```text
binding.gyp 的 OS==linux 分支
  → src/linux/selection_hook.cc + protocols/x11.cc
  → XRecord 输入事件 → ProcessMouseEvent
  + XFixes PRIMARY owner 通知 → OnSelectionEventCallback / ProcessSelectionEvent
  → EmitSelectionEvent
  → GetSelectedText(activeWindow) → GetTextViaPrimary
  → ReadSelection("PRIMARY", "SELECTION_DATA")
  → XConvertSelection(PRIMARY, UTF8_STRING)
  → SelectionNotify → XGetWindowProperty → JS 回调结果
```

- 平台归属：[binding.gyp:59–83][sh-build] 实际编译 Linux 文件、链接 X11/Xtst/Xfixes；Windows 的 UIA/clipboard 文件在另一个编译分支，不是 Linux 实现。
- 监听：[x11.cc:532–540][sh-record] 用 XRecord 监听 KeyPress 到 MotionNotify；[x11.cc:845–848][sh-fixes] 只订阅 PRIMARY 的 `XFixesSetSelectionOwnerNotifyMask`。收到 owner 为 None 的取消选择通知时跳过；传给上层的上下文只有本地取时的毫秒时间戳，没有 owner XID/PID。[x11.cc:901–927][sh-notify]、[common.h:250–254][sh-context]。
- 识别/等待：拖选阈值 8 像素、最长 8000ms；双击距离 3 像素、默认时间 500ms；手势与选区通知相关窗口 500ms。[selection_hook.cc:208–223][sh-times]。手势前已有通知走 Path A；通知后到则暂存 pending gesture，走 Path B；Path B 用有符号时间差的绝对值匹配，成功或失败都清除 pending。[selection_hook.cc:1360–1377][sh-path-a]、[1498–1532][sh-path-b]。
- 拖选过程中已收到选区通知时，松手可不受 500ms 相关窗口限制；新按下会清除旧 pending。[selection_hook.cc:1343–1357][sh-drag]、[1215–1223][sh-new-gesture]。源码中的 Path C / 200ms 防抖用于缺少输入监听的 fallback，不能把它当作常规 Xorg 的固定等待步骤。
- 读取：[x11.cc:258–310][sh-read] 创建 1×1 请求窗口，只请求 `UTF8_STRING`，以 10ms 间隔检查 SelectionNotify，名义等待预算 1000ms；响应只有目标类型确为 UTF8_STRING 才接受。此函数未实现 TARGETS 协商、STRING/COMPOUND_TEXT 回退或 INCR 分块拼接。它读的是全局 PRIMARY，不是按传入的 activeWindow 定向读取。
- 焦点/浮窗：这里是库，不包含鼠标小浮窗实现。发出结果时重新取当前 activeWindow，读取其程序名用于过滤，再读全局 PRIMARY；鼠标双击检查同窗口，拖入未聚焦窗口可允许焦点变化。代码没有把发出后业务浮窗的焦点生命周期、原宿主恢复或失焦撤销管理封装成完整策略。[selection_hook.cc:1260–1297][sh-focus]、[945–1013][sh-core]、[1613–1645][sh-emit]。
- 安全边界（源码推论）：owner 没有随事件上送、读取又以“当前活动窗口”加“全局 PRIMARY”组合，时间相关性不是严格同源证明。不能将这套机制自动解释成已解决 WPS 外壳/嵌入窗口身份或控件隐私问题。[通知上下文][sh-context]、[通知构造][sh-notify]、[发出时读取][sh-emit]。
- Ctrl+C/CLIPBOARD：正常 Linux 取词链不模拟复制、不读写 CLIPBOARD；Linux `GetSelectedText` 明确没有 clipboard fallback，相关开关为 no-op。另有显式 `ReadClipboard`/`WriteClipboard` API，不能扩大为“这个库任何调用都绝不接触剪贴板”。[核心][sh-core]、[no-op][sh-noop]、[独立 Clipboard API][sh-clipboard-api]。

### WPS 证据与不足

`docs/API.md:173–185` 的 `wps.exe` 仅是 Windows fallback 配置示例，紧跟 Windows 文档链接；不能据此声称 Linux WPS 有专用后端。JavaScript 枚举中 ATSPI 也只是 reserved，实际 Linux 取词核心仅尝试 Primary。[Windows 示例][sh-windows-example]、[保留枚举][sh-enum]、[Linux 核心][sh-core]。

本次 `repo:0xfullex/selection-hook WPS` issue/PR 搜索为 0 条；检查的 Linux 源码及文档没有提供可核验的 WPS Linux 成功用例。结论只限于本次检索范围，不是断言不存在未公开兼容结果。

## 4. Pot：当前依赖与历史复制路线必须分开

### 当前实际调用链

```text
用户配置的全局快捷键 / HTTP selection_translate 入口
  → window.rs::selection_translate
  → selection::get_text（锁定 1.2.0）
  → cfg(target_os="linux") → linux::get_text
  → XDG_SESSION_TYPE == "x11"
  → x11_clipboard::Clipboard::new().load(PRIMARY, UTF8_STRING, property, 100ms)
  → x11rb convert_selection(CURRENT_TIME) → 处理 SelectionNotify / INCR
  → 返回文本 → 再创建/聚焦译文窗口 → new_text 事件
```

- 触发：全局快捷键直接绑定 `selection_translate`，HTTP 入口也只是调用同一函数。所检查的这条取词路径没有内建 XRecord 鼠标松手监听、双击识别或划词按钮；外部工具可以触发它，但不是 Pot 已内建同样的鼠标链。[hotkey.rs:7–29,43–50][pot-hotkey]、[server.rs:64–66][pot-http]、[window.rs:226–239][pot-select]。
- 依赖分支：[Selection/src/lib.rs:6–18,31–32][sel-dispatch] 按平台分派；[src/linux.rs:10–45][sel-linux] 只按 `XDG_SESSION_TYPE` 选择路径，不识别或缺失时返回空字符串；X11 请求 PRIMARY，100ms 是传给底层库的名义超时预算，不是额外等待用户选区稳定的延迟。
- 更底层：[x11-clipboard/src/lib.rs:281–309][xclip-load] 调用 `convert_selection`，使用 `CURRENT_TIME`，源码自己标注应使用触发事件时间；[156–183][xclip-wait] 以超时检查加 50ms 轮询等待；[203–270][xclip-events] 检查 selection、目标类型，支持 INCR。它没有把 PRIMARY 转换失败自动重试为 Ctrl+C，也没有在这条路径调用 `store`。
- 显示顺序/焦点：先完整读取文本，再调用 `translate_window()`；已有窗口 `set_focus()`，新建窗口 `.focused(true)`；按鼠标所在显示器定位，避免越界。前端接收新文本后默认 `show()` + `setFocus()`。[window.rs:61–111][pot-build-window]、[125–223][pot-position]、[226–239][pot-select]、[SourceArea:52–65][pot-show]。因此它不是“不抢焦点”的小浮窗方案，但读取先于窗口激活。
- 生命周期：默认 `translate_close_on_blur = true`，blur 后 100ms 关闭；focus/move 可取消关闭。置顶或手动 pin 会取消 blur 监听；未在上述链看到绑定原来源窗口并恢复原宿主焦点的策略。[Translate/index.jsx:20–68,98–111][pot-blur]、[pin 操作:246–259][pot-pin]。
- 剪贴板：当前 `selection 1.2.0` 的 Linux 路线只读 PRIMARY，无 Ctrl+C、CLIPBOARD 备份/改写/恢复；`enigo`/`arboard` 在这个依赖的复制实现属于 Windows 条件依赖，不是其 Linux 代码。Pot 应用其他复制功能不在这个结论内。[Selection/Cargo.toml:17–24][sel-cargo]、[Linux 实现][sel-linux]。
- 局限：调用时读取“当前 PRIMARY”，没有选区 revision、owner 来源绑定或手势新鲜度证据；可以读到旧 PRIMARY。`XDG_SESSION_TYPE` 分支和 PRIMARY 支持也不是 WPS 专用适配器。[Linux 实现][sel-linux]、[底层 CurrentTime][xclip-load]。

### WPS issue 的完整证据链

[pot-app/pot-desktop #42][pot-42] 的报告明确给出 **Deepin 20.9、Linux、WPS 打开 PDF、Pot 0.1.15 / Tauri 1.2.4**，选中文字再快捷键取词，原文栏为空。不能将其泛化为所有 WPS 组件，也不能把它当作当前环境的复现。

| 时间 | 第一方来源 | 能证明什么 / 不能证明什么 |
| --- | --- | --- |
| 2023-04-19 | [维护者 Pylogmon，MEMBER][pot-42-known] | 承认已知问题，当时没有解决办法；对原因的归因是维护者判断，不是 WPS 内部实现证据 |
| 2023-05-12 | [关联修复提交][pot-old-commit] 和 [维护者评论][pot-42-attempt] | 表示尝试修复并关闭 issue，不等于真实 WPS 回归通过 |
| 2024-09-12 | [后续用户反馈][pot-42-later] | 自述当时最新版 Pot + WPS `12.0.1.17885` 仍不能对 PDF 取词；该回复未重新完整列出桌面/会话配置，因此保留上下文边界 |

历史提交 `5a77610...` 的实际 Linux 代码是：PRIMARY 成功读取后，若结果为空或与上次译文原文一致，则调用 `copy()`，再读 CLIPBOARD，读取预算仍为 100ms；**PRIMARY load 本身失败时直接返回错误，不会进入该 fallback**。[selection.rs:15–49][pot-old-read]。

`copy()` 明确通过 `#[cfg(any(target_os = "windows", target_os = "linux"))]` 编译到 Linux，先释放多个修饰键/其他按键，再发送 Ctrl+C。所检查的 Linux 函数没有备份/恢复原 CLIPBOARD，也没有复制后的独立稳定等待；因此会触发宿主复制动作、可能覆盖 CLIPBOARD，不能作为本项目“不模拟复制”的可直接采用方案。[selection.rs:247–263][pot-old-copy]。这是**确凿的历史 Linux 代码证据**，不是借 Windows 实现外推。

本次 `repo:pot-app/pot-desktop WPS` 搜索只返回 #42；`repo:pot-app/Selection WPS` 返回 0 条。现有材料不足以声称当前依赖已经稳定兼容 WPS，也不能从历史修复描述倒推出当前版本仍有 Ctrl+C fallback。

## 5. GoldenDict-ng：PRIMARY 监听与不接收焦点的小旗标

### Linux 实际调用链

```text
非 macOS 使用 SimpleClipboardListener
  → QClipboard::changed → MainWindow::clipboardChange(mode)
  → WITH_X11 && mode==Selection：开关/自有选区/修饰键过滤
      ├─ showScanFlag：显示小旗标，点击才 translateWordFromSelection
      └─ selectionDelayTimer：到时 translateWordFromSelection
  → translateWordFromClipboard(QClipboard::Selection)
  → clipboard->text("plain", mode)
  → translateWord：先保存 pendingWord，再 engagePopup(false, true)
```

- 入口归属：[clipboardlistener.cc:3–16][gd-listener] 对非 macOS 选择 Simple 实现；[simple.cc:15–22][gd-simple] 直接转发 `QClipboard::changed`。这是真正进入 Linux 的链，不是 Windows 悬停 OCR/屏幕取词的宣传替代。
- PRIMARY 触发：[mainwindow.cc:1141–1185][gd-trigger] 区分 CLIPBOARD 与 Selection，分别受配置开关控制。Selection 分支可忽略自身 ownsSelection，检查修饰键，然后显示 flag 或启动单次延迟 timer。这里依赖 Qt selection changed，没有要求鼠标手势与 owner 时间戳相关。
- 等待：[scanpopup.cc:374–379][gd-delay] 用 `selectionChangeDelayTimer` 防止选择尚未完成就显示，默认值 **500ms**，是可配置的稳定延迟；不是 PRIMARY 转换的硬超时。[config.cc:137][gd-config]。当前仓库在 Qt API 处结束，未锁定并审核具体发行版 Qt xcb 的内部取词超时/格式协商；不能为它编造底层超时常量。
- 读取：[scanpopup.cc:533–569][gd-read] 中易混淆的 `translateWordFromPrimaryClipboard()` 实际读 `QClipboard::Clipboard`；真正 PRIMARY 是 `translateWordFromSelection()` → `QClipboard::Selection`。不要仅凭函数名把 CLIPBOARD 当作 PRIMARY。

### 鼠标浮窗与焦点生命周期

- 小旗标：[scanflag.cc:15–27][gd-flag] 固定 30×30、`ToolTip | FramelessWindowHint | WindowStaysOnTopHint | WindowDoesNotAcceptFocus`，另设 `WA_X11DoNotAcceptFocus`；1 秒单次 timer 隐藏。[44–90][gd-flag-position] 按当前鼠标和屏幕边界摆放，只 `show()`，不主动 activateWindow。
- 点击行为：[scanflag.cc:30–34][gd-flag-click] 先停止 timer、隐藏 flag，再发 requestScanPopup；[scanpopup.cc:368–371][gd-delay] 连接到重新读取当前 PRIMARY。旗标阶段未冻结正文或绑定原 owner，点击前 PRIMARY 可能发生变化；“不接收焦点”不等于“已证明选区一直新鲜同源”。
- 完整浮窗不是同一焦点策略：[scanpopup.cc:572–584][gd-translate] 先把已读文本存入 `pendingWord`，再 `engagePopup(false, true)`；[616–691][gd-popup] 在鼠标附近摆放，显示后若 giveFocus 为 true，会 `activateWindow()` + `raise()`。所以不能宣称所有 GoldenDict-ng 取词 UI 都不抢焦点。
- 完整浮窗退出：[scanpopup.cc:347–354][gd-hide-times] 隐藏宽限为 400ms，鼠标位置每 10ms 轮询；[897–929][gd-mouse] 中未进入过窗口且离开 60px 邻域则立即隐藏，已进入过则给宽限；[979–1001][gd-leave] pin 或鼠标按下时不因 leave 触发该隐藏。[1179–1222][gd-hide] 隐藏时停 timer/轮询、撤销事件过滤器并清内容；当前实现使用轮询，不实际调用被注释的 grabMouse/releaseMouse。
- 剪贴板：上述 PRIMARY 监听/读取不模拟 Ctrl+C、不改 CLIPBOARD；另有 CLIPBOARD 监控和用户复制快捷键路线。Linux `hotKeyActivated` 仅延迟 10ms 后读 CLIPBOARD，以等待用户自身 Ctrl+C/Ctrl+C+C 完成；X11 hotkey 代码特意不 grab 普通复制键，不能将其说成程序主动合成 Ctrl+C。[mainwindow.cc:3369–3375][gd-copy-hotkey]、[x11hotkeywrapper.cc:216–226][gd-hotkey-x11]。
- 实现风险：`scanpopup.cc:568` 的 qDebug 会格式化输出所取文本；这不是本项目可照搬的日志策略，也不能把上游 demo 的宽松过滤理解为控件隐私认证。[读取及日志][gd-read]。

### WPS 证据与不足

本次 `repo:xiaoyifang/goldendict-ng WPS` issue/PR 搜索为 0 条，检查的 `src/` 未发现 WPS/Kingsoft 专用取词适配器。所核代码证明了 X11 PRIMARY + Qt popup 的实际实现，不证明 WPS 支持。尤其“有一个不抢焦点 flag”不能解决“宿主根本没有发布可读 PRIMARY”。

## 6. 对照与方案边界

| 方案（固定版本） | Linux/Xorg 通道 | 触发/等待 | UI 与焦点 | 自动 Ctrl+C / CLIPBOARD 写入 | WPS 真实证据 |
| --- | --- | --- | --- | --- | --- |
| selection-hook 当前 | PRIMARY / UTF8_STRING | XRecord + XFixes，500ms 关联；请求名义 1000ms | 库输出鼠标坐标，无内置浮窗 | 该取词链无 / 无 | 未发现 Linux 成功证据；wps.exe 示例属于 Windows |
| Pot 当前 + selection 1.2.0 | PRIMARY / UTF8_STRING | 用户快捷键/HTTP；请求名义 100ms | 先取词，再定位并聚焦译文窗口；默认 blur 100ms 关闭 | 该取词链无 / 无 | #42 为历史 Linux WPS PDF 失败及修复尝试，不是当前认证 |
| Pot 2023 历史修复 | PRIMARY → 条件性 CLIPBOARD fallback | PRIMARY 成功但空/重复才 copy，再读 100ms | 此处不以历史 UI 作为当前依据 | **有 / 可覆盖，无已见恢复** | 维护者尝试修复；后续仍有 PDF 失败反馈 |
| GoldenDict-ng 当前 | Qt QClipboard::Selection | selection changed；可配置延迟默认 500ms | flag 不接收焦点，点击后重读；完整 popup 可主动激活 | PRIMARY 链无 / 无；用户主动复制路线另计 | 未发现 WPS 成功证据 |

表中每项对应第 3–5 节的固定行号证据，不增加运行时兼容承诺。名义超时并非“整个调用必在此时间内返回”的实测保证；X11 同步往返和调度时间仍在审查边界之外。

### 已读取文本的快照与 UI 生命周期：能借鉴什么

这里的“快照”仅指内存中的文本副本，不自动意味着已经验证同源、新鲜、隐私安全或可回写。

| 项目 | 源码中的文本副本与显示顺序 | 缺失的保证 |
| --- | --- | --- |
| selection-hook | `EmitSelectionEvent` 读取 `selectionInfo` 后，回调 lambda 以值捕获 `[selectionInfo]`，再异步投递 JS；不是要求消费者显示时再读 PRIMARY。[1713–1721][sh-snapshot] | 库没有业务浮窗；事件到达后如何因自身/外部焦点变化保留或撤销文本，由消费者决定，不能据此认定其已有“已验证只读快照会话” |
| Pot 当前 | `selection_translate` 先获得 `String`，非空时复制到互斥状态，再构造/聚焦窗口并发出 `new_text`，所显示的是读到的文本副本。[226–239][pot-select] | 该副本没有原 owner/revision/控件隐私认证；空结果时函数没有更新该状态，不能把全局状态当作新鲜度证明；blur/pin 只管理 UI，不提供回写授权 |
| GoldenDict-ng 小旗标 | flag 显示本身不读取或冻结正文；点击时经信号重新读 PRIMARY。[flag 点击][gd-flag-click]、[连接][gd-delay] | PRIMARY 若在旗标显示至点击期间变化，未见原 owner/revision 锁定；它不等于“显示已捕获快照的小旗标” |
| GoldenDict-ng 完整浮窗 | 读取文本 → `pendingWord` 保存处理后的副本 → `engagePopup(false,true)`，随后才可能激活窗口；隐藏时清内容。[保存][gd-translate]、[激活][gd-popup]、[清理][gd-hide] | 保留显示副本不等于保留宿主实时选区或回写资格；本报告未发现 WPS 真实焦点往返认证 |

以下仅是供主线程方案评审的**推论/决策输入**，不授权生产代码变更：

- 若 WPS 已发布新鲜、同源、可读 PRIMARY，手势与通知的先后汇合、读取后再显示 UI、以及不接收焦点的小旗标值得分别比较；不能把任一上游的宽松活动窗口过滤直接替换现有来源/隐私守卫。
- 若 WPS 不发布 PRIMARY，单纯增大延迟、换成 Pot crate 或 GoldenDict-ng 的 Qt 读取仍没有证据能产生新通道；应由主线程结合其负责的 WPS 官方接口与本机证据决定是否另立方案。
- 历史 Pot 的复制 fallback 会改变宿主输入和剪贴板，违反本任务/项目当前不模拟复制的边界；这里只记录，不建议偷偷恢复。任何候选路径也不能把 Windows UIA/IAccessible/复制机制算成 Linux 可用能力。
- 这些上游没有提供本项目要求的 WPS 嵌入正文身份、控件隐私、安全新鲜度、弹窗焦点往返完整验收证据；无正文日志、无模型调用、合成材料及明确授权的真实验证仍需分层，不能用源码审查替代。

## 7. 许可证（源码声明，不推定本项目可直接复制）

| 范围 | 声明 | 固定源码 |
| --- | --- | --- |
| selection-hook | MIT | [LICENSE:1–21][sh-license] |
| Pot desktop | GPL-3.0-only | [Cargo.toml:1–8][pot-cargo]，根目录 [LICENSE][pot-license] |
| Selection 1.2.0 | GPL-3.0-only | [Cargo.toml:1–9][sel-cargo] |
| x11-clipboard 0.9.3 | MIT | [Cargo.toml:1–11][xclip-license] |
| GoldenDict-ng | GPL-3.0-or-later（根许可证明确允许 v3 或更新版本） | [LICENSE.txt:1–12][gd-license] |

这是所检查主项目/关键取词依赖的声明摘要，不是完整传递依赖许可证审计，也没有改变本项目许可证或复制上游实现。

## 8. 可复核性与未完成项

- 官方 REST 获取 commit / 仓库身份 / issue 搜索 / #42 comments 与 events；codeload 下载固定 SHA 源码归档；crates.io 包只解压不执行。工作快照在 `/tmp/wps-github-evidence/`，不是长期事实来源，长期来源是本文的固定 GitHub 链接及发布包校验和。
- WPS 搜索条件为 `repo:<上述四个主项目/Selection仓库> WPS`，响应 `incomplete_results=false`；结果计数依次为 selection-hook 0、Pot 1、Selection 0、GoldenDict-ng 0。它是关键词检索，不覆盖所有语言、历史删除内容、外部反馈或未提 WPS 名称的泛化问题。
- 未对任何上游进行构建、运行、安装或桌面手势验证；未研究 WPS 官方接口/本机 WPS/UOS/Crow；未证明 Writer/Spreadsheets/Presentation/PDF 各版本的兼容性；未审核发行版 Qt xcb 内部实现、Wayland 完整能力或全部依赖授权。
- Issue/评论链接是 GitHub 对应记录的直接链接，但其内容仍可能被作者编辑；源码链接均固定完整提交 SHA。不能将 issue 搜索的零结果当作不存在缺陷的证明。
- 唯一允许且实际写入的仓库文件：`docs/research/wps-linux-github-evidence.md`。本次结果交回主线程方案确认，不触发实现、打包、安装或发布。

## 固定源码索引

[sh-build]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/binding.gyp#L59-L83
[sh-record]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/protocols/x11.cc#L532-L540
[sh-fixes]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/protocols/x11.cc#L845-L848
[sh-notify]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/protocols/x11.cc#L901-L927
[sh-context]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/common.h#L250-L254
[sh-times]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/selection_hook.cc#L208-L223
[sh-path-a]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/selection_hook.cc#L1360-L1377
[sh-path-b]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/selection_hook.cc#L1498-L1532
[sh-drag]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/selection_hook.cc#L1343-L1357
[sh-new-gesture]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/selection_hook.cc#L1215-L1223
[sh-read]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/protocols/x11.cc#L258-L310
[sh-core]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/selection_hook.cc#L945-L1013
[sh-focus]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/selection_hook.cc#L1260-L1297
[sh-emit]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/selection_hook.cc#L1613-L1645
[sh-snapshot]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/selection_hook.cc#L1713-L1721
[sh-noop]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/selection_hook.cc#L745-L767
[sh-clipboard-api]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/src/linux/protocols/x11.cc#L312-L347
[sh-windows-example]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/docs/API.md#L173-L185
[sh-enum]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/index.js#L36-L46
[sh-license]: https://github.com/0xfullex/selection-hook/blob/d8ac605db1b0a87f816f6fdfd880e054033737e5/LICENSE#L1-L21
[pot-cargo]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/src-tauri/Cargo.toml#L1-L25
[pot-lock-selection]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/src-tauri/Cargo.lock#L5497-L5512
[pot-lock-x11]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/src-tauri/Cargo.lock#L8180-L8188
[pot-hotkey]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/src-tauri/src/hotkey.rs#L7-L50
[pot-http]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/src-tauri/src/server.rs#L64-L66
[pot-select]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/src-tauri/src/window.rs#L226-L239
[pot-build-window]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/src-tauri/src/window.rs#L61-L111
[pot-position]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/src-tauri/src/window.rs#L125-L223
[pot-show]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/src/window/Translate/components/SourceArea/index.jsx#L52-L65
[pot-blur]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/src/window/Translate/index.jsx#L20-L111
[pot-pin]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/src/window/Translate/index.jsx#L246-L259
[pot-license]: https://github.com/pot-app/pot-desktop/blob/594d32ede96acd106b0256deaa8bb440ffcdff40/LICENSE#L1-L8
[sel-dispatch]: https://github.com/pot-app/Selection/blob/622e8f32c851daabe45c88481a1c59d11bc7256e/src/lib.rs#L6-L32
[sel-linux]: https://github.com/pot-app/Selection/blob/622e8f32c851daabe45c88481a1c59d11bc7256e/src/linux.rs#L10-L45
[sel-cargo]: https://github.com/pot-app/Selection/blob/622e8f32c851daabe45c88481a1c59d11bc7256e/Cargo.toml#L1-L24
[xclip-load]: https://github.com/quininer/x11-clipboard/blob/2f0fafdf429c0213b8461385533080d7a0769f29/src/lib.rs#L281-L309
[xclip-wait]: https://github.com/quininer/x11-clipboard/blob/2f0fafdf429c0213b8461385533080d7a0769f29/src/lib.rs#L156-L183
[xclip-events]: https://github.com/quininer/x11-clipboard/blob/2f0fafdf429c0213b8461385533080d7a0769f29/src/lib.rs#L203-L270
[xclip-license]: https://github.com/quininer/x11-clipboard/blob/2f0fafdf429c0213b8461385533080d7a0769f29/Cargo.toml#L1-L11
[pot-42]: https://github.com/pot-app/pot-desktop/issues/42
[pot-42-known]: https://github.com/pot-app/pot-desktop/issues/42#issuecomment-1514611154
[pot-42-attempt]: https://github.com/pot-app/pot-desktop/issues/42#issuecomment-1545252665
[pot-42-later]: https://github.com/pot-app/pot-desktop/issues/42#issuecomment-2346313738
[pot-old-commit]: https://github.com/pot-app/pot-desktop/commit/5a77610fb955255df82ce5f1b9d8957ee207051f
[pot-old-read]: https://github.com/pot-app/pot-desktop/blob/5a77610fb955255df82ce5f1b9d8957ee207051f/src-tauri/src/selection.rs#L15-L49
[pot-old-copy]: https://github.com/pot-app/pot-desktop/blob/5a77610fb955255df82ce5f1b9d8957ee207051f/src-tauri/src/selection.rs#L247-L263
[gd-listener]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/clipboard/clipboardlistener.cc#L3-L16
[gd-simple]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/clipboard/simple.cc#L15-L22
[gd-trigger]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/mainwindow.cc#L1141-L1185
[gd-delay]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/scanpopup.cc#L366-L379
[gd-config]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/config.cc#L137
[gd-read]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/scanpopup.cc#L533-L569
[gd-translate]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/scanpopup.cc#L572-L584
[gd-flag]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/scanflag.cc#L6-L27
[gd-flag-click]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/scanflag.cc#L30-L34
[gd-flag-position]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/scanflag.cc#L44-L90
[gd-popup]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/scanpopup.cc#L616-L691
[gd-hide-times]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/scanpopup.cc#L347-L354
[gd-mouse]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/scanpopup.cc#L897-L929
[gd-leave]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/scanpopup.cc#L979-L1001
[gd-hide]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/scanpopup.cc#L1179-L1222
[gd-copy-hotkey]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/ui/mainwindow.cc#L3369-L3375
[gd-hotkey-x11]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/src/hotkey/x11hotkeywrapper.cc#L216-L226
[gd-license]: https://github.com/xiaoyifang/goldendict-ng/blob/c9487928bc66380851c38a3220db6af72358e32e/LICENSE.txt#L1-L12
