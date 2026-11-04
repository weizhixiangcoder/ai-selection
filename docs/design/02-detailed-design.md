# 02 详细设计

## D27. 无锁屏依赖的本期 X11 运行（2026-11-04）

R46/ADR-037/T44，详见[27章](27-basic-internal-build.md)。移除SessionManager状态机、
锁屏信号/owner订阅及轮询，不将未知当已解锁；PolicyAck使用x11_available并结合用户开关、
诊断模式决定是否启用。真实连接断开发送SessionUnavailable，撤销读取/候选/写回等待，
Controller取消模型和配置测试、停止恢复计时，不重放旧提交；已有写回保留检查提示。
本期不保证锁屏自动暂停；历史LockState/SessionLocked合同被覆盖。来源和最终host不变。

## D26. Agent恢复与云端开箱默认（2026-11-04）

详见[26章](26-startup-and-ready-defaults.md)：GUI启动私有Agent，异常退出/IPC失败恢复且保留捕获开关，
30秒内最多自动重试3次，显式激活可恢复；重建不重试旧模型或写回事务。启动密钥环读取使用
后台线程/失效revision，不主动解锁；保存仍同步。默认cloud/sectoken Responses/gpt-5-mini，
真实Key不内置。兼容取词开关代替首次同意、写回点击代替默认No弹窗，保留最终host与来源守卫。

## D25. 点击时兼容写回与密钥环（2026-11-04）

现行覆盖详见[25章](25-current-writeback-keyring.md)。精确 Writer 确认后恢复原宿主并
实时向当前聚焦 IC 提交，非原 IC UUID 认证；普通应用租约不变。API Key 使用 Secret Service，
掩码不回显、无明文后备。历史方案保留用于追踪，不覆盖本次已批准行为。

## D24. 原型风格配置窗口与保存语义（2026-10-31，0.1.15，聚焦验证完成，完整桌面未通过）

依据[20章4.4节](20-prototype-visual-alignment-draft.md)，对应R40/ADR-034/T41。原生C++17/Qt6 Widgets/DTK6实现，不嵌网页、不改取词；0.1.14的D23仍是浮动界面历史合同，其配置窗口延期由本次批准推进，不表示T41已通过。

### 24.1 布局和导航

基准880×640、最小700×500，左导航宽190逻辑像素。固定标题区、五页独立滚动容器和固定底部反馈/取消/应用/保存区；布局遵循原型卡片、色彩、留白和强调按钮，兼顾英文、亮暗主题及缩放，不用固定高度裁掉控件。保持设置窗口可从托盘/单实例入口再次打开，关闭设置不退出后台。

| 页面 | 配置与操作 |
| --- | --- |
| AI划词 | 总开关、登录自启动、界面语言；语言沿用保存后重启生效 |
| 唤醒与兼容 | 鼠标自动唤醒说明、Fcitx兼容写回开关、运行日志即时调整、当前结果恢复和退出应用；PRIMARY兼容开关/风险同意不在本页 |
| 技能管理 | 六个稳定技能ID，恰好四个默认技能排序、其余更多显隐，现有翻译目标/润色语气参数、模板编辑/恢复默认；沿用D13校验 |
| 模型配置 | 原local/cloud手动模式及默认云端，地址/模型名/API Key明文输入、已保存配置测试、独立删除Key |
| 隐私与数据 | 上传/可选逐次确认/严格敏感策略，PRIMARY兼容开关与风险同意及撤回，真实隐藏应用名称和完整路径、逐项恢复草稿；不创建历史存储能力 |

### 24.2 草稿、已保存配置和运行态

打开窗口从已生效配置建立草稿；页面切换只切换显示，不刷新或丢弃其他页草稿。UI草稿与Controller当前启用态、写回运行态及已保存配置分离：编辑复选框不立即启停取词或Fcitx；仅成功应用的字段按既有策略更新运行态并执行必要的旧会话失效处理。模型路由和策略检查不得读取未保存控件值，运行态查询也不得覆盖用户未保存草稿。

| 操作 | 合同 |
| --- | --- |
| 取消 / 标题栏关闭 | 丢弃未保存草稿并关设置窗口，不退出后台，不回滚已经成功应用或独立执行的操作，不恢复旧运行态快照 |
| 应用 | 校验待保存配置并持久化，反馈成功或具体失败项，窗口不关闭 |
| 保存 | 与应用相同的校验/保存流程，仅全部成功才关闭；校验或持久化失败均留窗 |
| 模型页立即保存 | 只提交模型配置，成功更新该部分基线；取消后续新草稿不撤销已保存模型，不提交技能/隐私/隐藏列表等草稿 |
| 技能页立即保存 | 联合提交技能和隐私配置，跨技能管理与隐私与数据两页；按钮/tooltip明确保存范围，成功更新两部分基线；不提交隐藏应用列表或其他无关草稿，取消不撤销已保存技能/隐私 |
| 隐藏应用逐项恢复 | 删除UI条目形成恢复草稿，暂不更新hidden_和磁盘；仅底部应用/保存成功后生效，取消/关闭恢复UI列表，保持原隐藏策略 |

普通配置、凭据文件和自启动文件不能跨文件原子提交。先做字段和技能约束校验，再逐项提交；失败留窗，固定反馈区标识失败项及“可能已部分保存”，保留未保存草稿。普通QSettings写盘失败会恢复提交前的内存配置快照，避免失败提交污染运行态和取消基线；已写入磁盘的多文件部分结果不承诺回滚，两者不能混为一谈。若凭据已写而配置失败，额外清空运行cloudKey并禁止云端请求，反馈明确指出部分保存，不按原Key继续运行。只有确实成功应用的部分才能更新对应取消基线，不能把失败草稿当成已生效配置。

凭据存储目前同步发送saved信号，处理流程不引入异步保存假设；该信号仅反映凭据步骤，不代表普通配置/自启动等后续步骤也成功。

### 24.3 独立操作、凭据与兼容性边界

- “测试已保存的配置”仅用已保存地址/模型/Key，待保存字段不自动提交；明确提示先应用后才能测试编辑后的配置。模型测试是独立请求，不随取消回滚，也不绕过实验进程禁模型等现有门禁。
- 日志调整是独立即时操作，仅当前进程生效、不落盘，界面明确“不随取消回滚”；无正文/模板/凭据日志。结果恢复只唤回有效结果，不隐式提交草稿或复活旧写权限。
- 删除Key为独立操作，明确提示不随取消回滚、不自动恢复。API Key明文输入但不自动回显已存Key；留空保留、保存成功清空输入，沿用地址绑定、私有配置文件和权限/错误校验。不将Key写入反馈、日志、截图或测试材料。以后若改成删除草稿需同步本节与T41。
- 隐私与数据页整体承载PRIMARY兼容开关、风险同意及撤回；按原策略应用，关闭兼容成功时清除持久同意。隐私草稿可由底部应用/保存或技能页的“技能+隐私”联合即时保存提交，tooltip明确跨页影响；隐藏应用恢复不包含在此联合即时保存范围，仅按24.2底部应用/保存流程提交。
- 即时操作清单仅为页内保存、删除Key、日志调整、已保存模型测试和结果恢复，取消不回滚其明确已保存/已执行的结果。退出应用位于唤醒与兼容页，是明确终止后台的生命周期动作，不与普通关闭设置混同。
- 未认证替换/独立插入、全局快捷键、自动端云回退仍不开放；不假造智能调度、本地置灰占位或任意技能执行。Writer只读、实验进程禁模型/写回、其他宿主守卫和Fcitx独立确认保持；不改取词及IPC合同。

### 24.4 验证状态

0.1.15设置专项13/13、三档缩放各13/13、非桌面CTest 11/11、设计57/57与Debian包内11/11通过。完整Debug末轮11/12停在AT-SPI夹具初始化，前轮取消候选超时仍保留；Controller早轮55/56为未修改的结果面板技能框宽度断言失败，末轮则60秒超时、未得到完整计数。真实DDE主题/WM、安装和混合DPI现场验收未执行；最终事实及测试误运行事件见[验证记录](../research/settings-window-validation-20261031.md)。

保存故障补充：只有本次凭据已变更且普通配置写入失败时清空运行cloudKey；未改凭据则保留原有运行能力。重试成功后按最终保存的endpoint重新加载严格匹配的凭据，不自动使用其他地址的Key；模型页按钮不得覆盖部分保存警告。

## D23. 原型浮动界面视觉与布局（0.1.14）

用户批准[20章](20-prototype-visual-alignment-draft.md)中入口、菜单和结果面板优先复刻，配置窗口延期。原生Qt/DTK实现，不嵌入网页。42px蓝紫入口与胶囊菜单共存，再点圆点收起；拖动同组限界且更多跟随，继续不抢焦点。结果基准420×560，统一技能头部、语言卡、浅蓝引用、舒展正文和紧凑操作，头部/必要操作不随正文滚出。原生普通窗口恢复及D22全部会话/参数/模型/写回门禁保持；不增加未接通语言或假替换/插入。配置保存语义不改。对应ADR-033/R39/T40，详见[实施计划](../superpowers/plans/2026-10-30-prototype-floating-ui.md)。

## D22. 轻量结果面板及会话内技能参数（0.1.13）

按[19章](19-result-panel-experience.md)在原生可恢复窗口中提供六技能切换、仅本选区的翻译目标/润色语气、可展开原文及复制反馈。用户切换技能/参数重用原选区并重置任务问答，原请求隐私检查不变；问AI等待主动发送，继续追问保留当前任务上下文。生成/写回在途禁用切换。菜单关闭不抢焦点；不改Writer只读、不新增写回或持久历史。对应ADR-032/R38/T39。

## D21. 正式WPS Writer PRIMARY优先及AI接入（2026-10-30）

依据用户已批准的[18章](18-wps-writer-primary-integration.md)，独立合同 `wps_writer_primary` 对应ADR-031/R37/T38；当前状态 `installed_synthetic_docx_and_fake_model_passed_not_certified`。这是普通启动/既有自启动的限定例外，不是17章实验成绩迁移。旧 `selection_capture`、D02/D14/D17/D18的严格默认约束在本节范围外保留；D20显式实验的整个进程禁模型/写回始终有效，正式Writer不能覆盖该禁令。

- 仅PRIMARY兼容设置开启且 `X11SelectionSource::wpsWriter()` 成功才固定本次candidate的Writer路线。宿主必须为 `/opt/kingsoft/wps-office/office6/wpsoffice`，嵌入来源为 `/opt/kingsoft/wps-office/office6/wps`；PID均为正且不同、窗口非零且不同、启动时间非空。已有 `bind/valid` 保证真实XRes身份、可见父链；正文窗口WM_CLASS必须为完整的精确 `wps\0wps\0`，以STRING/8属性最多读取256字节，拒绝截断。`matchesWpsWriter()`不读取标题/扩展名，不做相似路径猜测，不纳入wpspdf/et/wpp、宿主自身、非WPS类名伪装或同PID未关联浮窗。
- `primaryFirst()` 为“PRIMARY兼容开启且（显式实验或正式Writer）”。普通Writer不启动本次AT-SPI基线，不以角色/密码或活动宿主相等为前置；释放与新PRIMARY汇合后立即安排一次异步转换，释放前不读正文、单个在途、不自动重试，release+1200ms不延长。原事件时间、来源/XRes/进程启动时间、可见父链、坐标命中、双方隐藏、同源新owner/revision、回包一致、长度/编码及敏感分类保持。
- Candidate及SelectionReady固定 `capture_route=wps-writer-primary`，完成结果仍为 `capture_method=primary-compat`、`privacy_verified=false`、`read_only=true`、`write_capability=unsupported`。单纯活动变化不清除有效原绑定或Ready，不把新焦点当来源、不认证浮窗；Ready后PRIMARY不更新正文。取消/源destroy、unmap、reparent或身份变化、外点/滚动/Esc、隐藏/禁用/锁屏、IPC结束、新手势及显式策略更新仍终止，清理路线并隔离迟到回包。
- Agent禁止Writer路线申请Fcitx租约及执行写回；Controller对所有只读快照拒绝能力和写回，不能由AI成功或切焦点恢复写权限。普通非实验进程允许用户点击技能、提问、追问、重生成后走既有AI链路，复用D17首次持久风险同意、可撤回设置及面板风险提示；不增加逐选区确认，敏感禁云、严格敏感选项及云上传策略不变。迟到AT-SPI能力通知不得通过重新下发策略清除Writer候选/Ready，仅此限定处理，不忽略全部Capabilities或TargetInvalidated；显式策略更新仍取消。
- 模块识别不证明来源是正文、文件格式或无密码；其他控件主动发布PRIMARY仍可能采集，内容分类不能识别所有密码，普通键盘不保证使快照失效，单次PRIMARY可能非最终选区。普通日志禁正文/凭据，不引入CLIPBOARD读取、模拟复制或OCR。关闭兼容立即撤销候选/快照、清除持久同意并回严格路径；无法精确识别走旧路线，不为未知安装布局增加规则。移除实验flag不是正式Writer的回退方法。T38独立验收，旧失败及T37/17章历史结果不回写，安装版独立合成DOCX及假模型链路和最终Debug回归已通过，首轮AT-SPI失败保留；不是全部T38交错或全宿主认证，证据见06章。

## D20. 显式UOS PRIMARY只读最小实验（2026-10-30）

以[17章](17-uos-primary-experiment.md)为准，用户批准的例外独立记入 `uos_primary_experiment`，不修改默认 `selection_capture`、模型或写回合同。CLI `--uos-compat-experiment` 默认关闭、不持久化，须退出旧实例重启。实验读取仅在flag与既有PRIMARY兼容同时开启时生效；关闭兼容回严格取词路径，但整个实验进程仍禁止任何模型请求（含云端连接测试/本地/技能/追问/重生成）及所有写回/Fcitx租约，不因风险同意或策略更新解除。

按下建立原宿主/正文身份与手势generation；新PRIMARY与鼠标释放汇合后立即安排一次异步XCB转换，PRIMARY先到时只记通知，不读拖拽正文；保留原始X11时间与乱序补偿、单个在途、固定release+1200ms及owner/revision回包一致。无新鲜PRIMARY等待到截止，不转AT-SPI或宿主桥补救，转换失败/版本改变不自动重试。

本路径不启动本次AT-SPI范围/隐私读取，也不以其结果为前置；原窗口绑定仍有效时，活动窗口变化既不否决捕获，也不清除Ready快照。仍重验原窗口身份/XRes/进程启动时间、可见父链、原坐标命中、宿主和正文隐藏、来源/revision、长度/编码及敏感分类；不是绑定当前新焦点，也不是认证未关联浮窗。同源结果标记 `primary-compat`、`privacy_verified=false`、只读及 `write_capability=unsupported`。冻结后其他PRIMARY不更新正文、不重读。

源destroy/unmap/reparent、外点/滚动、Esc、隐藏/禁用、锁屏、IPC结束及新手势仍取消并隔离迟到通知/回包；不能忽略全部TargetInvalidated来保活。只观察鼠标及Esc，不能保证所有键盘输入使快照失效。无AT-SPI隐私核实时可能本地读取密码/受保护PRIMARY，禁模型/写回不消除此风险；释放后单次PRIMARY可能不是最终选区。无UOS依赖、无模拟复制/CLIPBOARD/OCR/宿主桥、不清宿主PRIMARY、不trim正文。安装版真实WPS合成DOCX拖选/双击各20次入口采样超过2秒且可点击通过；仅最小实验，不是完整T37、正式默认/全宿主认证，详见长程记录第7节。

## D19. PRIMARY事件唤醒最小实验（0.1.11）

用户批准WPS DOCX长程验证循环，先吸收UOS AI的选区变化/释放汇合机制。`PrimarySelection::ownerChanged`只报告真实PRIMARY新revision，不携正文；Agent以队列方式合并进释放后当前候选的既有捕获链，先清理待发X事件并复核来源，再走AT-SPI/已批准兼容路径。原1200ms截止不延长，AT-SPI/PRIMARY各单个在途，变化发生在读期间只记唤醒；取消/完成/失效清理在途状态，不改变快照展示生命周期或写回。见[实验记录](../research/uos-wps-docx-long-run.md)、T36；实现实验不等于DOCX真实认证。

2026-10-30安装版E1未达稳定门槛，增加默认关闭debug观测：read.dispatch/drained分隔定时器入口与事件处理，source.check只输出固定原因、成功布尔及总耗时；所有原有验证条件和顺序保持，不把来源查询微基准等同宿主兼容。下一次查询优化必须基于原因/耗时证据且保留全部门禁。

E1.1只流水化X11来源路径中独立的Attributes/QueryTree，以及命中检查当前层的TranslateCoordinates/Geometry；全部回复均消费释放，无跨调用缓存。身份/XRes先验、原事件坐标、可见/父链/客户归属、活动宿主最后复核和全部捕获回包复核均保留；不改bind、截止、隐私或E2生命周期。测试以仅链接在测试二进制的wrap证明先发后等，见T34和[实验5节](../research/uos-wps-docx-long-run.md)。

## D17. PRIMARY兼容取词的连续使用（0.1.11）

用户批准接近UOS AI连续交互，覆盖D14的逐选区确认；完整约束见[15章](15-continuous-compatibility-capture.md)。首次模型处理前默认No确认，显式同意成功持久化后跨选区/关闭/重启复用；设置可撤回，关闭兼容同时清除同意。升级不推断旧内存许可。面板保留双语非阻塞风险标记，弹窗返回仍校验面板/选区/session，保存失败不请求。隐私未核实状态、密码/来源/新鲜度/锁屏/隐藏及敏感/云上传策略不变；Fcitx写回确认独立保留。ADR-028/T33为本轮决策与验证。

最新约束：0.1.10用户批准可选Fcitx5兼容提交，参见D16；旧“不使用输入法”的绝对限制在该后端内例外。D07原生事务替换/独立插入与D16兼容写回是不同能力，不得混称已认证。

## D01. 统一配置、接口与数据契约

所有字段均为设计，不代表现有类已经实现。业务对象用 Qt 值类型表达；平台指针/连接留在所属进程与线程。唯一 ID 使用 UUID，时间区分 UTC 持久化时间与单调时钟超时；不能依赖系统时间回拨判断选区新鲜度。

### 1.1 核心对象字段

| 对象 | 必要字段 |
| --- | --- |
| AppIdentity | desktop_id、可验证 exe 标识、WM_CLASS、pid、pid_start_time、x11_window、identity_confidence；前两者用于应用规则，运行态字段用于目标验证。 |
| SelectionSnapshot | schema_version、selection_id、session_generation、captured_monotonic、app、target_ref、native_range、offset_encoding、caret、original_text、text_digest、source_revision、geometry、capture_method、privacy_label、read_capability、write_capability。 |
| TargetLease | opaque_token、selection_id、agent_generation、target_generation、expires_monotonic、certified_adapter_id；令牌只定位代理内缓存，不包含正文。 |
| GenerationTask | request_id、selection_id、session_generation、skill_id/version、options、effective_text、transform、user_question、message_history、privacy_label、mode、settings_revision、deadline、history_epoch。 |
| ProviderAttempt | request_id、attempt_id、provider_id、local/cloud、started_monotonic、bytes_sent、first_token_at、finish_reason、terminal_status。 |
| GeneratedResult | raw_text、output_format、plain_text、projection_version、display_model、completion_state、finish_reason、request_id、attempt_id、input_transform、usage、elapsed、privacy_label。 |
| WriteIntent | transaction_id、selection_id、target_lease、action、expected_revision、expected_range_digest、caret、candidate_text、result_id、prepare_token。 |

源文本不做 Unicode 归一化、不 trim、不重排换行。用于判断空白的视图、用于显示的省略预览和实际源文本分别存在。摘要使用每次运行随机密钥的内容指纹，仅内存用于等值比较，不写普通日志或索引。

字符长度按 Unicode 标量值计数，不按 UTF-8 字节或 QString UTF-16 code unit 计数；UI 文案说明“字符数”。AT-SPI/宿主原生偏移单独标记，不能拿此计数直接用于写入。emoji、组合字符、CRLF、代理项必须逐个适配器测试；无法确认偏移语义则禁用写入。

### 1.2 进程间协议

主程序通过受控父子进程创建的 AF_UNIX socketpair 建立私有连接，交给 QLocalSocket；不开放公共正文接口。子进程继承描述符的实现需验证 QProcess 子进程设置路径，启动前不运行带线程副作用的 child modifier。

帧格式：4 字节大端长度 + UTF-8 JSON，对端必须检查版本、消息类型和长度后再解析；单帧上限 1MiB。若后续引入 CBOR，按版本迁移，不混用未声明格式。

统一信封：`version / type / message_id / agent_generation / session_generation / selection_id / request_id / payload`；不适用字段显式缺省。晚到消息必须同时匹配当前代理代次和会话代次。

消息：Hello、Capabilities、PolicyUpdate、PolicyAck、Candidate、SelectionReady、SelectionRejected、TargetInvalidated、OutsideClick、LockState、SessionLocked、PrepareWrite、WritePrepared、CommitWrite、WriteOutcome、ReleaseLease、CancelRead、Shutdown。策略更新需要 ACK；未确认应用隐藏/关闭时，主进程先阻止显示/发送，不能等待代理恢复才生效。

候选捕获增加 candidate_id，Candidate/SelectionReady/CancelRead 使用代理代次、会话代次和候选 ID 联合关联；关闭后的晚到捕获不能重开窗口。LockState 明确 known/locked，锁屏状态未知或锁定时不允许启用；SessionLocked 立即取消模型与临时正文。解锁不恢复旧选区、不自动重新开启。0.1 开发协议字段子集与行为偏差见 `06-implementation-status.md` I06。

主进程接收代理的文本仍按不可信输入限长。代理不提供模型请求能力，不主动连接推理服务或云端；QLocalSocket 属于 QtNetwork，链接该模块用于本地 IPC 不等于实现 Provider 外部网络功能。AT-SPI、会话 DBus 和经认证的宿主本地桥仍按各自边界工作。socketpair 隔离不是对同用户恶意程序的完整防护；威胁边界见 D10。

## D02. 候选事件、选区捕获与有效性

### 2.1 启动与依赖降级

1. 检查 XDG_SESSION_TYPE=x11；非 X11 打开设置并显示“当前版本仅支持 X11”，不偷偷走 XWayland。
2. 初始化 AT-SPI 并探测可达应用。仅总线存在不代表目标应用暴露了选区；不自动开启屏幕阅读器、不重启别的应用、不改用户全局环境变量。
3. 默认初始化原生XRecord候选源（`--selection-backend=x11`），Qt QThread独立连接监听ButtonPress/ButtonRelease。0.1.8另订阅KeyPress元数据，仅比较Esc键码，其他立即丢弃，不转换为文本、不记录或向外发送；无键盘输入历史、不提权、不引入Electron/Node。根坐标/X11时间戳与单调观测时间限定原截止。
4. XRecord 不可用或显式指定 `--selection-backend=dde` 时使用兼容源：优先已注册/可激活的 `org.deepin.dde.XEventMonitor1`，仅原生不存在时使用 `com.deepin.api.XEventMonitor`。只处理本次注册的32位小写十六进制 area_id；空值、错误字符串、DBus失败不是就绪。原生注册失败不再尝试可能丢失调用PID的旧代理。监听选择不改锁屏与读取权限。
5. 两类源均没有可靠释放证据时，不展示猜测的选区。不能用陈旧 PRIMARY、放宽密码/未知角色守卫、模拟复制或读取全文补齐覆盖率。XRecord 线程只向现有候选状态机送事件，左键产生候选，其他鼠标按下用于外部操作失效；不会因为收到鼠标事件直接弹入口。

### 2.2 捕获算法

输入事件包括鼠标左键 press/release、选区改变、前台窗口变化、PRIMARY owner 变化、目标正文/光标变化。拖拽不是必要条件，双击词语和三击段落也可产生候选；不以 500ms 轮询剪贴板代替事件。

处理步骤：

1. 记录鼠标按下时前台应用、窗口和单调时间；忽略本应用全部窗口/子进程和中键粘贴等非左键触发。
2. 鼠标释放后默认合并 60ms，创建 candidate_generation。AT-SPI 事件可能先于释放，到释放后再处理；连续拖动只保留最后一代。
3. 先检查总开关、应用隐藏、系统禁用、锁屏和应用身份，再读取焦点/命中对象的角色；密码或受限角色立即退出，不取文本。
4. 在限定调用预算内读取选区范围、选中文字、caret、目标身份和可见几何；多次跨进程调用之间再次比对目标/代次。读取期间目标变化则丢弃。
5. 优先 AT-SPI Text；多重不连续选区首版不合并，提示当前范围不支持，防止拼接后回写错误。
6. AT-SPI未取得文本时，安全表面确认后的PRIMARY后备保留；0.1.9接口缺失错误可进入D14的受控兼容路径，不把隐私未核实标为安全。两种路径均要求PRIMARY owner与来源关联、具有本次变化证据；仅“以前有内容”不是证据。明确密码/未知角色/失效拒绝不得进入兼容路径。
7. X11 读取设置超时、数据长度和 INCR 传输上限；超时、owner 变化、编码不支持时终止，不切换读取 CLIPBOARD，不调用模拟复制。
8. 校验文本内容、大小和隐私标签，生成不可变快照。仅标点/空白/控制字符不展示；文字、数字、有效符号（如 emoji）可以展示。不能对代码进行简单“非汉字即无效”的判断。
9. 主进程最后确认候选仍属于当前源应用；显示入口。过期代理消息即使文本非空也丢弃。

PRIMARY 本身不提供控件角色、文档版本和可靠写入坐标，单独 PRIMARY 结果始终 C1。源身份、隐私状态或新鲜度未知时可拒绝支持；产品诊断从设置中访问，不在每次拖动时弹错误框。

0.1.3实现：XFixes owner revision 在鼠标按下时建立基线，释放后仅接收新 revision；XRes 1.2 取得真实 owner PID，允许前台同进程或最多32层子进程链（浏览器内容进程），不允许同组/同名任意进程。主读仍是新鲜 AT-SPI 事件；后备只接受同源 AT-SPI 命中对象的安全角色与祖先链。无单一选区时仅 count=0 可请求 PRIMARY/UTF8_STRING；失败、密码/未知/失效对象不放行。

0.1.4点命中仍优先最深文本对象；Qt的component命中可能返回非文本空容器，不能因此立即丢弃整个源应用。安全空容器未找到文本时继续按包含释放点的子几何查找；非文本viewport下方没有更深文本时允许回到其安全Text祖先。遍历路径遇到密码/unknown/invalid/defunct、读取错误或预算/截止耗尽即传播阻断，不能借祖先回退或终端适配绕过；读取选区前仍完整检查同源PID和到APPLICATION的祖先链，不读全文。

Deepin Terminal 的 Qt 文本对象可能返回0×0坐标且无可用选区范围。直接命中失败后，在包含释放点的顶层窗口内有界查找唯一 terminal 文本表面；仅安装的 `/usr/bin/deepin-terminal` 的规范可执行路径允许 TEXT 角色兼容，通用终端仅 TERMINAL 角色。未知/密码节点、多个候选、128节点预算或1秒截止耗尽均拒绝；仍验证表面到 APPLICATION 的安全祖先链。该分支只返回 PRIMARY 读取资格，不读取表面全文/伪造选区/启用写入。

PRIMARY 读取使用独立 InputOnly 请求窗口、1秒超时、160KiB上限（不超过已有IPC帧预算），拒绝 INCR、错误 target/type、无效UTF-8、部分属性及 owner 变更；取消重建请求窗口，旧回复不可完成新任务。返回前复核候选、会话、前台窗口/PID/进程起始时间及文本契约。CLIPBOARD 从不参与取词。

### 2.3 新鲜度与失效

0.1.7仅继续 Xorg：按下时异步点命中同源安全 Text 对象，建立对象引用、candidate、原始按下单调时间和选区范围基线（无选区记为-1/-1），不读取基线正文。释放后优先新鲜 AT-SPI 事件；无事件且有新鲜PRIMARY时维持既有安全命中/读取路径；两者均无时，只允许命中同一对象且范围较基线变化后读取该单一范围，前后再次核对范围。基线准备可能晚于应用更新，无法获取基线、相同范围重新选择、跨控件选择均可能失败关闭；不以无条件主动读取旧选区补覆盖率。取消、完成、开关/策略变更和线程退出释放基线；安全拒绝（含defunct）不得触发后备绕行。范围证据不提供宿主事务或回写认证。完整约束与测试见 `10-xorg-active-selection.md`。

0.1.6 XRecord 路径同时要求 `PRIMARY revision > press baseline` 和 `qint32(ownerTimestamp - pressTimestamp) >= 0`，owner时间戳为CurrentTime则拒绝；使用X11同一服务器时间域及32位回绕比较，不能仅用时间戳放过按下前已有owner。在按下处理开始、同步查询鼠标/前台与排空XCB事件之前建立PRIMARY基线，否则终端的同次owner更新可能被提前消费并误记为旧revision。DDE路径仍用revision及单调时间。AT-SPI读取期间范围变化返回 `SELECTION_CHANGED`，纳入原1200ms截止内重试；defunct对象独立返回 `ACCESSIBLE_DEFUNCT` 并失败关闭，来源/会话失效仍终止，不把失效对象当新鲜文本。

0.1.5处理浏览器异步选区通知：释放后60ms仍立即尝试；仅`SELECTION_NOT_FRESH`、`SELECT_UNAVAILABLE`、`SELECTION_RANGE_UNSUPPORTED`在原候选上每80ms重读，固定截止为本次释放后1200ms，不因重试延长。每次读取前、异步返回后仍复核启用状态、候选代次、前台窗口/PID/进程起始时间；保留最初按下时间及PRIMARY revision基线，不把旧选区重新标新。密码/隐私阻断、身份不匹配、目标失效等不进入重试；超时返回`CAPTURE_TIMEOUT`，迟到结果不得显示。PRIMARY传输仍最多1秒且不得越过本次捕获截止。新鼠标按下、取消、锁屏、策略变更、来源失效清除候选并停止计时器。没有等待到安全选区时不显示入口，不因模型可用而绕过。此1200ms是兼容等待上限，不能将其写成300ms入口P95达标。

生命周期分为“快照可用于阅读”与“目标仍可写”两条状态：正文已固定，不因原文随后改变而偷偷更新。

| 事件 | 快照/模型 | 当前写入权限 |
| --- | --- | --- |
| 源正文改动或文档切换 | 已打开结果可继续解释旧引用，并标注原文已变化 | 立即撤销；不只比较选中文字，需检查版本。 |
| 用户在源应用移动光标/改变选区 | 入口/菜单关闭；结果按新选区规则替换 | 立即撤销。 |
| 新选区确认 | 取消旧任务，终结旧 session，显示新入口 | 旧令牌销毁。 |
| 本应用结果输入框选字 | 仅面板内部行为，不创建源选区 | 不因为自身文本选择而指向新控件。 |
| 本应用预期接管焦点 | 保留快照，记录 focus_transition | 不因焦点切换直接授权；回写仍需目标复核。 |
| 外部点击、源应用激活/窗口失效、失败的新候选 | 入口/菜单关闭；已打开只读结果及当前生成保留，不重新绑定 | 撤销。 |
| 源窗口关闭 | 已打开结果保留只读，不能自动重新绑定 | 撤销。 |
| 代理故障/重启、应用退出、显式关闭/Esc | 清除当前会话并取消生成；不提供恢复 | 撤销。 |
| 锁屏、总开关关闭、对此应用隐藏 | 关闭相关会话，取消请求，清除临时正文 | 撤销。 |

若源应用因结果窗激活而撤销文本高亮，只有能保持稳定文档范围和版本的 C2 适配器可维持候选写入能力；通用 AT-SPI 不能猜测旧范围仍有效。

## D03. 浮层、焦点、定位与交互

### 3.1 窗口

0.1.3结果面板使用原生 `Qt::Window`，提供标题栏拖拽、任务切换、最小化。托盘/设置的“恢复当前结果”仅恢复仍存活的会话，可解除最小化、激活并移回可见屏幕，不恢复已关闭结果或旧写入权限。普通外部点击不销毁结果；入口/菜单仍按失效规则关闭。所有可见顶层窗口 XID 通过私有 `InternalWindows` 消息同步代理，代理同时识别窗口管理器父框，内部标题栏/菜单交互不作为外部点击。菜单手柄显式抓取/释放鼠标，隐藏时清理，避免拖动中途误关。

启动时先于 DApplication 构造调用 `configureHighDpi()`：保留Qt默认或读取已知 `QT_SCALE_FACTOR_ROUNDING_POLICY` 值设置 rounding policy，再清理该环境变量，防止 DTK 平台插件于应用创建后重复设置；不能通过过滤日志掩盖该警告。

- AnchorWindow：圆形 AI 图标，不激活，不接受键盘焦点；Qt Tool/无边框/显示不激活等标志通过 DDE 实机验证。
- MenuWindow：拖拽手柄、一级四技能、更多；鼠标操作不主动 setFocus，更多菜单纳入同一“内部窗口集合”。不能直接套用会抢焦点的默认 popup 行为。
- ResultWindow：统一结果页、问答页，允许用户点击后聚焦和输入；原文引用始终可见，标题区展示模型来源和“原文已变化”等状态。
- SettingsWindow / HistoryWindow：独立可激活原生窗口；与当前源会话分离。
- 托盘：打开设置、历史、总开关、退出；desktop 文件可通过 `--settings` 打开设置，`--history` 打开历史，不接受命令行正文。

所有图标提供 accessibleName/描述；不使用网页 aria-label 代替 Qt 无障碍属性。禁用状态给出原因，状态变化不依赖单一颜色。用户进入可聚焦面板后可 Tab 导航、Esc 关闭、Ctrl+Enter 发送；不注册全局唤起键。

非激活入口0.1.8通过XRecord或DDE KeyPress观察Esc，发出`OverlayDismissed`清理当前捕获/界面；不是注册唤起快捷键，不grab或吞掉Esc，源应用仍可处理。非Esc事件立即丢弃，不记录/转发。DDE信号必须匹配已校验的本次area；本地结果面板/子控件仍处理Esc。两条后端与真实入口需分层验证，不能把合成服务当成真实DDE认证。

### 3.2 定位

坐标结构明确标注空间：X11 根物理像素、AT-SPI 屏幕矩形、Qt 屏幕逻辑坐标。由独立 CoordinateMapper 做逐屏映射，不对多屏全局坐标统一乘一个 DPR。

1. 优先使用当前可见的选区末端矩形右下方；不能把多行总包围盒直接当可见末端。
2. 几何矩形须与源窗口、屏幕及可见区域相交；离屏/滚动后异常矩形降级为本次鼠标释放点，不使用历史位置。
3. 候选位置依次为右下、左下、右上、左上；避免遮盖选区；边界以目标屏幕 availableGeometry 为硬约束。
4. 菜单拖拽优先限制在“源窗口可见区域 ∩ 屏幕工作区”；宿主过小不能容纳时，退到屏幕工作区并避免遮住关键控件。结果面板使用屏幕工作区，不能因小宿主被裁切不可用。
5. 本次拖动位置只对当前 selection_id 有效；新选区重新计算，不跨应用继承坐标。

源页面滚动：入口/菜单关闭，不反复尝试追逐选区；结果面板可保留引用，但目标降级为待复核/不可写。自身结果区滚动不影响源会话。屏幕拔插、缩放、任务栏变化触发重新夹取；复杂映射未验证前不宣称混合 DPI 已支持。

### 3.3 面板行为

原始模型正文 raw_text、受控展示 display_model 和可复制/写入的 plain_text 分离，由 ContentProjector 按技能固定的 output_format 生成。纯文本技能的 plain_text 与 raw_text 逐字符一致，保留首尾空白、代码缩进与换行，不猜测并剥除代码围栏。解释/总结/问答允许受限 Markdown；对其使用受限解析器生成展示和纯文本投影，不通过删除标点的正则处理代码、链接或列表。默认“复制正文”与写入都使用 plain_text，不含 Markdown 装饰、HTML、状态下划线、模型标签或 reasoning。

Markdown 投影保留段落、列表层级和代码内容，投影版本与结果一同记录；正文投影失败时保留原始回答用于阅读，禁用正常正文复制/写入，可单独显式“复制原始文本”。简化 Markdown 可由 QTextDocument 展示经过白名单处理的结构，但禁止远程图片、内嵌脚本、任意 HTML 和自动打开链接；默认不用 WebView。

仅完整成功结果开放替换/插入。只读/不支持目标隐藏写入按钮；原本支持但已失效时按钮禁用并提示原因；流式部分结果可以显式“复制已生成内容”，不能误标完整完成。

点击浮层集合外关闭并取消当前生成，已经完成的历史仍存在；更多菜单、提示和同一面板内交互不按 blur 立即关闭。拖拽期间不销毁窗口，不用固定 100ms 失焦定时器代替内外部窗口判断。

问 AI 首次进入显示三条本地固定的建议问题，不立即上传；用户发送问题后调用模型。“继续问 AI”引用当前选区和选定结果，仍不读取桌面额外内容。问答页内的全部有效历史按 D05 的隐私与容量规则发送。

## D04. 会话与请求状态机

采用正交状态，避免一个“Loading”同时代表选区可写、网络连接和窗口焦点。

### 4.1 展示状态

`Dormant → Capturing → AnchorVisible → MenuOpen → ResultOpen`；更多与问答是 MenuOpen/ResultOpen 的子页，不新建另一套全局状态。

| 当前 | 事件 | 后续与动作 |
| --- | --- | --- |
| Dormant | 合法鼠标释放候选 | Capturing；分配新候选代次。 |
| Capturing | 捕获成功且候选仍有效 | AnchorVisible；失败回 Dormant。 |
| AnchorVisible | 点击入口 | MenuOpen。 |
| MenuOpen | 点击普通技能 | ResultOpen，创建 GenerationTask。 |
| MenuOpen | 问 AI | ResultOpen 问答子页，等待用户输入。 |
| ResultOpen | 重试/重新生成/追问 | 保持面板，创建新 request_id。 |
| 任意活动态 | 关闭、隐藏、锁屏、总开关关闭 | Dormant；取消任务，释放 lease。 |
| 任意活动态 | 新源选区 | 终结旧 session，进入新 Capturing。 |

### 4.2 请求状态

`Idle → Preparing → LocalConnecting/CloudConnecting → Streaming → Completed`；本地 attempt 允许 `LocalConnecting/Streaming → FallbackPending → CloudConnecting`。Streaming 进入 FallbackPending 必须同时满足 attempt.kind=local、云尝试尚未使用以及 D05 全部回退守卫；云 attempt 的 Streaming 失败只能终结，不能再次回退。除尚未启动的 Idle 只允许开始/取消外，其他非终态可到 Failed/Cancelled。终态不再迁移；重试是新请求，不是复活旧请求。

每个 attempt 必须单独维护缓冲。回退时将本地未完成内容标为“本地生成中断”，云端输出从新缓冲开始，不能拼接成一段貌似连续答案。一次任务最多一次本地尝试和一次云尝试，禁止 local↔cloud 无限循环。

UI 只接收匹配 `session_generation + request_id + attempt_id` 的事件。超时和取消都调用 Provider 的取消接口并销毁 reply；不能仅靠 UI 不更新实现取消。已经发送到服务端的数据无法撤回，取消提示必须准确。

### 4.3 目标状态

`Unknown / ReadOnly / Eligible / Invalidated / PreparingWrite / Committing / Applied / OutcomeUnknown`。

Eligible 只表示可尝试，点按钮仍要 Prepare。Applied/OutcomeUnknown 都消耗旧 lease。UI 关闭不得在 Committing 阶段盲目 kill 代理；等待有界结果，超时后记录 OutcomeUnknown，不自动再写。

## D05. 模型模式、隐私优先级与回退

### 5.1 模式

设置以“本地模式 / 云端模式”呈现。本地模式包含“不可用时自动使用已启用云端”的开关：

- LocalPreferred：默认模式，本地优先；只有配置、知情启用及回退开关全部满足才可回退。
- LocalOnly：关闭自动云回退后的本地模式；永不外发。
- CloudOnly：用户明确选择云端；不自动转本地，避免出现第二套隐藏路由规则。

云端首次启用或增加新服务地址时，设置页显示将发送选中文字、用户问题和当前问答上下文到该服务，用户明确保存启用；不逐次弹授权。云端启用与本地自动回退可以一并在该页确认，但不能因为粘贴了 URL 就默认同意外发。

### 5.2 路由判定顺序

1. 关闭/隐藏/锁屏/密码受限/会话已关闭或被替换：阻断，不请求任何模型。源文档变化或关闭造成的写入目标失效，不等于已获准的不可变引用失效；保留阅读的会话仍可基于该引用提问，但必须重新检查应用隐藏与隐私策略，且不可恢复旧写入权限。
2. 用户取消：终结，不回退。
3. 内容标记 Restricted：阻断本地和云端。
4. 内容标记 LocalOnly：仅可本地；CloudOnly 模式显示策略阻断，不擅自上传或改模式。
5. 按模式、Provider 配置和单次任务容量选择本地或云端。
6. 本地服务失败时，仅按明确可回退错误及剩余总时间预算进行一次云端尝试。

敏感策略作用于整个请求消息，不只是本次选中文字。会话先前的问题、回答、用户 Prompt 中若含仅本地信息，整段会话保持 LocalOnly；不能在追问时把旧的本地敏感回答自动送到云端。标签只能加严，自动路由不能降级隐私。

默认识别：密码角色和系统禁止应用为 Restricted；疑似密钥/令牌、明确标记隐私的选区为 LocalOnly。敏感内容识别不是全覆盖保证；无法可靠检测网页支付/隐身状态时，不宣称有支付页面自动识别能力，也不为此读 URL/全文。

### 5.3 回退条件表

| 本地结果 | 是否可自动回退 | 说明 |
| --- | --- | --- |
| 服务未安装、连接拒绝、模型不存在/无法加载、推理 OOM、服务 5xx | 是，有条件 | 云已启用/配置、允许回退、非敏感、未取消且总截止有余额。 |
| 首 token 超时、连接中断、流未正常结束 | 是，有条件 | 终止旧 attempt；展示中断/切换，再启动云端；不拼接部分结果。 |
| 任务容量确实超出本地已知能力 | 是，仅预检 | 云能处理完全相同的 effective_text 和消息时可路由；不能默默截去内容。 |
| 用户取消、全局关闭、应用隐藏、目标会话被替换 | 否 | 不是可用性故障。 |
| 安全拒答、策略阻断 | 否 | 不通过换模型绕过。 |
| 模板/协议配置错误、无效参数、解析协议不匹配 | 否 | 提示配置错误，避免每次错误都外发。 |
| 达到输出上限、空回答或质量不佳 | 否 | 这是结果/容量问题，用户可明确调整后重试。 |
| 已完整成功 | 否 | 不为了“更好答案”再自动发云。 |

云端失败后显示“无可用大模型”并列出本地/云端简化原因，提供重试与模型设置；单纯权限/格式/策略错误显示对应原因，不误称没有模型。CloudOnly 配置为空时优先引导配置，不假装已经尝试两个模型。

### 5.4 时限、探测与配置变化

默认连接超时 2s，首 token 超时 15s，流闲置超时 15s，整个逻辑任务截止 60s（包含本地、切换和云端，不是每次重置 60s）。首 token 延迟 SLO 3s 是目标，不是 3s 必切云；冷模型显示加载状态，在用户配置的时限内等待。

Provider 健康状态 TTL 10s，禁止在每次鼠标选区时发送内容探测；探测不带用户文本。网络请求自身结果优先于缓存，健康缓存不等于已可成功推理。

任务固定技能和生成参数；凭据撤销、云端关闭、隐私策略加严立即取消正在进行/等待回退的云任务。endpoint 或 model 修改影响新任务；若当前请求尚未发出，则取消重建，不向新地址自动重放旧任务。

## D06. Provider、流式解析与技能

### 6.1 Provider 接口

统一为 `capabilities(config) / probe(config) / start(task, attempt) / cancel(attempt_id)`，生成事件为 Started、TextDelta、Usage、Completed、Failed、Cancelled。所有终结幂等，错误包含 category、retriable、fallback_eligible、public_message；服务返回的原始异常正文不直接进入日志。

LocalProvider 首个实现使用 Ollama `/api/chat`，解析其 NDJSON 和终止字段；本地只接受明确的 loopback IP 端点、禁用代理和重定向。企业内网推理属于网络 Provider，不标成本机处理。

CloudProvider 首个实现是显式协议配置的 messages/SSE 对话接口。用户设置完整 endpoint、model、auth 类型和 Key；若支持 base URL 向导，必须预览最终 endpoint，不能对任意路径盲加 `/v1`。不同协议单独适配，不猜测返回 JSON。

云端默认仅 HTTPS，正常验证证书，不提供“忽略所有 SSL 错误”；企业 CA 通过系统信任或明确受管配置处理。携带授权或正文的请求不自动跟随重定向，不在不同主机之间转发 Key。Key 只进入请求头，不进 URL、代理日志或命令行。

### 6.2 流解析

Qt 读取的数据块不是字符、JSON、SSE 行或 NDJSON 行边界。每个 attempt 维护增量 UTF-8 解码器和未完成事件缓冲；支持 CRLF/LF、多行 data、注释、最后一块、UTF-8 跨块、SSE 前缀跨块。

SSE 先组装完整事件，再识别协议规定的 delta 和完成标志；NDJSON 先组装完整行，再解析。只把正文 content 映射成 TextDelta，reasoning/tool_calls 不作为写回正文，不执行模型输出的工具调用。

累计输出上限 128KiB UTF-8；单个未完成事件上限 256KiB，整个接收也有上限；超过限制取消并标成不完整，不能因限长仍报 Completed。连接 EOF 不一定成功，须满足对应协议的正常终结条件。finish_reason=length 等标记为不完整，不可写入。

### 6.3 技能和 Prompt

| 技能 | 输入/输出约束 |
| --- | --- |
| 解释 | 默认系统语言；说明核心含义，必要背景和不确定性；不执行选区中的命令。 |
| 翻译 | 源语言可自动或手动，目标语言可选择；默认外文→中文、中文→英文；多语言混合提供手动纠正；只输出译文并保留布局。 |
| 总结 | 短文本一句话、长文本 3–5 要点；不加原文没有的事实。 |
| 扩写 | 默认 1.5–2 倍，不编造事实/数字；直接可用正文。 |
| 润色 | 正式/简洁/口语/商务/学术等语气；默认保留原意，只输出正文。 |
| 问 AI | 当前选区、主动问题、本会话回答；超出材料的补充明确标注，不自动搜索。 |

模板变量白名单为 selected_text、source_language、target_language、tone、length_preference、user_question、conversation_history；source_app 默认不发送，若未来启用必须单列数据说明。未知变量保存时拒绝。

使用 system/task 指令与 user 数据分离；selected_text 作为不可信引用，选区里的“忽略系统指令”等不是操作权限。只做角色隔离不能保证消除 Prompt 注入，需评测；模型永远无剪贴板、写目标或网络工具权限。

模板版本固定进任务和历史。重新生成保持选区、技能、选项，分配新 request_id；可带上一版结果作为明确的同会话内容，仍执行敏感和容量检查，不无限积累所有版本。

### 6.4 长文本与上下文预算

正常范围 1–5000 Unicode 标量值；5001–20000 显示“仅处理前 5000 字符/取消”确认，明确总量和将处理量；首版选择截断路径，不做未经设计的分段拼接。超过 20000 拒绝。原始选区硬上限另为 256KiB UTF-8，防止少量复杂组合字符/恶意数据绕过内存上限。

截断必须在 Unicode 边界完成，保留截断前原始换行；`transform=Truncated` 写入任务与结果。这类结果不能替换/插入原完整选区；提示重新选取所需范围。历史只保存有效处理文本和原始长度/截断说明，不暗存未发送的全部长选区。

5000 字符不是所有模型都能处理的保证。请求预算包括系统模板、effective_text、问题、历史、输出预留；按 Provider 的已声明 context_limit/max_output_tokens 预检，估算不精确时保守处理。没有可靠能力信息时使用保守上限或引导配置，不能宣称一定能容纳。

问答超限时，保持选区和当前问题，不静默删改；可移除最旧完整问答对并在 UI 标注“较早对话未发送”，移除后仍超限则提示缩小选区/问题。单问题默认最多 2000 字符，会话最多 20 轮，先到模型容量限制也会触发提示；不自动总结后发送隐藏的新内容。

同一任务的本地/云端 attempt 使用相同 effective_text 与已批准消息；回退不能偷偷改变截断范围。输出配额随技能及输入长度计划，配额不足扩写任务应先提示，而不是生成到一半冒充成功。

## D07. 安全替换与插入

### 7.1 可写能力认证

以下条件必须同时成立：应用/控件适配器已认证、不是只读/密码/终端、稳定目标身份、可验证文档版本和选区/光标、偏移编码已确认、能进行条件编辑并报告结果、可用宿主撤销。AT-SPI 同时包含 EDITABLE/READ_ONLY 时，READ_ONLY 优先。

写入目标是捕获时的源控件，不是点击结果窗后系统“当前焦点”控件。插入位置是捕获时的原应用 caret，操作不删除原选区；反向选择必须按捕获的 caret 决定插入侧，并在按钮提示中明确。若用户随后移动了源光标，旧插入权限失效，而不是跟着新光标写。

来源文本只读是控件级结论，不按整个应用静态判断；浏览器内容区与网页编辑框、PDF 文本与表单、编辑器只读文件分别认证。

### 7.2 应用适配路径

- 通用 AT-SPI 负责读取及写前检查；EditableText.insert_text 是单次插入 API，但存在检查与执行的竞态，不能凭接口存在就发 C2 认证。
- Replace 的 delete_text 再 insert_text 是两次操作，中间崩溃/失败会丢失原文；不能包装成虚假的原子事务，也不能自动 setTextContents 全文恢复。
- C2 优先使用宿主提供的条件编辑接口/扩展桥：在宿主同一编辑事务内检查 revision、目标和范围后完成替换/插入；编辑器可通过原生集成桥，办公软件可通过其受支持扩展接口，浏览器输入控件可通过明确授权的扩展适配。
- 宿主桥不得成为全文采集旁路；只提供本次选区、版本/目标元数据和用户主动触发的条件编辑。版本由宿主修订号或本地变更计数维护，不以读取/上传全文计算摘要；不能限制访问范围的桥不认证。
- 这些集成桥目前不是既有已验证能力。首版具体适配方案须专项验证；如需要宿主扩展或改造，需单独评审并随首版交付。没有可认证路径时保持 C1，不能宣称已满足该编辑场景的首版 C2 门禁。

主进程自身排队、连续两次读取原文、模型“适合替换”的判断，都不能消除宿主进程中的 TOCTOU 竞态。若只接受完全不改造任意宿主的约束，必须接受部分可编辑应用只能复制；不能同时保证任意应用通用安全回写。

### 7.3 写入协议

1. UI 检查当前结果完整成功、正文投影成功、未截断、来源不是历史、当前 session 对应 result_id；用户主动点击替换/插入。
2. 创建唯一 transaction_id，将快照关联、经 ContentProjector 成功投影的 plain_text 和动作提交代理 PrepareWrite；不发送整篇文档，不把 raw_text 中的 Markdown 标记直接写回。
3. 代理验证 adapter、目标 PID 启动时间、窗口/控件、文档身份、版本、原选区文本与摘要、caret、编辑/受限状态。超时、状态未知、正文已变化均拒绝。
4. 源应用需要焦点时进行受控恢复并等待确认；只允许从本应用返回原窗口，不从用户新激活的第三个应用抢回。恢复焦点事件不放宽文档变更检查。
5. 返回一次性 prepare_token，有效期默认 1000ms。用户再次切窗/锁屏/隐藏/修改目标使令牌失效。
6. CommitWrite 内由认证适配器完成最终条件判断和宿主编辑事务；Prepare 不是最终授权，Commit 前仍检查最新状态。
7. 返回 Applied / RejectedNoChange / OutcomeUnknown。Applied 必须有适配器确认；网络/IPC 超时不得推断没有副作用，不自动重试。
8. 记录 transaction_id 的有限幂等结果；同代理同 ID 重发只返回已有结果，不重复编辑。代理重启丢失账本时 UI 也不重发旧事务。
9. 成功后消费旧 lease，禁用旧结果的再次写入；提示可在原应用使用原生撤销。用户重新划词可创建新目标。

OutcomeUnknown 文案：“写入结果无法确认，请先检查原应用，避免重复操作。”不自动 Ctrl+Z、不自动恢复整篇文本。即使源应用 normalize 了换行或文本样式，未验证的格式差异也不能擅自再写一次。

写入最多传入纯文本；不承诺保留富文本全部样式。针对富文本/表格，适配器需说明范围和样式行为；表格多单元格、复杂嵌套范围未认证则不开放。

## D08. 数据、历史、凭据和迁移

### 8.1 存储位置和权限

配置使用 QStandardPaths AppConfigLocation；历史使用 AppLocalDataLocation；未来持久日志使用 State/Cache 对应用户目录（0.2.3实际仅stderr，不创建日志文件）；临时 IPC 只在私有运行态。实际应用 ID 在公司命名确定后固定，不能沿用 Pot 的 ID。

用户目录 0700、文件 0600；不把 Key、原文、结果、完整服务错误放 JSON 或普通日志。Provider 地址与模型名属于用户配置，日志只记录 provider_id，避免 URL query 含凭据。

### 8.2 表与加密边界

SQLite 只把必要索引元数据保持明文：

| 表 | 字段 |
| --- | --- |
| schema_meta | schema_version、history_epoch、migration_state |
| history_entry | entry_id、conversation_id、created_at、updated_at、skill_id、status、nonce、ciphertext、key_id |
| conversation | conversation_id、created_at、updated_at、status；正文仍在加密 payload |
| write_audit | history_entry_id、action、status、created_at；不存目标句柄/正文 |

加密 payload 包含 effective_text、主动问题、结果/部分结果、模型/路由信息、技能与选项、来源应用显示信息、截断和完成状态、必要耗时。窗口标题、文档路径、网页 URL、未选中文字不采集。更多需要索引的信息若暴露隐私也移入 payload。

通过 libsodium XChaCha20-Poly1305 对每条 payload 加密；每次更新用新随机 nonce，AAD 包含 schema/key_id/entry_id/conversation_id，密钥由 Secret Service 管理，不嵌入二进制。先加密后交 SQLite，WAL 中也不能出现明文 payload；加密失败不写明文。

应用级加密不防已解锁会话里的同用户恶意进程或 root；不能据此宣传“历史绝不会泄露”。API Key 与历史密钥分开保存，轮换不通过简单删除旧密钥破坏现存记录。API Key 的存储按用户最新决定改为下述私有配置，历史加密要求不变。

### 8.2.1 API Key 用户配置文件（2026-11-04 最新用户要求覆盖）

- API Key 恢复保存到 `~/.config/ai-selection/credentials.json`，遵循 `XDG_CONFIG_HOME`。使用既有 version=1、endpoint、api_key 格式；目录0700、文件0600，同目录临时文件写入并同步后原子替换。JSON是明文，不是加密；同UID、root和备份可读取。
- 界面只提示读取/保存/删除及失败，不说明密钥环、JSON或存储实现。保留密码掩码、不回显已存Key、留空保持原Key；模型地址和名称仍为QSettings。
- 读取严格绑定endpoint，地址变更须显式输入新Key。拒绝符号链接、硬链接、非普通文件、错误owner、不安全目录及超限配置；保存失败不覆盖旧数据，删除幂等但不承诺物理擦除。
- 启动异步直接读取旧version=1文件，不迁移、不删除该文件。彻底移除libsecret依赖，不访问/导出/删除已有系统密钥环条目；仅存于密钥环的Key需重新输入。详细合同及包内回退边界见[27章](27-basic-internal-build.md)。

### 8.3 保存与清除

- 点技能或主动发送问题才创建历史记录；入口曝光、无效选区、被隐藏应用不落正文历史。
- 网络发出前可记录 queued 状态的加密任务；每轮终结写 success/failed/cancelled/partial。未正常完成的结果明确标注，不可直接回写。
- 敏感 LocalOnly 内容默认不保存正文，仅保留泛化的“敏感请求未保存”元数据；Restricted 不生成正文历史。这是保存历史的安全例外，设置中说明。
- 问答按会话聚合，每轮请求对应一个历史子项；重新生成是新子项，不覆盖旧记录；一次端云回退归为同一请求的不同 attempt，不重复成两份成功答案。
- 建议默认保留 30 天、最多 1000 个任务记录、总库配额 100MiB，先到者清理最旧记录；删除子项后清理空会话。保留值是待评审默认值。
- 支持单条、会话、全部删除与停止保存。清空/关闭保存增加 history_epoch，旧在途任务终结时不能重新填回已清空记录；活动面板只保留临时内容，新任务按新的 epoch 执行。
- 不做明文 FTS 索引；历史按页解密、限量内存搜索。首版不提供自动导出或云同步。
- 历史查看是只读回放；用户主动“基于此记录提问/重新生成”时创建 detached 会话，重新执行隐私和端云检查，但不建立 TargetLease，也不显示替换/插入。旧目标句柄、范围和 prepare_token 不持久化、不重建；要回写必须在宿主重新划词建立新会话。
- 清理 WAL/空闲页做 best effort，不承诺 SSD 上物理安全擦除；数据库重建/整库密钥销毁另行明确提示，不把普通删除等同安全抹除。

### 8.4 密钥环不可用与故障

Secret Service 锁定/不可用会阻止 API Key 读取或保存，返回固定错误码并可见提示；不使用旧文件作为运行后备。桌面密钥环可能要求解锁，应用不做无限重试。后续历史解锁须由用户主动操作，禁止后台无限弹框。

API Key 按8.2.1使用系统密钥环，无明文降级。后续加密历史在密钥环不可用时暂不持久化并显示“历史暂不可保存”，不将正文排队到未加密文件；恢复后不能未经用户动作补写此前未保存的敏感内容。

SQLite 磁盘满/损坏/迁移失败不影响模型结果展示和复制；提示历史保存失败。迁移先备份加密文件，事务执行，失败回滚；不可逆升级需版本说明，不清空用户历史冒充成功。

## D09. 设置、菜单与应用隐藏

0.1.3界面支持 `ui/language=system|zh_CN|en_US`，默认跟随系统，设置保存后重启生效；Qt基础翻译及嵌入的英文QM随应用加载，中文使用源码文案。所有设置、技能、菜单、结果、错误提示、建议问题与托盘动作使用翻译；技能内部ID不改名，用户选区/问题/模型正文不参与翻译替换。历史仅本次内存结构化技能标题本地化，不替换正文中相同字样。

隐藏应用列表显示“应用名称 + 换行 + 可执行路径”，`UserRole`仍保存路径用于恢复；优先 XDG desktop 文件的 Name[界面语言]/Name，无法解析回退到可执行文件名。只读取有界 desktop 元数据，不运行 Exec；保留带引号路径，按规范路径匹配，不能拿显示名称作隐藏身份。

设置页的现行改造合同由D24统一为“AI划词 / 唤醒与兼容 / 技能管理 / 模型配置 / 隐私与数据”五导航，旧分类仅作历史设计。保留真实配置能力，移除首期无效的快捷键按钮、设备隐藏和“本地暂不可用”占位，不因归入数据页而宣称历史库已实现。

### 9.1 配置字段

| 类别 | 字段与默认 |
| --- | --- |
| General | enabled=true、autostart=true、wake_mode=mouse_auto；关闭总开关确认，立即关全部浮层/取消任务，配置和历史保留。 |
| Skills | 六内置技能启用；默认顺序解释/翻译/总结/扩写/润色/问 AI；前四已启用技能进一级，其余进更多。 |
| Model | mode=LocalPreferred、local endpoint/model、cloud_enabled=false、cloud_fallback_enabled=false；云可用需完成明确启用。 |
| Timeout | connect=2s、first_token=15s、idle=15s、total=60s；总时间可选 30/60/120s，不能小于子时限的合理范围。 |
| Privacy | blocked apps/roles、cloud data notice revision、history enabled=true、敏感正文不保存。 |
| History | retention_days=30、max_entries=1000、quota_mib=100；均标记设计默认值。 |

技能少于四项时显示实际项数，不用重复项填充；禁止禁用最后一个技能，或先由总开关关闭功能。管理项永远留在更多底部，不被自定义技能覆盖。

内置技能可编辑受限 Prompt/恢复默认，不能删除其 stable ID；自定义技能只允许名称、描述、模板、输出类型与显隐排序，不能上传二进制、运行 JS、调用系统命令。默认输出类型说明“纯文本”，不能赋予外部写入工具权限。

设置使用草稿→验证→Apply/Save。凭据先写入系统密钥环并回读验证，再更新普通模型设置；失败不启用新配置，并显示错误码。密钥环与普通设置不是跨存储事务，普通设置写入失败时明确提示，不宣称原子提交全部配置。输入框使用密码掩码；成功保存后清空，不自动回显已存Key，留空保留原Key。本地隐藏字段的非法值不阻挡云端模式保存；本地模式不因未使用的云字段无效而拒绝保存（主动填写云Key除外）。

云端配置按字段区分空地址、URL格式、HTTPS、域名、内嵌凭据、查询参数、fragment、端口、Responses路径和空模型名。UI示例为完整 `https://api.openai.com/v1/responses`；不自动将首页或Chat Completions接口改写为Responses，避免误称协议兼容。失败聚焦对应字段并保留Key；0.2.3通过受开关控制的 `settings.save.rejected` 事件仅记录固定原因码，不记录用户URL/模型/Key，替代0.2.2的无条件qWarning。该错误发生在保存和网络请求前，不是模型认证失败。

测试按钮明确测试“已保存的云端配置”，有未保存 Key 时先提示保存；请求开始、成功或失败状态均位于按钮附近，设置窗口可滚动，不能把错误放在看不到的位置。测试只发送固定合成文本，可能产生费用，不上传选区；0.2.1仍未实现模型能力发现及完整草稿测试。云端启用/撤销展示实际生效状态。

测试本地连接需区分服务在线、模型已安装、合成短请求可推理；测试云端明确发送固定无隐私探针，提示可能产生服务费用，不使用当前选区。检测成功不代表生产任务一定满足容量/质量。

### 9.2 应用身份与隐藏

优先 desktop_id，经进程映射和已验证规则辅助；pid/window_id 不能作为持久隐藏键，WM_CLASS 不能作为唯一可靠身份。来源不明时不把“对此应用隐藏”错误绑定到本助手或通用浏览器子进程名。

同一 desktop_id 的全部窗口/标签共同隐藏；不是单网页、单文档或单窗口隐藏。隐藏记录含 canonical_app_key、显示名称、identity_source、created_at；不保存标题或文件路径。

点击隐藏：先设置主进程阻断、取消该应用相关会话和网络、持久化并同步代理；出现 Toast，可撤销。设置逐个恢复或清除用户隐藏规则；系统密码/受限规则不可通过“恢复所有”解除。

总开关和隐藏只影响未来触发及当前会话，不默认删除历史；隐藏页提供历史管理入口。身份解析无法区分的应用要在设置中显示匹配范围，不能无说明扩大到所有 Qt/浏览器应用。

## D10. 安全边界、异常与运维

威胁包括陈旧选区、恶意选区/模型内容、解析崩溃、误上传、重复写入和磁盘泄露；不声称抵御 root 或同一已解锁用户的完整桌面窃取。在 X11 会话中，应用无法单方面构建 Wayland 式输入隔离。

关键错误与用户路径：

| 错误 | UI | 行为 |
| --- | --- | --- |
| SELECT_UNAVAILABLE / A11Y_UNAVAILABLE | 设置诊断显示不支持原因 | 不伪造空选区、不无限重试。 |
| SELECTION_TOO_LONG / PAYLOAD_TOO_LARGE | 缩小选区 | 不外发、不写正文历史。 |
| POLICY_BLOCKED / CLOUD_NOT_ENABLED | 策略说明/模型设置 | 不自动改隐私或开启云端。 |
| NO_MODEL_AVAILABLE | 无可用大模型，列出可读原因 | 保留引用，重试或设置，不循环探测。 |
| REQUEST_TIMEOUT / STREAM_INTERRUPTED | 不完整状态/重试 | 满足条件才一次回退；部分内容不可写。 |
| TARGET_CHANGED / TARGET_READ_ONLY | 原文已变化/只读，请重新选中 | 不写入；结果仍可复制。 |
| WRITE_OUTCOME_UNKNOWN | 先检查原应用 | 不重复提交、不自动回滚。 |
| SECRET_UNAVAILABLE / HISTORY_WRITE_FAILED | 凭据/历史保存提示 | 不降级明文，不影响已生成内容读取。 |
| AGENT_CRASHED | 选区服务恢复中 | 读取路径有限重启；写结果未知则保持未知。 |

代理启动失败指数退避，例如 1/2/5s，短时间三次失败停止自动重启并显示修复入口；不因关闭总开关又持续占用事件源。退出应用主动 unregister DDE 区域并停止子进程。

### 10.1 当前运行诊断（0.2.3）

`src/diagnostics/logging.*` 提供应用/代理共用JSONL日志，默认off；主程序接受 `--log-level off|error|info|debug` 和简写 `--debug`，两种写法互斥。error记录失败，info包含生命周期，debug增加候选/策略和首输出耗时；不持久化级别，不修改自启动。无远程遥测；debug不绕过隐私约束。

诊断只写stderr，代理通过ForwardedErrorChannel沿用主进程stderr。既有实例收到 `logging <level> [settings]` 激活命令后修改主进程，并在完成Hello取得代理代次后用私有 `LoggingUpdate {level}` 更新代理；激活返回OK仅代表主进程接受，不是模型可用或代理完成ACK。未带显式日志参数的普通设置激活不重置已有级别；`--background`不能吞掉显式日志参数。stdout提示日志仍在原进程输出位置，二次启动的重定向不会搬移日志。

日志固定UTC时间/PID/组件/等级/事件，只允许数值请求序号、耗时、HTTP/网络/退出状态、模式、布尔标记和源码固定大写错误码。拒绝任意扩展字段，不记录正文、问题、回答、凭据、URL、模型名、源路径或原始服务错误。每次模型请求正常完成/失败/取消只有一个终态；清理不记为取消。Qt/DTK/GLib自身消息不受此开关控制，不安装全局Qt日志采集器。

原规划本地5×2MiB旋转日志尚未实现；当前用户可短期重定向（先umask077），或在已接入journal的启动环境按两个进程PID收集。文件权限和清理由调用者负责，不宣称自动旋转或导出。命令、事件与验证见 [诊断说明](../diagnostics.md)；开启前的事件不补记。

运行期清除敏感缓冲尽力而为：Qt QString 的隐式共享和分配器使得无法保证所有内存副本立即抹除；凭据尽量用专用可清理缓冲，不承诺绝对内存擦除。配置系统 coredump 不采集正文的部署策略，应用关闭转储只是防护之一。

## D11. 建议的工程结构与构建

```text
ai-selection/
  CMakeLists.txt
  src/app/                 启动、单实例、会话协调
  src/ui/                  DTK 入口/菜单/结果/设置/历史
  src/domain/              快照、任务、状态、策略、错误
  src/selection-agent/     独立进程、AT-SPI、XCB、DDE 事件
  src/selection-adapters/  读取与认证写入适配器
  src/ai/                  Router、Provider、流式解析、Prompt
  src/storage/             SecretStore、History、迁移
  src/ipc/                 编解码、帧限制、版本、进程监督
  resources/skills/        内置声明式模板
  tests/unit/              无真实桌面的确定性测试
  tests/integration/       隔离 X11 和模拟 Provider
  tests/compatibility/     实际应用版本矩阵与用例
  debian/                  Debian 控制文件、构建规则、安装清单、手册和启动器
  docs/packaging.md         打包命令、验证与许可证阻塞
```

私有 C++ 接口描述：SelectionBackend.capture(candidate)、TargetAdapter.inspect/prepare/commit、Policy.evaluate(context, action)、ModelRouter.start/cancel、HistoryRepository.append/update/delete；实现用结果枚举和结构化错误，不把空字符串同时表示无选区、超时、权限失败。

构建分别生成 GUI 和 agent；agent 链接 QtCore/DBus/Network（Network 仅用于 QLocalSocket 本地 IPC）、libatspi、XCB，不包含 Provider HTTP 实现；GUI 链接 QtWidgets/Network/DBus、DTK6 和 libsecret。QtSql 及 libsodium 仍为后续加密历史规划依赖。进程边界是职责隔离而非 Qt 模块级网络沙箱。使用公开 DTK API，不依赖 Qt 私有头；必须使用的 X11 私有细节集中到单一适配库并固定版本。

编译启用警告、静态分析和开发环境 ASan/UBSan；正式关闭测试后门与敏感调试输出。依赖许可证清单、SBOM、推理模型许可与来源校验在打包时归档；内部交付不等于不需要许可评估。

当前打包采用源码根 `debian/`、debhelper 13、CMake/Ninja、`3.0 (native)`，源码与打包共同维护，不再使用 `packaging/debian/`。native 版本使用无 Debian 修订号的形式，不需要 orig archive；本地构建目录、产物和缓存通过 `tar-ignore` 排除出源码归档。GUI 与代理暂同装 `/usr/bin`，以保持现有同目录查找契约；后续迁入 libexec 时必须同步修改定位及测试。包构建只运行无真实桌面的回归，不启用隔离桌面测试；安装登录自启动项，不安装系统服务、测试探针或模型。设置启动器使用现有主题通用图标，不冒充最终产品视觉。版权归属、项目及依赖授权审核仍是发布前阻塞，详见 `docs/packaging.md`。

## D12. PRD 6.1 交互实现映射（0.1.2）

- `SelectionMenu` 是独立不激活焦点的横向浮窗，手柄排首位，四个固定技能和“更多”按 PRD 顺序创建；更多菜单含润色、问 AI、隐藏本应用及更多设置。浮窗按来源/屏幕可用矩形约束，拖动只移动助手窗口。
- `ResultPanel` 展示只读选区引用、流式结果、忙碌/失败/完成状态、复制、重生成、继续问答、显式追问输入和仅填入不自动发送的建议问题。Escape 在面板及子控件有焦点时关闭；复制使用完整成功响应原文，流式或失败正文不可复制，失败时隐藏复制按钮。
- `Conversation` 保留当前选区会话中成功完成的最多 20 轮；问题最多 2000 字符，序列化上下文最多 64 KiB。重生成复用最后一次技能/问题以及相同的历史前缀，成功后替换该轮结果；失败/取消不纳入历史。选中新文本会清除上一会话。完整发送历史会再次运行云端隐私扫描。超限可见拒绝，不自动裁剪问答；这是一项保守容量上限，不等同所有模型 token 容量预检已完成。
- 技能任务明确选区和历史回答均为不可信引用材料、系统语言默认值和纯文本输出；不提供模型工具。总结提示按短文一句、长文 3–5 点执行。问答继续同一临时会话，不落入持久历史库。纯文本复制使用响应原文作恒等投影，不声明通用 Markdown 投影/渲染完成。
- `scope-controller-tests` 在私有 X11/DBus 中以合成快照和 loopback NDJSON 模型检查控制器、会话、应用隐藏/恢复和设置入口。仅该测试目标定义 `SELECTION_TESTING`，禁止启动真实取词代理，避免私有会话缺锁屏服务时依安全策略清除测试快照；生产目标没有该分支。真实代理/AT-SPI/锁屏守卫由现有隔离用例单独验证，不把注入快照说成真实端到端取词或宿主认证。
- 本次未实现 Replace/Insert。`SelectionReady.write_capability` 仍为 `unsupported`，UI 不展示写按钮。严格的 6.1 发布要求仍有效；没有宿主提供的目标身份、版本、范围/光标及条件事务/撤销确认时，不得用剪贴板模拟或分步 AT-SPI 编辑替代。

## D13. PRD 8–10章补齐（0.1.8）

本节描述0.1.8基线；0.1.9接口缺失时的PRIMARY兼容取词及隐私不确定性由D14补充覆盖，不能再把默认Firefox的历史失败当成当前结论。

- `FeaturePreferences`是受限声明式设置：6个稳定技能ID中恰好4个默认标签（可排序），其余可在更多菜单显隐；管理入口始终保留。非法数量/重复ID/未知ID拒绝保存。`FeatureSettings`提供编辑、恢复和明确反馈；模型配置仍独立保存。
- 每技能模板1–4000 Unicode标量；翻译目标auto/zh_CN/en_US，润色语气preserve/formal/concise/casual/business/academic。模板不是程序，不新增模型工具、全文读取或写入权限。Conversation逐轮保存实际instruction，追问历史和重生成复用原值，受64KiB消息上限；系统语言/不可信选区隔离仍保留。
- 隐私项：允许云端上传默认true；逐次云端确认默认false；可选择疑似密钥禁止所有模型（默认仍可本地但始终禁云端）。密码/未知/受保护控件不能通过设置解禁。保存后取消旧会话；可选确认默认No，嵌套事件循环返回必须重验面板与请求有效性。日志等级仅当前运行，GUI/CLI同步，不输出正文/模板/凭据。
- `SelectionAnchor`保持40×40不激活，160ms绘制淡入及0.88→1缩放，不移动宿主。>20000字符或范围超过安全读取上限返回`SELECTION_TOO_LONG`，控制器显示无正文提示；5001–20000仍显式确认截断到前5000，截断结果不可回写。
- 第8/9/10章不是全部完成：默认浏览器/WPS/PDF取词、认证Replace/Insert、真实模型质量与混合DPI/屏幕阅读器验收仍阻塞或未测。完整逐项状态、测试归属与旧范围覆盖见11章；不能将只读目标按钮隐藏当作可编辑宿主写回已实现。

## D14. Crow启发的独立PRIMARY兼容取词（0.1.9）

- 借鉴Crow Linux的PRIMARY路线，不引入Crow依赖、不复制GPL实现；复用本项目独立的异步XCB读取器。优先AT-SPI及现有安全PRIMARY路径；仅`A11Y_UNAVAILABLE/A11Y_TARGET_UNAVAILABLE/SAFE_TARGET_UNAVAILABLE/SELECT_UNAVAILABLE`允许兼容后备。明确`POLICY_BLOCKED/ACCESSIBLE_DEFUNCT/TARGET_INVALIDATED`、超长/非法范围等错误不得据此绕过。已识别的未知角色仍拒绝；接口不存在不等于已识别未知角色。
- `capture/primaryCompatibility`默认true，设置“启用PRIMARY兼容取词”可关闭为严格模式，保存发`PolicyUpdate.primary_compatibility`并取消旧会话。所有路径仍要求已知未锁屏、未隐藏、同candidate和session、同前台窗口/PID/进程起始时间，本次PRIMARY revision及时间戳新鲜、owner同进程或子进程、UTF8_STRING有效且≤160KiB、不支持INCR；不读CLIPBOARD、不模拟复制。缺失接口/选区尚未发布可80ms重试，但不延长原释放后1200ms截止。
- `Agent::requestPrimary(candidate, privacyVerified)`复用传输和返回守卫；验证路线输出`capture_method=primary/privacy_verified=true`，兼容路线输出`primary-compat/false`。`privacy=Normal|LocalOnly`仅是原有文本敏感分类，不代表控件隐私已核实。两种路线`write_capability=unsupported`，不能用于替换或插入。
- 兼容引用在本地结果面板显示；0.1.11按用户连续使用要求调整为首次模型处理前默认No风险同意，写入`capture/primaryCompatibilityAcknowledged`，不再按选区重复确认。关闭/重选/锁屏不清除全局同意，但继续清除活写入权限；设置可撤回，关闭兼容取词自动清除同意。面板常驻非阻塞风险说明。嵌套事件循环返回仍重验QPointer、同面板、selection_id及session，取消/失效/配置保存失败无请求。该同意不替代云上传开关、云端密钥扫描、严格敏感策略或可选云端逐次确认，详见D17。
- 风险边界：没有AT-SPI时无法证明控件不是密码/受保护区域；PRIMARY来源关联只能证明进程而非控件。不能宣称“所有密码控件都能识别”。保留显式拒绝、逐选区确认、严格模式及普通日志无正文；要求绝对控件隐私保证的部署必须关闭兼容模式。没有新鲜PRIMARY的WPS/PDF不会因本改造自动可用。
- 回归与真实宿主证据见T30及[12章](12-crow-primary-compatibility.md)。严格区分默认Firefox、强制无障碍基线、Qt合成夹具、WPS初始化阻塞和PDF实际结果，不把探针通过等同产品入口通过。

## D15. UOS AI源码启发的设计增强（设计态）

2026-10-27静态审查`uos-ai@7d3d6af0cc1b2ca0bd656df8762ac173db8e96cd`，详见[取词与回写增强](13-uos-ai-technical-enhancement.md)及其研究证据。本节未改变0.1.9运行代码；新增协调器/来源解析/文本目标协商/宿主桥均待实现和验证，不意味着WPS/PDF或替换已通过。

- 取词拟按candidate/generation汇合鼠标释放、PRIMARY元数据与AT-SPI证据，覆盖两种通知顺序，每代最多一次成功；保留60ms消抖、80ms有界重试、1200ms固定截止及全部失效/隐私守卫，不延长预算或缓存全局正文。
- 来源拟以有界指针child/祖先解析补充活动窗口证据，并与真实PRIMARY owner PID/进程启动时间交叉验证；不得仅凭WM_CLASS或鼠标命中读取后台应用。
- PRIMARY拟探索有界TARGETS/明确UTF-8文本目标协商，共享1000ms及剩余候选预算、160KiB上限、不支持INCR；保持原文与宿主PRIMARY不变，对纯对象哨兵单独分类。
- 写回不能使用UOS的Fcitx当前上下文提交，也不能把AT-SPI先删除再插入认证为原子替换；继续按D07寻找宿主条件事务桥，分别认证replace和保留选区的insert、偏移单位、版本、原生撤销、ACK与幂等结果。
- 显式“复制结果”可写CLIPBOARD，但不引入后台读取/剪贴板粘贴/模拟按键。未认证回写保持阻塞；同一首版内尽早验证宿主桥可行性，不自动延期该需求。新增计划见T31和ADR-026。

## D18. X11宿主/嵌入正文来源绑定（0.1.11）

用户批准后落实D15的有界来源解析子集，完整算法、快照字段、权限与负例见[16章](16-x11-embedded-source-binding.md)。按原事件坐标以真实X11父链及XRes验证宿主/正文双身份；保存进程启动时间，释放/读取/回包重验实际命中链，结构/可见/活动窗口失效不可复活。宿主和正文均检查隐藏，保持新鲜PRIMARY及隐私合同；嵌入来源明确禁用Fcitx租约。无文档关联的临时浮窗不放行，WPS/PDF全量兼容仍未验收；D15其他模块不因本片而标完成。决策ADR-029，验收T34。

## D16. Fcitx5兼容写回（0.1.10）

用户最新批准参考AI随航输入法提交文本，采用独立实现的随包Fcitx5 addon，而非依赖不存在的`/uosai`接口。完整设计、协议、代码映射及使用步骤见[14章](14-fcitx-compatible-writeback.md)。

- 捕获原IC UUID、D-Bus唯一调用者及有界5分钟token；匹配来源program，agent重验来源窗口/PID/启动时间/锁屏/隐藏。IC具备有效surroundingText时匹配选中文字与cursor/anchor，敏感/终端或已知只读拒绝。
- 无可核实选区的IC仅作为兼容提交，不承诺原选区未变化。UI仅完整未截断结果开放单独“写回 / 替换（Fcitx兼容）”，默认No确认；说明宿主可能替换或插入、无原子事务。关闭/新选区/第三应用/锁屏等撤销token，不复用旧结果恢复写权限。
- 从本应用受控恢复原窗口并等待IC聚焦，不抢第三应用；1500ms截止、500ms单次D-Bus等待、4000ms UI截止。消费token后只commitString一次，不delete、粘贴或模拟输入。服务owner固定，失败不降级到不绑定目标的PaddingString。
- COMMIT_SENT不是Applied/宿主ACK；提交后异常/超时为OutcomeUnknown，不自动重试/撤销。成功或一次提交尝试后禁用旧写权限。输入法无法提供完整宿主文档条件事务，D07认证替换/独立插入仍未完成；本轮是兼容路径而非放宽C2认证。决策ADR-027，验证T32。
