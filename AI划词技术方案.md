# AI 划词技术方案

## 1. 文档定位

本文档描述当前 `/home/wzx/ai-selection` 的实现方案，重点说明“取词”和“替换/写回”两条关键链路，供后续开发、排障和其他 AI 模型接手使用。

- **对应源码基线**：`0.1.17`
- **对应提交**：`27cb79c fix: remove lock service dependency for X11 selection`
- **运行平台**：Debian 13 系列、DDE 桌面、Xorg/X11
- **技术栈**：C++17、Qt 6、DTK、X11/XCB、AT-SPI2、D-Bus、Fcitx5
- **产品定位**：桌面端系统级 AI 划词应用，与输入法业务无关；Fcitx5 仅作为可选的安全写回适配通道
- **当前范围**：重点支持 X11；Wayland 不属于当前实现范围；暂不处理锁屏场景

本文档描述的是**已经编码的实际方案**，不是对所有应用兼容性的承诺。尤其需要区分：

1. “能读到文本”不等于“能安全写回”；
2. “Fcitx 接口调用成功”不等于宿主应用已经完成替换；
3. WPS Writer 的兼容路径是精确识别的特例，不是任意嵌入式控件的通用放宽；
4. 前期合成夹具或隔离环境通过，不等于所有真实应用版本均已验收通过。

## 2. 总体架构

系统由 GUI、Selection Agent 和 Fcitx5 Bridge 三部分组成：

```text
┌────────────────────────────────────────────────────────┐
│ AI Selection GUI                                       │
│ Qt/DTK：入口、技能菜单、结果窗口、设置、模型请求       │
└───────────────┬────────────────────────────────────────┘
                │ 私有 IPC（JSON，session/candidate/selection 绑定）
┌───────────────▼────────────────────────────────────────┐
│ selection-agent                                        │
│ XRecord 手势、X11 来源绑定、AT-SPI、PRIMARY、写回守卫  │
└───────────────┬────────────────────────────────────────┘
                │ D-Bus Session Bus（显式提交时调用）
┌───────────────▼────────────────────────────────────────┐
│ Fcitx5 Bridge 插件                                     │
│ 当前 InputContext 校验、lease、commitString()          │
└────────────────────────────────────────────────────────┘
```

### 2.1 模块职责

| 模块 | 主要职责 | 不负责的事情 |
| --- | --- | --- |
| GUI `src/app`、`src/ui` | 展示 AI 入口和结果、发起模型请求、发起用户明确的写回动作 | 不直接监听全局鼠标，不直接操作宿主控件 |
| Agent `src/selection-agent` | 监听手势、识别来源、读取选区、校验生命周期、协调写回 | 不负责模型推理，不直接把模型结果写入宿主 |
| Fcitx Bridge `src/fcitx-bridge` | 在当前输入上下文上执行最终安全校验和 `commitString()` | 不参与输入法按键、预编辑、候选词或逐字删除 |
| IPC `src/ipc` | GUI 与 Agent 的私有消息传输及会话代次隔离 | 不传输未经校验的任意外部请求 |

### 2.2 关键对象和身份

一次划词操作至少包含以下标识：

- `session_generation`：GUI 与 Agent 当前运行会话；配置变化、断连或重新建立通道后旧消息失效；
- `candidate_id`：一次鼠标按下到释放手势的候选标识；
- `selection_id`：成功取词后的不可变选区快照标识；
- `source_window`：供守卫和展示定位使用的宿主窗口；
- `capture_window`：实际发生选区的窗口，嵌入式应用中可能与宿主窗口不同；
- `pid`、`pid_start_time`、`executable`：来源进程身份；
- `capture_method`：`atspi`、`primary` 或 `primary-compat`；
- `capture_route`：例如 WPS Writer 的 `wps-writer-primary`；
- `read_only`、`privacy_verified`、`write_capability`：读取权限和写回能力的明确标记。

所有异步回调都必须同时匹配会话、候选或选区标识，不能因为旧回调晚到而覆盖新选区。

## 3. 取词设计目标与原则

### 3.1 目标

在不依赖剪贴板、不把应用正文写入普通日志、不模拟复制粘贴的前提下，获取用户刚刚通过鼠标选中的文本，并把它绑定到原始宿主和本次手势。

### 3.2 当前采用的取词顺序

当前 X11 实现不是简单地“监听鼠标后读取一次剪贴板”，而是以下组合：

1. **XRecord** 负责可靠获取全局鼠标按下/释放和 Escape；
2. **X11 来源绑定** 负责确认鼠标发生在哪个宿主/文档窗口；
3. **AT-SPI2** 是普通应用的主取词路径，直接读取可访问文本对象的选区范围；
4. **安全 PRIMARY** 作为 AT-SPI 缺少新鲜选区事件或特定兼容宿主的读取路径；
5. 读取成功后冻结 `SelectionReady` 快照，后续模型请求只使用该快照；
6. 取词失败、来源变化、超时或策略变化时发送拒绝/失效消息，不伪造入口。

当前实现明确**不使用**以下方法作为产品取词方案：

- 不读取 `CLIPBOARD`；
- 不模拟 `Ctrl+C` / `Ctrl+V`；
- 不使用 `xdotool` 或 `ydotool` 完成产品取词；
- 不通过屏幕 OCR 推断用户选区；
- 不把鼠标释放本身当成“已经取词成功”。

## 4. X11 全局手势监听

源码：

- `src/selection-agent/x11gesture.cpp`
- `src/selection-agent/x11gesture.h`
- `src/selection-agent/agent.cpp`

### 4.1 XRecord 监听

`X11GestureSource` 在线程中打开独立的 Xlib display：

- 一个 display 用于创建和管理 XRecord context；
- 一个 display 用于异步接收事件；
- 监听 `ButtonPress`、`ButtonRelease`；
- 同时监听 `KeyPress`，识别 Escape；
- 通过 `poll()` 驱动 XRecord 异步回复，避免阻塞 GUI 线程。

每个鼠标事件带有：

- 鼠标按钮；
- 根窗口坐标；
- X11 时间戳；
- Agent 观察到事件的单调时钟时间。

### 4.2 按下阶段

`Agent::beginSelection()` 的关键动作：

1. 丢弃 Agent 自己窗口上的点击，避免点击菜单或结果窗口重新触发取词；
2. 清理旧候选、旧写回事务和旧选区；
3. 记录前台窗口；
4. 通过 `X11SelectionSource::bind()` 绑定来源；
5. 记录来源进程、可执行文件和进程启动时间；
6. 记录按下时间和鼠标坐标；
7. 记录 PRIMARY 的当前 owner/revision 基线；
8. 为本次操作生成 `candidate_id`；
9. 向 GUI 发送 `Candidate`，但此时还不发送正文，也不请求模型。

若来源不能绑定、来源是自身进程、来源在隐藏应用列表中或身份不可用，则不会展示 AI 入口。

### 4.3 释放阶段

释放左键后：

- 对嵌入式来源检查释放位置仍在原文档路径内；
- 设置本次取词截止时间，当前为约 `1200ms`；
- 普通 AT-SPI 路径使用约 `60ms` debounce，等待异步无障碍事件到达；
- WPS Writer 的 PRIMARY 优先路径释放后立即安排读取；
- 同一手势最多保持一个读取请求在途；
- 截止时间内没有符合条件的选区，发送 `SelectionRejected`。

## 5. 来源窗口与进程身份绑定

源码：`src/selection-agent/x11selectionsource.cpp`、`x11selectionsource.h`。

取词和写回都不能只依赖“当前活动窗口”或窗口标题。当前实现按以下信息绑定来源：

### 5.1 身份采集

- 读取 `_NET_ACTIVE_WINDOW`；
- 通过 `_NET_WM_PID` 和 XRes 获取 X11 客户端 PID；
- 读取 `/proc/<pid>/exe` 获取可执行路径；
- 读取 `/proc/<pid>/stat` 获取进程启动时间；
- 沿 X11 父窗口链建立宿主到文档窗口的路径；
- 检查窗口是否可见、可映射、仍属于同一客户。

### 5.2 来源有效性

`X11SelectionSource::valid()` 会复核：

- 窗口身份是否仍一致；
- PID、可执行文件、启动时间是否仍一致；
- 父子窗口关系是否仍一致；
- 路径中的窗口是否仍为 `Viewable`；
- 来源窗口是否被销毁、隐藏或重父化。

鼠标坐标通过 `containsPoint()` 沿原始窗口路径重新解析，不能只用宿主矩形包含判断。这样可以避免浮窗、同进程兄弟窗口或新文档窗口覆盖原来源后误取词。

### 5.3 嵌入式文档

嵌入式文档将区分：

- `host`：外层宿主窗口；
- `document`：实际接收选区的子窗口；
- `path`：从宿主到文档的可见父链。

来源一旦发生销毁、取消映射、重父化、身份变化或路径变化，当前候选、选区和写回能力都会失效，旧候选不能复活。

## 6. AT-SPI2 主取词路径

源码：`src/selection-agent/accessibility.cpp`、`accessibility.h`。

### 6.1 线程与事件模型

Agent 在独立线程中创建 GLib `GMainContext` / `GMainLoop`，初始化 AT-SPI，并注册：

```text
object:text-selection-changed
```

事件回调只记录最近发生变化的 `AtspiAccessible` 对象及发生时间；鼠标释放后再读取该对象的实际选区。这样可把“选区变化事件”和“鼠标释放手势”关联起来，避免读取旧选区。

### 6.2 读取校验

读取文本前按顺序检查：

1. AT-SPI 对象 PID 与 X11 来源 PID 相同或属于允许的相关进程；
2. 对象不是 Agent 自身或 GUI 进程；
3. 对象及祖先可追溯到应用角色；
4. 对象不是 `PASSWORD_TEXT`、`UNKNOWN` 或 `INVALID` 角色；
5. 对象不处于 `DEFUNCT` 状态；
6. 对象具有文本接口；
7. 读取选区数量和范围；
8. 选区长度不超过实现限制；
9. 文本是合法 UTF-8、非空且满足统一选区限制；
10. 读取前后选区范围一致，避免读取过程中内容变化；
11. 根据文本分类计算 `privacy`，敏感内容不得绕过隐私策略上传云端。

当前 AT-SPI 文本控件会携带 `read_only` 状态。只读表示“可以读取”，不表示“允许写回”。

### 6.3 常规成功结果

成功结果至少包含：

```json
{
  "selection_id": "...",
  "text": "...",
  "capture_method": "atspi",
  "privacy_verified": true,
  "read_only": false,
  "write_capability": "unsupported",
  "pid": 1234,
  "start": 100,
  "end": 120,
  "source_window": 1001,
  "capture_window": 1001,
  "session_generation": "...",
  "candidate_id": "..."
}
```

`write_capability` 默认为 `unsupported`，因为 AT-SPI 取词成功本身不足以证明宿主支持安全替换。

### 6.4 缺少新鲜事件时的安全基线

当前实现保留一个受限的“基线/变化”路径：

- 按下时记录安全文本对象及其选区范围，但不读取正文；
- 释放后只有同一对象的范围发生变化才认为可能是本次新选区；
- 仍需通过 PID、对象角色、来源窗口、时间和截止时间校验；
- 若目标明确属于受保护或密码角色，不允许用 PRIMARY 降级绕过。

该机制解决部分浏览器/编辑器事件时序问题，但不能保证所有应用都暴露足够的 AT-SPI 信息。

## 7. PRIMARY 选区路径

源码：`src/selection-agent/primaryselection.cpp`、`primaryselection.h`。

### 7.1 读取方式

PRIMARY 路径使用 XFixes 监听 PRIMARY owner 变化，并通过 X11 selection conversion 请求 `UTF8_STRING`：

```text
XFixesSelectionNotify
  -> 记录 PRIMARY owner/revision/PID/时间戳
  -> xcb_convert_selection(UTF8_STRING)
  -> SelectionNotify
  -> 读取临时 X11 property
```

这不是读取 `CLIPBOARD`，也不模拟 Ctrl+C。请求结果读取后立即删除临时 property。

### 7.2 新鲜度和来源校验

PRIMARY 只有同时满足以下条件才可用于当前手势：

- owner 在鼠标按下后发生变化；
- owner revision 与按下前基线不同；
- owner 时间戳或变化时间满足手势新鲜度；
- owner PID 与原始来源进程相同或属于允许的子进程关系；
- 请求期间 owner 和 revision 没有变化；
- 返回类型为 `UTF8_STRING`、格式为 8；
- 数据长度在限制内且 UTF-8 合法；
- 原来源窗口、进程和截止时间仍有效。

因此，PRIMARY 不会因为“当前有一段文本”就自动把旧选区当成本次新选区。

### 7.3 两种 PRIMARY 标记

| 标记 | 含义 | 隐私强度 |
| --- | --- | --- |
| `primary` | PRIMARY 读取同时得到足够的 AT-SPI 角色/对象安全确认 | 高于兼容路径，但仍不是写回认证 |
| `primary-compat` | 来源已绑定，但控件隐私属性未由 AT-SPI 完整确认 | 较弱；结果页提示用户检查敏感内容 |

`primary-compat` 不是“安全认证”，只能表示兼容取词结果。已知密码/受保护控件仍应拒绝；未知控件不能假定没有敏感信息。

## 8. WPS Writer 兼容取词

源码：`src/selection-agent/x11selectionsource.cpp`、`agent.cpp`；设计依据：`docs/design/18-wps-writer-primary-integration.md`。

WPS Writer 是当前明确实现的嵌入式兼容特例，原因是 WPS 文档窗口的 AT-SPI 选区暴露和普通应用不同。

### 8.1 精确身份匹配

只有下列身份同时满足才进入 WPS Writer 路径：

- 宿主：`/opt/kingsoft/wps-office/office6/wpsoffice`；
- 文档窗口：`/opt/kingsoft/wps-office/office6/wps`；
- 宿主和文档窗口 PID 不同；
- 宿主和文档窗口 X11 窗口不同；
- 两者进程启动时间有效；
- XRes PID、可见父链和坐标路径校验通过；
- 文档窗口 `WM_CLASS` 精确为 `wps\\0wps\\0`。

不按窗口标题、文档扩展名、相似路径或同 PID 弹窗匹配，不把 WPS PDF、表格、演示和其他嵌入窗口放入该路径。

### 8.2 读取流程

```text
鼠标按下
  -> 绑定 wpsoffice host + wps document
鼠标释放
  -> 等待/确认本次新 PRIMARY
  -> 验证 owner、PID、revision、时间和原来源
  -> 读取 UTF8_STRING
  -> SelectionReady(capture_method=primary-compat,
                   capture_route=wps-writer-primary,
                   read_only=true)
```

该路径不启动 AT-SPI 隐私前置，也不把兼容读取结果声明为隐私认证；只读取文本快照，保留原来源绑定和 1200ms 截止。

### 8.3 能力边界

- WPS Writer 兼容取词不等于 WPS PDF 取词；
- WPS Writer 可读不等于所有 WPS 文档类型可读；
- WPS Writer 的 PRIMARY 兼容路径可能无法识别所有敏感控件；
- 关闭兼容取词后回到严格路线；
- 兼容路径不会扩展为任意嵌入控件的 PRIMARY 兜底。

## 9. 取词状态机与 IPC

### 9.1 状态流程

```text
Idle
  │ ButtonPress
  ▼
SourceBound / Candidate
  │ ButtonRelease
  ▼
CapturePending
  ├─ AT-SPI selection event + valid range ──► SelectionReady
  ├─ safe PRIMARY + valid owner/data ───────► SelectionReady
  ├─ source invalidated ────────────────────► TargetInvalidated
  └─ deadline reached ──────────────────────► SelectionRejected
```

`SelectionReady` 后：

1. GUI 验证会话、候选、来源和文本长度；
2. 展示 AI 圆形入口；
3. 用户点击技能后才请求模型；
4. 模型结果与 `selection_id` 绑定；
5. 新选区、Escape、隐藏策略变化或 X11 断连会关闭旧交互。

### 9.2 私有 IPC

GUI 与 Agent 通过 `src/ipc/channel.cpp` 的私有 socket 发送版本化 JSON 信封，包含：

- `version`；
- `type`；
- `message_id`；
- `agent_generation`；
- `payload`。

正文只在必要的 `SelectionReady`、模型请求和用户明确的 UI 操作链路中传递，不写入普通日志。诊断日志只输出阶段、耗时、布尔值和固定错误码。

## 10. 替换/写回总体设计

### 10.1 设计原则

当前写回不是剪贴板替换，而是“当前输入上下文提交”：

```text
结果面板点击“写回 / 替换”
  -> GUI 校验当前结果仍对应 selection_id
  -> 私有 IPC 发送 FcitxCommit
  -> Agent 校验来源、窗口、焦点和事务
  -> FcitxWriter 通过 D-Bus 调用 Bridge
  -> Bridge 校验当前 InputContext
  -> InputContext::commitString(text)
```

优点：

- 不覆盖用户系统剪贴板；
- 不模拟 Ctrl+C/Ctrl+V；
- 不需要把宿主应用改造成 AI 专用插件；
- Fcitx 负责提供当前输入上下文和 surrounding text 能力。

限制：

- `commitString()` 的行为由宿主应用的输入上下文决定；
- 它可能替换选区，也可能在当前光标处插入；
- 当前没有宿主级原子替换协议；
- `COMMIT_SENT` 只表示提交调用已发出，不代表宿主完成了预期替换；
- 终端明确禁止写回；
- 已发送但无法确认的事务不能自动重试，避免重复插入。

### 10.2 写回入口

结果面板只有在 Agent 报告 `FcitxCapability(available=true)` 后才显示写回按钮。GUI 的 `Controller::writeback()` 还会检查：

- 当前结果窗口仍存在；
- `selection_id` 和 `session_generation` 未变化；
- 当前结果文本仍是原始选区对应的有效纯文本投影；
- 输出非空且不超过输出长度限制；
- 不是历史结果重放；
- 当前没有其他写回事务；
- 目标没有被隐藏、禁用或标记为终端。

写回是用户明确点击后才发起的动作，不因模型生成完成自动提交。

## 11. Fcitx5 Bridge 设计

源码：

- `src/fcitx-bridge/bridge.cpp`
- `src/fcitx-bridge/bridge.h`
- `src/fcitx-bridge/factory.cpp`
- `src/selection-agent/fcitxwriter.cpp`

### 11.1 D-Bus 接口

服务名：

```text
org.deepin.AISelection.FcitxBridge1
```

对象路径：

```text
/org/deepin/AISelection/FcitxBridge1
```

方法：

| 方法 | 用途 |
| --- | --- |
| `Capture(selection, program)` | 为普通可编辑目标创建一次性写回 lease |
| `Check(token)` | 检查 lease 对应 InputContext 是否仍是原目标 |
| `Commit(token, text)` | 消费 lease 并提交文本 |
| `CommitCurrent(selection, program, text)` | WPS Writer 兼容路径按提交时当前 InputContext 提交 |
| `Cancel(token)` | 取消未提交 lease |

Bridge 以 D-Bus caller 作为租约归属，避免其他进程拿到 token 后提交。

### 11.2 普通应用 lease

`Capture()` 的校验包括：

- D-Bus caller 有效；
- 原文非空、UTF-8 合法、长度在上限内；
- 当前存在 Fcitx InputContext 且处于焦点；
- 当前程序 basename 与来源程序 basename 一致；
- 目标不是密码/敏感控件；
- 目标不是终端；
- surrounding text 若有效，则 `selectedText()` 与原文一致；
- 保存 InputContext UUID、cursor、anchor、原选区和五分钟租约期限。

任何同一 caller 的旧 lease 会被清理，防止旧选区长期持有写回能力。

### 11.3 Check 和 Commit

`Check(token)` 在真正提交前重新验证：

- token 存在、caller 匹配且未过期；
- InputContext 仍存在；
- InputContext 仍有焦点且是最近焦点上下文；
- surrounding text、cursor、anchor 和选区仍与 Capture 时一致。

`Commit(token, text)` 的顺序是：

1. 校验 token 和 caller；
2. 先消费 token，防止重复提交；
3. 校验输出 UTF-8、非空和长度；
4. 再做一次目标校验；
5. 调用 `context->commitString(text)`；
6. 异常返回 `OUTCOME_UNKNOWN`，不自动重试。

先消费 token 的含义是“一次性事务”，不是保证宿主编辑原子性。

## 12. 普通应用写回流程

源码主流程：`src/app/controller.cpp`、`src/selection-agent/agent.cpp`。

```text
SelectionReady
  -> Agent::captureWriteTarget()
  -> FcitxWriter::capture()
  -> Bridge::Capture()
  -> FcitxCapability(available=true)
  -> 用户点击写回
  -> GUI 恢复/激活原宿主窗口
  -> Agent 等待并检查焦点
  -> FcitxWriter::check()
  -> Bridge::Check()
  -> FcitxWriter::commit()
  -> Bridge::Commit()
  -> InputContext::commitString()
  -> FcitxOutcome
```

Agent 在等待期间还会检查：

- 来源进程和启动时间；
- 来源窗口、宿主窗口和文档父链；
- X11 窗口是否可见；
- 活动窗口是否回到原宿主；
- 当前事务是否仍对应相同 `selection_id`；
- 写回事务是否已发送；
- 截止时间是否到达。

写回过程中发生新选区、来源失效、X11 断连、焦点超时或策略变化时，未发送事务会取消；已经发送的事务返回 `OUTCOME_UNKNOWN`，UI 提示用户检查原应用且不重试。

## 13. WPS Writer 写回流程

WPS Writer 采用不同于普通应用的“点击时确定当前 InputContext”路径，源码为 `FcitxWriter::prepareCurrent()` 和 `commitCurrent()`。

### 13.1 为什么不使用普通 lease

WPS 文档窗口是嵌入式客户，取词时可读到 PRIMARY 文本，但 WPS 的原始 Fcitx InputContext 不稳定，提前绑定 UUID 容易在结果窗口显示和恢复宿主后失效。因此兼容路径不承诺原始 IC UUID 连续性。

### 13.2 提交流程

```text
SelectionReady(capture_route=wps-writer-primary)
  -> Agent 精确确认 WPS Writer 路由
  -> 预检 Bridge 是否支持 CommitCurrent
  -> 用户点击写回
  -> 恢复 wpsoffice 宿主窗口
  -> 等待原宿主成为活动窗口
  -> 重新获得当前 Fcitx InputContext
  -> 校验 program basename == wps
  -> 校验非密码、非终端、UTF-8 和 selectedText
  -> CommitCurrent(selection, "wps", text)
  -> context->commitString(text)
```

提交前仍要检查：

- 本次 selection/session 未变化；
- WPS host/document 双身份仍有效；
- 窗口父链、坐标和可见性仍有效；
- 活动窗口是原 `wpsoffice` host；
- Bridge owner 未变化；
- 当前 InputContext 的程序名与 WPS 文档程序匹配。

该流程借鉴 UOS AI 的“恢复宿主后向当前输入上下文提交”思路，但没有把它扩展为任意应用的无条件写入。

### 13.3 WPS 特例边界

- 仅支持精确识别的 WPS Writer，不等同于 WPS PDF；
- 只读快照仍标记为 `read_only=true`、`privacy_verified=false`；
- 兼容写回资格由 Agent 单独授予，普通嵌入式控件不会获得资格；
- `CommitCurrent` 成功只代表 Bridge 调用了 Fcitx 提交接口；
- 若宿主实际插入而非替换，应用不会伪造“原子替换成功”。

## 14. 状态码与失败处理

### 14.1 取词失败

常见状态码：

- `SOURCE_BINDING_UNAVAILABLE`：无法绑定来源窗口；
- `SOURCE_UNAVAILABLE`：来源进程身份不可用；
- `SOURCE_HIDDEN`：应用已被用户隐藏；
- `SELECTION_NOT_FRESH`：没有本次手势的新鲜选区；
- `SELECTION_RANGE_UNSUPPORTED`：AT-SPI 无法提供合法范围；
- `PRIMARY_UNAVAILABLE`：PRIMARY 不可用或 owner 不匹配；
- `PRIMARY_IDENTITY_MISMATCH`：PRIMARY owner 与来源进程不相关；
- `POLICY_BLOCKED`：密码/未知/受保护对象被策略阻止；
- `ACCESSIBLE_DEFUNCT`：无障碍对象已经失效；
- `CAPTURE_TIMEOUT`：超过 1200ms 取词截止时间；
- `TargetInvalidated`：来源窗口、父链、身份或坐标路径变化。

### 14.2 写回结果

- `WRITE_CANCELLED`：事务尚未发送即被取消；
- `TARGET_CHANGED`：宿主、来源、焦点或身份变化；
- `TARGET_NOT_FOCUSED`：原 InputContext 不再聚焦；
- `SELECTION_CHANGED`：原选区范围或 surrounding text 变化；
- `FOCUS_TIMEOUT`：等待宿主/Fcitx 焦点超时；
- `TARGET_BLOCKED`：密码、敏感控件或终端；
- `COMMIT_SENT`：已调用 `commitString()`；
- `OUTCOME_UNKNOWN`：请求可能已发送，但无法确认宿主结果。

遇到 `OUTCOME_UNKNOWN` 不自动重试。因为宿主可能已插入一次，重试会造成重复内容。

## 15. 安全与隐私边界

### 15.1 数据边界

- 仅处理用户明确选中的文本和用户主动输入的问题；
- 不自动读取全文、屏幕、页面或输入历史；
- 不读取系统 `CLIPBOARD`；
- 正文不进入普通日志；
- 模型请求受本地/云端模式和隐私策略控制；
- `primary-compat` 结果必须按“控件隐私未完全核实”处理。

### 15.2 写回边界

- 取词权限和写回权限分离；
- 只读控件不能因为能读到文本就获得通用写回权；
- 终端明确禁止写回；
- 写回只能由用户点击结果面板按钮触发；
- 写回只允许一次提交；
- 不承诺原子替换、撤销和所有宿主的一致行为。

### 15.3 X11 断连和锁屏范围

当前版本不查询、订阅或轮询锁屏服务，也不伪造“已解锁”。X11 连接断开时：

- 停止新的取词；
- 撤销候选和等待中的写回；
- 取消未发送模型任务；
- 已发送写回不能撤回，UI 保留“请检查原应用且不要重试”的提示。

## 16. 支持矩阵与当前能力判断

| 场景 | 取词主路径 | 写回 | 当前判断 |
| --- | --- | --- | --- |
| 普通 Qt/GTK 文本控件 | AT-SPI | 条件性 Fcitx lease | 取词和安全门禁已实现，需按应用版本验证 |
| 浏览器文本内容 | AT-SPI/安全 PRIMARY | 通常不开放 | 取词依赖浏览器无障碍选区暴露，不能承诺所有版本 |
| 文本编辑器 | AT-SPI | 条件性 Fcitx lease | 已有编辑器验证记录 |
| 终端 | AT-SPI/PRIMARY | 明确禁止 | 可取词不等于可写回 |
| WPS Writer DOCX | 精确 WPS PRIMARY 兼容路径 | `CommitCurrent` 兼容写回 | 已有隔离/安装版有限验证，不代表全量稳定 |
| WPS PDF | 不进入 WPS Writer 特例 | 不开放 | 当前目标外，不能复用 Writer 结论 |
| 任意嵌入式控件 | 严格来源绑定，必要时拒绝 | 拒绝 | 不做通用 PRIMARY 放宽 |
| Wayland 应用 | 未实现 | 未实现 | 当前范围外 |

## 17. 已验证内容与未验证边界

### 17.1 已有证据

仓库中可参考：

- `docs/design/07-selection-capture-verification.md`：早期取词验证；
- `docs/design/08-browser-selection-verification.md`：浏览器选区时序问题；
- `docs/design/09-xrecord-selection-verification.md`：XRecord 路线；
- `docs/design/10-xorg-active-selection.md`：Xorg 当前取词约束；
- `docs/design/12-crow-primary-compatibility.md`：PRIMARY 兼容调查；
- `docs/design/13-uos-ai-technical-enhancement.md`：UOS AI 借鉴结论；
- `docs/design/14-fcitx-compatible-writeback.md`：Fcitx 写回接口；
- `docs/design/16-x11-embedded-source-binding.md`：嵌入式来源绑定；
- `docs/design/18-wps-writer-primary-integration.md`：WPS Writer 特例；
- `docs/research/wps-installed-writeback-validation-20261103.md`：安装版 WPS 有限验证；
- `docs/research/fcitx-installed-session-validation-20261103.md`：真实会话 Bridge/WPS 验证。

### 17.2 不能宣称已完成的内容

- 所有浏览器、办公软件、PDF 阅读器和终端版本的通用取词；
- WPS PDF 取词；
- 所有应用的原子替换和可靠撤销；
- `commitString()` 后宿主实际行为的统一确认；
- Wayland 支持；
- 锁屏自动暂停；
- 通过测试夹具推导真实桌面全量验收；
- 端侧模型质量、云端网络和真实 Key 的持续可用性。

## 18. 排障建议

### 18.1 没有 AI 入口

按以下顺序检查：

1. 是否运行在 Xorg/X11；
2. GUI 是否已自动启动并拉起 `ai-selection-agent`；
3. Agent 是否向 GUI 返回 `PolicyAck(enabled=true, x11_available=true)`；
4. 是否点击了已隐藏应用；
5. 是否有 `Candidate`，以及是否出现 `SOURCE_BINDING_UNAVAILABLE`；
6. 释放后是否在 1200ms 内出现 `SelectionReady` 或 `SelectionRejected`；
7. 普通应用检查 AT-SPI 是否暴露文本选区；
8. WPS Writer 检查 host/document 双身份和 PRIMARY owner/revision；
9. 确认没有把 `primary-compat` 误看成 AT-SPI 严格路径。

### 18.2 写回按钮不显示

检查：

1. Agent 是否发送 `FcitxCapability(available=true)`；
2. Fcitx5 是否加载 `ai-selection-bridge` 插件；
3. 普通应用是否有焦点 InputContext、程序名和来源程序匹配；
4. 是否属于终端、密码或敏感控件；
5. WPS 是否精确命中 Writer 兼容路由；
6. 结果是否为当前 `selection_id`，不是历史结果；
7. Bridge owner 是否在预检和提交期间发生变化。

### 18.3 写回结果不确定

看到 `COMMIT_SENT` 或 `OUTCOME_UNKNOWN` 时，不要自动再次点击或重试。先回到宿主应用检查：

- 选区是否被替换；
- 文本是否插入到光标位置；
- 是否发生重复内容；
- 是否需要使用宿主自身撤销。

## 19. 后续演进建议

在不破坏当前守卫的前提下，后续可按以下顺序推进：

1. 为浏览器、WPS Writer、主流编辑器建立真实版本兼容矩阵；
2. 继续完善 AT-SPI 对象与 X11 来源的映射，减少 `primary-compat` 范围；
3. 为可认证宿主增加明确的替换适配器，而不是扩大 `commitString()` 的假设；
4. 将写回结果拆成“请求已发送”“宿主已确认替换”“结果未知”三类用户可理解状态；
5. 在单独设计和验收后再考虑 Wayland，不把当前 X11 方案直接移植为 Wayland 假设；
6. 对 WPS PDF 单独调查其窗口模型和可访问性能力，不复用 Writer 的身份规则。

## 20. 关键源码索引

| 主题 | 文件 |
| --- | --- |
| XRecord 鼠标和 Escape | `src/selection-agent/x11gesture.cpp` |
| 选区来源绑定 | `src/selection-agent/x11selectionsource.cpp` |
| AT-SPI 取词 | `src/selection-agent/accessibility.cpp` |
| PRIMARY 读取 | `src/selection-agent/primaryselection.cpp` |
| Agent 状态机 | `src/selection-agent/agent.cpp` |
| GUI 写回协调 | `src/app/controller.cpp` |
| Fcitx D-Bus 客户端 | `src/selection-agent/fcitxwriter.cpp` |
| Fcitx5 Bridge 服务 | `src/fcitx-bridge/bridge.cpp` |
| 结果面板写回按钮 | `src/ui/resultpanel.cpp` |
| 取词和写回安全常量 | `src/domain/contracts.h` |
