# AI 划词 · 0.1.19 开发基线

当前源码的取词和写回实现说明见：[AI 划词技术方案](AI划词技术方案.md)。

## 0.1.19 Debian 打包修复

完整二进制包现在安装已构建的 `ai-selection-cli` 及其能力说明文件。此前两项进入
`debian/tmp` 却未列入安装清单，导致 `dpkg-buildpackage` 在 `dh_missing` 阶段失败；
普通 CMake 编译不受影响。构建与验证结果见[打包说明](docs/packaging.md)。

## 0.1.18 技术方案文档

新增按当前源码整理的取词、来源绑定、AT-SPI/PRIMARY、WPS Writer 兼容取词和 Fcitx5
替换/写回技术方案；文档同时列出已验证能力、未验证边界和排障入口。本次不改变运行逻辑。

## 0.1.17 不依赖锁屏服务

按本期范围移除锁屏查询、订阅及轮询；新系统缺少旧会话服务、返回未知或锁定状态均不再
阻止X11划词启用。不会伪造“已解锁”，也不再提供锁屏自动暂停；需要时请手动关闭划词或退出。
X11断连、来源失效、用户禁用和写回的一次性提交守卫保留，断连后不自动重放请求。
安装后退出旧AI划词后台并重开即可，无需重启Fcitx。详见[设计](docs/design/27-basic-internal-build.md)
和[验证记录](docs/research/session-lock-out-of-scope-20261104.md)，不改变已有模型配置。

## 0.1.16 图标与 Key 显隐

应用、托盘和配置窗口统一浅蓝图标。模型配置的 API Key 右侧提供“显示/隐藏”按钮，
默认密码模式且不自动回填；点击“显示”可查看新输入或已加载的 Key。切页、关闭、
切换本地模式、保存或测试后恢复隐藏；未编辑的旧 Key 预览不作为新凭据保存。
用户已批准查看已保存 Key；下文历史“不回显”约束由此覆盖。详见[27章](docs/design/27-basic-internal-build.md)。

## 当前凭据保存方式（2026-11-04）

按最新要求恢复用户JSON配置保存（目录0700、文件0600、原子写入），不再依赖密钥环。
设置界面不描述存储实现，默认密码掩码，允许显式查看已保存Key、留空保留；保存/删除有反馈。
原version=1文件直接读取，仅存于密钥环的Key需重新填写；不自动导出或删除旧密钥环。
详见[27章](docs/design/27-basic-internal-build.md)。下文密钥环描述仅为历史，不适用于当前版本。

## 内部可用基础版（2026-11-04）

用户确认的[27章](docs/design/27-basic-internal-build.md)将默认云端模型改为
`gpt-6.1-sol-pool`，支持源码树外私有文件注入生产GUI资源；普通源码不含真实Key。
该内部deb携带可提取共享凭据，不得公开分发；用户保存配置优先，删除可禁用内置回退。
使用浅蓝图标；窗口和五类宿主实测状态以[06章](docs/design/06-implementation-status.md)为准。
以下旧默认值及无包内Key说明属于历史，由27章覆盖。

## 历史：2026-11-04 启动与默认体验修复

启动自动拉起私有Agent，异常退出/IPC故障有界重启；启动密钥环读取不再阻塞GUI。
默认云端 `https://sectoken.cqcyht.com/v1/responses` / `gpt-6.1-sol-pool`，已有用户选择保留。
兼容取词默认同意、写回按钮直接提交，无兼容确认弹窗；隐私提示和关闭入口保留。
API Key仍需本机系统密钥环配置，不内置真实Key。目标守卫/不自动重试及非原子写回限制不变。
详见 `docs/design/26-startup-and-ready-defaults.md`；历史默认No说明由本章覆盖。

## 历史：2026-11-04 点击时写回改造

WPS Writer 借鉴 UOS AI，改为用户确认、恢复原窗口后向提交时聚焦的 Fcitx IC 提交；
普通应用仍用原 UUID 租约。此兼容路径不认证同 DOCX/原始选区，也不保证原子替换或单步撤销。
API Key 使用系统 Secret Service 密钥环，掩码输入、不回显，不回退 JSON。设计和验证边界见
`docs/design/25-current-writeback-keyring.md` 与 `docs/design/06-implementation-status.md`。

用户安装后的隔离WPS完整产品UI独立批4/4精确替换、默认No取消通过；单步撤销仍不完整，
主会话端到端与真实密钥环解锁未认证。验证详见 `docs/research/current-writeback-keyring-validation-20261104.md`。

## 应用图标与设置首进优化（2026-11-02）

应用窗口、设置、托盘及启动器统一使用自带 AI 划词图标，支持多尺寸资源。配置窗口显示后预热技能控件，首次切入“技能管理”复用缓存；关闭时取消未执行预热并失效本轮绘制计时。验证结果与真实桌面待验收边界见 `docs/research/settings-icon-skills-prewarm-validation-20261102.md`。

## 历史：原型风格设置窗口（2026-10-31）

配置窗口采用标题、190px左导航、五类独立滚动内容和固定底部操作，保留原生DTK窗口恢复。取消/关闭丢弃未保存草稿，应用保存但不关闭，保存仅全部成功后关闭；跨普通配置、凭据和自启动文件不保证原子事务，部分失败明确提示。页内保存、删除Key和运行时日志调整是独立即时动作，不随取消回滚。保留云端/本地切换、Key明文配置与真实隐藏应用恢复，不增加快捷键、自动端云回退或认证替换能力。设计和验证边界见 `docs/design/06-implementation-status.md`。

## 历史：0.1.14原型浮动界面复刻（2026-10-31）

入口、浮动菜单和结果面板按原型视觉与布局改为原生Qt/DTK实现；配置窗口当时延期，现已由0.1.15的D24单独实现。保留可恢复窗口、取词来源、模型/隐私和写回能力门禁。验证和未完成能力见 `docs/design/06-implementation-status.md`。

## 结果面板体验改进（2026-10-30）

保留原生窗口恢复和取词链路，结果面板改为紧凑布局，原文支持展开/收起。在同一面板切换六项技能；翻译目标和润色语气可就地调整，只对本次选区生效、不覆盖设置。切换技能或参数从原选区开始新任务，不携带旧任务问答；“问AI”仍需主动发送，连续追问保留当前任务上下文。生成/写回中禁用切换。增加复制成功反馈和菜单关闭按钮，支持中英文。详见[交互设计及验证边界](docs/design/19-result-panel-experience.md)；未增加Writer写回、独立插入、自动端云回退或持久历史。

## WPS Writer正常启动接入（2026-10-30）

用户批准功能优先，按[18章](docs/design/18-wps-writer-primary-integration.md)将已验证的PRIMARY优先路线接入正常启动的WPS Writer。开启兼容取词后无需实验参数，不等待AT-SPI控件隐私核验，来源绑定仍有效时不因单纯焦点变化清除入口。选区只读，主动AI使用原有首次持久风险同意和模型策略，不启用Writer写回。可能本地采集Writer其他控件发布的敏感PRIMARY；模块匹配不等于正文认证，严格隐私场景请关闭兼容。实现/安装验收以[当前状态](docs/design/06-implementation-status.md)为准，PDF及其他模块未扩大承诺。

## 历史：UOS取词最小实验通过（2026-10-30，非默认策略）

[最小实验设计](docs/design/17-uos-primary-experiment.md)以默认关闭的 `--uos-compat-experiment` 隔离验证WPS Writer DOCX；退出旧实例后显式带参启动，不保存配置或写入自启动项。复用XRecord/XCB PRIMARY/真实Qt入口，无UOS依赖、无宿主桥。需同时开启PRIMARY兼容：本路径无需AT-SPI前置，允许单纯活动窗口变化，但原窗口身份/可见父链/坐标命中、同源新revision、取消/隐藏/X11连接及释放后1200ms截止仍有效。新PRIMARY与释放汇合后立即安排一次读取，释放前不采正文，Ready冻结且不因单纯切焦点清除。

安装新deb并核对GUI/agent后，在既有WPS独立合成DOCX完成拖选20/20、双击20/20：每次有效高亮、同一40×40入口8–9次采样跨越2.100–2.398秒、点击打开菜单。先行3+3及末端检查20+20也全部成功；不带flag对照仍不稳定。仅本次最小读入口实验通过，不代表普通DOC/PDF、任意文档、正式隐私或写回认证。完整Debug回归仍有AT-SPI偶发失败，详见[证据与限制](docs/research/uos-wps-docx-long-run.md)。

**风险与回退：**实验不核实控件隐私，可能本地采集密码/受保护文本；其他键盘输入不保证使快照失效，单次PRIMARY可能不是最终选区。整个实验进程禁用任何模型请求（含连接测试）及所有写回；关闭PRIMARY兼容仅回严格取词路径，不解除禁令。退出后不带参数重启结束实验限制；0.1.12正式Writer路径回退须关闭兼容。历史实验当时未改默认路径，最新正式批准见18章。

C++17 / Qt6 Widgets / DTK6 的普通用户会话应用，当前只面向 DDE/X11。取词独立于输入法；按用户最新要求，新增可选Fcitx5桥接兼容写回。
默认云端 GPT，本地 Ollama 可切换，登录桌面后台常驻。交互基线含PRD6.1四项横向菜单、更多分组、拖拽提示、结果面板与多轮追问。**Fcitx兼容提交不等于认证原子替换，也不提供独立插入；6.1及第8/9/10章尚未全部完成**；自动端云回退、加密历史、混合DPI和五类真实应用认证也未完成，不是完整首版。

## Fcitx兼容写回

0.1.10随包提供原生Fcitx5桥接插件，不依赖AI随航的安装或`/uosai`接口。安装新包后，退出旧AI划词后台，并通过输入法菜单重启Fcitx5或重新登录，再运行`ai-selection --settings`。程序不会自动重启或切换输入法。

在通过Fcitx5输入模块连接的可编辑输入框中重新选中文字，生成完整结果后，符合条件时出现“写回 / 替换（Fcitx兼容）”。点击后默认“不”确认；接受才向捕获时的原输入上下文提交一次正文。宿主可能替换仍有效的选区或插入文本，提交后请检查结果；不保证原子事务、不自动重试。插件缺失、目标受限/只读/失效、程序名或可用选区不匹配时不提供按钮，仍可复制。设置可关闭“启用Fcitx5兼容写回”。详见[实现及边界](docs/design/14-fcitx-compatible-writeback.md)。

## 历史划词改进（0.1.6–0.1.11）

0.1.11补充PRIMARY通知早于排队鼠标按下时的顺序修正，保留原始X11时间、新revision及重复/取消重放保护；已构建并系统安装deb，GUI/agent与包成员一致。安装版WPS可出现新鲜读取后因浮窗激活撤销，Reader有高亮但无新PRIMARY，二者稳定入口仍未通过，见[本轮验证与下一步](docs/research/wps-primary-event-ordering.md)。此修正不等于已解决WPS未关联浮窗或Reader选区接口缺口。

0.1.11新增[X11宿主/嵌入正文双来源绑定](docs/design/16-x11-embedded-source-binding.md)，按原手势坐标、真实父链及XRes验证WPS外壳/正文不同进程，保留来源与隐私守卫，嵌入来源不授予Fcitx写回。隔离回归与真实产品现场结果分开记录，**WPS稳定可见入口和Reader取词仍未通过验收**，详见[当前状态](docs/design/06-implementation-status.md)。不引入模拟复制、CLIPBOARD读取或OCR。

0.1.9借鉴Crow的Linux PRIMARY取词路线，修复“浏览器有选区但无AT-SPI目标就完全拒绝”的共同门禁。保持AT-SPI优先，接口缺失时独立读取本次同源新鲜PRIMARY，不引入Crow依赖或复制其源码。默认Firefox双击/拖选已通过产品代理→控制器→40×40可见入口验证。详细机制及验证见[PRIMARY兼容修复](docs/design/12-crow-primary-compatibility.md)。

兼容取词默认开启，可在“划词功能设置”关闭。**兼容选区无法核实控件隐私**：0.1.11首次发送模型前默认“不”确认，明确同意后持久保存，新选区和重启不重复弹窗，面板保留非阻塞风险提示；可在划词功能设置取消“已了解兼容取词风险”并保存来撤回，关闭兼容取词也会清除同意。此提示与默认关闭的“逐次云端上传确认”不同。已识别的密码/受保护/未知角色仍拒绝；严格隐私场景请关闭兼容模式。保留0.1.8菜单/模板/翻译目标/润色语气与隐私设置；替换/插入、WPS/PDF兼容和真实模型质量仍有缺口，不能宣称完整首版。

当前只处理 Xorg/X11。0.1.7 在鼠标按下时异步建立安全文本控件的范围基线；没有新鲜 AT-SPI 事件/PRIMARY 时，释放后只有同一控件范围发生变化才读取选中文字。不读取基线正文、不接受旧选区、不模拟 Ctrl+C。没有无障碍接口的应用仍无法通过此路径取词，不能据此承诺所有应用。实现与当前证据见 `docs/design/10-xorg-active-selection.md`。

0.1.6 采用 selection-hook 的 X11 原生路线：默认 XRecord 监听鼠标，Qt/DTK 展示入口，不引入 Electron/Node.js。XRecord 不可用时回退 DDE；`--selection-backend=dde` 可用于对照诊断，切换前须退出旧托盘进程。AI 入口不依赖模型或 API Key，但必须实际读到安全的新鲜选区，不会因普通点击伪造入口。

编辑器、默认Firefox、显式强制无障碍Firefox和Deepin Terminal的双击/拖选曾通过隔离完整入口验证；合成密码手势不显示入口，Qt密码目标即使发布新PRIMARY仍明确拒绝。早期隔离WPS受首次许可弹窗阻挡，2026-10-29已按用户授权进入已有WPS正文验证，最新来源修复与剩余问题以16章和实现状态为准；12章及09/10/11章保留各自历史证据。不能承诺所有应用、所有密码控件或所有可见文字均可取词。

安装本轮包请明确选择 `ai-selection_0.1.12_amd64.deb`，不要用通配符误装历史高版本号旧包；退出旧后台再执行 `ai-selection --settings --debug`。

## 快速使用与 API Key

安装后从托盘退出旧进程，再执行 `ai-selection --settings`。在云端模式填写你自己的 API Key，点击“保存模型配置”；成功后点击“测试已保存的云端配置”，再用鼠标重新选择文本，点击 AI 入口和技能。

保留0.1.5的浏览器异步选区修复：释放后同一候选最多等待1200ms，仍需本次新鲜选区和来源/策略检查。DDE原生监听兼容源与编辑器视口修复保留；请明确安装`ai-selection_0.1.11_amd64.deb`，退出旧后台后重启。历史浏览器故障见[浏览器故障记录](docs/design/08-browser-selection-verification.md)，早期错包与编辑器问题见[划词故障验证记录](docs/design/07-selection-capture-verification.md)。历史0.2.4代码更旧但数字更高，不按通配符选包。

点击 AI 入口后默认横向显示“解释 / 翻译 / 总结 / 扩写”，更多菜单提供“润色 / 问 AI / 对此应用隐藏 / 更多设置”。最左侧手柄可拖动，悬停提示“拖拽移动划词窗口”。结果完成后可复制、重新生成或继续问 AI；输入问题后点击发送或 Ctrl+Enter，不自动发送建议问题。追问携带当前选区会话已完成问答；重新生成替换最近一轮，不累积旧版本。新选区或关闭面板即清空临时会话。

结果窗可通过原生标题栏拖动、最小化和任务切换；普通外部点击不再销毁当前只读结果。托盘或设置中的“恢复当前结果”可找回被遮挡、最小化或移出屏幕的窗口；显式关闭、新选区确认、X11断连或策略变更后不恢复旧会话。设置支持“跟随系统 / 简体中文 / English”，保存语言后退出并重启生效；隐藏应用列表显示应用名称及可执行路径，按路径逐项恢复。

取词优先AT-SPI；缺少事件时保留同安全控件范围变化及安全PRIMARY后备。接口缺失时可走独立PRIMARY兼容路径，标记控件隐私未核实并在发送模型前确认；明确安全拒绝不降级。所有PRIMARY均须本次owner更新、时间戳新鲜、PID与前台同进程或子进程；不读CLIPBOARD、不模拟Ctrl+C。无新鲜PRIMARY的宿主仍可能不支持。

API Key输入框使用密码掩码；成功保存后清空输入框，不自动回显已存Key。云端地址填写完整Responses接口（默认 `https://sectoken.cqcyht.com/v1/responses`），模型名不能为空。仅填首页、`/v1`或`/chat/completions`不能用于当前Responses适配器；校验失败时尚未请求模型，不能据此判断Key有效性。设置只显示中性操作反馈，不展示存储实现。

API Key 按用户要求保存为 `~/.config/ai-selection/credentials.json`（遵循 `XDG_CONFIG_HOME`），明文文件权限0600、目录0700，不再使用密钥环。界面输入框留空保留原Key，可在设置中删除。不要分享、提交或把该配置写入日志；同UID进程、root与备份仍可读取。已有JSON直接读取；不自动迁移旧密钥环数据，仅存于密钥环的Key须重新填写。

## 文档入口

- [文档总览与维护规则](docs/README.md)：后续开发者与 AI 的统一入口。
- [整体架构与详细设计](docs/design/README.md)：需求矩阵、设计约束、验收及风险。
- [实现状态与接手指南](docs/design/06-implementation-status.md)：当前真实完成范围、偏差和后续任务。
- [UOS AI源码研究与方案增强](docs/design/13-uos-ai-technical-enhancement.md)：取词/写回/替换机制与待验证改进，未改变运行行为或启用回写。
- [原始需求与交互原型](docs/reference/README.md)：随源码保存的输入基线。

## 构建与验证

当前环境需 CMake、Ninja、GCC、Qt6 6.8、DTK6、AT-SPI2/GIO、XCB/XFixes/XRes、Xlib/XTest/XFixes 开发包（新增 `libx11-dev`、`libxtst-dev`、`libxfixes-dev`）及 Qt LinguistTools（`qt6-l10n-tools`、`qt6-tools-dev`），无libsecret依赖。

0.1.10还需`libfcitx5core-dev (>=5.1.12)`（及其config/utils开发依赖）构建随包插件；运行兼容写回需要Fcitx5。无需安装AI随航或修改系统无障碍设置。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j2
ctest --test-dir build --output-on-failure
python3 docs/design/validate_design.py
```

默认九组CTest不读取真实桌面，覆盖偏好、会话、菜单/结果界面、双语资源、模型协议和安全守卫。凭据测试仅操作临时目录合成数据，日志测试验证级别过滤、脱敏和请求生命周期。隔离桌面测试额外需要Xephyr、dbus-run-session、Python3和可连接的父X显示：

```sh
cmake -S . -B build -DSELECTION_ENABLE_DESKTOP_TESTS=ON
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

也可单独执行 `python3 tests/integration/run_desktop_checks.py --build build`。
安装 Deepin Editor、Firefox、Deepin Terminal、xdotool、gdbus、xprop 后可增加 `--real-hosts`，只在隔离显示中打开临时编辑器文档、本地网页与合成终端输出，验证实际选中文本；编辑器和Firefox额外通过产品代理/控制器检查可见的40×40 AI入口（不访问用户文档/浏览配置/终端）。
脚本只操作自动分配的嵌套 X 显示、私有总线和合成材料；私有总线仅允许启动 AT-SPI 服务，不自动启动桌面门户/FUSE。
真实宿主完整入口使用 XRecord 鼠标源，不再要求合成锁屏服务；DDE 专项测试使用鼠标替身。AT-SPI、XCB、DTK 和子进程为真实库/进程，不能等同五类真实应用已兼容。
可用`--real-hosts --host editor --host browser --host terminal`限定宿主，增加`--hosts-only`仅执行指定宿主回归，不计作完整CTest通过。0.1.6终端合成材料的双击/拖选完整入口已通过，不以此前局部探针代替当前证据；默认全宿主兼容仍未验收。

可单独运行`python3 tests/integration/check_dde_monitor.py --build build`检查当前真实DDE的代理注册身份和注销：代理仅连接一个空的私有X显示，绝不在真实桌面生成输入或取词。不查询或修改锁屏状态，不修改全局无障碍设置，也不验证锁屏自动暂停。

## Debian 打包

打包文件位于 `debian/`，使用 debhelper 13、CMake/Ninja 和 `3.0 (native)` 格式，版本为 `0.1.6`，不能附加 `-1` 等 Debian 修订号。安装构建依赖后，在项目根执行 `dpkg-buildpackage -us -uc -j8`；仅构建二进制包可增加 `-b`。

安装包包含 GUI、配套代理、登录自启动项、设置启动器和手册页。设置可关闭自启动，不注册系统服务。DTK6 依赖需要目标 DDE 软件源。版权归属和许可证尚待确认，当前 `UNRELEASED` 包不能据此直接对外分发。验证边界见[Debian 打包说明](docs/packaging.md)。

## 手动运行

```sh
./build/ai-selection
```

## 问题定位日志

应用诊断日志默认关闭，使用 `--log-level off|error|info|debug` 或 `--debug`（等价于debug）开启。参数只在当前进程有效，不保存到配置、自启动项；两种写法不能同时使用。日志逐行JSON写入stderr，包含时间/PID/组件/事件和安全错误码，不含Key、选区、问题、回答、URL或模型名。

```sh
# 已有后台实例：直接调高或关闭原进程和代理的日志
ai-selection --log-level debug
ai-selection --log-level off

# 需要文件时：先从托盘退出旧实例，再启动新实例并复现
umask 077
ai-selection --debug --settings 2> ai-selection-debug.log
```

**第二次运行的重定向不能收集原后台进程日志**；它们仍写入原进程的stderr（若桌面启动器接入journal，可按PID查询）。文件由调用者管理，不自动旋转，定位后关闭日志。Qt/DTK自身消息不受本应用日志开关控制。错误码、事件及安全收集方法见[诊断说明](docs/diagnostics.md)。

## 运行行为

- 默认后台取词开启并持久化开关，`--background` 用于登录自启动，`--settings` 唤出现有实例；不依赖锁屏服务，X11连接断开时暂停且不重放旧请求。
- 手动配置已经安装的 Ollama 模型名及本机 `http://127.0.0.1:11434/api/chat`；也支持 `[::1]`。不自动安装/下载模型，不把内网地址当成本机模型。
- 重新鼠标选择文本；点击AI入口和技能才请求模型，兼容选区须额外确认。云端仅接受HTTPS Responses接口，默认 `https://api.openai.com/v1/responses`、`gpt-5-mini`，可能产生API费用。只用新鲜AT-SPI或同源PRIMARY，不模拟复制、不读CLIPBOARD。
- 结果只允许完整成功后复制；已识别密码目标拒绝读取，兼容模式无法核实的控件须由用户检查引用。未认证目标始终无替换/插入，取词不赋予写入能力。
- 单应用隐藏按可执行文件路径保存，可逐项恢复；普通设置不含正文，独立凭据JSON包含API Key；当前不保存历史。
- 关闭设置窗口不退出应用；再次运行 `ai-selection --settings` 或用托盘打开，使用托盘或设置里的“退出应用”退出。

`--diagnostic-only --quit-after-ms 800` 仅用于启动冒烟验证：不注册全局候选、不读取选区、不请求模型。
测试探针/夹具只在 `BUILD_TESTING=ON` 时构建，安装仅包含两个产品可执行文件。

## 实现结构与接手

- `src/app`：DTK 窗口、临时选区会话、设置与进程管理。
- `src/ui`：四项菜单、更多分组、拖拽与结果/追问面板。
- `src/selection-agent`：DDE/X11 候选、X11连接/来源守卫、AT-SPI 工作线程，只读取词。
- `src/ai`：有界临时多轮会话、本机 Ollama NDJSON、云端 Responses SSE、限长、取消；完整自动回退 Router 尚未接入。
- `src/domain`、`src/ipc`：领域约束、回退守卫和私有长度前缀消息。
- `tests`：契约、IPC、本机 HTTP、隔离桌面回归，不调用真实模型。

设计变更与真实实现边界以 `docs/design/06-implementation-status.md` 为入口；修改产品行为时同步详细设计和对应验收用例。
不要把当前开发基线的临时简化固化为缩减首版需求。
