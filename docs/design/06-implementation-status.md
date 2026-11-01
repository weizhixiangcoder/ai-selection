# 06 实现状态与 AI 接手指南

## 配置窗口原型风格改造（2026-10-31，0.1.15，聚焦验证完成，完整桌面未通过）

用户已批准[D24](02-detailed-design.md)/ADR-034/R40/T41，当前推进[20章4.4节](20-prototype-visual-alignment-draft.md)配置窗口切片，不再等待方案确认。0.1.14仅浮动界面完成的记录保留；本节描述批准合同与研发状态，不把并行源码改动或文档同步称为已交付。

- 五导航固定为“AI划词 / 唤醒与兼容 / 技能管理 / 模型配置 / 隐私与数据”；窗口880×640、最小700×500、左190，各页独立滚动、固定反馈footer。PRIMARY兼容开关及风险同意整体在隐私与数据页；唤醒页为自动说明/Fcitx/日志/结果恢复/退出，保留其他既有能力。
- 草稿与已保存配置、启用/写回运行态分离；切页留草稿，取消/关闭丢未保存编辑，应用落盘不关，保存全部成功才关。隐藏应用恢复仅删除UI条目形成草稿，底部应用/保存成功才更新hidden_与磁盘，取消恢复列表。普通QSettings写盘失败恢复提交前内存配置快照，避免运行/取消基线污染，但多文件磁盘部分写入不承诺回滚；凭据已写而配置失败清空运行cloudKey禁云，留窗明确部分保存。
- 模型页立即保存只模型；技能页立即保存技能+隐私，跨两页并以tooltip明确范围，不提交隐藏列表等无关草稿。即时操作仅页内保存/删除Key/日志/已保存模型测试/结果恢复；取消新草稿不回滚已明确保存或执行结果。凭据当前同步发送saved信号，不称异步，不据此宣称全流程保存完成。
- 不改取词协议；Writer读取快照仍只读，WPS专用Fcitx兼容写回仅在显式用户确认后开放，实验禁模型/写回、原模型/隐私及Fcitx确认门禁保持，不开放未认证原子替换/独立插入、快捷键或自动端云回退。
- 最终设置专项13/13、100%/150%/200%各13/13且正常退出、非桌面CTest 11/11、设计57/57与完整Debian构建（包内11/11）通过，采集20张中英文亮暗合成截图。Controller早轮55/56为未修改的结果面板技能框宽度断言失败，末轮60秒超时未完成；完整Debug末轮11/12停在AT-SPI夹具初始化，前轮取消候选得到TEST_TIMEOUT而非SELECTION_NOT_FRESH仍保留，不因专项通过标整组成功。未安装本轮包、未操作用户后台或文档，真实DDE主题/WM/混合DPI和宿主现场验收未完成；详见[0.1.15证据](../research/settings-window-validation-20261031.md)，含一次未隔离测试覆盖普通用户设置事件及防误运行门禁。
- 后续修复设置页底部“取消 / 应用 / 保存”按钮缺少 hover/pressed 视觉反馈：普通按钮增加主题感知状态，保存按钮的渐变样式增加对应状态；点击信号和草稿保存语义不变。设置交互专项仍通过；本次未宣称完整桌面回归通过。

changelog、版本、根README、workflow和JSON合同/校验器已统一到0.1.15/D24。后续接手以本节、D24/T41和验证证据为当前事实，下面“延期/待评审”段落为历史状态；不要抹掉失败或扩大认证范围。

## UOS AI写回交互复刻切片（2026-11-01，源码实现并已安装，UI写回仍待真实确认）

- 已按UOS AI时序接入WPS Writer兼容写回：用户确认后隐藏结果面板，延迟约200ms，重新检查会话、选区、目标和能力，再通过现有Fcitx5 bridge发送一次提交。
- WPS Writer的`read_only=true`快照现在可以建立独立标记的兼容写回租约；普通只读快照、普通嵌入来源、终端、实验模式仍不建立租约。WPS例外分开保存document与host身份，active/激活使用顶层`wpsoffice`，Fcitx Capture使用正文进程`wps`。该能力仍不是认证原子替换或独立插入。
- `COMMIT_SENT`仍只表示bridge已调用输入法提交；提交前目标变化会恢复结果面板并提示未提交，提交后超时/异常按`OUTCOME_UNKNOWN`处理且不自动重试；pending期间禁止恢复结果/设置窗口抢焦点。
- 本轮补齐两个P0状态边界：当前选区的能力终态闩锁会阻断终态后及Candidate/SelectionRejected/TargetInvalidated/OutsideClick后的迟到`FcitxCapability`，代理IPC失败与进程退出的重复通知由一次性闩锁处理；写回已进入`OUTCOME_UNKNOWN`后再发生的首次代理故障也不会清掉终态结果。新增Controller回归覆盖`COMMIT_SENT`/`OUTCOME_UNKNOWN`、失效事件、终态后故障和重复断连；桌面写回专项入口已同步执行这些用例。
- Agent 67/67、写回状态专项新增回归通过、非桌面CTest 11/11、设计校验59/59、Debian构建和正常安装均通过；直接运行完整Controller合成套件时65项通过、1项既存offscreen字体宽度断言失败（`panelReferenceExpansionAndRetryAfterTaskFailure`，与本轮状态机改动无关），不得将其写成整套Controller通过；安装版真实WPS已验证`PRIMARY_FRESH`→`capture.ready`→`selection.ready`→`writeback.capability available=true`。
- 安装版“AI结果→确认→写回→WPS可见替换”本轮仍未形成可信证据，原因是WPS自动化坐标/焦点和PRIMARY更新时间不稳定；详见[最小宿主验证报告](../research/wps-fcitx-minimal-host-writeback-validation-20261101.md)。不得把本轮写回入口标为完成。

## WPS Writer兼容写回最小宿主验证（2026-11-01，机制通过，生产写回未开放）

- 在当前 Xorg/DDE、WPS Writer DOCX 和已安装 Fcitx5 bridge 中，同一 D-Bus caller 完成 `Capture -> Check -> Commit`，WPS 实际替换选区；重复 token 被拒绝；跨应用焦点失效本轮未形成可采信证据；中文、emoji、换行和缩进可见保留。
- 合成 `fcitx-writeback` 1/1 与真实 Fcitx5 + Qt 宿主测试均通过；真实 WPS 证据见[验证报告](../research/wps-fcitx-minimal-host-writeback-validation-20261101.md)。
- 本轮直接调用 bridge，绕过正常 UI/Controller；系统安装 `0.1.14`，源码 `0.1.15` 未安装。WPS 选区变化拒绝、宿主 ACK、原生撤销完整恢复和文档 revision 仍未验证。
- 结论限定为“UOS 风格兼容提交机制可行”；后续源码切片已开放WPS专用兼容租约，但不得写成认证原子替换或独立插入已完成；默认确认和`COMMIT_SENT`非`Applied`语义保持。

## 原型浮动界面复刻完成（2026-10-31，0.1.14未发布）

已按用户批准的D23实现入口、浮动菜单和结果面板，配置窗口暂不改。生产入口为42px蓝紫渐变，菜单展开时入口保持可见并可再次点击收起；结果使用DTK可恢复窗口、420px基准、统一标题区、翻译双列参数、引用强调卡、固定底部操作和滚动正文。更多菜单使用右下/左下/右上/左上候选位置并在最后裁剪，避免屏幕边缘覆盖主菜单；结果面板在窄窗口纵向排列操作区，生成或写回期间禁用追问和任务切换，流式正文高度计算使用40ms节流。取词、模型、隐私、问答、Fcitx写回门禁未放宽。聚焦视觉/UI/英文及菜单控制器用例已通过；Debug全量为11/12，唯一失败是既有隔离活动选区时序用例，复跑仍失败；Debian构建及包内11/11测试通过。证据见[原型浮动界面验证记录](../research/prototype-floating-ui-validation-20261031.md)。配置窗口仍沿用旧表单，后续单独实施。

## 原型截图与复刻方案待评审（2026-10-30，运行版本仍0.1.13）

用户要求依据原HTML截图分析再复刻。已独立Firefox渲染15个原始状态及1个解除外层裁切辅助状态，采集8张生产Qt控件/设置夹具图，形成菜单、结果、设置三组对照与DOM测量。确认上一轮没有充分还原渐变入口、圆点/菜单共存、结果视觉和分类设置；原型自身翻译/润色卡被外层裁切、问AI及替换/插入是JS演示，不照搬缺陷或冒充能力。详见[20章待评审方案](20-prototype-visual-alignment-draft.md)及其中证据清单。

建议按Qt/DTK原生控件还原，保留普通可恢复窗口，先验证DTK头部融合、拖动/最小化/托盘恢复，再改结果界面；设置改导航分页需明确草稿/取消/应用/保存语义。方案尚待用户确认，生产源码、翻译和构建参数未改，本轮不重新打包安装，也不把截图比较记为完整主题/真实模型/写回验收。19章和既有取词/能力边界继续有效。

## 结果面板体验及就地技能操作（2026-10-30，0.1.13）

用户批准原型差距审查后的第一步，落实[19章](19-result-panel-experience.md)/D22/ADR-032/R38/T39：紧凑原生结果窗口、DTK圆角引用卡片和展开/收起、六技能切换、仅本选区翻译目标/润色语气、复制反馈、横向菜单关闭及中英文。技能/参数变化清除旧任务上下文并重用原文；继续追问保留当前任务问答，问AI需主动发送。生成/写回在途禁切换；现有敏感检查、兼容同意、实验禁模型/写回及Writer只读不变。小工作区由滚动容器容纳，英文问答输入不再被压成一行。

新增控制器两项、复制反馈、英文目录、技能宽度及英文问答可用性均先红后绿。最终完整Debug11/11（97.17秒），Controller54/54、UI15/15、英文4/4，设计55/55（38需求/39验收组）。中间一次隔离AT-SPI测试出现两个POLICY_BLOCKED不匹配，保留记录、未改无关取词。生产控件合成截图人工检查中文翻译/英文问答；不是逐像素原型、多屏、真实模型或Writer写回验收。最终完整deb退出0、包内10/10（3.31秒），正常认证安装0.1.13且GUI/Agent与包一致；隔离配置下安装版版本/诊断设置启动和脚本退出0。退出日志仍有既有Agent清理错误，脚本前两次portal清理失败后修正；详情及散列见[本轮记录](../research/result-panel-experience-validation.md)。未替用户退出旧后台，需重启AI划词才显示新UI。

剩余产品缺口不变：认证替换、独立插入、自动回退、持久历史、13.7增强重新生成、完整应用/性能/真实模型验收。PDF仍不作本次Writer门槛；本轮不修改既有取词链路。OpenSpec CLI检查为缺失，未擅自安装或创建仿制格式，本轮实施跟踪使用既有19章/R38/T39和workflow-state，不声称已生成OpenSpec。

## 正式Writer接入及安装版限定验收通过（2026-10-30，0.1.12）

用户已批准[18章](18-wps-writer-primary-integration.md)/D21/ADR-031/T38/R37：先最大化功能，暂不做Writer控件级隐私前置。正常启动精确匹配嵌入Writer时走PRIMARY优先，保留来源/新鲜度/取消/隐藏/锁屏/1200ms截止；只读快照允许主动AI及追问，继续使用原有持久风险同意和敏感内容模型策略，不建立写回租约。原实验flag统一禁模型/写回不变。此项覆盖下述历史“正式采用待批准”，不删除失败证据，也不把模块识别当正文/密码认证。

本轮Source身份测试84/84，Agent新增红测11项失败后最小实现59/59，扩展守卫67/67；Controller47/47。完整Debug首轮10/11既有AT-SPI时序失败，复跑11/11；独立审查无阻断但保留夹具覆盖限制。完整deb构建包内10/10，正常认证安装0.1.12并核对系统GUI/Agent散列。普通启动独立合成DOCX先3+3、再拖选20/20及双击20/20全部成功；每次有效高亮/自动Writer路线/Agent与GUI Ready，同入口8–9次采样跨2126–2413ms并实际打开菜单。真实菜单扩写→本地假模型完整结果→上下文追问→第二次可见结果通过；无真实Key/云请求或写回。设计校验54/54，37项需求、38组验收规格；这不是全部T38交错、正文隐私、所有DOCX布局/普通DOC、真实模型质量或Writer写回认证。完整证据及首轮脚本GI错误见[正式接入验证](../research/wps-writer-normal-start-validation.md)及[元数据](../research/wps-writer-normal-start-trials-20261030.json)。

## UOS PRIMARY最小实验：安装版合成DOCX最小验收通过（2026-10-30）

用户已批准[17章](17-uos-primary-experiment.md)/D20/ADR-030/T37。已实现GUI/Agent默认关闭CLI、PRIMARY优先只读分支、限定焦点变化例外、模型/连接测试/写回硬门禁及迟到Capabilities不重置实验会话。完整deb正常认证安装且GUI/agent与包一致，在真实WPS合成DOCX完成最小入口验收，无新UOS依赖。需求R36及独立合同同步；仍不是正式默认采用或完整宿主认证，下述E1/E1.1历史失败不改写。

- 默认关闭CLI `--uos-compat-experiment`，须退出旧实例重启，不持久化；PRIMARY兼容开启时才无AT-SPI前置、允许单纯活动窗口变化。原窗口绑定/父链/坐标/新revision/取消/隐藏/锁屏/释放后1200ms仍保留，Ready冻结后不因单纯焦点变化清除。
- 新PRIMARY与释放汇合立即安排一次读取，释放前不采正文；关闭PRIMARY兼容回严格取词，但整个实验进程始终禁止任何模型请求（含连接测试）、所有写回及Fcitx租约。退出后不带flag启动完整回退；默认严格合同未改。
- 显式代价：可能本地采集密码/受保护PRIMARY，普通键盘输入不保证使快照失效，释放后单次PRIMARY可能不是最终选区。无模型/写回不能消除本地采集风险，无UOS依赖或宿主桥，PDF不在本轮门槛。
- 私有Agent红测5项、Controller红测2项后完成实现；最终Agent48/48、Controller18/18、独立锁屏守卫7/7通过。覆盖实验/默认取消矩阵、事件顺序、只读冻结、独立租约/模型门禁。未将零captured信号当作未启动AT-SPI基线的证明，该分支由源码审查核对。独立审查无阻断项。
- 完整Debug三次均10/11，分别为AT-SPI取消超时、锁屏拒绝码不一致和未改动ActiveSelection目标首次读取未取得正文；不隐瞒或修改无关用例。先前已有前两类失败，第三类本轮另记。完整deb非桌面10/10、正常认证安装及散列一致。
- 真实WPS独立合成DOCX：先3+3、末端2.1秒检查20+20、同一入口多次采样20+20全部成功。最后40次每次8–9个采样跨越2.100–2.398秒、有效高亮、Agent/GUI Ready、点击打开菜单；不带flag对照拖选0/3、双击1/3，默认仍不稳定。全程无Key/Fcitx关闭、不点击模型技能、日志无模型请求/写回事件；不修改保存用户文档。

本轮执行 `python3 docs/design/validate_design.py`：**46/46 PASS**，含新增7项实验约束检查；需求矩阵36条、验收组37项。既有合同内容不变，仅新增独立实验对象和R36索引；设计校验不代表T37全部通过或真实WPS认证。证据见[长程记录第7节](../research/uos-wps-docx-long-run.md)。

## E1.1查询流水化最小实验（2026-10-30，验收未完成）

依据安装版来源复核14–83ms、最终SOURCE_HOST_CHANGED的证据，仅对X11SelectionSource中已知路径查询及当前层坐标/几何进行流水化；不改绑定、身份/XRes、隐私、活动宿主最后复核、1200ms、写回或快照。请求顺序两例已先红后绿，销毁路径后下一查询恢复通过；完整回归、性能对照及安装版3+3仍须逐项记录，不能宣称WPS已修复。详见[长程记录5节](../research/uos-wps-docx-long-run.md)。

定向来源20/20、Agent27/27、守卫7/7及最终完整Debug11/11（82.37秒）通过；前两次既有主动取词基线偶发失败保留。隔离AB/BA性能总体受益但1/6轮变慢，只为最小实验依据。独立审查无阻断；正在完整构建新deb，安装版稳定入口仍未认证。

后续完整deb构建及正常安装均退出0，包内10/10（3.21秒），系统两成员散列已核对。初筛偶发入口不能作成功；强化空基线后的3+3及不移鼠标的3+3均有效高亮、Ready/稳定入口全0，仍是活动宿主变化。成功复核中位数18→12ms只说明样本中较快，不解决功能。下一轮退回架构评审安全读取事务/可验证宿主桥，再决定E2，禁止盲目加延时、同PID放行或把提前缓存视为已证实；见记录5.3–6节。

## E1已安装实测但未达标，补来源阶段诊断（2026-10-30）

- 用户安装后已核对系统GUI/agent与E1包一致，旧授权阻塞解除。旧蓝色高亮判据不适用WPS灰选区，先修正；合成DOCX修正后3+3有效高亮及独立1+1均无Ready/稳定入口，不能声称修复。首批未认证高亮5+5出现过一个可点击入口但不能当连续成功。
- 按失败重新分析，仅新增默认关闭、固定码的来源复核原因/耗时与定时器排空诊断，不改捕获判断或快照。成功转换只需1–4ms，前置检查/AT-SPI窗口待分项实测，不使用同PID例外或负隐私缓存。详见[长程记录第4节](../research/uos-wps-docx-long-run.md)及[元数据](../research/wps-docx-e1-gray-trials-20261030.json)。
- 诊断测试先红后绿，代理27/27，复跑完整Debug 11/11（84.35秒）、完整deb包内10/10（4.31秒）、设计39/39通过；首跑既有主动取词偶发失败仍记录。新诊断包正常认证等待超过3分钟未完成，已取消请求；已安装E1原包仍有效，不能混淆为用户未安装。新包待正常安装，散列及安全诊断探针限制见记录4.3–4.4。
- 恢复后已正常认证安装新诊断包并核对两成员散列；安装阻塞解除。安装版3+3均有效高亮，但拖选Ready仅1次、双击0次、两秒入口/菜单全0。产品source.check最终报告SOURCE_HOST_CHANGED、复核总耗时14–83ms；成功取词也在活动宿主变化后撤销。下一片仅验证保持全部守卫的查询流水化，E2仍未实现，详见记录4.5。

## UOS机制长程验证：E1事件汇合（2026-10-29）

- 用户授权持续分析→最小实验→构建安装→真实DOCX验证→失败重新分析。源码对照及边界见[长程记录](../research/uos-wps-docx-long-run.md)，E1只让新PRIMARY revision唤醒释放后候选的现有安全读取链，不放宽身份/隐私、不延长截止、不新增快照保留。采用独立合成DOCX，未编辑保存用户文件。
- 直接编译产品Agent的确定性交错测试23/23、PRIMARY 20/20、代理守卫7/7通过；删除调度/破坏合并/策略拒绝改重试/移除新鲜度四个变异均被识别且已撤回。空闲后完整Debug CTest 11/11（74.11秒）、完整deb构建内10/10、设计39/39通过；并行编译时一次既有主动取词测试超时保留记录，未声称修复。
- 完整构建避免了`-nc`复用旧戳的问题，新包已生成但正常Polkit安装两次被拒绝；系统仍为旧二进制，**E1真实DOCX尚未验证、整体任务未完成、不进入E2**。等待正常管理员安装授权，再核对包成员散列并先做5+5初筛。D19/T36、结构化合同、散列及复现步骤见长程记录；不能把夹具或包构建通过当作WPS已修复。
- 安装等待期间补充严格模式/密码释放后迟到revision负例，代理定向7/7、完整Debug 11/11（75.63秒）、设计39/39通过。只改测试/文档，未修改产品源码或覆盖原deb；该包仍是E1实验候选，现场安装授权未解除。

## 当前验收范围收敛为WPS文字DOC/DOCX（2026-10-29）

- 用户反馈deepin上的UOS AI可在WPS DOCX划词、PDF不可用，并明确当前目标与其一致。当前修复/最小验证聚焦Xorg下WPS文字DOC/DOCX正文；PDF（含WPS PDF和Reader）、表格、演示不作为本轮验收或扩改前置条件。不修改原始PRD，不将PDF永久删除或标为已支持，其他应用既有能力与回归保留。
- UOS AI兼容性为用户现场反馈，不是本机复测或所有版本认证。上一轮WPS手势记录没有完成DOC/DOCX格式认证，不能直接改标签当作DOCX验收；后续需明确宿主版本及实际测试格式，不把原生WPS文档证据混用。
- 本轮仅同步范围，无生产代码修改、桌面操作、构建安装或新的成功证据。下一步仍为一次独立最小实验，保留来源/新鲜度/隐私守卫；先验证DOCX取词及稳定入口，再决定全面修改，不为PDF引入OCR/复制/宿主桥。

## WPS最小验证获批：只补时间线，不扩改生命周期（2026-10-29）

- 用户批准先最小验证再全面修改。本轮先做方案A的V1安全读取前置门槛，只补现有`--debug`下的单调时间、原始X时间及PRIMARY请求/回包日志；日志字段白名单保持，不记录正文、内容哈希、XID、路径或按键。
- 不增加新的probe子系统，不改变读取时机、来源/隐私校验、默认行为、快照保留或写回。完整快照设计及V2/V3不能因为诊断代码完成就标记交付。日志语义、安装验证和停止条件见[最小验证记录](../research/wps-minimal-feasibility-validation.md)。
- 已构建并正常认证安装deb，GUI/agent与包成员一致；完整Debug CTest11/11、包内10/10、设计38/38通过，历史隔离桌面不稳定并未因此认证为已修复。安装版连续拖选20次仅1次接纳、双击20次尝试0次接纳（仅10次高亮正信号），2秒入口均0；出现过非空PRIMARY但最终选区无效，不能省略最终校验。
- 本轮V1稳定性未通过，不进入快照/全面修改；仅当前读取链的观测增强，不是事件驱动实验已实现或方案A已被否定。单次接纳后约120ms出现活动宿主变化，其余失败按有/无细分原因分别记录，不一律归因于浮窗。逐次证据、未验证项及下一最小实验均见记录；PDF未重测。

## Linux WPS取词方案调查，暂停生产修改（2026-10-29）

- 用户最新要求先调查常规方案、GitHub项目和Linux WPS能力，确定方案后才开发。本轮仅文档/元数据/源码调查；产品仍为`43fb340`的0.1.11，不新增构建安装、真实手势或成功认证，不改生产代码、测试、配置与JSON合同。
- 固定提交审查selection-hook、Pot及其锁定Linux依赖、GoldenDict-ng、Crow、UOS AI，以及WPS RPC/JS接口。普通PRIMARY已在本机有正文正例；非激活浮窗、缓存展示、已打开实例附着、加载项部署分别核对，不混用Windows/在线WebOffice/新建RPC实例的证据。
- 推荐候选为事件驱动PRIMARY获取及已验证只读快照/实时目标生命周期分离；如在焦点变化前无法完成安全读取则仍拒绝，不能靠同PID白名单或延长超时。宿主JS桥作为增强需先证明当前版本可加载且有文档绑定，RPC不作为默认已有实例方案。详见[方案及准入](../research/wps-linux-selection-plan-review.md)和[GitHub证据](../research/wps-linux-github-evidence.md)。
- 状态为等待用户评审；批准后先做时间线/生命周期实验与失败回归，证实可行再改生产实现。此前WPS/PDF真实入口及最终隔离桌面回归未通过的结论不变，不能以文档完成掩盖质量阻塞。

## 0.1.11 PRIMARY跨通道顺序修正与deb验证（2026-10-29）

- 用户要求后续编译、系统安装deb并自行实测。发现XFixes可先于排队的XRecord按下派发，旧基线将本次新revision覆盖为旧值；新增原始X11时间、新revision和前次arm水位守卫，保留重复/未知时间/错PID/取消重放拒绝。PRIMARY聚焦19/19、设计38/38通过；较早完整Debug CTest11/11通过，但收尾两次完整回归均10/11，分别在隔离桌面生命周期断言与AT-SPI准备失败，不能以较早全绿覆盖。独立PRIMARY复测仍19 passed，完整桌面不稳定根因待定位，细节见本轮记录第3节。
- 已运行`dpkg-buildpackage -b -us -uc -j8`，包内CTest10/10通过并生成`ai-selection_0.1.11_amd64.deb`；使用系统Fcitx开发依赖，不沿用临时SDK作为系统打包证据。包构建通过不等于安装成功或WPS验收成功。
- 已通过正常Polkit认证实际安装，dpkg状态`0.1.11 install ok installed`；GUI/agent包成员与`/usr/bin/`文件SHA-256相同。安装版WPS拖选一次新鲜读取后被浮窗激活撤销，双击及再次拖选也未通过稳定入口；Reader实测蓝色像素0→4860但无新PRIMARY，最终超时。具体场景及不含正文的证据见下文链接第4节；不能再以“尚未安装”代替真实未通过项。
- 真实XRecord/XFixes观察确认WPS可在释放后约100ms发布新PRIMARY并激活无可验证文档关联的浮窗；顺序缺陷修复不消除独立的焦点失效阻断。本次开发目录未通过稳定入口；不靠更换模型、无条件放行同PID浮窗或延长截止绕过。详细证据及安装验收状态见[时序与安装记录](../research/wps-primary-event-ordering.md)，设计D18/16章第6节、验证T35同步。

## 0.1.11 X11嵌入正文来源修复（2026-10-29）

- 用户批准下一步后，新增`X11SelectionSource`，按原手势坐标、真实X11父链、XRes PID及进程启动时间绑定受管理宿主与嵌入正文；`source_window`用于宿主，新增`capture_window`用于正文。不同于扩大兄弟进程规则；同PID更深原生控件不替换正文根。
- 释放/读取/回包复核可见父链及原正文实际命中；伪造/缺失身份、越界、归属回跳、同PID另一正文覆盖、取消映射/重父化/销毁、隐藏/锁屏/取消/超时及第三窗口激活均拒绝。订阅随绑定建立并在失效/销毁前清理。嵌入来源不给Fcitx租约，既有租约先取消，隐私未核实与首次风险同意保持。
- 聚焦来源测试15/15、真实代理守卫7/7通过，包含嵌入PRIMARY正例与零Fcitx Capture/Commit。完整环境曾暴露同PID原生后代覆盖来源根的回归，已修复并以显式PID夹具固化；不得只引用早期聚焦通过而忽略完整回归。
- 真实WPS多次已绑定正文；清选点击阶段曾短暂进入`selection.ready`，但被测拖选/双击仍受新revision缺失或活动宿主切换影响，最终未验证40×40可见入口，**不能标记WPS取词已恢复**。无文档关联的浮窗仍拒绝，Reader接口缺口未解决，本片未重测Reader。现场使用无Key临时配置，无模型/文档修改，未安装产品包，未重启输入法或用户应用。
- 完整设计见[D18/16章](16-x11-embedded-source-binding.md)，决策ADR-029、验证T34、需求R04/R13/R25/R34及结构化合同同步；真实证据见[现场记录第6节](../research/live-pdf-wps-primary-comparison.md)。下一步是可验证的文档/选区浮窗关联与时序，而不是更换模型或放宽同源/新鲜度守卫。
- 最终本轮`cmake --build build -j8`通过，完整CTest **11/11通过**（含隔离桌面，77.41秒）；设计 **37/37通过**，`git diff --check`通过。静态独立审查未发现剩余阻断，实测结果仍以本节区分的夹具/真实宿主为准。没有执行Debian全包构建，不把现有SDK前缀构建当成原命令打包已通过。

## 0.1.11 已打开PDF/WPS现场对照（2026-10-29）

- 用户授权后，在已有窗口同次手势运行Qt PRIMARY与产品XCB对照、真实agent私有IPC观察，无模型请求/模拟复制/写回/文档修改。WPS正文发布新鲜PRIMARY，Qt/XCB均非空且内存比较相等；产品却返回`PRIMARY_IDENTITY_MISMATCH`并`TargetInvalidated`，没有`SelectionReady`。
- 已定位WPS外壳活动窗口属于wpsoffice，实际嵌入正文和PRIMARY属于另一个wps进程；另有选区浮窗改变活动窗口。现有活动窗口单身份与严格同窗守卫分别阻断。不能只扩大PID祖先规则、取消失效或把相同leader当成原文档。
- 已打开Reader中确认蓝色拖选高亮，但PRIMARY仍为旧WPS owner，无新revision，严格来源探针未读取旧正文；本轮不声称Qt返回空或所有PDF均不支持。正文AT-SPI缺口与前次记录一致。
- 证据与待评审修复方案见[现场对照](../research/live-pdf-wps-primary-comparison.md)，协调状态见项目根`workflow-state.yaml`。运行代码/版本号/安全合同不变；WPS为已定位待修复，Reader仍未解决，均未通过产品可见入口验收。先评审宿主/正文双身份与临时浮窗关联，再补隔离回归和实现；该读取路径不自动授予Fcitx写回能力。

## 0.1.11 UOS AI的PDF/WPS专项审查（2026-10-29）

- 固定参考提交`7d3d6af0`的Xorg自动入口仍为XRecord+Qt PRIMARY+100ms事件汇合，未见Reader/WPS通用高亮正文接口；WPS图片哨兵、输入法地址兼容和应用图标表均不等于正文取词认证。
- 源码确有接受imagePath的DOcr子进程入口及DocParser PDF/Office整文解析，二者是独立输入能力，不是普通选区失败时的自动后备。可借鉴事件汇合、指针来源和有界目标协商，但不能为无PRIMARY/无Text的Reader制造正文；WPS仍须同次手势对照验证。
- 本轮只补充[带源码位置的专项审查](../research/uos-ai-pdf-wps-capture-audit.md)，不修改运行代码或隐私合同，不启动参考应用，不新增宿主验收；旧研究及上一轮动态证据保留各自基线。

## 0.1.11 安装后PDF/WPS故障复核（2026-10-28）

- 用户确认重启后TXT恢复；现场debug存在成功快照，也有无新PRIMARY/无安全AT-SPI选区最终超时，不能判为模型或全局代理故障。
- Deepin Reader 6.5.56在隔离合成文字层PDF中已确认真实拖选高亮，但PRIMARY无owner，正文AT-SPI为Form无Text；对应版本源码与之相符。在禁止模拟复制/OCR的当前约束下，不能靠延长重试或换模型修复这个宿主接口缺口。
- WPS在隔离PID/IPC/显示/配置中启动后受首次许可弹窗阻挡，未自动同意，未进入正文；不声称其根因与PDF相同。本轮不改运行代码、不把调查记录称为修复；证据、宿主适配及待批准复制后备见[专项复核](../research/pdf-wps-capture-followup.md)。

## 当前迭代：0.1.11 连续兼容取词

- 用户要求接近UOS AI连续使用体验；D17/ADR-028/T33/[15章](15-continuous-compatibility-capture.md)覆盖旧D14逐选区风险确认。首次发送任何模型前默认No，明确同意后保存`capture/primaryCompatibilityAcknowledged`，新选区、关闭结果和应用重启不重复弹窗。旧版内存同意不迁移为长期许可。
- 设置可显式勾选同意/取消并保存；关闭兼容取词自动清除同意，再开启不会恢复。首次请求接受后同步已有设置界面，避免旧UI覆盖同意。配置sync失败、拒绝或确认期间面板/选区/session失效不请求、不授予同意。
- 兼容结果紧邻原文引用显示双语非阻塞风险说明，不随生成/完成/失败状态被覆盖；AT-SPI路径不显示。不是控件隐私已核实；密码/受保护拒绝、同来源新鲜PRIMARY、隐藏/锁屏、敏感/云上传策略及Fcitx写回默认No/一次性守卫不变。
- 本轮不修改取词底层，不新增WPS/浏览器认证或真实模型评测；构建仍使用上一轮临时解包Fcitx SDK，未安装依赖/产品包、未重启用户输入法或后台应用。

### 本轮验证（2026-10-28）

- Debug `cmake --build build -j8`通过。`--controller-only`私有显示/总线定向回归：控制器 **16/16 PASS**、中英文界面 **4/4 PASS**，包含首次拒绝/接受、重选、重建控制器、设置撤回、确认期间失效、配置不可写时不请求及敏感/云上传阻断；测试中的确认必须点击真实Yes按钮，不能仅调用dialog.done来冒充同意。
- 非桌面 **10/10 PASS**；完整`ctest --test-dir build --output-on-failure`本轮两次 **11/11 PASS**，最终60.68s，含追加的配置不可写负例、隔离实际Fcitx输入模块及三轮选区/锁屏生命周期。上一轮取词不稳定的根因并未因此定位或修复，不据本轮通过宣布所有宿主兼容。
- CMake安装暂存仅GUI、agent、multiarch Fcitx插件及版本0.1.11的addon配置，无测试程序/用户配置安装。私有测试使用合成内容和合成HTTP响应；没有操作真实文档或调用用户模型。
- 设计36/36、翻译181项/0未完成、desktop文件、Python语法及changelog解析通过；完整Debian包构建未执行，仍需正常安装开发依赖。

## 历史迭代：0.1.10 Fcitx5兼容写回

- 用户最新批准参考AI随航的输入法提交机制；D16/ADR-027/[14章](14-fcitx-compatible-writeback.md)覆盖旧绝对不接入输入法的约束。取词仍独立于输入法；独立实现并随包交付Fcitx5 addon，不依赖`/uosai`，不复制UOS源码。
- `FcitxBridge`绑定原IC UUID、调用者、5分钟一次性token与可用选区；`FcitxWriter`固定服务owner且异步限时；agent重验来源PID/窗口/启动时间、锁屏/隐藏，并受控恢复原窗口，不从第三应用抢焦点。敏感/终端及已知只读拒绝，关闭/重选等撤销权限，不模拟按键或粘贴。
- 完整、未截断结果才开放单独“写回 / 替换（Fcitx兼容）”，默认No确认；可在设置关闭。COMMIT_SENT明确只表示输入法调用，不是宿主编辑ACK；超时/中断不自动重试。无surroundingText时选区不可核实，宿主可能替换或插入，不能冒充原子替换，独立插入仍未实现。
- 新增真实桥类+合成IC的私有总线测试，以及实际Fcitx5加载addon→Qt输入框的隔离提交、焦点往返、撤销/密码/剪贴板测试；控制器另测确认/取消/失效及一次IPC。代表WPS/浏览器的完整取词→模型→写回尚未验收，不能沿用0.1.9默认Firefox取词通过来宣称写回兼容。
- 新的带待发送数据的IPC关闭用例暴露`Channel`成员析构时socket信号可能回调已销毁buffer，已增加显式断开/关闭及50轮回归；不是通过绕过回写守卫规避崩溃。
- 当前系统只有Fcitx5运行库、无开发包且无免密sudo；开发使用临时目录解包的Debian 5.1.12-2 SDK链接系统同版本库，未安装依赖、未重启用户输入法/应用。正常Debian构建须先安装`libfcitx5core-dev`，不能把临时SDK构建称为原命令包构建通过。

### 本轮实际验证（2026-10-27）

| 项目 | 执行结果与边界 |
| --- | --- |
| Debug构建 | 临时SDK前缀下`cmake --build build -j8`通过；Qt6.8.2、系统Fcitx5.1.12；没有修改系统SDK或安装新包 |
| 非桌面回归 | `ctest --test-dir build -E isolated-desktop --output-on-failure` **10/10 PASS**；含桥接一次性/调用者/焦点/选区/敏感与终端/取消/失联、UI双语及IPC析构回归 |
| 定向实际输入模块 | `python3 tests/integration/run_desktop_checks.py --build build --fcitx-only`通过；私有总线/显示中运行真实Fcitx5并加载本次addon，Qt输入框完成原文替换、焦点往返、一次提交、Undo、密码拒绝与CLIPBOARD不变；控制器默认No/取消/失效/单次IPC通过 |
| 完整桌面回归 | **未通过**。多轮执行出现AT-SPI基线准备/新鲜度或SelectionReady不稳定失败；最后一次AT-SPI、UI、实际Fcitx模块及前两轮锁屏生命周期通过，第三轮`desktop_guard_tests.cpp`兼容取词预期被`POLICY_BLOCKED`拒绝。根因尚未定位，不能断言仅为环境问题，也不能宣称完整11/11通过；未放宽隐私或新鲜度守卫 |
| CMake安装暂存 | `/usr/bin/ai-selection`、`/usr/bin/ai-selection-agent`、`/usr/lib/x86_64-linux-gnu/fcitx5/libai-selection-fcitx.so`与addon配置四项正确；插件链接系统Fcitx库、无临时SDK RPATH，无测试程序安装；不等于Debian完整打包/安装验收 |
| 静态一致性 | 设计 **36/36 PASS**，翻译175项/0未完成，两个desktop文件、Python语法、changelog解析与`git diff --check`通过 |

尚未执行用户WPS/浏览器可编辑文档的完整取词→模型→确认→agent恢复焦点→写回验收；分层测试不能代替该验收，尤其不能用Qt合成宿主结果外推WPS/Chromium。旧0.1.9取词通过记录仍是历史证据。

## 历史设计补充：2026-10-27，0.1.9（仅研究）

- 完成本地`uos-ai@7d3d6af0cc1b2ca0bd656df8762ac173db8e96cd`的[取词源码审查](../research/uos-ai-selection-audit.md)与[写回/替换审查](../research/uos-ai-writeback-audit.md)。原仓库未修改，未编译/运行UOS AI、未操作真实桌面或输入法，未新增宿主实测。
- [13章增强方案](13-uos-ai-technical-enhancement.md)/D15/ADR-026/T31补充按候选的信号汇合、来源证据、有界PRIMARY目标协商、对象分类及宿主条件事务桥验证。上述新增模块/用例**尚未实现/执行**，运行仍为下述0.1.9，不因研究提高兼容等级。
- UOS实际写回依赖Fcitx当前输入上下文；独立替换/插入入口为空，另有未见外部调用的AT-SPI分步写实现。不可直接用于本项目非输入法的安全回写；`ADAPTER_NOT_CERTIFIED`和首版替换/插入发布阻塞保持。
- 下一步先补无正文诊断、WPS初始化后取词证据，并尽早验证指定编辑器/办公软件的宿主事务可行性；不要先假定通用EditableText可认证。默认Firefox的既有通过与WPS/PDF未完成仍以下述历史实证及12章为准。
- 本轮验证：设计一致性 **35/35 PASS**（含31组验收计划的引用校验，不代表31组运行测试通过）、校验脚本语法及`git diff --check`通过，changelog可解析且版本仍为0.1.9；未重新运行CTest或构建包，未改变运行代码。

## 历史迭代：0.1.9 Crow启发的独立PRIMARY兼容

- 已修复默认Firefox的共同AT-SPI资格门禁：保持AT-SPI优先，接口缺失白名单允许独立读取本次同源新鲜PRIMARY；不复制Crow源码、不模拟Ctrl+C、不读CLIPBOARD。`Agent::requestPrimary`统一返回守卫；`contracts.*`共享白名单，明确密码/未知/失效拒绝不降级。
- 兼容快照`capture_method=primary-compat/privacy_verified=false`，仍只读。新增默认启用、可关闭的`capture/primaryCompatibility`；兼容引用发送本地或云端模型前须默认No确认，仅本次选区有效，失效/取消不请求。不能把文本`Normal`误当控件隐私验证；严格隐私部署应关闭兼容取词。详见D14/ADR-025/T30。
- Debug完整CTest **10/10 PASS**；默认Firefox、强制无障碍Firefox、Deepin Editor、Deepin Terminal均在私有显示与合成材料完成双击/拖选→真实产品入口及Esc关闭。Qt密码控件即使发布新PRIMARY仍明确拒绝；兼容确认取消、重选、弹窗失效及严格模式均回归通过。当前记录与打包结果统一维护在[12章](12-crow-primary-compatibility.md)。
- **仍未完成**：WPS临时HOME被首次许可/隐私弹窗阻塞，未同意协议、未进入文档取词；Deepin Reader合成PDF未获得有效新鲜选区。没有验证用户实际WPS环境或Chromium，不宣称所有应用兼容。认证回写、自动端云回退、历史、真实模型质量及既有发行门禁不变。
- 接手先读12章与D14，再看`agent.* / primaryselection.* / controller.* / featurepreferences.*`及T30对应测试；09/10/11章中的默认Firefox失败均是历史版本，不覆盖本轮默认启动通过证据。
- 原命令Debian构建退出0、包内非桌面 **9/9 PASS**、设计 **34/34 PASS**；主包仅两个产品程序，包内GUI/agent解包后的默认Firefox完整入口另测通过。英文164条无unfinished；未自动安装或调用真实模型，既有源码归档/许可证风险保留。

## 历史迭代：0.1.8 PRD第8/9/10章核对与补齐

- 后续Crow源码研究新增诊断证据：默认Firefox的相同测试选区可被Crow原始类和本项目现有原生PRIMARY读取器读到，但安全取词仍因AT-SPI资格不足拒绝。证明存在共享前置门禁问题，**尚未修改生产策略或修复默认浏览器/WPS**；实证、风险和待决策方案见[Crow取词分析](../research/crow-translate-selection-analysis.md)。

- 按最新要求纳入8.11菜单/模板配置，覆盖旧的本次仅6.1限制；新增恰好4项默认菜单排序、更多技能显隐、6技能模板编辑/恢复、翻译目标、润色语气与明确保存反馈。原设备隐藏继续按已确认的应用级隐藏实施。
- `FeaturePreferences`持久化并校验；`FeatureSettings`管理配置；`Conversation`保存每轮实际指令，重生成不篡改旧模板。云上传开关、可选逐次确认、严格疑似密钥阻断及运行期无正文日志均在模型请求前生效；默认不逐次确认。
- 圆形入口新增160ms淡入缩放；观察Esc关闭当前浮层但不抓键、不留存普通键元数据；>20000字给固定错误及提示。新增偏好/界面/控制器/取词/按键回归，当前完整证据见[章节核对](11-prd-chapters-8-10-audit.md)。
- **第8/9/10章尚未全部完成**：认证替换/插入仍阻塞，默认浏览器/WPS/PDF取词、真实模型质量、多屏DPI/屏幕阅读器仍有缺口。不得用隐藏写按钮或强制无障碍测试代替需求完成。
- 最终Debug完整CTest **10/10 PASS**（53.21秒），设计 **33/33 PASS**，英文资源159条无unfinished；隔离真实编辑器/强制无障碍Firefox/终端的双击和拖选入口及全局Esc关闭通过，Firefox密码框拒绝。默认Firefox单独复测仍`A11Y_TARGET_UNAVAILABLE`。原命令Debian构建退出0、默认非桌面 **9/9 PASS**，主包仅两个产品程序；完整命令与未覆盖范围见11章。

## 历史迭代：0.1.7 Xorg 缺事件主动取词

- 当前研发仅Xorg/X11。鼠标仍默认XRecord/DDE后备，新增AT-SPI按下时安全对象/范围元数据基线；没有新事件或新PRIMARY时，只在同candidate/原始按下时间、同安全对象范围变化后读取选区，不读基线正文、不模拟复制。
- `accessibility.*`负责Baseline/Changed模式、清理和固定诊断；`agent.cpp`接入按下/取消/完成；PRIMARY日志细分revision/时间戳/身份原因，安全目标不存在与AT-SPI应用不可关联分开。原1200ms截止、隐私/来源/锁屏/主进程门禁保留。
- 最终Debug完整CTest **9/9 PASS**（46.20秒）、设计 **32/32 PASS**；新增无事件/无PRIMARY资格的7个合成主动查询场景，不将其称为真实宿主兼容。Deepin Editor、显式强制无障碍Firefox、Deepin Terminal的双击/拖选可见入口复测通过，Firefox密码框拒绝。默认Firefox临时profile实测`A11Y_TARGET_UNAVAILABLE`；强制基线与默认启动必须分开记录。WPS/PDF仍未解决，Chromium未认证。
- 完整机制、执行命令和最终证据维护在[10章](10-xorg-active-selection.md)，历史XRecord依据见09章。不能删除隐私守卫换覆盖率；异步基线缺失、同范围重选/跨控件仍可能拒绝。真实浏览器默认失败不能标为已修复。
- 用户原命令`dpkg-buildpackage -us -uc -j8`退出0，包内CTest **8/8 PASS**、设计 **32/32 PASS**；产物`../ai-selection_0.1.7_amd64.deb`，主包仅两个产品程序。未安装/停止用户旧实例、未请求真实模型；源码归档/许可证风险与其他发布门禁仍保留。

## 历史迭代：0.1.6 原生 XRecord 划词入口

- 本节为当前实现基线；后续0.1.5及更早记录为历史。新增 `src/selection-agent/x11gesture.*`：参考 selection-hook 的 X11 路线，用 Qt QThread + XRecord 监听鼠标 press/release，默认 `x11`，不可用回退 `dde`，支持启动参数显式选源；无 Electron/Node、键盘内容采集或模拟复制。
- Agent 复用原候选/锁屏/来源/隐藏/异步读取状态机。PRIMARY同时检查新revision与服务器按下时间戳，CurrentTime/旧owner拒绝；范围变化允许在原1200ms截止内重试，defunct仍拒绝。日志只含后端和固定原因码，没有选区、标题、路径或Key。
- 已执行 Debug 构建和9/9 CTest。XRecord测试覆盖坐标/时间、多轮生命周期、立即停止、批量按钮、无显示；私有关闭RECORD的Xephyr验证自动DDE回退。PRIMARY覆盖重复revision/旧时间戳/CurrentTime/回绕。设计校验31/31；Debian用户原命令结果在09章记录。
- 私有Xephyr/DBus中真实 Deepin Editor 和 Firefox：实际选区读取、双击/拖选经XRecord→代理→控制器→40×40可见入口通过；Firefox密码框无入口。锁屏服务是替身，不将其升级为真实DDE安全或全浏览器认证。
- WPS临时HOME启动被首次许可/隐私弹窗阻塞：未进入文档、未测选区，不自动同意，不修改用户配置。多屏DPI未认证；终端已通过双击/拖选完整入口（受限PRIMARY）；Deepin Reader合成PDF实测 `SAFE_TARGET_UNAVAILABLE`，保留待修复。总体“所有应用有入口”目标尚未完成。
- 接手先读09章，再看 `x11gesture.*`、`agent.*`、`primaryselection.*`、`tests/integration/real_host_checks.py`；不得用鼠标事件伪造入口或删除隐私守卫。设计调整覆盖旧DDE默认描述，不更改原始PRD。替换/插入、历史、自动端云回退等原发布门禁仍未完成。

## 历史迭代：0.1.5 浏览器异步选区入口

- 本轮现场安装已是0.1.4，不是上轮旧0.2.4错包。Firefox的完整产品链路已复现：首次60ms去抖读取时没有新鲜事件，旧代理立即销毁候选，而选区通知约445ms后才到达。上轮Firefox仅有局部探针通过，不能说明产品入口可用；证据及命令见[浏览器验证](08-browser-selection-verification.md)。
- 取词代理保留原候选/按下时间/PRIMARY基线，以80ms间隔等待暂未就绪的三类错误，固定释放后1200ms截止；每次复核来源、代次和隐私，取消/锁屏/目标变化停止等待，迟到结果不得恢复入口。其他错误不重试，无模拟复制、全文扫描、插件或模型调用。默认日志仍关闭，仅新增事件到达、布尔新鲜度、年龄与固定等待原因码。
- 测试补上实际Firefox双击/拖选→产品代理→控制器→40×40可见入口及密码框拒绝；合成夹具覆盖400ms迟到成功、等待中取消、1800ms事件越过截止不得恢复。探针用继承管道同步手势完成，不再只靠启动600ms计时。`--hosts-only`仅用于指定宿主复现，不算完整测试集；DDE鼠标/锁屏仍为私有替身，未操作用户浏览器或重启已有助手。
- Debug完整CTest **9/9 PASS**（59.91秒），设计 **30/30 PASS**，Python语法及`git diff --check`通过；隔离真实编辑器/Firefox双击、拖选可见入口与Firefox密码框拒绝通过，监听/迟到/取消/超时/锁屏生命周期连续3轮通过。`dpkg-buildpackage -us -uc -j8`退出0，构建内CTest **8/8 PASS**，生成`../ai-selection_0.1.5_amd64.deb`和dbgsym/native源码包。主deb仅两个产品程序，无测试探针/凭据/VCS；未安装或退出用户旧实例、未调用模型。终端0.1.4的安全目标失败仍未解决，不据此宣称五类宿主兼容、300ms入口P95、模型质量或完整PRD 6.1已验收。native源码包既有VCS归档问题仍未修复、不得分发，见打包文档。

## 历史迭代：0.1.4 无浮窗故障定位与修复

- 现场仍安装历史0.2.4，磁盘二进制散列与10:59旧包一致，不是16:41生成的0.1.3。不能仅凭“编译/安装过”或数值更高确认当前运行最新代码；详细证据、复现和安装步骤见[划词故障验证记录](07-selection-capture-verification.md)。本次未自动安装或退出用户实例。
- 真实旧DDE代理把重复注册错误作为普通字符串返回，原代码错误当作区域ID并报告就绪，事件ID永久不匹配。现在优先直连原生`org.deepin.dde.XEventMonitor1`、校验32位ID；原生仅缺失时才选旧服务，不以任意非空字符串冒充成功。非法ID有固定错误码和重试，日志记录固定原生/旧后端代码。
- Deepin Editor点命中已复现并修复：空容器继续按包含点的几何查找，非文本viewport允许回到安全Text祖先；密码/未知/失效与调用错误/预算耗尽向上传播阻断，不能借此绕过隐私或终端守卫。
- 新回归：原生/旧服务共存时优先原生、旧服务正常/空/伪成功错误返回；合成viewport/密码点命中；实际Deepin Editor临时文档选区读到预期文本后，双击和拖选分别经产品代理→控制器→40×40可见AI入口，Debug与Release均通过。Firefox局部实际取词通过；Deepin Terminal初次曾通过，2026-10-26最终复测`SAFE_TARGET_UNAVAILABLE`，不记本轮PASS，完整`--real-hosts`仍失败，未放宽守卫。所有宿主操作仍在私有显示、私有总线及合成材料，DDE鼠标/锁屏为替身。
- 真实DDE原生接口已实测诊断客户端PID归属和成功注销。产品代理初次锁屏检查正确阻断且无残留；2026-10-26解锁态检查真实代理注册归属本进程PID、退出成功注销。未更改锁屏或无障碍设置，代理只连接空私有显示，不在真实桌面生成输入/取词。
- 验证：Debug最终完整CTest **9/9 PASS**（44.81秒），设计 **29/29 PASS**，Python语法检查及`git diff --check`通过。八路编译同时运行时曾出现隔离AT-SPI夹具`SELECT_UNAVAILABLE`，单独复测通过，测试就绪同步仍有加固空间。编辑器双击/拖选可见入口和Firefox AT-SPI通过，终端复测失败单独保留；新增`--host`可限定目标回归，不掩盖默认全宿主失败。`dpkg-buildpackage -us -uc -j8`退出0，构建内CTest **8/8 PASS**，生成`../ai-selection_0.1.4_amd64.deb`及dbgsym/native源码包；主包只含两个产品程序，无探针、凭据或VCS。不是五类真实宿主、回写或完整PRD 6.1验收。源码包既有VCS归档问题仍见`docs/packaging.md`，不得分发native源码归档。

## 历史迭代：0.1.3 五项可用性修复

- DPI：`src/ui/applicationinit.*` 在 DApplication 前应用 rounding policy 并清理已消费环境变量，避免 DTK 构造后重复设置；隔离启动回归检查原警告不再出现，不屏蔽日志。
- 窗口：原生可任务切换结果窗；内部窗口XID/WM父框排除外部点击，手柄抓取鼠标；外部点击、失败选区和源窗口失效保留当前只读结果。托盘/设置“恢复当前结果”找回最小化、被遮挡或屏外窗口。显式关闭、新选区确认、锁屏、禁用/隐藏/策略变更、代理故障清空，不恢复旧写入权限。
- 双语：全部产品GUI文案使用翻译，内嵌英文QM，设置支持跟随系统/简体中文/English，重启生效。内部技能ID、用户与模型正文保持原样，结构化会话标题单独本地化。
- 隐藏列表：`src/app/appidentity.*` 读取XDG desktop名称，显示名称与可执行路径；未知应用回退文件名；恢复始终按UserRole中的路径而非名称。
- 取词：`src/domain/processidentity.*` 识别前台子进程；`src/selection-agent/primaryselection.*` 使用XFixes/XRes验证本次新PRIMARY owner和来源，安全AT-SPI表面确认后才请求UTF8_STRING；1秒/160KiB，拒绝INCR/无效UTF-8/owner变更/陈旧与取消响应。不读取CLIPBOARD、不模拟复制粘贴。
- Deepin Terminal 的文本角色为 TEXT，几何0×0、状态不可用于点命中。受限兼容仅安装的规范可执行路径；在对应顶层窗口中找唯一文本表面，安全祖先链、128节点预算、1秒截止与新PRIMARY同源守卫仍生效；没有将一般容器/未知对象放行，也没有读取全文或启用回写。设计变更见D02/D03/D09与ADR-018/019。
- 验证入口：默认8组CTest，额外隔离桌面组包含PRIMARY协议、窗口恢复、双语及锁屏回归。`--real-hosts`仅在私有Xephyr/DBus中启动Firefox临时profile/本地网页和Deepin Terminal合成输出，已分别取得AT-SPI和PRIMARY的实际选中文字；不是五类应用全部认证，也没有触碰用户已有窗口/选区或调用真实模型。
- 验证：Debug完整CTest **9/9 PASS**（45.28秒），可选真实宿主读取通过：Firefox为AT-SPI、Deepin Terminal为PRIMARY；两轮桌面回归各重复3次取词/取消/源销毁/锁屏生命周期，全部通过。英文源码/目录 **125/125**匹配，无未完成或多余译文；设计 **28/28 PASS**，`git diff --check`通过。`dpkg-buildpackage -us -uc -j8`已通过，构建内CTest **8/8 PASS**，生成0.1.3主包、dbgsym及native源码包；最新补充文档/夹具随最终重建归档。
- 验证过程曾出现AT-SPI注册尚未完成的`SELECT_UNAVAILABLE`，测试探针仅在此错误下有界等待2秒；也曾单次未收到夹具销毁后的锁屏消息，增加失败进程/诊断输出并各重复3轮，目前未复现。不把重复通过当成真实DDE锁屏已验收；仍保留此门禁。另有既有DTK palette提示/CMake未使用变量告警，未将其屏蔽。
- 6.1替换/插入、自动端云回退、加密历史、其他真实宿主、多屏混合DPI和模型质量门禁仍未完成；历史章节中的“无PRIMARY”“结果失焦即关闭”和旧DPI警告描述已由本节取代。
- 源码归档额外发现既存VCS排除规则缺口：native tar包含`.git`，主deb不含；本次不修改无关打包规则，源码包禁止分发并列为后续单独修复项，详情见`docs/packaging.md`。不要把构建退出0误写成源码包分发安全已通过。

## 历史迭代：0.1.2 对齐 PRD 6.1

- 版本按用户确认统一为当前 `0.1.2`、上一提交对应 `0.1.1`。此前开发编号 `0.2.4`/`0.2.3` 分别对应这两次迭代；下方 `0.2.3` 及更早历史验证记录保留当时编号和产物路径，不改写既有 Git 提交或历史证据。
- 需求逐项映射见验收文档 V08、详细设计 D12；本次不新增 6.2 的自定义技能/排序、OCR、PDF 深度适配等。历史、自动端云回退等此前明确需求仍未完成；不能用范围调整消除已有承诺。
- 新增 `src/ui/selectionmenu.*`：横向四项解释/翻译/总结/扩写；更多分组含润色、问 AI、对此应用隐藏及更多设置；首位拖拽手柄提示“拖拽移动划词窗口”，拖动约束在当前屏幕/可容纳的来源窗口交集，新选区不复用位置。
- 新增 `src/ui/resultpanel.*`：只读选区引用、生成状态/正文、完整成功后精确保真复制、重生成/重试、停止、继续问答、显式输入发送及固定建议问题。模型失败时隐藏复制按钮；未认证宿主不出现替换/插入。
- 新增 `src/ai/conversation.*`：仅保留当前会话成功轮次；最多20轮、单问题2000字符、序列化请求64KiB。重生成复用最近任务及历史前缀、替换该轮结果，不重复追加；失败/取消不入历史。新选区/关闭/设置变更清空；外发前扫描本次全部上下文。
- 控制器将界面、会话和两种 Provider 接通；问 AI 首次等待输入，不发送空问题；追问包含本次成功问答且标题更新；隐私/配置失败与模型不可用分别提示。端云仍手动切换、默认云端，不调用模型工具、不读全文。
- **6.1 尚未全部完成**：替换/插入缺认证宿主条件事务接口，仍为本期发布阻塞（T15/T16/T25），不是延期到 6.2。`agent` 仅返回 `write_capability=unsupported`；没有以模拟复制粘贴或两步 AT-SPI 操作冒充安全回写。
- 真实五类宿主、混合 DPI/多屏热插拔、非激活源窗口的全局 Esc、屏幕阅读器和模型回答质量尚未验收；本次合成测试不能升级这些兼容承诺。当前纯文本显示，没有实现通用 Markdown 投影。
- 新测试为 `conversation-tests`、`scope-ui-tests` 及隔离桌面脚本运行的 `scope-controller-tests`。验证：Debug 完整 CTest **8/8 PASS**（含隔离 X11/DBus 桌面回归），设计合同 **26/26 PASS**，`git diff --check` 通过。原命令 `dpkg-buildpackage -us -uc -j8` 退出0，包内 CTest **7/7 PASS**，生成 `../ai-selection_0.1.2_amd64.deb`、dbgsym 和 native 源码包。主包仅含两个产品程序及既有启动/文档/手册资源；源码归档包含新增模块和测试，没有构建目录、验证产物或用户凭据。
- 本轮只在隔离桌面和合成模型上验证，没有安装生成包、调用真实模型或操作真实选区；包构建及合成测试不能解除替换/插入、真实五类应用、多屏 DPI、屏幕阅读器和模型质量的验收门禁。构建保留现有 CMake 未使用变量告警。

以下 0.2.3/0.2.2/0.2.1/0.1 章节是历史记录；与当前章节冲突时以本节为准，不把旧“未完成”或旧测试数量当作当前事实。

## 历史迭代：0.2.3 可控运行诊断

- 新增 `src/diagnostics/logging.*`，off/error/info/debug过滤、UTC/PID/组件JSONL、输出字段白名单与并发完整行写入。默认off，`--debug`简写；与显式 `--log-level` 互斥。级别不持久化，不改自启动项。
- 已运行实例可通过相同命令动态更新等级；主进程确认收到后经私有 `LoggingUpdate` 向代理透传，启动参数也传递等级。代理stderr转发至主进程原stderr。二次启动不能接管原日志输出，不能把终端重定向当作原实例日志文件。
- 覆盖启动/私有代理握手/退出/IPC、设置保存与校验、凭据配置结果、连接测试、锁屏/策略/候选和模型请求生命周期。模型日志包含模式、进程内请求序号、耗时、HTTP与Qt网络状态；无逐token或原始服务错误。替换无条件MODEL_CONFIG_REJECTED日志，UI错误提示不受off影响。
- 不记录Key、选区、问题、回答、URL、模型名、来源路径或请求体；未接管Qt/DTK自身输出。当前不创建/旋转日志，规划的5×2MiB文件日志仍未实现。实际使用见 `docs/diagnostics.md`，后续AI不能误称为持久诊断服务。
- 验证：2026-10-22 Debug构建、CTest **5/5 PASS**、设计 **25/25 PASS**；隔离AT-SPI/DTK/设置反馈/锁屏回归及CLI默认关闭、级别校验、后台动态启停/代理透传通过。合成transport覆盖成功、401、网络错误和取消，终态唯一且不泄漏合成输入/输出；未调用真实模型。
- 原命令 `dpkg-buildpackage -us -uc -j8` 退出0，生成 `../ai-selection_0.2.3_amd64.deb` 及native源码包；安装包仅两个产品程序，无凭据或测试程序，源码包含新诊断模块/文档/用例，不含构建产物。证据 `artifacts/runtime-logging/`。未安装、读取真实Key或操作真实选区，未改变Git暂存区；原CMake/DTK告警保留。

## 当前修复：0.2.2 Key明文输入与地址校验诊断

- 用户要求Key输入框明文显示，现用QLineEdit::Normal并显示屏幕隐私提示；保持保存后清空、不自动读取显示已存Key，不输出Key日志。
- 进程58893的用户journal中只有启动/窗口拖动记录，无配置拒绝原因或模型网络错误；无法从该日志恢复未保存的地址与模型字段。旧笼统提示来自保存前的 `validCloudEndpoint` 或空模型名检查，并不是API Key认证结果；不凭空判断具体输入错误。
- `cloudEndpointError`提供固定原因码，设置逐项解释并聚焦字段；支持的仍是HTTPS Responses，不自动转换Chat Completions。新日志仅记录固定拒绝原因码，无URL/模型/Key。单元及隔离界面测试覆盖HTTP、缺少Responses路径、query、空模型及明文echoMode。
- 版本0.2.2：Debug构建、CTest **4/4 PASS**、设计 **24/24 PASS**，隔离界面/AT-SPI/锁屏回归及 `dpkg-buildpackage -us -uc -j8` 完整打包通过。主包在项目父目录 `ai-selection_0.2.2_amd64.deb`，日志 `artifacts/endpoint-feedback/`。安装包无凭据或测试程序；未安装、读取用户Key、附加进程调试器或请求真实云模型。暂存区未修改，已有DTK/CMake告警保留。

## 当前覆盖：0.2.1 API Key 配置保存

- 用户明确取消密钥环方案。`src/app/credentials.*` 现在只读写 `~/.config/ai-selection/credentials.json`（遵循 `XDG_CONFIG_HOME`），文件0600/目录0700、原子写入、endpoint绑定；无 Secret Service 或 QtConcurrent，Key不进日志。
- 保存/删除失败有可见状态，输入保留供重试；测试按钮显示已保存配置的开始/成功/失败反馈，未保存Key先提示保存。窗口用滚动区域容纳全部内容。移除先前未完成的密钥环超时改动，不保留第二套凭据实现。
- 凭据是用户明确接受的明文存储，仅权限隔离，不宣称加密或抵御同UID/root；旧密钥环数据不自动迁移/清理。其余旧版描述以本节和对应 D08/D09/ADR-013 为准。API模式仍默认云端，本地可手动切换，端云自动回退/历史/安全回写尚未完成。
- `credentials-tests` 使用临时目录与合成Key，不操作用户真实Key或密钥环。版本0.2.1，2026-10-22 Debug构建和原命令 `dpkg-buildpackage -us -uc -j8` 均成功；非桌面CTest **4/4 PASS**、设计 **24/24 PASS**，隔离AT-SPI/DTK/设置反馈/锁屏回归通过。
- `settings-feedback-tests` 只由隔离桌面脚本运行，配置、显示、总线均隔离：验证无Key/未保存Key提示、非法地址保存反馈、保存成功、输入清空及测试失败可见，不发真实云端请求。
- 包位于项目父目录 `ai-selection_0.2.1_amd64.deb`；依赖及动态链接确认无libsecret/QtConcurrent，安装包只有两个产品二进制，没有凭据文件或测试程序。日志见 `artifacts/credentials-config/`，为可再生成产物。未安装到用户系统或验证真实云模型；保留原DTK高DPI及CMake未使用变量告警。暂存区未修改。

## 本轮修复：0.2.0 自启动项格式校验

- 用户报告的构建失败位于 `debian/rules` 的 desktop 文件校验，不是 C++ 编译失败：`OnlyShowIn=Deepin;DDE;` 中的 `Deepin` 未注册。
- 同步移除 `debian/autostart/ai-selection.desktop` 和 `src/app/startup.cpp` 生成内容的 `OnlyShowIn`。不能仅将其改为 `DDE` 或 `X-Deepin`：当前会话实际标识是 `Deepin`，修改为不同名称可能导致不自启动。
- 系统级与同名用户级自启动项都执行 `ai-selection --background`；设置开关继续用 `Hidden` 覆盖系统项。保留程序原有 X11 启动限制、DDE 锁屏守卫与单实例机制，不声称支持其他桌面。
- 此节仅记录该构建修复；下方 0.1 的功能与验证描述为历史基线，不代表暂存中的全部 0.2 改动已经验收。构建验证结果见 `docs/packaging.md` 第8节。
- 2026-10-22 按原命令完整打包退出0，CTest 3/3、设计23/23及包内/生成自启动文件校验通过。主包在项目父目录 `ai-selection_0.2.0_amd64.deb`，未安装或进行真实桌面/模型验收；用户暂存内容未改动，本次修复留在工作区待审阅。

状态：0.1 开发基线，首批代码已落盘；不是完整首版。产品需求与首版发布门禁不因迭代开发而降低。

## I01. 工作区与阅读顺序

- 产品源码位于项目根，本目录 `docs/design/` 为唯一持续维护的设计与验收基线；本文的代码路径均相对项目根。
- 接手先读项目根 AGENTS.md、README、`docs/README.md`、本目录 README 和本文，再读详细设计 D01–D11。
- 不把源码外 `/home/wzx/ai-selection-validation/` 的旧 Python 夹具当作正式产品实现；该目录仅是原开发环境的历史证据，不是项目依赖。
- 每次修改同步本文件的真实实现范围、偏差、验证命令与剩余阻塞；产品行为变化还需修改对应 D/A/V 章节及结构化合同。

## I02. 当前实现映射

| 代码位置 | 对应设计 | 当前状态 |
| --- | --- | --- |
| CMakeLists.txt | D11 | Qt6/DTK6 双进程，CTest；Debug和Release编译通过，安装暂存目录仅两个产品二进制 |
| src/domain/contracts.* | D01/D04/D05 | 文本限制、敏感标记、本机 endpoint 校验、请求迁移与11项回退守卫；路由守卫已测试，完整 Router 尚未接入 |
| src/ipc/channel.* | D01 | socketpair、长度前缀 JSON、帧上限、异步消息、代理代次；实进程握手通过 |
| src/selection-agent/accessibility.*、primaryselection.* | D02 | 独立 GMainContext、有限AT-SPI选区读取与安全点命中；新鲜同源PRIMARY后备与受限终端空几何适配；全部只读 |
| src/selection-agent/agent.* | D02/D10 | DDE 鼠标候选、来源 PID/进程起始时间/窗口校验、策略 ACK；锁屏未知/锁定阻断、自身窗口点击过滤、外部点击/滚动/活动窗口变化失效；真实 DDE 交互验证待完成 |
| src/app/controller.*、appidentity.*、src/ui/applicationinit.* | D03/D09 | 双语设置/入口/结果与托盘，结果恢复、窗口集合、DPI预初始化；隐藏名称/路径展示且按路径恢复；不是原型最终布局 |
| src/ai/ollamaprovider.* | D06 | 本机 Ollama NDJSON、取消、输出/事件限长；模拟 HTTP 测试通过，未验证真实模型质量 |
| tests/unit、tests/integration | V03/V07 | 领域守卫、分块解析、真实IPC、模拟本机HTTP、私有显示的AT-SPI/DTK/锁屏回归通过；不代表五类真实应用已兼容 |

## I03. 明确的实现边界

1. 开发构建默认关闭自动取词，每次启动由用户手动开启；不持久化启用状态，不安装自启动。这是开发安全措施，不改量产配置建议。非 X11 的非诊断启动当前直接返回65，尚未实现“打开设置并说明不支持”的最终交互。
2. 当前不支持云端、不保存划词历史、不开放替换/插入；界面须明确说明。它们仍为同一首版待实现功能，不能据此宣布产品完成。
3. 全部技能暂声明纯文本输出，raw_text 与 plain_text 相同；受限 Markdown ContentProjector 尚未实现，不能默默解析/剥除标点。
4. 问 AI 目前是显式发送单轮问题，不是完整多轮上下文管理；不能伪称追问会带上历史。
5. 当前捕获信任本次按下后、距读取不超过1500ms的AT-SPI选区事件，或满足D02全部守卫的新鲜同源PRIMARY。无安全表面/新鲜证据时拒绝支持。偏移未认证，不形成TargetLease；敏感标记仅启发式识别，不能当作完整DLP。
6. 几何定位使用显示时鼠标所在屏幕的 Qt 坐标，尚未严格锁定释放点，未认证混合 DPI；选区可见末端、多屏映射与拖拽后续实现。
7. 代理失败时停止取词、取消生成并提示重启；指数退避自动恢复尚未实现。
8. 当前本机 Provider 的网络超时简化为15s传输/闲置与60s总截止；独立2s连接预算、容量能力发现、探测界面和统一错误路由尚未完成。
9. 当前单实例锁防重复启动；再次启动的 DBus 激活/参数转发尚未实现。
10. 锁屏守卫使用当前环境已确认的 `com.deepin.SessionManager.Locked` 与 `LockedChanged`。状态未知/读取超时/服务 owner 变化均关闭；解锁不自动重启划词。没有新旧锁屏服务适配，其他环境保守禁用。
11. 0.1.3已分离候选失效和只读结果生命周期：来源失效/外部点击保留当前结果，新选区确认及显式关闭/锁屏/策略变更清除。恢复动作不会重新绑定写入目标。
12. 当前候选用 `candidate_id` 关联本次取词；关闭时取消未完成候选，避免晚到结果重新弹窗。`SelectionSnapshot` 是 D01 字段的开发子集，不生成 TargetLease。实际 IPC 子集与消息字段见 I06。

## I04. 下一步与发布阻塞

- 隔离 C++ AT-SPI 读取/密码拒绝/只读及候选链路已通过；下一步补真实 DDE 事件/焦点认证，再做五类应用逐项认证，尤其办公软件。当前尚未建立 AT-SPI 顶层对象与 X11 来源窗口的完整映射，多窗口同PID/浏览器多进程必须重点覆盖。
- 验证编辑器和办公宿主的条件事务桥；无可认证接口是发布阻塞，不用模拟粘贴或两步删除插入绕过。
- 补齐 ModelRouter、受控云凭据、端云回退、真实本地/云端评测。
- 实现完整原型菜单/拖拽/多轮问答、ContentProjector、加密历史、配置迁移及部署打包。
- 每个后续提交前构建并执行 CTest、设计一致性校验；不在真实用户桌面批量输入、读剪贴板或改文档。

## I05. 验证命令

以下命令统一在项目根目录执行。

下述结果来自初始开发验证。入库整理已清除 `build/`、`build-release/` 与 `artifacts/`；日志路径仅标识历史生成位置，复验需按命令重新构建，不代表这些文件随源码保存。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j2
ctest --test-dir build --output-on-failure
cmake -S . -B build -DSELECTION_ENABLE_DESKTOP_TESTS=ON
cmake --build build -j2
ctest --test-dir build --output-on-failure
python3 docs/design/validate_design.py
```

本轮最终结果：

| 验证 | 结果与证据 |
| --- | --- |
| Debug构建 | PASS；开启 `-Wall -Wextra -Wpedantic`，最终构建无编译告警 |
| CTest | **4/4 PASS**，最终一轮11.52s；`build/Testing/Temporary/LastTest.log`，生成日志不是发布兼容承诺 |
| 隔离AT-SPI | 合成可编辑与只读文本精确保留空白/中文/emoji；密码返回POLICY_BLOCKED且无正文 |
| 隔离桌面链路 | 真实AT-SPI事件→私有代理SelectionReady；候选关联、取消后释放不重开、来源切换/销毁失效；锁定拒绝启用、解锁不自启、再次锁定关闭、锁屏服务owner消失阻断 |
| DTK冒烟 | 私有显示上打开设置、启动诊断代理、定时退出；不启全局取词、不调用模型 |
| Release/无测试构建 | `-DBUILD_TESTING=OFF` PASS；暂存安装目录仅 `bin/ai-selection` 与 `bin/ai-selection-agent` |
| 代理符号检查 | `nm -C` 未发现OllamaProvider、Accessibility::probe、Backend::find；不把测试遍历器或模型Provider编入产品取词代理 |
| 设计一致性 | **23/23 PASS**；不是T01–T26产品验收 |

未调用真实本地/云端模型，没有改动真实应用文档、现有剪贴板、全局无障碍设置或系统锁屏状态。测试依赖 DDE 鼠标/会话服务替身，不把夹具结果记作真实 DDE 或五类应用通过；尚未执行的T01–T26仍保持待验收。

## I06. 开发协议与安全补充

- 主程序只链接 `selection-ai`，取词代理不链接 Provider；QtNetwork 仍用于 QLocalSocket。生产 `selection-accessibility` 不编入遍历测试探针，测试探针由独立编译目标及 `SELECTION_TEST_PROBE` 宏提供，均不安装。
- 信封实际必需字段：`version/type/message_id/agent_generation/payload`。会话代次放在 payload；尚未引入完整业务请求和租约字段，不能假定 D01 全契约已落地。
- Hello 回应代理 UUID；PolicyUpdate 携带 `enabled/hidden_executables/session_generation`，PolicyAck 返回实际 enabled，锁屏不允许时绝不 ACK 为已启用。
- 0.2.3新增 `LoggingUpdate`，payload仅 `level=off|error|info|debug`，代理只处理当前agent_generation，忽略非法级别；不读取正文、不影响策略。主进程Hello后同步当前级别，避免启动期切换丢失。
- 0.1.3新增 `InternalWindows`，payload为最多128个可见顶层XID；仅当前agent_generation处理。代理用集合及WM父框判断自身交互；不传窗口标题、正文或凭据。
- Candidate 和 SelectionReady 均携带 `candidate_id/session_generation`；主进程仅接受当前代理、会话、候选全部匹配的结果。`CancelRead` 按这三项取消，不取消其他新候选。
- 失效消息 `OutsideClick/TargetInvalidated/SessionLocked`；`LockState` 携带known/locked。外部失效仅撤销候选；已打开只读结果保留，锁屏/策略与代理故障清会话。未知/锁定均禁止代理自行重启取词；解锁需主进程重新下发策略。
- XCB 保留单连接，监听 active-window 与来源销毁；补充100ms事件队列排空，避免同步 property reply 已将事件读入用户态但不再触发 fd 通知。当前属性读取仍为代理内同步调用，不承诺全部 IPC 已有独立截止。
- UI 延迟销毁浮层；长文本确认后的嵌套事件循环重新检查面板身份。Provider 仅接受200状态正文，重定向不跟随，取消旧 reply 后不会覆盖新任务。
- 代理入口验证 AF_UNIX/SOCK_STREAM、同UID与父PID的SO_PEERCRED，接收后重新设置CLOEXEC；IPC拒绝非法UTF-8、缺失信封字段和超限帧。私有socketpair仍不是同用户恶意进程隔离沙箱。

## I07. 本机环境事实与验证隔离

- 当前 `/etc/os-release` 为 SCALEOS Desktop v1.0，`/etc/debian_version` 实读为 **13.6**，不是最初约定的13.5镜像。当前构建结果不能替代 Debian13.5 发布镜像验证；产品目标仍为用户确认的平台范围。
- 已用工具链：GCC14.2、CMake3.31.6、Qt6.8.2、DTK6.7.42、AT-SPI2.56.2、XCB1.17.0。
- 桌面测试通过 Xephyr `-displayfd` 动态分配独立显示；不向父显示注入输入。配置、缓存、数据、runtime 均为临时目录，session bus 仅启用 AT-SPI 服务，DDE 鼠标/锁屏用合成服务。
- 早期完整桌面总线测试曾自动激活门户/FUSE，导致临时目录清理失败；现改用 `tests/integration/session-bus.conf` 限定可激活服务。没有修改用户系统总线、锁屏状态、真实文档或剪贴板。
- 早期系统Qt/DTK冒烟曾有高DPI初始化顺序告警，0.1.3已提前应用策略修复并检查该警告不再出现；这不等同混合DPI已验收。测试中的前台窗口属性仅设置在嵌套显示。

## I08. 文档归档与交接约定

- 全套设计文档、需求矩阵、结构化合同与校验脚本已归入项目内 `docs/design/`，源码外旧设计目录已移除，不保留双份维护源。
- 原始 DOCX 和 HTML 的字节不变快照归入 `docs/reference/`；设计校验只依赖项目内文件，不依赖原开发工作区。
- 根 README、AGENTS.md 和 `docs/README.md` 提供统一阅读入口及同步更新规则；修改设计时在同一代码变更中更新本文件。
- 此次仅调整文档布局与校验路径，不改变产品行为；I05 的构建与桌面验证结果仍是先前开发基线记录，不声称本次重新运行了这些测试。
- 迁移后验证：从项目根、其他工作目录和只含项目文档的临时副本运行设计校验，均为 **23/23 PASS**；项目内 Markdown 文件链接有效，原始输入 SHA-256 与逐字节比较均一致，旧设计路径引用已清除。

## I09. Debian 打包基线

- 打包位于项目根 `debian/`，采用 debhelper 13、CMake/Ninja、`3.0 (native)`、非 root 构建及 dpkg hardening 标志，当前版本 `0.1.0`，无 Debian 修订号，发布目标暂为 `UNRELEASED`。
- 构建依赖按现有 CMake 目标声明，DTK6 需目标 DDE 软件源；运行依赖以 shlibs 自动推导，并补充 AT-SPI 会话服务、用户 DBus 和 Qt 平台插件。不将尚未实现的存储/云凭据依赖提前列入。
- 安装两个产品二进制、设置启动器、手册与说明；保持同目录代理定位，不安装测试探针、自启动、系统服务或模型，不修改系统无障碍配置。
- 默认包构建运行三组非桌面 CTest、设计校验与 desktop 文件校验；`nocheck` 关闭测试编译与执行。安装布局 autopkgtest 标为 superficial，不能代替真实桌面/模型认证。
- 包维护者初始值取自当前工作区 Git 配置，发布前需确认。上游版权归属、代码与文档授权尚未明确，`debian/copyright` 如实标注未知，不虚构开源许可；依赖许可和模型交付合规仍须独立审核。
- 命令、文件用途、源码包基线及实际验证记录统一见 `docs/packaging.md`。不把打包成功表述为完整产品或正式发行完成。
- 初始 quilt 基线在隔离源码副本完成默认二进制包、源码包、dsc 解包及 `nocheck` 二进制重建；默认非桌面 CTest **3/3 PASS**，设计 **23/23 PASS**，包安装布局和 PIE/RELRO/BIND_NOW 检查通过。没有安装到当前系统，未运行 lintian、完整 autopkgtest 或目标镜像安装回归。当前 native 格式的修复与验证单独记录，不用旧结果代替。

## I10. 初始版本入库整理

- 仅清除可再生成的构建目录、打包验证副本、包文件和缓存；保留产品源码、测试与合成夹具、完整设计、原始需求/原型和 Debian 打包文件。
- 构建目录、包产物及日志不纳入初始版本；`.gitignore` 覆盖常用 CMake、Debian 生成文件。历史验证结论保留，并明确生成证据已清理。
- 原始 HTML 自带空白告警，不为整理入库改写输入基线；`.gitattributes` 仅对归档 HTML 禁用换行转换与空白检查，DOCX 标为二进制，确保后续 Git 操作不改变校验散列。
- 本次整理不改变产品行为，不代替新一轮构建验收；没有提交、创建分支或调整用户已有暂存内容，初始版本由用户自行暂存并提交。

## I11. native 打包修复

- 工作区将源码格式改为 `3.0 (native)` 后，版本 `0.1.0-1` 的 Debian 修订号导致 `dpkg-source -b .` 拒绝构建，尚未进入编译。保留 native 选择，将版本修正为 `0.1.0`；源码与打包共同维护，不要求 orig archive。
- `debian/source/options` 使用 `tar-ignore` 排除本地构建、打包副本及缓存；原 `extend-diff-ignore` 仅对差异生效，不能阻止这些目录进入 native tar。README、D11 和打包说明同步更新，不修改产品契约或用户暂存区。
- 在 `artifacts/package-build-fix/verify/` 按原命令 `dpkg-buildpackage -us -uc -j8` 完整构建成功（退出0），主包、dbgsym 和 native 源码包均生成；非桌面 CTest **3/3 PASS**，设计 **23/23 PASS**，desktop 校验通过。
- 源码归档排除标记验证通过，所有 Git 跟踪文件保留；dsc 解包后设计 **23/23 PASS**，原始输入散列一致。主包仅含两个产品可执行文件，启动器/手册存在，PIE/RELRO/BIND_NOW 保留。日志与限制见 `docs/packaging.md` 第7节；未安装到用户系统，不扩大真实应用兼容或发布结论。
