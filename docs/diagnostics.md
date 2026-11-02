# 运行诊断（0.1.9；含历史日志设计）

## 0.1.9 PRIMARY兼容诊断

- `capture.primary.compatibility`仅记录接口缺失固定原因码；`capture.ready.method=primary-compat`说明取词成功但控件隐私未核实，不意味着安全认证。原`atspi/primary`方式保留，日志不含正文。
- `A11Y_UNAVAILABLE/A11Y_TARGET_UNAVAILABLE/SAFE_TARGET_UNAVAILABLE/SELECT_UNAVAILABLE`在兼容开关启用且PRIMARY新鲜同源时可降级；`POLICY_BLOCKED/ACCESSIBLE_DEFUNCT/TARGET_INVALIDATED`等明确拒绝不降级。`SELECTION_INVALID`也可能是密码遮罩/标点等无效内容，不能凭它推断密码识别已完成。
- 兼容引用发送任何模型前默认No确认；“未发送请求”可能是用户取消或严格模式关闭，不是模型配置按钮失效。`capture/primaryCompatibility=false`关闭独立兼容通道；原安全PRIMARY不受影响。实际机制/风险/验证见`docs/design/12-crow-primary-compatibility.md`。

## 0.1.8 设置与浮层诊断

- 设置的“运行日志等级”可在off/error/info/debug之间切换，GUI与CLI同步，仅当前运行，不持久保存。原运行参数仍有效；默认off，不输出选区、Prompt、回答、密钥、URL或可执行路径。
- `selection.overlay.dismissed`：代理收到XRecord或同一区域DDE的Esc，控制器取消当前选区/请求并清除浮层；不表示宿主按键被截获。普通按键不记录或转发。
- `SELECTION_TOO_LONG`：超过20000字符或原生范围超过安全读取界限，拒绝正文传输并给用户通用提示；不得为排查在日志中打印文本。
- 功能设置保存反馈位于设置页内，与模型配置保存独立；云端上传关闭、可选确认取消、严格敏感策略均在发请求前拒绝，不要以“没有网络请求”误判为按钮无效。

## 0.1.7 Xorg 主动查询诊断

- `capture.atspi.baseline/BASELINE_READY`：按下后的异步安全范围基线已建立，只记录是否成功，不记录对象、坐标、范围或正文。
- `capture.atspi.active/ACTIVE_SELECTION_READY`：主动命中已读到选区；`PRIMARY_SAFE`仅表示可申请受限PRIMARY，仍须实际取回并校验正文才有入口。缺事件且PRIMARY不新鲜时必须同对象范围变化；不变返回`SELECTION_NOT_FRESH`。
- `A11Y_TARGET_UNAVAILABLE`：遍历预算内未找到可关联的AT-SPI应用；`SAFE_TARGET_UNAVAILABLE`：应用已关联但找不到安全Text表面。二者均不能用旧PRIMARY或模拟复制绕过。
- `capture.primary.freshness`增加原因码：`PRIMARY_NO_OWNER`、`PRIMARY_REVISION_UNCHANGED`、`PRIMARY_TIMESTAMP_STALE`、`PRIMARY_IDENTITY_UNAVAILABLE`、`PRIMARY_IDENTITY_MISMATCH`、`PRIMARY_UNAVAILABLE`或`PRIMARY_FRESH`。末者也不表示已读到选中文字。

默认Firefox与强制无障碍基线的证据及复测命令分开见`design/10-xorg-active-selection.md`。普通日志仍关闭，不读取用户浏览器profile、选区或凭据进行诊断。

## 0.1.6 鼠标后端诊断

默认原生 XRecord，启动 `ai-selection --settings --debug` 后应看到 `capture.monitor.ready` 的 `XRECORD_READY`；`capture.gesture.press/release` 的 `XRECORD` 表示鼠标已送到候选链路。`XRECORD_UNAVAILABLE` 后 `capture.monitor.fallback/DDE_FALLBACK` 表示改用DDE兼容源，可显式 `--selection-backend=dde` 对照（先退出旧托盘实例，不能热切换后端）。后端就绪不等于读到文本；继续检查 `capture.primary.freshness`、`capture.atspi.freshness`、`capture.read.wait` 与 `selection.ready`，不得用有鼠标事件证明全应用兼容。`SELECTION_CHANGED` 在原截止内重试，`ACCESSIBLE_DEFUNCT` 失败关闭。完整记录见 `design/09-xrecord-selection-verification.md`。

## 参数与等级

主程序接受 `--log-level off|error|info|debug`，默认 `off`；`--debug` 是debug的简写。同时指定两种写法或使用未知级别退出64。日志等级包括更严重的等级：error仅失败，info增加操作生命周期，debug增加选区候选、策略、首段输出耗时等。off不输出本应用结构化诊断，原有UI错误提示不变。

级别不写QSettings、不改登录自启动、不跨重启保留。私有代理由主程序带入 `--log-level`；运行期主进程经已认证私有IPC发送 `LoggingUpdate` 更新代理级别。手工启动代理仍需父进程的私有socket，不能把代理当命令行取词工具。

## 收集方式

```sh
# 已在后台运行，只修改当前实例；不弹设置
ai-selection --debug
# 同时唤出设置，复现配置保存和连接测试问题
ai-selection --debug --settings
# 复现后关闭；无需重启
ai-selection --log-level off
```

第二次启动只发送激活命令；成功提示说明原实例继续写到原来的stderr，**不会将原实例日志转发到本次终端或文件**。旧安装版本不支持日志激活协议时提示失败，须安装新版本并从托盘退出旧进程，再运行。

需要明确的日志文件时先从托盘或设置中退出旧实例：

```sh
umask 077
ai-selection --debug --settings 2> ai-selection-debug.log
```

应用自身不创建日志目录或文件、不做旋转。shell重定向可能截断已有文件；按需另取文件名，并避免长期开启debug。文件权限由shell/umask决定，程序启动后设置umask不能保护shell提前创建的文件。日志不含正文也属于诊断元数据，提交工单前检查，问题定位后关闭并删除不再需要的副本。

如果原后台实例stderr被桌面会话送入用户journal，可用 `journalctl --user _PID=<主进程PID> -f`；代理日志具有自己的PID，需同时按代理PID过滤，不能只查父PID就认为覆盖全部。并非每个启动方式都接入journal；不确定时采用退出重启加重定向方式。`--log-level off` 只控制应用新增的结构化日志，不拦截Qt/DTK/XCB/GLib自身输出，也不改变系统journal策略。

## 事件和字段

每条日志是独立JSON对象，固定元数据为UTC毫秒时间 `timestamp`、进程 `pid`、`component=app|agent`、`level`、`event`。只有字段白名单可进入诊断；debug不降低隐私标准。`request_id` 为当前进程递增序号，与PID组合关联请求；不是用户、选区或远端服务标识。

| 范围 | 事件示例 | 定位意义 |
| --- | --- | --- |
| 启动/退出 | app.start、app.stop、agent.launch、agent.start、agent.exited | 诊断模式标记、启动/退出/崩溃状态 |
| 单实例/IPC | activation.failed、agent.handshake.ready/failed、ipc.failed | 连接、握手、超时及协议错误码 |
| 设置 | settings.save.start/rejected/result、settings.test.start/rejected/completed/failed | 点击是否进入处理、哪条校验失败、写入/测试结果 |
| 凭据配置 | credentials.load/save.start/result | 读取/保存/删除成功与固定失败码；仅记录是否有Key |
| 选区 | selection.candidate/ready/rejected、capture.rejected、capture.policy/monitor/atspi相关事件 | 是否收到候选、安全读取是否拒绝、代理能力是否可用 |
| 锁屏 | session.lock、session.lock.changed/unavailable | 是否因锁屏或状态未知暂停 |
| 模型 | model.request.start/first_output/completed/failed/cancelled | 模式、请求序号、耗时；失败时HTTP状态与Qt网络错误整数 |
| 兼容写回焦点 | writeback.focus.wait/final、writeback.finished | 最后观测的等待阶段、累计毫秒及独立终态；阶段切换才记录，不逐轮刷屏 |

兼容写回使用 debug 日志区分窗口焦点与原输入上下文焦点。`writeback.focus.wait` 的固定 `code` 为 `HOST_ACTIVE_WAIT`（原 host 尚未活动）、`BRIDGE_CHECK_WAIT`（初次/重新进入 Bridge Check）、`ORIGINAL_IC_WAIT`（Check 返回原 IC 未聚焦）、`CHECK_DEADLINE`（READY 回调到达时预算已过）或 `COMMIT_DISPATCHED`（开始调用兼容提交，不是宿主编辑确认）。`writeback.focus.final` 记录同一事务最后阶段及 `elapsed_ms`，随后 `writeback.finished` 仍记录原协议终态。相邻同阶段不重复输出；没有事务标识、正文、token、路径或窗口ID。

`FOCUS_TIMEOUT` 应结合最后阶段定位：host 等待和原 IC 等待不是同一个条件；READY 回调超预算仍沿用 `TARGET_CHANGED`，但会记录 `CHECK_DEADLINE`。final 的兜底码 `NOT_WAITING` 仅表示结束前尚未观测到等待阶段，不是成功或额外等待条件。这些日志只证明当时哪个条件未通过，不能直接证明窗口管理器或宿主 IC 是唯一根因。1500ms预算、约200ms隐藏时序、最终守卫和未知结果不重试策略不变。

成功和失败的清理不会额外记为取消；用户取消或新请求替换旧请求才产生cancelled。无逐token日志；切换开启前的历史事件不会补记，不能以“没看到start”推断未发过请求。

常见固定原因码：
- `ENDPOINT_RESPONSES_REQUIRED`：地址不是完整 `/responses` 接口；保存校验失败，尚未验证Key。
- `ENDPOINT_HTTPS_REQUIRED`、`ENDPOINT_QUERY_FORBIDDEN`、`MODEL_EMPTY`：相应配置字段不满足约束。
- `KEY_MISSING`、`KEY_NOT_SAVED`：尚无已保存Key，或当前输入未保存。
- `CONFIG_WRITE_FAILED`、`SETTINGS_WRITE_FAILED`：凭据文件或普通配置保存失败。
- `AUTH_FAILED`：请求返回401/403；`RATE_OR_QUOTA_LIMIT`：429；其他非200为HTTP_ERROR。需结合 `http_status` 判断，不能仅凭固定码区分所有服务原因。
- `CLOUD_UNAVAILABLE`、`LOCAL_UNAVAILABLE`：网络等不可用，结合Qt数值 `network_error`；0不代表整个任务成功。
- `TASK_TIMEOUT`、`STREAM_INTERRUPTED`、`PROTOCOL_INVALID`：超时、响应中断或协议不符合要求。
- `SELECTION_NOT_FRESH`：没有本次新鲜AT-SPI选区；若有同源新PRIMARY会尝试安全后备。
- `capture.atspi.selection`记录选区事件到达；`capture.atspi.freshness`仅记录来源是否存在、新鲜度布尔值和事件年龄，`capture.primary.freshness`仅记录本次安全PRIMARY是否可用。`capture.read.wait`表示尚在固定1200ms等待窗；不输出事件源名称、网页、坐标或选区。
- `CAPTURE_TIMEOUT`：本次释放后1200ms仍未得到安全新鲜选区，候选终止。浏览器通知异步到达时，首次`SELECTION_NOT_FRESH`本身不再立刻拒绝；仍不可放宽隐私/来源检查。修复及证据见`docs/design/08-browser-selection-verification.md`。
- `SAFE_TARGET_UNAVAILABLE`：未找到安全AT-SPI文本目标，0.1.9可走隐私未核实兼容路径；`POLICY_BLOCKED`是明确密码/未知角色等拒绝，不能绕过。二者不再等价。
- `PRIMARY_UNAVAILABLE`、`PRIMARY_TIMEOUT`：后备能力/新owner/来源或文本不满足契约，或1秒未完成；`capture.ready`的`method=atspi|primary|primary-compat`只记录方式，不记录选区。
- `DDE_MONITOR_UNAVAILABLE`、`DDE_MONITOR_INVALID_AREA`：DBus调用失败或返回值不是有效32位区域ID；旧兼容代理可能把重复注册错误作为普通字符串返回，不能因此报告ready。0.1.4优先原生接口，`capture.monitor.ready`的固定代码`DDE_MONITOR_NATIVE|DDE_MONITOR_LEGACY`标识后端，不输出原始回复。

编辑器无浮窗时先核对`dpkg-query -W ai-selection`和`ai-selection --version`，再从托盘退出旧实例重启；这些版本命令只反映磁盘安装，不证明旧后台映像已换新。现场历史0.2.4不含0.1.4修复，数字排序不代表代码新旧。复现与安全验证见`docs/design/07-selection-capture-verification.md`；无需修改Key排查入口阶段故障。

终端/浏览器无反应时依次检查：`capture.policy.ack`是否启用、DDE monitor/AT-SPI是否就绪、是否产生candidate、是否被隐藏/锁屏/身份或隐私策略阻断。浏览器内容进程支持同前台子进程链；Deepin Terminal空几何兼容仅安全唯一表面。不能仅用PRIMARY有内容证明该内容是本次选区。结果窗口被遮挡可从托盘/设置“恢复当前结果”；不要为排查复制用户正文或凭据到日志。

禁止添加选中文字、问题、回答、请求体、Authorization、Key、完整URL/模型名、窗口标题、来源路径、原始服务错误或Qt `errorString()`。不要通过配置开启Qt网络body/header追踪来绕过这一边界。日志白名单过滤不是任意内容的脱敏器；新增事件须使用源码固定名称/原因码，不能把正文塞入允许字段。

## 验证边界

`runtime-logging` CTest使用子进程验证默认关闭、等级过滤、并发JSONL、白名单及注入过滤；合成网络transport验证云端成功、401失败、网络不可用与取消终态唯一且无输入/输出泄漏，不连接外网。隔离桌面脚本验证命令参数、已运行实例的动态开关与代理透传、关闭后无应用诊断、设置失败原因和凭据操作日志。所有配置和选区均为临时合成材料，不是实际用户模型或五类真实应用兼容认证。
