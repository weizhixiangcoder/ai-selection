# 14 Fcitx5兼容写回（0.1.10）

## 1. 最新需求与能力边界（ADR-027）

用户在UOS AI源码审查后明确要求“参考AI随航的Fcitx输入法提交文本实现写回或替换”。据此覆盖旧设计中**绝对禁止输入法通信**的限制：应用仍是独立Qt6/DTK6桌面助手，取词不依赖输入法，但新增可关闭的Fcitx5兼容提交后端。不引入输入法按键处理、预编辑、逐字删除、剪贴板粘贴或模拟按键；本期仍仅Xorg。

本次允许的是显式标记的**兼容写回**，不是把Fcitx认证为宿主条件事务。结果完整生成后显示“写回 / 替换（Fcitx兼容）”：由宿主处理一次commitString，原选区仍有效时通常替换，否则可能插入。不提供“保留原选区并在原caret插入”的独立插入按钮。D07的原子替换/独立插入仍未认证，不能据此宣称PRD全量完成；D15/ADR-026中不接入Fcitx的结论是旧决策，由本轮限定例外覆盖。

## 2. 部署与调用链

```text
SelectionReady -> agent FcitxWriter -> Bridge.Capture(selectedText, executable basename)
              <- 原输入上下文的一次性token（只留在agent）
              -> FcitxCapability(selection_id, available) -> UI
完整结果 -> 默认No确认 -> FcitxCommit(selection_id, transaction_id, plain text)
        -> agent重验来源/锁屏/隐藏 -> 受控激活原窗口 -> Check(token)
        -> Bridge.Commit(token, text) -> 原IC.commitString(text)
        <- COMMIT_SENT / 固定拒绝码 / OUTCOME_UNKNOWN
```

- 独立实现`src/fcitx-bridge/`插件，随主包安装`libai-selection-fcitx.so`及`ai-selection-bridge.conf`；未复制授权不明确的UOS生产代码。
- 会话服务/接口均为`org.deepin.AISelection.FcitxBridge1`，对象路径`/org/deepin/AISelection/FcitxBridge1`。不是标准Fcitx5控制器接口，也不依赖AI随航的`/uosai/PaddingString`，避免其返回签名不匹配及V25插件交付缺口。
- 运行需要Fcitx5 >=5.1.12及宿主通过Fcitx输入模块建立IC。取词在插件缺失时仍正常工作，只不显示兼容按钮。安装后需用户通过输入法菜单重启Fcitx5或重新登录；程序/包安装脚本**不自动重启输入法**，不加载到正在运行的输入法进程，不接触用户预编辑内容。
- 构建增加`libfcitx5core-dev`依赖（包含config/utils开发依赖）；插件为原生Fcitx addon，不链接Qt5或混用Qt6 UI栈。Fcitx4及其他输入法本轮不支持，不自动切换系统输入法。

## 3. 原目标绑定与隐私守卫

1. agent在本次有效取词后、来源仍聚焦时请求Capture；未获token不开放按钮。已知AT-SPI只读、终端可执行文件、隐藏/锁屏/失效目标不尝试；插件另拒绝Password/Sensitive/Terminal能力标志。
2. 插件只接受当前有焦点且program basename与来源可执行名一致的IC；记录原IC UUID，不在提交时随意选择另一个“当前输入框”。程序名来自客户端，**不是不可伪造的进程认证**；agent同时保留X窗口/PID/启动时间/路径交叉检查。包装器/不同程序名可能导致保守拒绝。
3. 若IC提供有效surroundingText，仅访问其缓存的**selectedText、cursor、anchor**匹配原选区；不向宿主额外索取全文，不把周边上下文送入模型。提交前重比对范围/选区；已验证的缓存失效则拒绝。无有效surroundingText允许兼容提交，但无法证明选区/文档未变化，必须在确认中披露，不能标记原子替换或完整控件隐私已验证。
4. 128bit随机token绑定D-Bus唯一调用者、原IC、原选区（若可验证）和5分钟有效期；每调用者最多一个、全局最多64个，每秒清理过期项。token和选区只在私有内存，不入配置/历史/普通日志。会话总线不是同UID恶意进程隔离边界。
5. agent捕获时固定桥服务的唯一owner；重启后不能把旧token发给新实例。关闭面板、取消、新选区、外部点击、第三应用激活、锁屏、策略变化或源退出使token失效；恢复只读结果不恢复写权限。
6. 点击后默认No确认，返回时重验面板QPointer、selection/session及能力；截断输入、部分/失败/取消结果、诊断模式均不得提交。设置`writeback/fcitxEnabled`默认true，可关闭；关闭使现有会话及token失效。

## 4. 提交、焦点与结果语义

- 最多从本应用受控请求激活捕获时的原窗口，1500ms内等待原窗口与IC实际聚焦；当前为第三应用时拒绝，不抢焦点。Check可以轮询，**Commit不得轮询重试**。
- agent在最终发送前重验锁屏/来源及截止。插件在Fcitx事件线程内重验UUID/敏感标志/可用选区，消费token后只调用一次commitString；不先删除选区、不调用deleteSurroundingText。正文<=128KiB、有效UTF-8且无NUL，保留空白/缩进/Unicode。
- 最终原子性只到“在该IC提交一次消息”，并不包含宿主处理、文档版本条件或撤销事务。不同宿主可能替换、插入、忽略或改变格式；需要焦点恢复的Qt控件也可能重建IC，此时保守拒绝。Fcitx未核实的控件可能不可靠提供只读/密码标志，这不能被来源检查替代。
- 插件回复`COMMIT_SENT`只表示已调用输入法提交，UI明确“请检查原输入框”，不映射为D07的Applied。其他已知前置拒绝表示未调用commitString；提交后超时/异常/中断为OutcomeUnknown，不自动重试或撤销。UI等待最多4000ms，即使恢复结果窗也不重发旧transaction。
- 成功或一次提交尝试后消费写权限，禁用旧结果再次写入；复制/重新生成仍可用，但没有新划词不重新授予写权限。日志只有固定原因码和能力布尔值，无正文/凭据/token/范围摘要。
- 本应用不读取或写入CLIPBOARD来完成写回，也不修改PRIMARY；宿主正常处理编辑后改变自己的选区属于宿主行为，不保证PRIMARY跨编辑保持不变。显式“复制结果”仍可写CLIPBOARD。

## 5. 代码与验证映射

| 模块 | 源码 | 责任 |
| --- | --- | --- |
| 原生插件 | `src/fcitx-bridge/bridge.* / factory.cpp` | 原IC token、敏感/终端/选区检查、单次提交、固定状态 |
| 异步客户端 | `src/selection-agent/fcitxwriter.*` | owner固定、500ms请求、取消、未知结果与不重试 |
| 系统守卫 | `src/selection-agent/agent.*` | 来源生命周期、策略、受控恢复焦点、私有IPC |
| 界面 | `src/app/controller.* / src/ui/resultpanel.*` | 完整结果门禁、默认No确认、单独兼容按钮、设置、双语状态 |
| 合成边界测试 | `tests/integration/fcitx_writeback_tests.cpp` | 私有D-Bus及真实插件类/合成IC；不是真实宿主认证 |
| 实际输入模块测试 | `tests/integration/fcitx_host_tests.cpp` | 隔离Fcitx5加载插件、Qt输入框提交/撤销/密码负例；不等于WPS/浏览器验证 |

T32验收计划覆盖上下文/来源变化、一次性、取消/默认No、错误签名/服务丢失、选区变化、纯文本保真与完整入口接线。最终执行结果在06实现状态记录；测试只能操作私有总线、私有显示和合成数据，不自动同意WPS协议或操作用户真实桌面。

本轮非桌面10/10及`--fcitx-only`定向实际输入模块通过；完整桌面套件仍存在AT-SPI取词/生命周期不稳定失败，**没有完成完整回归放行**。WPS/浏览器写回及完整入口到宿主的端到端验收尚未执行，具体证据与阻塞以[06当前迭代](06-implementation-status.md)为准。

## 6. 使用与故障定位

安装0.1.10并退出旧应用后台，重启Fcitx5或重新登录；新选中文字、生成完整结果，符合条件时点击兼容按钮并确认。设置可关闭该能力。插件缺失或目标未通过Capture时按钮隐藏，仍可复制，不要反复点击尝试未知结果。

可只读检查服务是否存在，不读取输入上下文或发送文本：

```sh
gdbus introspect --session --dest org.deepin.AISelection.FcitxBridge1 \
  --object-path /org/deepin/AISelection/FcitxBridge1
```

不存在：先检查包内插件/配置、Fcitx版本与加载状态，再由用户重启输入法。服务存在但无按钮：可能未连接Fcitx、IC program不匹配、焦点已变、AT-SPI只读/终端/敏感标志、可用选区不一致或模型输入截断。使用`ai-selection --debug`收集固定能力/拒绝码，不共享正文或凭据。本轮不承诺WPS、Chromium或全部浏览器输入框已兼容。

## 5. WPS Writer最小宿主验证（2026-11-01）

真实 WPS Writer DOCX 中已完成一次受限机制验证：同一 D-Bus caller 使用 `Capture -> Check -> Commit`，`Check` 返回 `READY`、`Commit` 返回 `COMMIT_SENT`，WPS 实际替换选区；重复提交同一 token 返回 `LEASE_INVALID`；跨应用焦点变化保护本轮未形成可采信证据。中文、emoji、换行和缩进可见保留。详细证据见[最小宿主验证报告](../research/wps-fcitx-minimal-host-writeback-validation-20261101.md)。

本验证直接调用已安装桥接服务，绕过了 AI Selection UI/Controller 当前的 Writer 只读门禁；系统运行版本为 `0.1.14`，源码 `0.1.15` 未安装。因此它只证明 **UOS 风格 Fcitx 兼容提交在当前 WPS Writer DOCX 中可产生替换效果**，不证明正常产品链路已完成，也不证明认证原子替换、独立插入、文档 revision 校验、宿主 ACK 或完整撤销。Writer 的生产 `read_only` 门禁保持不变。
