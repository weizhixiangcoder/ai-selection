# 14 Fcitx5兼容写回（0.1.10）

## 2026-11-04 新批准：Writer 点击时提交

[25章](25-current-writeback-keyring.md)覆盖本章针对精确 Writer 的提前租约要求：
Writer 仅预检 Bridge 并固定 owner，用户确认/恢复原宿主后调用 CommitCurrent，
提交时选当前聚焦 IC。不是原 IC UUID 恢复或文档认证；普通应用原租约不变。
下面 11-03 的“下一步先增强 Capture”是旧研究结论，不是本次实施顺序。

## 2026-11-03 特定IC来源进程机制（尚未接入生产）

[来源验证](../research/wps-source-link-validation-20261103.md)支持公开ObjectVTableBase回调内
读取特定UUID的frontend sender并经总线PID核对XRes document进程；不是通用owner查询接口。
严格FocusIn 20轮均匹配正文，19READY/1空Capture后同UUID恢复；另一接口批17/3独立记录。
来源归属缓存不是租约，PID匹配不能选IC或认证DOCX。拟先做当前Capture附加进程校验设计，
处理sender/UUID生命周期、异步代际和来源复验，后再评审不可提交预绑定/同UUID恢复。
不得直接吸收实验Verify同步调用或以同program重选目标；生产协议与守卫保持不变。

## 2026-11-03 提前UUID观察结果（不是生产预绑定）

[新40轮调查](../research/wps-prebind-validation-20261103.md)39次Capture为同Begin UUID，
1次取词超时；未出现Capture空IC，不能认证空窗恢复。8种合成边界区分同program不同UUID、
销毁/重建、敏感/终端及无焦点，但尚未实现候选状态机，敏感字段仅快照。
生产阻塞在Agent按下观察/来源绑定与原IC之间缺少可验证关联，不能将Control.Begin或
program相同当认证。下一步先设计该关联和不可提交预绑定/最终租约门禁，不直接前移Capture。

## 2026-11-03 原生WPS空窗证据与修复门禁

[40轮验证](../research/wps-native-focus-validation-20261103.md)中正常入口18/20 READY、
暂停测试GUI17/20 READY；5次原生空IC均在FocusOut/下一FocusIn之间，无Destroy。
因此不能仅归因入口展示，先Capture后SelectionReady不足以构成充分修复。
布尔事件不证明下一FocusIn为原IC，禁止等任意同program、last-used回退或Capture重试。
下一候选为更早且可认证的原IC预绑定/同事务恢复等待，未实现、未批准为生产修复；
先证明身份连续、双来源/caller-owner、敏感/取消/销毁终止及一次提交边界再推进。
本轮没有模型请求/写回，不替代实际会话验收，不解释全部历史失败，不解决中文撤销。

## 2026-11-03 共享连接安装后实际会话验证

最终共享载荷已安装，Fcitx34444实际映射新插件且Bridge/frontend同owner。实际会话/安装GUI与Agent/隔离WPS/假模型固定10次为9次可见替换、1次CAPTURE_NO_CONTEXT且不提交；额外默认No通过、中文可写但单步撤销仍失败。说明共享Bus并未消除全部真实WPS无IC空窗，不能将机制探针或9/10称完整修复。下一候选先做真实WPS焦点生命周期定向诊断，不自动重捕获、不取历史IC、不放宽原IC/敏感守卫。安装门禁解除、其余边界见[实际会话记录](../research/fcitx-shared-installed-validation-20261103.md)。

## 2026-11-03 共享DBus模块连接最小生产接入

用户确认继续原生A/B后的下一步。本轮factory从硬依赖`dbus`模块取得借用Bus，通过已安装Fcitx公开`callWithSignature<fcitx::dbus::Bus *()>("DBusModule::bus")`调用；名称与签名已对照官方5.1.12模块头，与`call<IDBusModule::bus>()`最终展开相同，不复制模块头或引入当前镜像不可达的modules-dev依赖。构建仍用Fcitx5Core>=5.1.12；运行显式依赖fcitx5-modules>=5.1.12。缺模块/空或不可用Bus即不加载，不回退独立连接。

Bridge构造注入`Bus&`，不创建、attach/detach、关闭或释放Fcitx名称；仅注册本接口并用原Queue申请本服务名。析构先停止定时器、撤销对象槽，再释放本对象成功申请（包括排队）的名称；后续初始化异常同样回滚。硬依赖确保dbus在Bridge后析构。Bridge重建可能保留相同unique owner，但旧租约表已销毁，随机token不迁移；Agent仍固定原owner/caller，不改协议或重捕获。

新增测试覆盖共享owner、同连接析构后控制接口继续工作/路径消失/名称释放/超过一秒定时器无悬空回调/重建后旧token无效、另一个caller不能Check/Commit/Cancel原租约、队列Bridge卸载但连接存活不能晋升，以及Check后同program另一IC或cursor改变时Commit拒绝。生产Capture/Check/Commit/Cancel守卫不变，不使用last-used或追加sleep。历史A/B报告与证据保持原基线，不再要求历史源码散列等于当前源码；当前探针验证已接入的共享实现，历史A/B重现需checkout其提交。

构建、安装与宿主验收结果单独见[共享接入验证](../research/fcitx-shared-bus-integration-validation-20261103.md)；不能因本段实现描述推断已安装、真实WPS根因全部解释或中文撤销已修复。

## 2026-11-03 原生顺序最小A/B（仅测试）

私有真实Fcitx前端已证实：独立Bridge Bus可在已路由的Out/In之间执行Capture；临时复用`IDBusModule::bus()`后同刺激顺序为Out→In→Capture。每变体2001次，成功/拒绝与实际读取一致，明确失焦、另一program或销毁不授权；无提交、无生产修改。这里只通过机制验证，不能宣称真实WPS根因已全部解释或共享迁移已交付。后续候选需明确dbus开发依赖、借用Bus与槽生命周期，原Queue/caller/unique owner/原IC/选区/敏感守卫及一次提交保持；先回归再安装宿主验证。见[完整证据](../research/fcitx-native-focus-order-validation-20261103.md)。历史安装后方法头证据仍不等于当时原生顺序。

## 2026-11-03 新诊断安装后定位（最新）

用户系统重启后新插件已加载。实际会话/隔离WPS固定10次：7次正文替换、2次`CAPTURE_NO_CONTEXT`且不提交、1次`ORIGINAL_IC_WAIT`超时；额外中文可见但单步撤销仍失败。只读焦点对照支持Capture执行时暂无焦点IC，不能证明AI入口抢焦点；方法到达顺序不等于Fcitx独立Bus间应用顺序。共享DBus模块或单次事件驱动等待仅为待验证候选，不属于本轮实现，也不授权重捕获/使用历史IC。计数、日志隐私与下一最小验证见[安装后记录](../research/fcitx-diagnostics-installed-validation-20261103.md)，当前捕获/目标/提交守卫保持。

## 2026-11-03 Capture能力不可用的最小诊断

本切片只消除故障信息折叠，不修复或猜测前次WPS固定10次中2次能力不可用的根因。沿用原`Capture(ss) -> s`接口：成功仍返回32位小写hex租约；拒绝返回有限大写原因码，不抛带正文的D-Bus错误、不增加探测请求。拒绝优先级按现有检查顺序细分为`CAPTURE_CALLER_INVALID / INPUT_INVALID / NO_CONTEXT / PROTECTED / TERMINAL / NOT_FOCUSED / PROGRAM_MISMATCH / SELECTION_MISMATCH / CAPACITY / RANDOM_FAILED`（后九项同样带`CAPTURE_`前缀）。surrounding无效仍允许兼容租约，不改变拒绝条件、同caller旧租约清理位置或容量/随机数策略。原因码只表示最先命中的拒绝条件，不能反推其余条件都通过。

Agent在`info/debug`经现有日志开关输出两个事件：`writeback.capture.owner`和`writeback.capture.reply`。每次Capture分配进程内独立`request_id`，两个事件关联该ID，各自记录`elapsed_ms`，不冒充产品任务ID或完整取词/写回耗时；不关联选区ID。owner正常为`OWNER_READY`，服务无owner为`OWNER_MISSING`，正常空owner为`OWNER_INVALID`；传输错误固定映射为`DBUS_TIMEOUT / DBUS_SERVICE_UNAVAILABLE / DBUS_ERROR`。Capture正常为`CAPTURE_READY`，旧插件空回复为`CAPTURE_LEGACY_REJECTED`，未在语义白名单中的回复为`CAPTURE_PROTOCOL_INVALID`。原始错误名/消息、未知原因码、token、选区、模型正文、路径、程序名和IC/owner身份均不输出；日志原有进程pid等信封元数据不变。`off/error`不输出新增info事件，运行时切换继续生效。

取消或新一轮Capture使旧epoch失效：旧回复只记`CAPTURE_CANCELLED`，不得更新当前能力或调用旧业务回调；仅晚到的合法token向其原unique owner发送Cancel，拒绝码不可当token。保持owner查询和Capture各500ms、一次Capture、owner固定、无自动重捕获或提交重试。writer销毁后不运行旧回调；未返回给存活writer的租约仍按原TTL清理，不新增后台恢复。

滚动升级兼容：新Agent+旧插件仍可写，拒绝粒度只到LEGACY；旧Agent+新插件成功路径不变，正常拒绝码无法通过其token正则。旧Agent过期回调可能`Cancel(原因码)`，桥接仅按原caller/token精确查表，无匹配且不会删除合法租约；有回归覆盖。新Agent进一步严格拒绝含尾换行的token。D-Bus服务名、签名、Check/Commit/Cancel及默认No守卫不变；插件热更新不生效，只有用户正常重启Fcitx后才有新拒绝码，不由应用或测试重启用户输入法。

测试与边界见[Capture诊断验证](../research/fcitx-capture-diagnostics-validation-20261103.md)。源码隔离测试通过不代表新插件已安装/已加载，也不能事后还原历史两次失败。下一步在新插件加载后采样新一轮WPS合成DOCX的产品入口，先读原因码再决定修复，禁止先延长等待或放宽原目标检查。

## 2026-11-03 安装并重启后：实际Bridge已恢复

用户安装Queue修复后重启，当前Bridge与控制器均归实际Fcitx37404，插件散列匹配新包。使用实际总线/锁屏服务和隔离显示的安装版WPS产品链路，10次新选区8次替换、2次能力不可用；额外中文和独立重选成功，默认No取消通过，中文单步撤销仍不完整。详见[实际会话验证](../research/fcitx-installed-session-validation-20261103.md)。不再把服务缺席/待安装列作当前阻塞，也不将有限样本当作稳定性、原子替换或真实模型验收；本轮不改变守卫。

## 2026-11-03 重启名称竞争最小修复

用户重启后新Fcitx已映射当前插件，Bridge仍无owner。私有总线双实例回归复现：旧实例占名时新插件`requestName(None)`失败并撤销接口，之后旧实例退出也无法恢复。最小修复改为`Queue`，只排队保留接口，不抢占旧owner；旧进程退出由总线提升，租约不迁移，旧token在新进程仍拒绝，一次提交/未知不重试及所有目标守卫不改。排队成功不等于已持名；退出时连接销毁清除排队资格。详见[复现及验证](../research/fcitx-bridge-restart-validation-20261103.md)。普通会话须安装修复版并由用户安全重启后另验，中文撤销失败仍保留。

## 2026-11-03 安装版复核

安装文件已核对，安装路径组件在隔离Xorg桌面完成真实WPS产品入口链路：固定批次10次新选区9次替换、1次能力不可用；独立重选及中文正例后共11次发送并观察到正文变化。默认No取消通过，中文单步撤销和ASCII单步重做未通过。普通会话Bridge服务没有owner，旧Fcitx进程映射已替换文件，初始化根因未定；未擅自重启输入法。此结果取代“尚未验证安装版入口”的绝对描述，但不是普通用户会话、真实模型、认证原子替换或全宿主通过。完整环境、失败分母及合成证据见[验证报告](../research/wps-installed-writeback-validation-20261103.md)。本轮未改变后文任何运行时守卫或能力边界。

## 1. 最新需求与能力边界（ADR-027）

用户在UOS AI源码审查后明确要求“参考AI随航的Fcitx输入法提交文本实现写回或替换”。据此覆盖旧设计中**绝对禁止输入法通信**的限制：应用仍是独立Qt6/DTK6桌面助手，取词不依赖输入法，但新增可关闭的Fcitx5兼容提交后端。不引入输入法按键处理、预编辑、逐字删除、剪贴板粘贴或模拟按键；本期仍仅Xorg。

本次允许的是显式标记的**兼容写回**，不是把Fcitx认证为宿主条件事务。结果完整生成后显示“写回 / 替换（Fcitx兼容）”：由宿主处理一次commitString，原选区仍有效时通常替换，否则可能插入。不提供“保留原选区并在原caret插入”的独立插入按钮。D07的原子替换/独立插入仍未认证，不能据此宣称PRD全量完成；D15/ADR-026中不接入Fcitx的结论是旧决策，由本轮限定例外覆盖。

## 2. 部署与调用链

```text
SelectionReady -> agent FcitxWriter -> Bridge.Capture(selectedText, executable basename)
              <- 原输入上下文的一次性token（只留在agent）
              -> FcitxCapability(selection_id, available, compatibility) -> UI
完整结果 -> 默认No确认 -> 重验并隐藏结果窗 -> 请求激活冻结原host -> 延迟约200ms -> FcitxCommit(selection_id, transaction_id, plain text)
        -> agent重验来源/锁屏/隐藏 -> 受控激活原窗口 -> Check(token)
        -> Bridge.Commit(token, text) -> 原IC.commitString(text)
        <- COMMIT_SENT / 固定拒绝码 / OUTCOME_UNKNOWN
```

- 独立实现`src/fcitx-bridge/`插件，随主包安装`libai-selection-fcitx.so`及`ai-selection-bridge.conf`；未复制授权不明确的UOS生产代码。
- 会话服务/接口均为`org.deepin.AISelection.FcitxBridge1`，对象路径`/org/deepin/AISelection/FcitxBridge1`。不是标准Fcitx5控制器接口，也不依赖AI随航的`/uosai/PaddingString`，避免其返回签名不匹配及V25插件交付缺口。
- 运行需要Fcitx5 >=5.1.12及宿主通过Fcitx输入模块建立IC。取词在插件缺失时仍正常工作，只不显示兼容按钮。安装后需用户通过输入法菜单重启Fcitx5或重新登录；程序/包安装脚本**不自动重启输入法**，不加载到正在运行的输入法进程，不接触用户预编辑内容。
- 构建增加`libfcitx5core-dev`依赖（包含config/utils开发依赖）；插件为原生Fcitx addon，不链接Qt5或混用Qt6 UI栈。Fcitx4及其他输入法本轮不支持，不自动切换系统输入法。

## 3. 原目标绑定与隐私守卫

1. agent在本次有效取词后、来源仍聚焦时请求Capture；未获token不开放按钮。除第7项精确Writer兼容例外外，已知只读目标不尝试；终端可执行文件、隐藏/锁屏/失效目标始终拒绝，插件另拒绝Password/Sensitive/Terminal能力标志。
2. 插件只接受当前有焦点且program basename与来源可执行名一致的IC；记录原IC UUID，不在提交时随意选择另一个“当前输入框”。程序名来自客户端，**不是不可伪造的进程认证**；agent同时保留X窗口/PID/启动时间/路径交叉检查。包装器/不同程序名可能导致保守拒绝。
3. 若IC提供有效surroundingText，仅访问其缓存的**selectedText、cursor、anchor**匹配原选区；不向宿主额外索取全文，不把周边上下文送入模型。提交前重比对范围/选区；已验证的缓存失效则拒绝。无有效surroundingText允许兼容提交，但无法证明选区/文档未变化，必须在确认中披露，不能标记原子替换或完整控件隐私已验证。
4. 128bit随机token绑定D-Bus唯一调用者、原IC、原选区（若可验证）和5分钟有效期；每调用者最多一个、全局最多64个，每秒清理过期项。token和选区只在私有内存，不入配置/历史/普通日志。会话总线不是同UID恶意进程隔离边界。
5. agent捕获时固定桥服务的唯一owner；重启后不能把旧token发给新实例。关闭面板、取消、新选区、外部点击、锁屏、策略变化或源退出使token失效；恢复只读结果不恢复写权限。普通路线的第三应用激活仍撤销；第18章 Writer PRIMARY 路线只因活动窗口变化不立即销毁租约，以容忍 WPS 选区工具栏，不重绑或信任该浮窗。最终提交时若活动窗口既非原 host 也非本应用，仍拒绝并取消；隐藏延迟、host 激活、Bridge Check 与原 IC 守卫不变。焦点离开后返回且无其它失效证据不单独证明选区仍有效，无 surroundingText 的兼容风险继续披露。
6. 点击后默认No确认，返回时重验面板QPointer、selection/session及能力；确认后结果窗先隐藏，约200ms后再次重验并只发送一次提交。截断输入、部分/失败/取消结果、诊断模式均不得提交。设置`writeback/fcitxEnabled`默认true，可关闭；关闭使现有会话及token失效。
7. 正常模式且由`X11SelectionSource::wpsWriter()`精确匹配的WPS Writer路线（`capture_route=wps-writer-primary`）是唯一允许`read_only=true`快照建立兼容租约的例外；读取快照仍为只读，认证writeback仍为false。该例外由独立配置`writeback/fcitxEnabled`控制，并以`compatibility=true`标记。普通只读、普通embedded、实验进程、终端及其他宿主不因本例外放宽。
8. WPS embedded来源必须冻结host/document双身份绑定：host为`/opt/kingsoft/wps-office/office6/wpsoffice`，document为`/opt/kingsoft/wps-office/office6/wps`，二者PID/窗口必须非零且不同；重验`valid()`、XRes、可见父链和捕获的双身份精确匹配，并保留取词原坐标命中及双应用隐藏守卫。Fcitx Capture的program使用document basename `wps`；提交前最终Agent Check、来源存活校验和active guard不可省略。激活和active窗口判断只使用host窗口，不能把document窗口当作宿主焦点。

## 4. 提交、焦点与结果语义

- 结果窗隐藏约200ms只是UOS交互时序，不是焦点已恢复或提交成功的保证。最多从本应用受控请求激活捕获时的host窗口，1500ms内等待host与IC实际聚焦；当前为第三应用时拒绝，不抢焦点。Check可以轮询，**Commit不得轮询重试**。
- agent在最终发送前重验锁屏/来源及截止。插件在Fcitx事件线程内重验UUID/敏感标志/可用选区，消费token后只调用一次commitString；不先删除选区、不调用deleteSurroundingText。正文<=128KiB、有效UTF-8且无NUL，保留空白/缩进/Unicode。
- Controller对每个当前选区维护写回能力终态闩锁：开始新`anchor()`前保持关闭；收到新Candidate、SelectionRejected、TargetInvalidated或OutsideClick时关闭；用户确认写回、`finishWriteback()`、超时、未知结果和代理断连后也关闭。迟到或重复的`FcitxCapability`只能被丢弃，不能复活按钮或旧租约。
- Agent断连由一次性生命周期闩锁处理。IPC失败与`QProcess::finished`可能连续到达时，第一次调用保留结果面板并显示未提交/无法确认状态，后续调用不再`dismiss()`或清除上下文；即使写回已先进入`OUTCOME_UNKNOWN`或其他终态，首次后续代理故障也只取消后台任务，不清除终态结果；新建代理进程时才重置闩锁。
- 最终原子性只到“在该IC提交一次消息”，并不包含宿主处理、文档版本条件或撤销事务。不同宿主可能替换、插入、忽略或改变格式；需要焦点恢复的Qt控件也可能重建IC，此时保守拒绝。Fcitx未核实的控件可能不可靠提供只读/密码标志，这不能被来源检查替代。
- 插件回复`COMMIT_SENT`只表示已调用输入法提交，UI明确“请检查原输入框”，不映射为D07的Applied。其他已知前置拒绝表示未调用commitString；提交后超时/异常/中断为OutcomeUnknown，不自动重试或撤销。UI等待最多4000ms，即使恢复结果窗也不重发旧transaction。`OUTCOME_UNKNOWN`不得通过恢复结果窗、重新获得焦点或重复点击自动重试。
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

本轮非桌面10/10及`--fcitx-only`定向实际输入模块通过；新增Controller延迟隐藏/单次提交回归通过。完整桌面套件仍存在AT-SPI取词/生命周期不稳定失败，**没有完成完整回归放行**。当前没有宣称已安装源码入口到WPS宿主的端到端写回通过；WPS compatibility lease 的安装后E2E仍待执行，具体证据与阻塞以[06当前迭代](06-implementation-status.md)为准。

## 6. 使用与故障定位

### 2026-11-02 安装后焦点空窗修复

安装旧切片后真实新鲜选区出现 `TARGET_CHANGED`：确认框关闭和结果窗隐藏会使 `_NET_ACTIVE_WINDOW=0`，被最终 Agent 正确拒绝。不能仅等待200ms或把0/工具栏加入可信目标。Qt6.8.2 的外部 `QWindow::fromWinId()->requestActivate()` 在未映射包装对象下可能延后激活，不作为恢复实现；Controller 使用与 Agent 相同的 `_NET_ACTIVE_WINDOW` XCB 消息，仅请求冻结 `source_window`（host），不请求 document/工具栏。

“是”按钮 pressed 时记录 native 活动窗口确实属于本应用；确认返回后再检查原 panel/session/selection/能力，且当前活动窗口只可为本应用、刚关闭确认窗、原 host 或这次确认后的0空窗。第三应用活动时不发恢复请求。随后关闭确认框、隐藏结果窗、发送一次恢复请求并等待约200ms。日志 `writeback.focus.request success=true` 只表示已发请求，不是焦点或编辑成功；`writeback.focus.guard` 只记录固定原因码，不含窗口标识。

0只允许这次用户确认后的恢复请求，绝不允许 Agent 向无焦点目标提交。Agent 身份/锁屏/隐藏/原IC/Bridge Check/最终 host active 检查完全不变；宿主不接受恢复则保守拒绝，未知结果不重试。私有焦点回归入口为 `python3 tests/integration/run_desktop_checks.py --build build --focus-only`，需要 Xephyr/KWin/xdotool，仅操作合成宿主。现场证据见[安装后复核](../research/wps-writeback-installed-focus-validation-20261102.md)。

### 2026-11-02 分阶段焦点诊断

原 `FOCUS_TIMEOUT` 同时覆盖“host 未活动”和“host 活动但原 IC 未聚焦”，不能单凭终态推断原因。Agent 新增仅用于诊断的事务开始时间和最后等待阶段，不参与权限判断。`writeback.focus.wait` 仅在阶段变化时记录固定 `code` 与累计 `elapsed_ms`，结束时用 `writeback.focus.final` 记录最后阶段；原 `writeback.finished` 和 IPC 终态不变。

- `HOST_ACTIVE_WAIT`：活动窗口仍属于本应用，等待冻结 host 成为 active。
- `BRIDGE_CHECK_WAIT`：进入初次 Check，或从 host 等待重新进入 Check。
- `ORIGINAL_IC_WAIT`：Bridge Check 返回 `TARGET_NOT_FOCUSED`；后续同条件轮询不重复记录。
- `CHECK_DEADLINE`：READY 回调到达时已过截止，仍按既有 `TARGET_CHANGED` 拒绝，不提交。
- `COMMIT_DISPATCHED`：开始一次兼容提交调用，不表示 host 已接收、原子替换或撤销成功。

若结束前尚未观测到任何等待阶段，final 使用 `NOT_WAITING` 兜底；它不是成功或第六种等待条件。

1500ms预算、50ms既有条件轮询、原IC/token绑定、host/document双身份、第三应用拒绝和未知结果不重试均不改。取消/结束清理诊断状态；迟到Check回调不能写入旧事务阶段或提交正文。私有独立D-Bus连接的可控桥仅供合成测试，不安装、不替换生产桥。真实WPS间歇失败及单步撤销不完整的边界保持。

安装0.1.10并退出旧应用后台，重启Fcitx5或重新登录；新选中文字、生成完整结果，符合条件时点击兼容按钮并确认。设置可关闭该能力。插件缺失或目标未通过Capture时按钮隐藏，仍可复制，不要反复点击尝试未知结果。

可只读检查服务是否存在，不读取输入上下文或发送文本：

```sh
gdbus introspect --session --dest org.deepin.AISelection.FcitxBridge1 \
  --object-path /org/deepin/AISelection/FcitxBridge1
```

不存在：先检查包内插件/配置、Fcitx版本与加载状态，再由用户重启输入法。服务存在但无按钮：可能未连接Fcitx、IC program不匹配、焦点已变、AT-SPI只读/终端/敏感标志、可用选区不一致或模型输入截断。使用`ai-selection --debug`收集固定能力/拒绝码，不共享正文或凭据。本轮不承诺WPS、Chromium或全部浏览器输入框已兼容。

## 5. WPS Writer最小宿主验证（2026-11-01）

真实 WPS Writer DOCX 中已完成一次受限机制验证：同一 D-Bus caller 使用 `Capture -> Check -> Commit`，`Check` 返回 `READY`、`Commit` 返回 `COMMIT_SENT`，WPS 实际替换选区；重复提交同一 token 返回 `LEASE_INVALID`；跨应用焦点变化保护本轮未形成可采信证据。中文、emoji、换行和缩进可见保留。详细证据见[最小宿主验证报告](../research/wps-fcitx-minimal-host-writeback-validation-20261101.md)。

本验证直接调用已安装桥接服务，绕过了 AI Selection UI/Controller；系统运行版本为 `0.1.14`，源码 `0.1.15` 未安装。因此它只证明 **UOS 风格 Fcitx 兼容提交在当前 WPS Writer DOCX 中可产生替换效果**，不证明源码入口已安装、不证明认证原子替换、独立插入、文档 revision 校验、宿主 ACK 或完整撤销。源码切片已将Writer兼容租约与普通只读门禁分离，仍须安装后做端到端验证。
