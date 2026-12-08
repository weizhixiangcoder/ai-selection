# AI 划词项目文档

## 0.1.19 打包修复

Debian 安装清单补入 CLI 和能力说明文件，解决 `dh_missing` 因未安装文件导致的构建失败。
验证与边界见[打包说明](packaging.md)和[实现状态](design/06-implementation-status.md)。

## 技术方案

- [AI 划词技术方案](../AI划词技术方案.md)：当前源码中全局取词、AT-SPI/PRIMARY 路径、WPS Writer 兼容取词，以及 Fcitx5 替换/写回实现与边界。

## 0.1.18 当前文档变更

本版本仅补充当前源码技术方案文档和文档索引，不改变运行逻辑；运行基线和验证证据仍以
下方 `0.1.17` 记录及 `docs/design/06-implementation-status.md` 为准。

## 0.1.17 当前范围

用户明确暂不考虑锁屏。当前运行不再依赖锁屏D-Bus接口，也不提供锁屏自动暂停；X11断连
仍撤销取词/模型/写回等待，已发送写回不得自动重试。以[27章](design/27-basic-internal-build.md)、
[06章](design/06-implementation-status.md)和[本轮证据](research/session-lock-out-of-scope-20261104.md)
为准。下文及历史章节“锁定/未知必须暂停”已被本次范围覆盖。

## 0.1.16 当前补充

最新[27章](design/27-basic-internal-build.md)批准浅蓝图标及显式查看已保存Key。
默认隐藏，保存/测试/切页/关闭恢复掩码，预览不改变凭据保存或跨域守卫。
见[显隐与图标验证](research/api-key-visibility-icons-20261104.md)。以下“不回显”为历史。

最新覆盖：[27章](design/27-basic-internal-build.md)恢复用户API Key的JSON保存方式，
设置文案保持中性、不展示存储实现。最新状态及验证边界先读06章。

当前批准改造：[点击时兼容写回与密钥环](design/25-current-writeback-keyring.md)。
精确 Writer 不提前绑定 IC，提交时选当前聚焦 IC；普通租约不变。API Key 改为 Secret Service，
掩码输入、不回显，不写新 JSON。结果以[06章](design/06-implementation-status.md)为准。
本轮[验证记录](research/current-writeback-keyring-validation-20261104.md)区分密钥环、Qt、
真实WPS机制小样本与待安装产品链路；单步撤销和完整界面回归尚未全部通过。

最新：[IC来源进程关联验证](research/wps-source-link-validation-20261103.md)。严格FocusIn
路径可核对正文进程并观察空Capture后同UUID恢复；尚无恢复实现/写回，先设计附加来源校验。

最新最小调查：[手势前UUID连续性](research/wps-prebind-validation-20261103.md)。
新40轮39READY/1次取词超时，未复现Capture空窗；不能称预绑定修复通过，生产未改。

最新诊断：[WPS原生焦点40轮对照](research/wps-native-focus-validation-20261103.md)。
正常18/20、暂停GUI17/20 READY；5次原生空窗，入口未展示仍会失败，生产尚未修复。
当前用户后台已在运行，下面“初检未发现”为历史；常驻稳定性仍未认证。

最新安装复核：[共享连接实际会话验证](research/fcitx-shared-installed-validation-20261103.md)。新插件已安装且用户Fcitx34444实际加载；隔离WPS/真实会话首次10次为9次替换、1次NO_CONTEXT，默认No通过，中文撤销仍失败。安装门禁已解除，不再重复要求安装；主显示后台初检未发现，未验证其常驻。

最新源码：[共享Fcitx Bus最小接入](research/fcitx-shared-bus-integration-validation-20261103.md)。明确借用连接、模块依赖和自身名称/槽清理，不增加重捕获或放宽守卫；安装及宿主结果分别记录，中文撤销未因此修复。

前序最小机制验证：[原生焦点顺序A/B](research/fcitx-native-focus-order-validation-20261103.md)。私有Fcitx真实前端、每变体2001次Capture；共享Bus临时变体消除本轮排队/异步焦点循环空窗，显式失焦/其他program/销毁仍拒绝。当时生产未改，当前接入见首段；WPS历史原因与中文撤销未认证。

最新实际安装复核：[Capture诊断包重启后WPS定位](research/fcitx-diagnostics-installed-validation-20261103.md)。新插件已加载，固定10次7次正文替换、2次Capture无IC、1次提交前原IC超时；未随意改捕获策略或声称稳定性已修复。前序待安装为历史。

最新源码增量：[Capture分阶段诊断](research/fcitx-capture-diagnostics-validation-20261103.md)。区分owner缺席/通信失败/Bridge固定拒绝原因，日志无正文；未把诊断交付称为WPS偶发失败或中文撤销已修复，安装版采样另记。

最新安装后事实：[真实会话Bridge与WPS复核](research/fcitx-installed-session-validation-20261103.md)。Queue修复已安装，用户重启后的实际Bridge可用；隔离显示使用真实会话服务，固定10次8次替换、2次能力不可用，中文撤销仍失败。前序“待安装/服务缺席”为历史，不重复要求重启。

用户重启后继续：[Fcitx Bridge名称竞争修复](research/fcitx-bridge-restart-validation-20261103.md)。新进程加载当前插件仍无服务，已红绿复现并最小改为Queue；不抢占、不迁移旧租约、不重试提交，安装/普通会话边界见记录。

最新安装版验证：[2026-11-03 WPS 写回](research/wps-installed-writeback-validation-20261103.md)。隔离Xorg中的安装路径组件在真实WPS完成有限产品链路；10次新选区9次替换、1次能力不可用。普通会话Bridge缺席、中文撤销不完整仍待处理，不等同完整产品验收。

成绩时间点：下文Controller 55/56为本轮早期记录；最终当前源码Controller运行60秒超时未完成，完整CTest仍11/12且停在AT-SPI夹具初始化。历史宽度/取消候选失败保留，详见验证记录，不把早轮计数写成末轮成绩。

0.1.15聚焦验证完成，完整桌面未通过：[20章配置窗口方案](design/20-prototype-visual-alignment-draft.md)/[D24](design/02-detailed-design.md)/ADR-034/R40/[T41](design/03-verification-and-delivery.md)。五导航、880×640/最小700×500/左190、独立滚动和固定反馈保留。PRIMARY兼容开关与同意在隐私页；唤醒页自动说明/Fcitx/日志/恢复/退出。隐藏恢复只改UI草稿，底部应用/保存才更新hidden_和磁盘，取消恢复；模型页即时保存只模型，技能页即时保存技能+隐私并明确跨页提示。即时仅页内保存/删Key/日志/已保存模型测试/结果恢复，取消不回滚已明确保存结果。

QSettings写盘失败恢复提交前内存快照以保护运行/取消基线，不承诺多文件磁盘回滚；凭据已写而配置失败清cloudKey禁云、未变更凭据则保留原云端能力，并明示部分保存，凭据同步发送saved信号不等于全流程成功。设置专项13/13、三档缩放各13/13、非桌面11/11、设计57/57和包内11/11通过；Controller55/56及完整Debug11/12未全过；[证据记录](research/settings-window-validation-20261031.md)已记录最终结果与未测边界，不宣称全量或安装视觉验收成功，不改取词及真实能力边界。

历史界面交付：0.1.14已实现入口、浮动菜单和结果面板，当时配置窗口延期；本次批准只推进后续配置窗口切片，不改写旧版本记录。当前进展和分工见[实施状态](design/06-implementation-status.md)。

当前体验增量：[19章结果面板与技能参数](design/19-result-panel-experience.md)。只改界面和同选区任务交互，Writer取词/只读边界不变；验证结果见[本轮记录](research/result-panel-experience-validation.md)。

最新批准：[正常启动WPS Writer PRIMARY接入](design/18-wps-writer-primary-integration.md)，功能优先、不再要求控件级隐私前置；原来源绑定/新鲜度保留，主动AI沿用现有同意及模型策略，快照只读。安装实测与剩余限制统一看[06章](design/06-implementation-status.md)，不将17章历史实验等同完整产品验收。

最新只读调查：[Linux/Xorg WPS取词方案评审](research/wps-linux-selection-plan-review.md)及[GitHub源码证据](research/wps-linux-github-evidence.md)。先调查、后评审、再验证开发；推荐PRIMARY事件驱动与只读快照/实时目标分离，宿主JS桥为备选增强，均未实施，不改变当前守卫和运行合同。

最新[PRIMARY时序与系统安装验证](research/wps-primary-event-ordering.md)：修复XFixes先于排队鼠标按下的revision误拒绝，区分包构建、系统安装和真实入口验收；不把该竞态等同于所有WPS失败。

本轮来源修复：[X11宿主/嵌入正文双来源绑定](design/16-x11-embedded-source-binding.md)，对应D18/ADR-029/T34。读取来源已实现，保留未关联浮窗拒绝及嵌入写回禁用；WPS/PDF完整兼容状态见[06章](design/06-implementation-status.md)，不以绑定成功替代入口验收。

最新0.1.11：[连续兼容取词](design/15-continuous-compatibility-capture.md)改为首次风险同意持久化，后续非阻塞提示；设置可撤回，关闭兼容清除同意，写回确认独立保留。

0.1.10：[Fcitx5兼容写回](design/14-fcitx-compatible-writeback.md)已按用户批准接入。取词仍独立于输入法，兼容提交与认证事务替换/独立插入分开；旧UOS研究结论按当时基线保留，不覆盖本轮限定例外。

所有持续维护的设计文档均在本项目内；代码、设计及实现状态应作为同一变更一并交付，不维护源码外的另一套设计。

## 阅读顺序

最新最小实验：[UOS PRIMARY只读方案](design/17-uos-primary-experiment.md)已在安装版真实WPS独立合成DOCX验证拖选/双击各20次同入口采样超过2秒及菜单点击。默认关闭，实验全程无模型/写回；隐私风险及完整Debug回归失败保留，见[长程记录第7节](research/uos-wps-docx-long-run.md)，不是正式默认或全宿主认证。

最新现场对照：[已打开PDF/WPS的Qt PRIMARY/XCB比较与修复续篇](research/live-pdf-wps-primary-comparison.md)。初始调查定位WPS外壳/正文来源与浮窗失效；获批来源实现见16章，Reader仍无新PRIMARY。历史调查与当前实现分节记录，参见项目根`workflow-state.yaml`。

UOS AI专项复核：[PDF/WPS自动划词与OCR/文件解析的区别](research/uos-ai-pdf-wps-capture-audit.md)。源码存在不等于目标版本兼容认证；本轮为只读审查，不改变运行能力。

安装后兼容性复核：[PDF/WPS取词失败实证](research/pdf-wps-capture-followup.md)。0.1.11重启后TXT恢复；Deepin Reader已确认可见拖选未发布PRIMARY且正文无AT-SPI Text，WPS隔离正文验证仍受首次许可弹窗阻挡；不把记录当成已修复。

专项研究：[Crow Translate取词源码与隔离对照](research/crow-translate-selection-analysis.md)；[授权及依赖侧项](research/crow-translate-reuse-notes.md)。研究保留历史证据；当前修复与剩余限制以[PRIMARY兼容修复](design/12-crow-primary-compatibility.md)为准，不将局部通过当作全应用修复。

UOS AI研究：[Xorg取词源码](research/uos-ai-selection-audit.md)、[写回/替换源码](research/uos-ai-writeback-audit.md)与[技术方案增强](design/13-uos-ai-technical-enhancement.md)。本轮为静态分析/设计同步，未改变0.1.9运行代码，未新增宿主验收或认证回写。

1. [项目说明](../README.md)与[开发约定](../AGENTS.md)：平台、安全边界和构建入口。
2. [设计基线](design/README.md)：用户确认决策、原始需求冲突处理和文档导航。
3. [实现状态与 AI 接手指南](design/06-implementation-status.md)：已实现范围、偏差、验证证据和下一步。
4. [整体架构](design/01-architecture.md)、[详细设计](design/02-detailed-design.md)及[验收计划](design/03-verification-and-delivery.md)：按待改模块深入。
5. [需求与原型归档](reference/README.md)：查阅原文；原文不能覆盖已确认的产品决策。
6. [Debian 打包说明](packaging.md)：打包文件、依赖、源码包与验证边界。
7. [运行诊断](diagnostics.md)：日志开关、后台实例激活、事件和安全收集。
8. [PRD 6.1 本期范围对照](design/03-verification-and-delivery.md#v08-prd-61-本期范围对照)：逐项实现、测试与替换/插入阻塞；不要把合成通过视为完整需求交付。
9. [划词故障验证记录](design/07-selection-capture-verification.md)：DDE原生/旧代理差异、编辑器完整入口链路、安装错包核对与验证边界。
10. [浏览器入口验证](design/08-browser-selection-verification.md)：Firefox异步选区通知、固定等待截止、安全终态及完整产品入口回归。
11. [XRecord 划词验证](design/09-xrecord-selection-verification.md)：selection-hook原生路线、默认后端/回退、三类真实入口证据与WPS/PDF剩余问题。
12. [Xorg 主动取词](design/10-xorg-active-selection.md)：缺事件时的安全范围基线、PRIMARY诊断、默认/强制无障碍浏览器测试与兼容限制。
13. [PRD 8–10章核对](design/11-prd-chapters-8-10-audit.md)：逐项研发完成度、新设置与交互、保留的真实宿主/回写/质量阻塞。
14. [PRIMARY兼容修复](design/12-crow-primary-compatibility.md)：独立兼容通道、严格模式与隐私确认、默认Firefox实际入口及剩余阻塞。
15. [UOS AI技术方案增强](design/13-uos-ai-technical-enhancement.md)：按候选事件汇合、来源交叉校验、有界文本传输与宿主条件事务；待实现与验证。
16. [Fcitx5兼容写回](design/14-fcitx-compatible-writeback.md)：0.1.10原IC桥接、一次性提交、确认和部署；不冒充原子替换/独立插入。

## 维护规则

- `design/` 是唯一持续维护的设计基线；新建设计文档也放在此目录，并更新导航。
- 代码调整若影响设计，同步相关设计章节、实现状态及验收用例；涉及需求映射或可检查约束时，同步 CSV 和 JSON。
- 实现状态明确区分已完成、临时简化和发布阻塞；不把文档检查或合成测试当成真实应用验收。
- `reference/` 保存字节不变的输入快照，不随日常设计修订改写；正式变更输入基线时应记录变更依据并更新校验散列。
- 前期外部验证与第三方源码位置仅作历史证据，缺少它们不影响阅读核心设计和运行设计校验。
- 构建、测试及设计校验命令统一从项目根执行；内部文档链接相对所在文件解析。

```sh
python3 docs/design/validate_design.py
```

脚本按自身位置查找项目内文档与输入快照，也可从其他工作目录以绝对路径执行。
