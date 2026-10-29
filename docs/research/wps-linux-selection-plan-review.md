# Linux/Xorg WPS取词调查与方案评审

日期：2026-10-29。产品基线：`43fb340`、0.1.11。状态：**调查完成后的建议，等待用户确认；不是已批准设计或兼容认证**。

后续进展：用户已批准“最小改动验证，再全面修改”；先执行V1安全读取时间线门槛，见[本轮范围与证据](wps-minimal-feasibility-validation.md)。此批准不等于完整方案或快照实现已验收；下文保留原研究时的背景。

用户最新要求：先调查Linux常规方案和GitHub实现，确定方案后才开发，禁止无方案修改代码。本次只读取代码、文档、已保存的无正文现场证据及软件包元数据；不修改生产代码/测试/运行配置，不安装加载项、不启动RPC、不操作真实文档、不请求模型。下面的流程是供评审的方案，不改变当前JSON合同、来源守卫或写回能力。

## 1. 先明确要解决的问题

目标是**用户在正常启动的Linux WPS里选中文本，系统级AI应用自动显示可点击入口**。不是由AI应用新建一个WPS实例，不是读取文件全文，不是模拟用户复制，也不是输入法读取周围文字。首个目标为已测版本的WPS文字正文；WPS表格、演示、WPS PDF必须分别列验收，不使用“WPS”三个字统包承诺。

当前系统包：`wps-office 12.1.2.28080.AK.preread.sw`。历史现场证据见[安装版记录](wps-primary-event-ordering.md)第4节：

1. WPS确实可以发布新鲜PRIMARY，Qt与产品XCB曾在同次手势取到一致的非空文字；不是缺少全部取词通道。
2. 管理外壳与正文分属不同进程；前一片已按真实父链和XRes实现双来源绑定，不能再重复把它当尚未修复的唯一原因。
3. 安装版曾在一次被测拖选中得到`PRIMARY_FRESH → primary-compat → selection.ready`，随即因选区工具条激活被撤销。另一些手势在读取完成前就失效，或没有及时得到新revision；需要分别看待。
4. 该工具条与正文同PID/leader，但无已验证的原文档关联。这些标记不能直接作为跨文档读取/写回许可。
5. 最终完整回归还有隔离桌面失败，尚未定位；不能用此前一次全绿覆盖，更不能把它当作生产代码已经可靠。

**因此必须区分：手势识别、选区文本获取、已获取内容的展示、宿主写回。把四者绑在同一“活动窗口必须不变”的状态下，会将已经取得的合法只读内容与失效的写回目标一起撤销。**这是对当前代码及现场记录的分析，不是说焦点变化前后可以无限读取。

当前入口相关代码：`src/selection-agent/agent.cpp`中的60ms读取启动、AT-SPI回调后来源复核、`ACTIVE_HOST_CHANGED`统一失效；`primaryselection.cpp`的owner/revision与异步转换；`x11selectionsource.cpp`的宿主/正文绑定。它们属于不同层，应先通过实验确定是哪一层阻断，不能一次放宽所有守卫。

## 2. 常规技术路线核对

| 路线 | 实际提供的能力 | WPS本机证据/限制 | 决策 |
| --- | --- | --- | --- |
| AT-SPI Text | 获取可访问文本对象的选区范围，再按范围取文本 | 现场正文返回目标不可用；需要宿主真正暴露正文Text，不是应用基于Qt就必然具备 | 保留优先路线，不单押它解决当前WPS |
| X11 PRIMARY | 从选区owner请求选中文字；与CLIPBOARD不同 | 已有同次新鲜正文正例；需要关联手势、X时间、owner与来源，并处理异步转换 | 普通安装WPS的首选修复方向 |
| Qt `QClipboard::Selection` | Qt对PRIMARY机制的封装 | 可作A/B对照与目标格式协商参考；不是新的正文接口，也不自动提供文档身份 | 不为换API重写后端，不等同换成Qt即修复 |
| XRecord/XInput2/selection-hook鼠标层 | 提供全局按下/移动/释放线索 | 鼠标事件本身没有文档选区正文 | 与文本通道配合，不单独当取词方案 |
| 模拟Ctrl+C、读CLIPBOARD并恢复 | 请求宿主复制当前选择 | 可能影响焦点/文档与剪贴板，异步owner、其他程序并发更新、富格式和剪贴板管理器使恢复并非无副作用 | 当前明确禁止；本轮不实现或暗中开启 |
| WPS宿主JS加载项 | 宿主内读取当前Selection并可接收Office事件 | 官方有Linux部署说明；版本/版本类型/实际加载与事件行为仍需本机验证 | 可靠文档语义的增强候选，不默认强制所有用户安装 |
| Linux WPS RPC/SDK | 由客户端控制WPS实例、订阅事件并读Selection | 有真实Linux示例；正常桌面已打开实例的可靠附着尚无充分证据 | 不选作系统级默认路线 |
| OCR/文件解析/输入法周围文字 | 分别是像素识别、整文件内容、输入上下文 | 都不等于当前精确文本选区；输入法提交是写回不是取词 | 不用于掩盖本问题，不扩大授权 |

官方依据：Qt说明X11的Selection/Clipboard分离及事件驱动特性[S1]；GNOME的接口明确要求`AtspiText`对象[S2]。辅助功能环境变量不保证正在运行的WPS画布突然出现Text接口。本次不改WPS启动参数或会话环境。

## 3. GitHub及本地参考实现

### 3.1 Crow Translate：Linux PRIMARY，不是Linux模拟复制

本地固定提交`3ee31549c37c3391d26e06bb2fd343079e8ad5e3`；`src/selection.cpp`的Linux分支直接读取`QClipboard::Selection`，Windows分支才备份剪贴板并发Ctrl+C[S3]。可借鉴Qt封装与翻译结果使用快照的思路，但该文件不提供当前WPS版本/多文档场景通过的证据。不得把Windows后备迁入本项目后称为原样采用Linux方案。

### 3.2 UOS AI：事件汇合后使用缓存

本地固定提交`7d3d6af0cc1b2ca0bd656df8762ac173db8e96cd`[S4]：

- `src/wordwizard/private/xclipboard.cpp`在PRIMARY变化时读文本并保存缓存；有WPS图片哨兵过滤，不是专有正文读取协议。
- `src/wordwizard/wordwizard.cpp`通过100ms定时器汇合鼠标释放和PRIMARY变化，使用该缓存显示入口；与本项目不断在异步AT-SPI之后重查当前活动宿主不是同一个生命周期。
- 100ms不是保证WPS全部事件都完成的规范常量；不能照抄固定延迟，更不能借鉴其日志输出正文或修改宿主PRIMARY的做法。
- 借鉴重点是**事件关联与只读内容缓存/展示分离**；本次没有运行UOS AI来认证真实WPS兼容。

### 3.3 selection-hook、Pot和GoldenDict的源码专项

详见并行调查的[GitHub源码证据](wps-linux-github-evidence.md)，已实际追踪Linux源码/锁定依赖：

| 项目 | 固定基线 | 可借鉴点与实际限制 |
| --- | --- | --- |
| selection-hook | `d8ac605db1b0a87f816f6fdfd880e054033737e5` | 有Linux原生实现，XRecord + XFixes + PRIMARY；无Linux Ctrl+C后备或内置浮窗。`wps.exe`兼容示例属于Windows，不是Linux WPS证据 |
| Pot | `594d32ede96acd106b0256deaa8bb440ffcdff40` | 锁定`selection 1.2.0`的Linux依赖读取PRIMARY；先取得文本副本，再聚焦译文窗。其2023年历史修复确曾模拟Ctrl+C，不能与当前代码混淆 |
| GoldenDict-ng | `c9487928bc66380851c38a3220db6af72358e32e` | Qt PRIMARY + 非激活小旗标；但点击才重读PRIMARY，不直接满足本项目冻结同次选区/来源要求，不照抄该点击重读行为 |

Pot issue #42最初是Linux WPS PDF取词失败；2023-05-12关闭后，2024-09-12仍有人反馈失败。它不能作为Writer正文或本机版本已解决的证据。Pot仓库检索时已于2026-09-07归档，也不宜将替换成它的依赖当作长期维护保证。

每个项目须分别核对操作系统分支、触发方式与结果窗口生命周期，不能把“支持划词”的README等同Linux/WPS正例。具体许可证、源码链接及不直接复用的风险以配套记录为准；本次没有引入这些项目代码。

### 3.4 pywpsrpc：能得到Selection.Text，但不等于能接管已有实例

固定提交`c930c7c19584b51d9d67e452321bbcd8da6f9190`[S5]。`examples/rpcwpsapi/embedded/demo.py`给出完整路径：创建RPC、设置`-x11embed`等启动参数、取得应用、注册`WindowSelectionChange`，回调先判断Start/End再读取`selection.Text`。这是“由客户端启动/管理的实例”正例，不是“任意已有桌面WPS”正例。

维护者在issue #64的2023-03-11答复中，没有给出已有实例附着API，建议尝试进程参数中的端口信息[S6]。这仅说明**公开证据不足**，不能扩大成“所有WPS版本绝对不能附着”；但也不能反向凭SDK存在`setWpsWid`就宣称attach成立。本次不尝试私有端口探测，不启动新实例，不接受协议或改用户进程。

本机包静态清单确有`librpcwpsapi_wpsqt.so`、`librpcetapi_wpsqt.so`、`librpcwppapi_wpsqt.so`，`readelf`显示文字RPC库依赖`libQt5CoreKso.so.5`。它们证明组件存在，不证明当前实例可连接或与Qt6主进程ABI适配。若以后采用，需独立评审版本与进程隔离。

SDK镜像`timxx/wpsrpc-sdk`固定提交`4c24464a9c0189443108be0996ee1cc4ad6545dd`的`include/common/wpsrpcsdk.h`带Kingsoft专门许可条款[S7]。pywpsrpc的MIT不能替代厂商SDK条款；本项目不复制或重分发这些库。

### 3.5 WPS JS加载项：官方宿主内路线，部署是硬前提

WPS官方说明加载项通过`window.wps`提供宿主交互，publish模式列出Linux安装目录，支持说明限定Linux企业版相应分支；还说明`jsplugins.xml`模式自12.1.0.16910起受限[S8]。本机版本号更新不等于已经验证版本类型/许可、加载项开放或所有接口可用。只发现`addons/jsapi`等库存在，不更改oem.ini、不安装发布清单。

官方客户端Selection文档给出Text、Type与文档窗口语义，并提醒折叠选区仍可能返回旁边字符[S9]。因此不能仅以`Selection.Text`非空判为选中，必须先验证范围/选择类型、原文档身份；也不能采用第三方示例的`trim()`破坏原始选区。

GitHub `lc2panda/wps-skills`固定提交`a82533662268b3245f93d8685bc45dffede048b6`的`wps-claude-assistant/main.js`有`Application.Selection.Text`读取，安装脚本有Linux目录分支[S10]。该代码证明宿主JS桥模式存在，但注释/模块多按macOS组织；本轮未见当前DDE/WPS版本的同场景验收，所以不能将跨平台安装脚本当Linux实测认证。不照搬其写入/远程控制能力。

另外，WPS WebOffice在线编辑文档也有`WindowSelectionChange`等事件，但与Linux桌面加载项不是同一运行环境[S11]。不可把网页SDK的事件表或在线PDF支持移植成当前桌面版本的承诺。

## 4. 建议选择：无插件主线与可选宿主增强

### A. 推荐主线：PRIMARY事件驱动获取 + 分离只读快照与实时目标

理由：本机普通启动的WPS已证实可提供PRIMARY，不需要换技术栈、接入Electron或控制WPS启动。应先消除“可读内容被自己的显示生命周期撤销”，再决定是否需要额外宿主通道。

供评审的数据流：

```text
真实左键手势 → 绑定宿主/正文、记录原始时间和generation
释放及同源新鲜PRIMARY事件汇合 → 启动一次有界异步文本转换
来源/owner/revision/隐私判定全部通过 → 形成不可变只读快照
快照 → AI入口/菜单/结果展示
实时宿主目标 → 独立失效；不得从快照恢复写回权限
```

关键边界：

1. 仍仅在用户本次手势及固定截止内读取，不监听到任意PRIMARY就长期缓存所有应用文本。不能读取旧owner、不相关应用或上一手势。
2. 事件到达即唤醒当前候选；在已允许的兼容路径中研究是否可避免“60ms后AT-SPI异步结束才开始PRIMARY转换”的额外延迟。AT-SPI严格路径仍保留，明确敏感/密码拒绝不能被并行PRIMARY结果覆盖；未通过所有判定的内容不能展示或请求模型。
3. 原始事件乱序、读取回包期间owner/revision变化、隐藏/锁屏/关闭、目标销毁或截止均保持终态；只有在源有效时完整取得并通过判定的内容才成为快照。不能以Qt回调先后认定物理发生顺序；晋升快照前必须处理待发失效通知并最终复核身份、owner/revision和会话，迟到回包不得晋升。原始事件时间、接收时间、转换完成与判定时间分开记录，具体实现可证明程度由V1验证，不假设上游已解决。
4. **待批准的行为变化**：快照形成后，非用户输入引起的活动窗口变化可只撤销实时目标，不必立刻清除已验证只读快照；随后外部点击/按键、新选区、滚动、Esc、锁屏、隐藏/禁用或来源销毁均关闭入口。入口应非激活显示，允许用户点击自身控件，不抢回WPS焦点。
5. 上一条不需要认定“该浮窗必属原文档”，也不允许切焦点后从新窗口继续读取。它是对**已获取内容展示政策**的明确调整，不是同PID白名单，不能自动带来Fcitx/认证替换许可。点击自身控件的输入目标必须可靠识别，不能将任意同PID窗口、短时间豁免或自动切焦点当成内部交互；新读取仍需新手势及完整来源守卫。
6. 若WPS工具条在快照完整形成之前就抢焦点，仍按当前源有效性要求拒绝。本方案不能承诺靠抢时间覆盖全部机器；应由下述实验决定是否足够，失败时不得反复延时或去掉来源检查。

这条主线会改变当前“活动宿主变化统一撤销选区”的合同，**必须用户评审通过后，先更新设计和用例再实现**。本次不改JSON合同、不新加状态类，也不把候选方案写为已实现。

### B. 增强路线：受控WPS JS选区桥

如果A在真实版本上无法稳定取得快照，或后续要求精确文档/范围语义，可选择宿主内加载项。先验证本机允许加载及事件能力，再设计“原文档/窗口会话 + 选区版本 + 选区类型/范围 + 限长文字”的只读桥；首次探针不提供任何写入、模型调用或整文读取。

桌面主程序仍为Qt/C++/DTK，只有宿主加载项使用JavaScript。桥必须认证发送方、会话/nonce、消息长度、顺序及取消，不能因为来自localhost就信任，也不能对任意网页暴露无认证取文接口。文本范围/窗口标识如何跨进程可靠映射必须实测，不能由插件自己声称的任意PID或字符串证明。

加载项可能需要用户部署和重启WPS，版本类型/企业许可也可能限制覆盖。任何安装/重启/配置修改都另行确认，不为验证影响当前文档。该路线不自动兼容WPS表格、演示或PDF，也不意味着已实现原子替换。

### C. 不选择的默认方案

- 不改用RPC控制启动WPS，替代用户正常桌面使用；只有已有实例附着得到厂商/可复现证据时才重开评估。
- 不引入“Linux模拟Ctrl+C总能取到”的静默后备。
- 不因selection-hook能监听鼠标，就把现有Qt取词后端整体推倒重来；Pot本次追踪路径是快捷键/HTTP触发，鼠标坐标用于摆放窗口，不把它误称内置全局划词手势监听。
- 不继续只增加60ms/100ms/1200ms等待值；无接口或源已失效不是等待不足。

## 5. 先验证、后开发的门禁

以下是**待用户同意后**执行的技术实验与验收计划；本轮没有运行它们。临时探针与生产实现分开，源/正文仍不写日志。

| 验证 | 要回答的问题 | 通过标准/失败后的决策 |
| --- | --- | --- |
| V1 同次事件时间线 | PRIMARY通知、开始转换、完成转换、AT-SPI判定和工具条激活各在何时 | 区分原始X时间/接收/转换完成/最终判定，处理队列中失效并作最终复核；证明是否存在完整安全读取窗口，不能凭回调先后猜测 |
| V2 快照生命周期隔离 | 为何ready后入口撤销；只撤销实时目标是否能稳定使用已验证内容 | 合成夹具先复现旧行为并失败；新行为正例通过，外部输入/锁屏/隐藏等负例仍通过 |
| V3 WPS正文真实手势 | A在实际版本是否足够，不是偶尔成功 | 拖选与双击各连续20次，入口可见至少2秒且可点击（无取消输入时）；记录每次成功数与失败阶段，不只挑成功样例 |
| V4 多文档/跨进程隔离 | 同应用两个文档是否混淆，切应用或旧owner是否被误读 | 合成文档正反例；未完成读取时切源拒绝，快照不产生任何写回租约，迟到回包不能复活 |
| V5 编码/非文本选择 | 空选区、图片、表格、中文/emoji、多段文字是否正确 | 确认真实文本范围及原文保真；非文本不显示入口，选择类型不凭Text非空判断 |
| V6 JS桥能力（仅选B时） | 当前版本能否加载，能否稳定绑定原文档并读选区 | 用户批准的隔离合成材料；无重启已有WPS/修改用户配置的默认授权。能力未通过不开发完整桥 |
| V7 交付回归 | 是否确实是安装包在运行，旧后台与测试环境是否混用 | 修复隔离桌面不稳定；定向和全量回归通过，再构建deb、系统安装、核对GUI/agent及真实WPS入口 |

V3的2秒只是观察窗口，不是建议把产品入口强制定时关闭；应保持到相应关闭事件。表格/演示/PDF分别制定其选区语义与测试材料，不纳入本轮“文字正文通过”统计。对于真实用户文档不执行写入/替换或测试模型。

## 6. 结论与需要确认的唯一设计选择

建议**先选择A：保留Xorg/Qt/C++技术栈，验证事件驱动PRIMARY读取，并将已验证只读快照的展示与实时宿主目标失效分开**。B作为A无法稳定覆盖时的宿主增强，不将RPC或模拟复制作为默认后备。

需要用户确认的是：是否接受第4节A的明确生命周期变化——已经在有效来源下完整取得的只读选区，不因之后单纯的非用户焦点变化立即消失；实时目标和写回权限仍即时撤销。未批准前停止于调查/方案，不开发或安装新程序。

## 7. 一手来源索引与调查边界

- S1 [Qt QClipboard：X11与Selection说明](https://doc.qt.io/qt-6/qclipboard.html)。在线最新Qt文档仅用于稳定API语义，不把页面版本当本机Qt版本。
- S2 [GNOME AT-SPI Text.get_selection](https://gnome.pages.gitlab.gnome.org/at-spi2-core/libatspi/method.Text.get_selection.html)。
- S3 [Crow Linux/Windows分支](https://github.com/crow-translate/crow-translate/blob/3ee31549c37c3391d26e06bb2fd343079e8ad5e3/src/selection.cpp)。
- S4 本地UOS AI仓库实际origin为`Debian13-dde-v25/uos-ai`，不假定该提交在上游仓库也可访问：[XClipboard](https://github.com/Debian13-dde-v25/uos-ai/blob/7d3d6af0cc1b2ca0bd656df8762ac173db8e96cd/src/wordwizard/private/xclipboard.cpp)；[事件汇合与展示](https://github.com/Debian13-dde-v25/uos-ai/blob/7d3d6af0cc1b2ca0bd656df8762ac173db8e96cd/src/wordwizard/wordwizard.cpp)。来源可能为本地维护分支，结论只覆盖这个固定源码，不代表UOS正式发布版验收。
- S5 [pywpsrpc嵌入示例](https://github.com/timxx/pywpsrpc/blob/c930c7c19584b51d9d67e452321bbcd8da6f9190/examples/rpcwpsapi/embedded/demo.py)；[Selection绑定声明](https://github.com/timxx/pywpsrpc/blob/c930c7c19584b51d9d67e452321bbcd8da6f9190/sip/rpcwpsapi/Selection.sip)。
- S6 [pywpsrpc issue #64：已有实例](https://github.com/timxx/pywpsrpc/issues/64)。历史维护者答复，不当作当前厂商绝对承诺。
- S7 [WPS RPC SDK头文件与许可](https://github.com/timxx/wpsrpc-sdk/blob/4c24464a9c0189443108be0996ee1cc4ad6545dd/include/common/wpsrpcsdk.h)。
- S8 [WPS官方客户端加载项开发/部署](https://open.wps.cn/documents/app-integration-dev/wps365/client/wpsoffice/wps-integration-mode/wps-addin-development/wps-addin-development-instructions)。
- S9 [WPS官方客户端Selection对象](https://open.wps.cn/documents/app-integration-dev/wps365/client/wpsoffice/jsapi/wps/Selection/obj)。
- S10 [wps-skills宿主JS读取](https://github.com/lc2panda/wps-skills/blob/a82533662268b3245f93d8685bc45dffede048b6/wps-claude-assistant/main.js)；[安装脚本](https://github.com/lc2panda/wps-skills/blob/a82533662268b3245f93d8685bc45dffede048b6/scripts/install.sh)。
- S11 [WPS在线WebOffice事件机制](https://open.wps.cn/documents/app-integration-dev/docs-center/online-preview-edit/web/events)，仅用于区别产品边界，不作为Linux桌面事件能力证据。

GitHub文件固定提交，官方动态文档注明本次检索日期。GitHub侧其他项目证据在配套记录单独列明。网络工具agent-reach已按技能启动，但其固定Python运行时下载重试后失败；本机无gh，采用内置网页检索、官方GitHub REST/raw与本地已有仓库交叉核对，没有安装替代工具或读取登录凭据。部分GitHub API遇到403/网络失败，标为未核实而不补写想当然结论。

本报告不是完整实现设计，不覆盖替换、模型或PDF接口，也不宣布WPS取词已修复。若批准A，再形成实现级状态/IPC/守卫设计，更新需求矩阵及JSON合同，然后先写失败回归再开发。
