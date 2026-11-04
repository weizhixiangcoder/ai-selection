# 18 WPS Writer默认兼容取词与AI接入

2026-11-04 用户新批准覆盖：见[25章](25-current-writeback-keyring.md)。取词不变，精确
Writer 不再提前 Capture IC；预检 Bridge、默认 No 确认、恢复原 host 后即时 CommitCurrent。
不再保证原 IC UUID；本章以下租约及既有样本为历史，不作为新路径通过证据。

最新事实（2026-11-03后续）：用户已安装并重启，真实会话Bridge已恢复；实际总线/锁屏服务及隔离显示WPS产品入口固定10次新选区8次替换、2次能力不可用，额外中文成功，原生撤销未通过，见[本轮记录](../research/fcitx-installed-session-validation-20261103.md)。下文历史安装待验/服务缺席不覆盖此结果，完整兼容与原子替换仍未认证。

日期：2026-10-30；状态：用户已批准上一轮接入建议，并要求暂缩小隐私范围、优先实现功能；实施与现场结果另记，不能复用17章实验成绩代替本轮验收。

## 2026-11-03 验证状态更新

安装路径GUI/Agent/插件已在私有Xorg/D-Bus、合成桌面服务、假模型及真实WPS合成DOCX验证完整入口到正文：10次新选区9次替换、1次能力不可用；另有独立重选及中文正例。普通会话Bridge无owner、中文原生撤销不完整仍未通过，不宣称全量安装验收或认证替换。详见[安装版记录](../research/wps-installed-writeback-validation-20261103.md)。下文安装待验描述是历史状态；结构化合同保留完整验收未通过，另记录此隔离环境有限正例。

## 范围与批准边界

普通启动/既有桌面自启动时，PRIMARY兼容设置开启且当前手势绑定的宿主/嵌入客户符合当前已核对WPS Writer模块身份，就默认采用17章已验证的PRIMARY优先及只读快照/实时焦点分离机制，无需CLI实验参数。恢复用户点击技能、发送问题、追问和重生成时的现有模型链路。其他应用保持原路线；PDF/表格/演示不纳入新的宽松匹配。现有`--uos-compat-experiment`不删除或解除其整个进程禁模型/写回的限制。

本轮不再要求证明来源是正文控件或通过AT-SPI角色/密码检查；以Writer模块为功能边界，不把模块识别称为正文或隐私认证。无需新增逐选区确认，继续使用现有兼容取词首次持久风险同意及结果面板风险提示。关闭兼容恢复严格路径并清除该同意；不增加风险确认层或使无法识别的宿主走任意PRIMARY兜底。

明确接受：若Writer内其他输入控件主动发布PRIMARY，也可能本地读取；内容分类不能识别所有密码。现有敏感材料禁止云端/用户隐私设置仍生效，日志不含正文/凭据。不使用真实模型Key做自动验收，不保存/修改用户文档。该批准不等于本轮启用写回、替换或独立插入。

## 模块识别与最小实现

依据本机`/proc/PID/exe`和X11元数据：宿主为`/opt/kingsoft/wps-office/office6/wpsoffice`、嵌入客户为同目录`wps`；本次绑定窗口的`WM_CLASS`为精确的`wps\0wps\0`。实际身份来自已有XRes PID/可执行路径/进程开始时间验证及真实可见父链，不读取标题、文档路径或按扩展名判断。匹配要求宿主/客户不同PID与窗口、有效身份；拒绝`wpspdf`/`et`/`wpp`、宿主自身、相似路径及只有类名伪装的其他程序。固定当前安装布局，其他路径返回旧路线，不为未知发行版添加猜测规则。

`X11SelectionSource::matchesWpsWriter(host, document, windowClass)`提供可测试的身份组合判定，`wpsWriter()`在真实有效嵌入绑定上读取有界STRING/8位`WM_CLASS`后调用。它只证明受支持模块特征，不能单独认证正文、文件格式或无敏感内容。匹配一次固定到本次candidate，所有取消/策略更新/源失效清理；不以当前焦点重新绑定。

Agent用统一`primaryFirst()`选择“显式实验或正式Writer”且兼容开启的读取分支：释放和新PRIMARY汇合后立即安排一次异步转换，不启动本次AT-SPI基线；原来源/XRes/父链/坐标、同源新owner/revision、release+1200ms、单个在途及取消/锁屏/隐藏/结构失效保留。仅单纯活动窗口变化不撤销原绑定只读快照，不认证浮窗同属宿主。新PRIMARY不更新已完成快照。

Candidate和SelectionReady携带固定元数据`capture_route=wps-writer-primary`。最终快照仍为`capture_method=primary-compat`、`privacy_verified=false`、`read_only=true`、`write_capability=unsupported`；只读capture和认证writeback均不因本例外改变。只有在独立配置`writeback/fcitxEnabled`开启、正常模式、结果完整且路线仍为精确Writer匹配时，Agent才建立带`compatibility=true`标记的Fcitx compatibility lease。普通embedded、普通read_only和`--uos-compat-experiment`均拒绝。Controller只接受同一路由的兼容能力，不把它升级为认证原子替换。

Writer兼容租约只允许`X11SelectionSource::wpsWriter()`精确匹配，必须同时冻结document和host身份。document `/opt/kingsoft/wps-office/office6/wps` 用于Capture的program basename `wps`、原文档存活及来源绑定；host `/opt/kingsoft/wps-office/office6/wpsoffice` 用于active窗口判断和受控激活。两者必须是非零且不同PID/窗口；重验`valid()`、XRes PID/启动时间/可执行文件、可见父链和捕获的双身份精确匹配，保留取词原坐标命中、双应用隐藏及结构变化守卫。不得用document窗口激活，也不得因active短暂变化就重新绑定到新窗口。200ms隐藏延迟仅为交互时序，不保证焦点恢复；最终仍由Agent执行Check、来源存活和host active guard，unknown结果不得自动重试。

Controller保留实验进程的统一模型阻断；正式Writer不带实验flag，复用正常请求和现有授权/云端/敏感策略。pending Candidate或Ready快照是Writer路线时，迟到AT-SPI能力通知不重新下发策略清空选区。显式设置变更/锁屏/取消仍清理，不把所有Capabilities或TargetInvalidated都忽略。AT-SPI不可用提示不得谎称所有划词已关闭，新增可见文案须有英文翻译。

### WPS 工具栏与写回租约生命周期（2026-11-02 最小修复）

现场已确认 Writer 选中后的迷你工具栏可成为活动窗口，但不属于捕获的 host、也没有 `WM_TRANSIENT_FOR`；旧活动窗口变化即取消租约导致 UI 能力过时和 `WRITE_REJECTED`。正式 Writer PRIMARY 路线的焦点变化现只记录 `writeback.active.deferred`，保留原租约直至真实失效事件或提交检查；实验路线仍没有写回租约。此为生命周期修正，不增加浮窗目标白名单，不修改 `windowIsOurs()`/`pointerIsOurs()`，不把相同 PID 或类名当作写回授权。

外部鼠标点击、新选区、显式取消、隐藏应用、锁屏、策略变化、来源销毁/重父化/取消映射/身份改变仍撤销。提交前活动窗口必须是原 host 或本应用，随后仍只能激活原 host，重验来源和 Bridge Check 后一次性向原 IC 提交；任意浮窗或第三应用保持活动时不允许提交。焦点变化本身不证明选区有效，无 surroundingText 时的兼容限制不变；不承诺全键盘编辑检测或原子替换。

新增两个合成代理回归先红后绿，专项 Agent 69/69、Controller 18/18 通过。源码 `build/` 产品已在真实独立临时 DOCX 完成 UI→模型夹具→确认→可见正文替换一次，详见[现场记录第6节](../research/wps-writeback-minimal-validation-20261102.md)。此证据不替代安装版复测或全部 T38 验收，后文“未验证”指历史/安装版边界。

## 验证、回退和不承诺

2026-11-02 安装后复核又发现确认框/结果窗关闭后的0焦点空窗。Controller 在本应用有 native 焦点的主动确认及原会话重验后，关闭浮窗，再通过 `_NET_ACTIVE_WINDOW` 请求冻结 host；不使用会延后激活的外部 QWindow 包装，不在 document 或工具栏上恢复。第三应用切入阻止恢复请求；0只允许此次确认的恢复请求，不能绕过 Agent 的最终活动 host/双身份/Bridge Check。详见[14章](14-fcitx-compatible-writeback.md)及[新证据](../research/wps-writeback-installed-focus-validation-20261102.md)。当前安装切片现场失败与新源码可见替换分别记录；原生单次撤销仅部分生效，不能宣称撤销完整通过。

先红后绿：模块身份组合正反例、真实非WPS夹具即使伪造类名仍拒绝；正式Writer零AT-SPI等待、读前/Ready后焦点变化可保留、取消/隐藏/锁屏/超时/旧revision仍拒绝、关闭兼容回严格路径，候选不能泄漏路线到下一手势。Controller在无实验flag时用假服务验证AI请求/追问、持久同意不重复弹窗、迟到能力不清候选及快照、WPS兼容写回默认No确认和延迟单次提交；普通只读写回仍硬拒绝；现有实验进程禁模型与全部其他回归保持。
本轮补充验证了写回终态闩锁：`COMMIT_SENT`与`OUTCOME_UNKNOWN`之后的迟到能力通知、以及Candidate/SelectionRejected/TargetInvalidated/OutsideClick后的旧能力通知均不会重新启用写回；IPC失败与代理退出重复到达时，unknown结果面板保持可见且不会被第二次故障清理。

完整构建deb、正常管理员认证安装，核对包/系统GUI与agent散列。在既有WPS独立合成DOCX以普通启动验证拖选20次/双击20次：每次清空确认有效选区，同入口多次采样超过2秒并点击菜单；再使用临时无Key配置和本地假服务验证真实菜单→AI结果→追问链路。只操作合成材料，不测试修改用户文件或点击写回；假服务不能冒充真实云模型质量认证。当前不得宣称已安装WPS compatibility lease 或完整入口到宿主的E2E写回通过，必须另行执行并记录该验证。保留完整Debug既有偶发失败，不通过延时或修改无关用例掩盖。

关闭PRIMARY兼容设置立即撤销当前候选/快照并恢复严格读取；关闭独立Fcitx写回配置撤销兼容租约，恢复只读结果不恢复写权限。实验flag关闭不再是正式Writer功能的回退方法。正式模块识别不确定则使用原路径。本例外不推广浏览器/PDF、其他安装布局、全键盘失效、正文控件认证、加密历史或认证写回；普通DOC/所有DOCX布局也不得由单个合成DOCX推导认证。

## 流程说明

用户已明确批准上述单一接入改动，当前按现有缺陷取词的有限修复推进，无Jira读写。OpenSpec可用性检查发现CLI缺失，未擅自安装、未创建仿OpenSpec文件；本轮不执行OpenSpec分解阶段。实现计划沿用项目既有Superpowers计划目录，不将其冒充OpenSpec产物。

## 历史取词实施及限定验证结论（非兼容写回E2E）

0.1.12已实现并正常认证安装。Source84/84、Agent67/67、Controller47/47；完整Debug复跑11/11，首轮既有AT-SPI时序失败保留。普通启动在真实WPS独立合成DOCX拖选20/20、双击20/20，自动识别正式路线，同入口8–9次采样跨2126–2413ms且菜单可点击；独立初筛3+3也通过。真实菜单“扩写”→假本地模型结果→追问及可见结果链路通过，不使用真实Key/云模型。只读、持久同意和模型策略没有因此转为写回/隐私认证。

详见[验证记录](../research/wps-writer-normal-start-validation.md)及[结构化证据](../research/wps-writer-normal-start-trials-20261030.json)。独立审查指出matcher正例和Agent私有标记测试不能单独证明自动路由、非WPS属性负例可能被路径拒绝遮蔽；现场已补自动路由链路，属性守卫另经源码核对，不将其描述成独立变异认证。未穷举全部T38交错，不推广其他安装布局、PDF/表格/演示；这些历史证据不证明新批准的Writer兼容租约已完成安装后E2E写回。
