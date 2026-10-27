# UOS AI 划词写回／替换／插入源码审计

## 1. 结论与研究边界

- 审计日期：2026-10-27。源码根目录：`/home/wzx/uos-ai`；核对 HEAD 为 `7d3d6af0cc1b2ca0bd656df8762ac173db8e96cd`，审计前后该仓库工作树均干净。
- 本文以本地一手源码和调用点检索为依据，未生成知识图谱或安装工具；取词主线另记录Graphify启动条件的限制。
- 仅静态只读分析：没有运行应用、构建、宿主测试、操作用户桌面、连接输入法 D-Bus 或读取用户剪贴板；没有联网。所有“可确认”均指源码行为，不代表该路径在实际宿主上验证成功。
- 范围是 `src/wordwizard` 的结果写回及必要的 D-Bus、Fcitx、AT-SPI、语音调用来源、构建和授权说明。取词和事件研究由主线负责，本文不重复展开；不分析 `plugin-aibar` 的独立功能。
- **明确结论：本基线不能直接支撑本项目“非输入法＋条件原子事务”的写回约束。** 划词和写作窗的实际按钮只将 `m_reply` 提交到 Fcitx 当前输入上下文，没有原目标／原选区／版本条件和宿主事务确认；AT-SPI 写函数虽存在，但是独立的分步删除、插入实现，全仓符号检索未发现外部调用，不是已接通的划词替代写回方案。证据见 E01–E14。
- 本文是[设计增强](../design/13-uos-ai-technical-enhancement.md)、D15／ADR-026／T31的研究依据，**不表示增强项已实现或已完成宿主验收**；本轮没有修改产品运行代码或版本。

### 证据约定

下文 `src/...`、`plugin-fcitx/...`、`CMakeLists.txt`、`debian/...` 均相对 **`/home/wzx/uos-ai`**；`本项目/...` 相对 **`/home/wzx/ai-selection`**。每个 `路径:行号` 是准确的证据起点，必要时列出多个起点，不以函数存在代替调用或宿主验证。“推断／风险”表示由源码机制推出的待验证情形。

## 2. 最关键调用链

### 2.1 划词结果窗：标为 Paste to Text，并非独立 Replace／Insert 协议

1. 划词功能信号连接到 `WordWizard::onFunctionTriggered`：`src/wordwizard/wordwizard.cpp:270`；普通技能分支发出 `sigToLaunchAiQuick(wizardtype, m_clipText, cursorPos, isCustom)`：`src/wordwizard/wordwizard.cpp:676`。此处传文本和显示位置，不传可写宿主身份或条件事务。
2. `Application` 接收信号并创建结果窗：`src/application.cpp:331` → `src/application.cpp:432` → `src/application.cpp:287`；调用 `setQuery`，保存 `m_query`、`m_pos`：`src/wordwizard/gui/aiquickdialog.cpp:658`。
3. 结果逐步累积至 `m_reply`，生成结束后恢复结果操作按钮：`src/wordwizard/gui/aiquickdialog.cpp:1513`、`src/wordwizard/gui/aiquickdialog.cpp:1535`。这里确认的是生成／展示流程结束，**不是宿主编辑成功**。
4. `m_replaceBt` 实际文案为 **Paste to Text**：`src/wordwizard/gui/aiquickdialog.cpp:316`；点击接入 `onBtClicked`：`src/wordwizard/gui/aiquickdialog.cpp:590`。
5. 点击后首次使用只展示“重启输入法”教程并记录配置：`src/wordwizard/gui/aiquickdialog.cpp:897`；后续检查 `WordWizard::fcitxWritable()`，否则提示未选中输入框；通过后直接 `commitString(m_reply)`：`src/wordwizard/gui/aiquickdialog.cpp:918`、`src/wordwizard/gui/aiquickdialog.cpp:931`。
6. `FcitxInputServer::commitString` 只把一个字符串发给会话总线方法 **PaddingString**，返回异步 `QDBusPendingReply<bool>`：`src/dbus/fcitxinputserver.h:51`；连接会话总线见 `src/dbus/fcitxinputserver.cpp:8`。
7. 插件端在调用到达时选择输入上下文：Fcitx4 的 `FcitxInstanceGetCurrentIC` → `FcitxInstanceCommitString`：`plugin-fcitx/fcitx4/bus.cpp:120`；Fcitx5 的 `lastFocusedInputContext` ＋ `hasFocus` → `ic->commitString`：`plugin-fcitx/fcitx5/uosai.cpp:344`。

**可确认的源码终点**是调用外部 Fcitx API；实际宿主如何处理选区、是否替换原文、Undo 是否合并一次，已超出本仓库能证明的边界。不能把“提交一次字符串”写成“在原选区完成一次原子替换”。`WordWizard::onInsertBtnClicked`／`onReplaceBtnClicked` 本身还是空函数，并无调用点：`src/wordwizard/wordwizard.h:78`、`src/wordwizard/wordwizard.h:79`。

### 2.2 无选区写作窗：隐藏后等待 200ms，再提交到届时焦点

无选区且可写时由快捷入口显示写作窗：`src/wordwizard/wordwizard.cpp:693`。写作窗显示时主动 `activateWindow()`：`src/wordwizard/gui/aiwriterdialog.cpp:600`。结果按钮同样叫 Paste to Text，点击连接见 `src/wordwizard/gui/aiwriterdialog.cpp:306`、`src/wordwizard/gui/aiwriterdialog.cpp:459`。

非首次点击执行 `setVisible(false)`，延迟 **200ms** 调用 `fillToText`：`src/wordwizard/gui/aiwriterdialog.cpp:842`。后者只检查全局 Fcitx 可写布尔值，发 `commitString(m_reply)` 后关闭自身：`src/wordwizard/gui/aiwriterdialog.cpp:1251`、`src/wordwizard/gui/aiwriterdialog.cpp:1282`。

**推断／风险：**这是依赖窗口管理器／输入法恢复焦点的时序方案，不是按保存的 XID／控件令牌恢复原目标。200ms 是等待，不是事务超时；期间切换到第三方输入框可能改变提交对象，是否复现必须隔离宿主验证。

### 2.3 AT-SPI：存在写入实现，但不能连成已使用的划词或语音回写链

`AtspiDesktop::atspiInsertText` 声明及 `IatAnsType` 枚举：`src/utils/compliance/atspidesktop.h:19`、`src/utils/compliance/atspidesktop.h:32`。实现步骤如下：

1. 只先检查缓存的 `m_AtspiEditableText`／`m_AtspiText` 非空：`src/utils/compliance/atspidesktop.cpp:69`。
2. 读取**调用时**选区第 0 项；范围非空便先删除：`src/utils/compliance/atspidesktop.cpp:78`、`src/utils/compliance/atspidesktop.cpp:83`。
3. NoPgs 非空正文或 PgsApd：读取当前 caret，随后 `doInsertText`：`src/utils/compliance/atspidesktop.cpp:86`。
4. PgsRpl：删除 `[m_insertCaretOffset, 当前caret)`，设置 caret，再插入新正文：`src/utils/compliance/atspidesktop.cpp:96`。
5. `doInsertText` 的 GTK 分支传 UTF-8 字节长度并单独设置 caret；非 GTK 分支传 `QString::length()`：`src/utils/compliance/atspidesktop.cpp:56`。
6. 函数忽略 `finish`；底层编辑和光标 API 的返回值均未检查，错误参数传 `nullptr`，最后返回 `true`：`src/utils/compliance/atspidesktop.cpp:71`、`src/utils/compliance/atspidesktop.cpp:105`。

**调用来源核查结果：**对全部 Git 跟踪内容执行 `git grep -n -E 'atspiInsertText|doInsertText|getSelectedContext'`，只命中本类声明、定义及 `atspiInsertText` 内部对 `doInsertText` 的调用；未找到 `atspiInsertText`／`getSelectedContext` 的外部调用点。`src/audiowizard/audioaiassistant.cpp:75` 确有启动 `AtspiDesktop` 的代码，但**启动监听不等于使用其写接口**。只能称其为“带语音式枚举的、在本基线未见接线的写实现”，不能宣称语音或划词实际通过它编辑宿主。

`getSelectedContext` 是同一缓存对象上的读取接口，带 PID 相等检查：`src/utils/compliance/atspidesktop.cpp:334`；它既未被此写函数调用，也未形成版本、范围或事务授权。本文不展开其取词逻辑。特别是写函数并没有复用这里的 PID 条件。

### 2.4 语音真实调用：仍是 Fcitx，不是上述 AT-SPI 写接口

`AudioAiassistant::speechToText` 检查 `fcitxWritable` 后创建 `IatWidget`，失败状态有 500ms 单次延迟检查：`src/audiowizard/audioaiassistant.cpp:144`。识别模型信号连接到 `IatWidget::onTextReceived`：`src/audiowizard/gui/iatwidget.cpp:292`。

- **V23：**`onTextReceived` 调 `commitToPreEdit(text)`：`src/audiowizard/gui/iatwidget.cpp:497`；Fcitx5 插件操作最后聚焦上下文的预编辑区：`plugin-fcitx/fcitx5/uosai.cpp:383`。关闭语音窗调用 `setPreEditOn(false)`：`src/audiowizard/gui/iatwidget.cpp:322`；插件在关闭预编辑时会取出预编辑正文、重置面板并 `commitString(preedit)`：`plugin-fcitx/fcitx5/uosai.cpp:363`。因此该路径的“关闭”不应被理解为撤销全部输入。
- **非 V23：**新识别正文不是旧正文前缀时，按旧 `m_text.length()` 次数逐个 `deleteChar`，再提交新正文；否则只提交增量：`src/audiowizard/gui/iatwidget.cpp:500`。Fcitx4 `DeleteChar` 用 **XTest 合成 Backspace**：`plugin-fcitx/fcitx4/bus.cpp:104`；Fcitx5 的同名操作则是 `deleteSurroundingText(-1, 1)`：`plugin-fcitx/fcitx5/uosai.cpp:353`。

上述逐字删除／预编辑是**语音路径**。划词结果按钮只调用 PaddingString，不能把语音的 Backspace 行为错误归给划词替换，也不能以预编辑存在证明划词具有原子事务。

## 3. 核心证据表

| 编号 | 可由本地源码确认的事实 | 精确证据 | 判断边界／推断 |
| --- | --- | --- | --- |
| E01 | 划词按钮提交的唯一业务参数是 `m_reply`，无 Replace／Insert 动作、目标或范围参数 | `src/wordwizard/gui/aiquickdialog.cpp:931`；`src/dbus/fcitxinputserver.h:51` | 无法在此协议表达“只对捕获时原选区替换”或“保留选区并在原 caret 插入” |
| E02 | Fcitx4 使用当前 IC；Fcitx5 使用最后聚焦且仍有焦点的 IC | `plugin-fcitx/fcitx4/bus.cpp:120`；`plugin-fcitx/fcitx5/uosai.cpp:344` | 是执行时焦点路由，不是捕获时控件／文档／选区绑定；误写窗口为待测风险 |
| E03 | 全局可写标记初始为 true，FocusIn／Out 仅改布尔值；焦点信号无目标参数 | `src/wordwizard/wordwizard.cpp:45`；`src/wordwizard/wordwizard.h:131`；`src/dbus/fcitxinputserver.h:79`；`plugin-fcitx/fcitx5/uosai.cpp:496` | 不是启动服务可用性验证，也不是控件可编辑、非密码、非只读或原目标证明 |
| E04 | Quick 窗设 `WindowDoesNotAcceptFocus`；按钮的 `setNotAcceptFocus` 只设置自定义成员 | `src/wordwizard/gui/aiquickdialog.cpp:126`；`src/wordwizard/private/transbutton.h:24`；`src/wordwizard/private/transbutton.cpp:95` | 窗口级有不抢焦点意图；自定义成员用于绘制，不能单凭名字推断设置了 Qt FocusPolicy 或锁定宿主 |
| E05 | Quick 的动态可写显示更新处于 `if (false)`；初次教程可强制显示写按钮；V25 还做可写标记 OR 合并 | `src/wordwizard/gui/aiquickdialog.cpp:130`；`src/wordwizard/gui/aiquickdialog.cpp:1279`；`src/wordwizard/gui/aiquickdialog.cpp:1755` | 可见按钮不是新鲜写权限；点击时虽重查全局布尔值，仍不能解决目标竞态 |
| E06 | Writer 激活自身；写回前隐藏并等 200ms；发送后立即关闭，不等待编辑结果 | `src/wordwizard/gui/aiwriterdialog.cpp:610`；`src/wordwizard/gui/aiwriterdialog.cpp:860`；`src/wordwizard/gui/aiwriterdialog.cpp:1282` | 没有可确认的原窗口恢复 ACK；不能把关闭窗口当写入成功 |
| E07 | 客户端声明 `QDBusPendingReply<bool>`，插件 PaddingString 都没有输出参数；两处 UI 均丢弃异步返回 | `src/dbus/fcitxinputserver.h:51`；`plugin-fcitx/fcitx4/bus.cpp:21`；`plugin-fcitx/fcitx4/bus.cpp:124`；`plugin-fcitx/fcitx5/uosai.cpp:151`；`src/wordwizard/gui/aiquickdialog.cpp:931`；`src/wordwizard/gui/aiwriterdialog.cpp:1283` | 源码可见接口返回签名不匹配；具体 Qt 错误表现未运行验证。即使 D-Bus 空回复成功，也不是宿主文本确认 |
| E08 | 两个写回按钮及代理／插件编辑函数没有事务 ID、版本条件、幂等结果或撤销令牌，也未消费成功后的写权限 | `src/dbus/fcitxinputserver.h:51`；`plugin-fcitx/fcitx4/bus.cpp:120`；`plugin-fcitx/fcitx5/uosai.cpp:344`；`src/wordwizard/gui/aiquickdialog.cpp:897`；`src/wordwizard/gui/aiwriterdialog.cpp:1251` | 范围限定于已审计写链；单次输入法提交不等于条件原子编辑。Quick 连点可能重复提交，待测 |
| E09 | 写链没有应用层编辑截止、PendingCallWatcher、宿主结果回读或 Applied／Rejected／Unknown 分型；Writer 的 200ms 只是定时触发 | `src/dbus/fcitxinputserver.h:51`；`src/wordwizard/gui/aiquickdialog.cpp:918`；`src/wordwizard/gui/aiwriterdialog.cpp:860`；`src/wordwizard/gui/aiwriterdialog.cpp:1282` | 不声称 Qt／D-Bus 底层永不超时；这里只能确认应用没有处理写回超时／不确定结果 |
| E10 | “Cancel”恢复本地结果备份；Quick 关闭取消模型请求，不取消已发出的宿主写入 | `src/wordwizard/gui/aiquickdialog.cpp:946`；`src/wordwizard/gui/aiquickdialog.cpp:732`；`src/wordwizard/gui/aiwriterdialog.cpp:878` | 模型取消／本地结果恢复不是宿主 Undo；宿主原生 Undo 的实际粒度未验证 |
| E11 | 划词／Writer 写回函数不经剪贴板或 Ctrl+V；Copy 则显式设置系统剪贴板 | `src/wordwizard/gui/aiquickdialog.cpp:931`；`src/wordwizard/gui/aiquickdialog.cpp:1319`；`src/wordwizard/gui/aiwriterdialog.cpp:1283`；`src/wordwizard/gui/aiwriterdialog.cpp:1068` | 只能确认受审计写链无直接剪贴板操作，不能宣称宿主写入后 PRIMARY 状态不变；Copy 未见保存恢复 |
| E12 | AT-SPI 是选区删除、可能再次删除、插入与设置 caret 的多个调用；未检查返回值，最终 true | `src/utils/compliance/atspidesktop.cpp:78`；`src/utils/compliance/atspidesktop.cpp:96`；`src/utils/compliance/atspidesktop.cpp:56`；`src/utils/compliance/atspidesktop.cpp:105` | 明确不是本实现保证的原子事务；删除成功而插入失败可能丢失原文，无回滚保障 |
| E13 | AT-SPI 缓存由焦点事件替换，窗口停用／销毁时按应用名清理；写函数只检查指针，未做 PID／版本／原范围守卫 | `src/utils/compliance/atspidesktop.cpp:168`；`src/utils/compliance/atspidesktop.cpp:203`；`src/utils/compliance/atspidesktop.cpp:69`；`src/utils/compliance/atspidesktop.h:51` | 缓存不是一次性目标租约；写函数也未锁定与后台缓存更新的共享状态，接通后有竞态风险，未做动态复现 |
| E14 | AT-SPI 写接口全仓未见外部调用；语音确实启动 AT-SPI 监听，但识别正文直接经 Fcitx 写入 | `src/utils/compliance/atspidesktop.h:32`；`src/utils/compliance/atspidesktop.cpp:69`；`src/audiowizard/audioaiassistant.cpp:75`；`src/audiowizard/gui/iatwidget.cpp:487` | “无外部调用”是全 Git 跟踪符号检索结果，不是对动态二进制或外部项目的全称判断 |
| E15 | X11 与 atspi-2 为主程序构建依赖；非 Wayland 工厂返回 XClipboard／xEventMonitor | `src/CMakeLists.txt:21`；`src/CMakeLists.txt:27`；`src/wordwizard/private/baseclipboard.cpp:20`；`src/wordwizard/private/basemonitor.cpp:19` | 有 Xorg 实现路径，不能因此证明任意 Xorg 宿主可写；不重复展开取词时序 |
| E16 | V20 构建 Fcitx4；V23 构建 Fcitx5；V25 不进入这两个插件分支，而客户端非 V23 分支仍选 Fcitx4 服务名 | `CMakeLists.txt:86`；`CMakeLists.txt:167`；`plugin-fcitx/CMakeLists.txt:1`；`src/dbus/fcitxinputserver.h:17` | V25 的配套服务可能来自系统或其他交付，当前文件不足以确认；不能以有 V25 UI 代码宣称写回完整可用 |
| E17 | `debian/copyright` 只有 Format、Upstream-Name 两个字段，没有明确许可授予 | `debian/copyright:1`；`debian/copyright:2` | 仅记录该文件事实，不推定整个项目为任何许可证，也不据此断言不存在其他授权关系 |

### 剪贴板边界补充

`XClipboard::setClipText`／`clearClipText` 只是改缓存字符串：`src/wordwizard/private/xclipboard.cpp:35`、`src/wordwizard/private/xclipboard.cpp:40`，不能把名字中的 clipboard 误读为系统剪贴板写回。另一方面，此类对图片占位符会显式清除 `Selection`：`src/wordwizard/private/xclipboard.cpp:20`；因此“整个应用绝不改 PRIMARY”也不成立。以上仅为区分写回副作用，不重复研究选区捕获。

## 4. 与本项目约束的对照及风险

本项目禁止引入输入法或模拟复制粘贴、禁止未认证宿主启用替换／插入：`本项目/AGENTS.md:5`、`本项目/AGENTS.md:9`。当前条件编辑设计要求稳定目标、原 caret、版本、宿主事务和结果确认：`本项目/docs/design/02-detailed-design.md:273`、`本项目/docs/design/02-detailed-design.md:275`、`本项目/docs/design/02-detailed-design.md:291`。

| 项目要求 | UOS AI 本基线可证明的机制 | 结论 |
| --- | --- | --- |
| 非输入法 | 两个结果写按钮均依赖 Fcitx PaddingString，首次使用要求重启输入法；语音也复用该服务（E01、E06、E14） | **不满足**；不能仅抽掉 UI 教程后称为与输入法无关 |
| 捕获时窗口／控件／文档／范围绑定 | 写入只传字符串；插件执行时取当前／最近焦点；AT-SPI 只是缓存接口和 caret（E01–E03、E13） | **不满足**；窗口同 PID、控件切换、延迟后目标变化均无条件绑定 |
| Replace／Insert 明确语义 | 共用 Paste to Text；两个命名明确的静态入口为空；AT-SPI 进入任何分支前可能先删选区（2.1、2.3） | **不满足**；不能把宿主输入法自然替换选区等同独立插入契约 |
| 条件原子事务 | Fcitx 没有版本和范围条件；AT-SPI 显式分步 delete／insert（E08、E12） | **不满足**；即使某宿主一次 commit 恰好可一次撤销，也不证明提交前条件原子成立 |
| 剪贴板无回写副作用 | 受审计按钮走输入法而非粘贴；Copy 显式改剪贴板（E11） | 可借鉴“分离 Copy 与直接编辑”，但不能以输入法替代本项目认证桥 |
| 撤销、超时与结果确认 | 丢弃异步回复，插件无 bool 输出，无宿主 ACK／幂等账本；Cancel 是模型／本地状态（E07–E10） | **不满足**；不能证明 Applied、无变化拒绝或安全重试 |
| Xorg | X11 依赖、Xorg 工厂和 Fcitx4/XTest 路线存在；V25 配套分支有缺口（E15、E16） | **仅证明静态路径存在**，不是本项目 Xorg 条件事务的可用实现 |

### 优先风险

1. **误目标／越权写入（高）：**只按焦点提交，布尔值不是原目标权限；Writer 隐藏后的 200ms 扩大切窗窗口。依据 E01–E06；是机制风险，不是已观察到的用户文档破坏。
2. **AT-SPI 非事务丢文（高）：**delete 成功、insert 失败没有恢复；`atspi_text_get_selection` 返回后直接解引用而没有空指针检查，先删除还发生在 NoPgs 空正文／未知 pgstype 分支判断之前。依据 `src/utils/compliance/atspidesktop.cpp:78`、`src/utils/compliance/atspidesktop.cpp:86`、`src/utils/compliance/atspidesktop.cpp:105`。这些是潜在接线风险，**不是已接通划词路径的现发故障**。
3. **结果未知与重复提交（高）：**界面不消费异步结果、无写操作令牌消费；服务回复与宿主结果没有绑定。依据 E07–E09；不要自动重试或用“没报错”提示成功。
4. **偏移／Unicode 修正（中高）：**GTK 与非 GTK 的 insert 长度分支不同，caret 使用 `QString::length()`，语音回退又按旧字符串长度重复 Backspace。依据 `src/utils/compliance/atspidesktop.cpp:56`、`src/audiowizard/gui/iatwidget.cpp:500`。UTF-8 字节、UTF-16 单元、宿主字符／字素语义是否一致需验证，本文不武断认定所有中文或 emoji 必然损坏。
5. **正文日志（高，禁止借用）：**Quick `setQuery` 直接输出 query，语音结束日志输出识别正文；AT-SPI 调试开关为 false，但其 PgsRpl 调试语句含正文。依据 `src/wordwizard/gui/aiquickdialog.cpp:660`、`src/audiowizard/gui/iatwidget.cpp:513`、`src/utils/compliance/atspidesktop.cpp:20`、`src/utils/compliance/atspidesktop.cpp:102`。未核验实际日志配置或已有日志；只确认代码含相应语句，不复制到本项目。

## 5. 可借鉴与禁止照搬

### 可以借鉴的思路（只提炼，不复制生产代码）

- 明确区分“复制结果”和“写入宿主”的用户动作，生成阶段禁用结果操作按钮；但能力显示必须换成本项目的新鲜认证结果，而非 Fcitx 布尔值。参见 E05、E11、`src/wordwizard/gui/aiquickdialog.cpp:1740`。
- Quick 不激活窗口的 UI 意图可供体验评审，不能取代提交时目标校验；写作窗会主动抢焦点这一差异应纳入测试。参见 E04、E06。
- 对输入能力缺失给出可理解提示的交互思想可借鉴，**不沿用“重启输入法”修复方案**。参见 `src/wordwizard/gui/aiquickdialog.cpp:900`、`src/wordwizard/gui/aiwriterdialog.cpp:1254`。
- 把 AT-SPI 分步编辑作为反例建立故障注入用例；不要将已有接口重新包装成安全适配器。参见 E12、E13。

### 禁止直接移植的部分

- Fcitx 插件、当前焦点 PaddingString、预编辑及 Backspace 修正链：违反非输入法边界，也没有捕获目标事务。参见 E01、E02、2.4。
- AT-SPI “删除再插入”、不检查底层结果却返回 true、缓存句柄即授权、用延时赌焦点：不能满足本项目 D07，参见 E06、E12、E13。
- 以按钮可见、EditableText 存在、一次 D-Bus 调用、一次宿主 Undo 或单一夹具成功作为认证依据：均缺少完整条件事务证据。
- 正文日志、自动 Ctrl+Z、模拟复制粘贴、为演示跳过目标守卫、自动重试结果不明的编辑。正文日志依据第 4 节，其余是本项目的禁止性建议，不声称 UOS AI 本基线全部实施了这些行为。
- **不复制第三方生产代码，也不指定或推定其许可证。** `debian/copyright:1`、`debian/copyright:2` 只有 Format／Upstream-Name，不能作为明确许可授予；授权补充由后续独立确认，本文不做外网调查。

## 6. 建议验证列表（本次全部未执行）

以下只供后续设计及 T31 拆分使用，须在隔离 Xorg／私有总线／合成材料执行，经授权后才启动真实宿主，不操作用户桌面。

| 优先级 | 验证项 | 必须取得的证据／判定 |
| --- | --- | --- |
| P0 | 非输入法架构资格 | 不加载 Fcitx／不模拟键入粘贴仍有明确的宿主条件编辑接口；否则能力保持只读／复制，不开启替换插入 |
| P0 | 捕获目标固定 | 原窗口、同 PID 多窗口、多控件、切换第三应用、原窗口销毁／重建、文档换页后提交：只能编辑绑定目标，变化即无变化拒绝，不能跟随当前焦点 |
| P0 | 条件原子性 | 宿主同一事务内核对 revision、范围、caret 和权限并编辑；在检查与提交之间注入更改，证明拒绝且无副作用；两次 AT-SPI API 不算通过 |
| P0 | 结果确认／幂等 | Applied 必须有宿主确认；断总线、服务重启、提交后丢 ACK 必须落 OutcomeUnknown，不自动重试；同事务重发不重复编辑 |
| P0 | Replace／Insert 分离 | Replace 只改捕获范围；Insert 保留原选区，在捕获 caret 一侧插入；正反选择、原 caret 改变、空／只读／密码／终端目标均逐项拒绝或认证 |
| P0 | 撤销与失败无损 | 成功编辑有宿主原生撤销证据；中途失败不丢原文、不自动写全文恢复；UI Cancel、关闭、超时与宿主撤销分开记录 |
| P1 | Fcitx 原路径只作对照 | 需要时在隔离条件下验证 PaddingString 的真实 D-Bus 签名、无焦点、插件缺失、输入法重启与不同宿主行为；不能因此将它纳入本项目生产实现 |
| P1 | AT-SPI 未接线代码反例 | 只用合成宿主模拟空 selection、delete 成功而 insert 失败、空正文／未知 pgstype、缓存更新；记录副作用，不直接接入产品 |
| P1 | 中文／emoji／换行／富文本 | 明确宿主偏移编码和规范化行为，覆盖 UTF-8／UTF-16、代理对、组合字符、反向选择；不以 ASCII 成功代表中文可用 |
| P1 | 焦点／剪贴板／隐私 | 独立记录 Xorg 焦点迁移、PRIMARY 与 CLIPBOARD 前后状态，确认 Copy 是显式行为；普通日志不含输入／输出正文 |
| P1 | 构建交付与授权 | 单独核对 V20／V23／V25 的实际服务、插件交付及批准的授权材料；不以能编译或两个 copyright 字段替代许可与宿主验收 |

## 7. 静态核验与交接

- 已执行：HEAD／工作树核对；`git grep` 全跟踪内容检索写接口调用来源；逐行阅读上述按钮、代理、插件、AT-SPI 写实现及必要构建文件；指定文档的路径行号有效性与格式检查。
- 未执行：构建、测试、运行应用、D-Bus 调用、真实宿主输入、桌面／剪贴板操作、外网调查；无真实宿主成功声明。
- 唯一交付文件：`/home/wzx/ai-selection/docs/research/uos-ai-writeback-audit.md`。没有修改 `/home/wzx/uos-ai`、产品实现、设计基线、版本号或其他文件，没有提交。
- 给设计主线的最短结论：**可以借鉴交互分层和反例用例，不能借用现有 Fcitx／AT-SPI 机制完成“非输入法＋条件原子事务”认证。必须继续寻找受支持的宿主条件事务桥；未认证时保留只读／复制，并如实保留首版回写缺口。**
