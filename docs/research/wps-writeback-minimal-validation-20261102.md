# WPS Writer 写回/替换最小验证（2026-11-02）

最新结果见第6节：源码新构建和最终 deb 解包产品分别在真实临时 WPS DOCX 观察到一次完整 UI 写回替换。第2–5节保留此前的未验证/失败结果；尚不能用源码/解包产物通过替代安装版验收。

## 1. 验证范围

本轮验证当前 Xorg/DDE 环境下的“写回 / 替换”最小能力，区分三层结果：

1. Fcitx5 桥接和真实 Qt 输入宿主能否完成一次 `commitString()` 替换；
2. AI 划词 Controller 的确认、延迟、失效和一次性提交守卫是否有效；
3. 已安装产品从真实 WPS 选区、结果面板到写回按钮的完整 UI 链路是否能在本轮现场完成。

本轮不读取、输出或使用真实 API Key，不调用云模型，不写入用户真实文档，不读写用户桌面的 `CLIPBOARD`，不模拟复制粘贴。后续第5–6节仅在独立临时 DOCX 验证写回；结束关闭时 WPS 保存了该合成临时文件，详见第6.5节。Qt 宿主夹具只在私有显示中写入合成剪贴板哨兵，核对写回前后该哨兵不变。

## 2. 回归验证结果

环境为源码工作区 `/home/wzx/ai-selection`，构建目录为 `build/`，Xorg 会话使用隔离 X11/DBus 测试环境。

| 验证项 | 结果 | 证据 |
| --- | --- | --- |
| 全部 CTest | 通过，11/11 | `ctest --test-dir build --output-on-failure`，首轮 9.09 秒，文档更新后复跑 12.27 秒 |
| Agent 写回生命周期 | 通过，67/67 | `agent-wake-tests` |
| Controller 写回专项 | 通过，18/18 | `scope-controller-tests` 写回专项 |
| Fcitx5 真实插件 + Qt 宿主 | 通过 | `fcitx-host-tests`：选区替换、撤销、密码控件拒绝、CLIPBOARD 不变 |
| 设计约束 | 通过，59/59 | `python3 docs/design/validate_design.py` |

Controller 专项覆盖：默认 No 确认、WPS 只读兼容租约、约 200ms 延迟提交、提交前失效/取消、提交后超时、`COMMIT_SENT` 与 `OUTCOME_UNKNOWN` 终态、Agent 断连、迟到能力通知、旧事务重复写回拒绝。失焦返回 `TARGET_NOT_FOCUSED` 及重新聚焦后 `READY` 由真实 Fcitx5 + Qt 宿主夹具验证，不是 WPS 焦点认证。测试证明应用只发出一次 `FcitxCommit`，但不证明宿主返回了应用确认。

## 3. 真实 WPS 现场结果

当前桌面已有用户 WPS Writer 进程（`wps`/`wpsoffice`），打开的是用户文档。仓库现有真实宿主检查在发现任何 WPS 进程时主动终止并报告：

```text
RuntimeError: Refusing WPS test while another WPS process exists
```

因此本轮没有强行关闭用户 WPS，也没有在 `/home/wzx/桌面/` 下的文档中进行写回。此前已完成的真实 WPS 证据仍然有效：

- Fcitx5 `Capture → Check → Commit` 在 WPS Writer DOCX 选区上的实际替换机制通过；
- 同一 token 二次提交返回 `LEASE_INVALID`；
- 中文、emoji、换行和缩进可见保留；
- `COMMIT_SENT` 只代表 Fcitx 桥接受提交，不代表 WPS 返回 `Applied` 确认；
- 真实产品 UI 的“结果面板 → 默认 No 确认 → 隐藏 → 一次提交 → WPS 正文变化”仍未形成可信闭环。

## 4. 当前结论

当前门禁维持如下状态：

- **Fcitx bridge 机制：通过。**
- **真实 Fcitx5 + Qt 宿主替换：通过。**
- **Controller/Agent 写回守卫：通过。**
- **真实 WPS Writer 兼容提交机制：此前已通过。**
- **已安装 AI Selection 产品 UI 到 WPS 的写回 E2E：未验证。**
- **认证原子替换：未完成。**
- **独立插入：未完成。**

不能把本轮合成测试、`COMMIT_SENT`、历史桥接直调或 `writeback.capability available=true` 写成产品 UI 写回通过。下一次现场验证必须使用独立临时 DOCX，并在不存在其他 WPS 进程时启动；需要观察 WPS 正文选区实际变化，同时保留默认 No、一次性 token、失焦拒绝和 unknown 不重试证据。


## 5. 用户退出 WPS 后的现场续验（2026-11-02）

用户明确退出 WPS 后，本轮仅打开 `/tmp/ai-selection-writeback-e2e/validation.docx`，未使用用户真实文档、真实 API Key 或云模型。模型为回环地址 `http://127.0.0.1:18888/api/chat` 的合成 Ollama 夹具，固定回答“替换验证结果”。

### 5.1 构建与运行身份

- `cmake --build build -j2`、`dpkg-buildpackage -us -uc -j8` 完成，包内 CTest 11/11 通过，生成 `ai-selection_0.1.15_amd64.deb`。
- 本次 `sudo dpkg -i` 因没有可用的终端密码认证而退出，**未安装本轮新包**。后续现场运行 `/home/wzx/ai-selection/obj-x86_64-linux-gnu/ai-selection` 及同目录 Agent，不冒充系统 `/usr/bin` 安装版验收。
- 后续诊断改动重新构建了 `build/` 和 Debian 构建目录的 GUI/Agent，日志单测 13/13 通过。
- 自动化命令的后台子进程会被会话回收，改用持久 PTY 后才形成有效的产品运行证据；旧 `app-new.log` 不代表 PTY 进程输出。

### 5.2 有效现场观察

| 项目 | 结果 | 证据/边界 |
| --- | --- | --- |
| WPS Writer 精确来源识别 | 通过 | `EMBEDDED_DOCUMENT`、`WPS_WRITER_PRIMARY`、`WPS_WRITER_BOUND_SOURCE_CURRENT` |
| 新鲜 PRIMARY 取词 | 通过，但并非每次成功 | 成功轮出现 `PRIMARY_FRESH`、`capture.primary.convert.reply success=true`、`capture.ready`、`selection.ready`；部分轮 `PRIMARY_REVISION_UNCHANGED` 后 `CAPTURE_TIMEOUT` |
| AI 圆形入口和技能菜单 | 通过 | `with-anchor.png`、`menu-new.png` |
| 兼容写回能力协商 | 通过一轮 | `writeback.target.check blocked=false`、`writeback.capability available=true`；不等于写回成功 |
| 本地合成模型及结果面板 | 通过 | `model.request.completed http_status=200`，`result-retry.png` 显示“替换验证结果” |
| 写回按钮及确认弹窗 | 通过 | `writeback-confirm.png`，按钮显示“写回 / 替换（Fcitx兼容）”；点击“否”取消 |
| 产品 UI 到 WPS 实际替换 | **未通过** | 点击“是”后收到 `WRITE_REJECTED`，结果面板恢复并提示未提交；未观察到本次模型输出替换正文 |
| 直接 Fcitx Bridge 对照 | 机制通过 | 同一临时 WPS 的直接 `Capture/Check/Commit` 得到 `READY/COMMIT_SENT`，可见原选区变成合成英文标记；绕过产品 UI，不计 E2E 通过 |

成功取词时序示例：2026-11-02 13:01:54（本地时间）`PRIMARY_FRESH → convert.reply → capture.ready → target.check blocked=false → capability true → selection.ready`。产品 UI 提交失败发生于 13:08:00，Controller 收到 `writeback.result code=WRITE_REJECTED`。

第二轮加入提交条件诊断后，取词仍成功，但未形成新的有效能力回调/提交闭环，因此不能把 `WRITE_REJECTED` 归因到某一个已证实的条件。下一步应使用新鲜选区在 5 分钟租约内完成操作，采集 `writeback.commit.check` 的 `SESSION_MISMATCH / SELECTION_MISMATCH / SOURCE_NOT_ALIVE / TEXT_INVALID` 原因，再定位来源身份、窗口存活或租约取消链；不得先删除守卫。

### 5.3 本轮最小改动

- 新增 `writeback.target.check` 和提交拒绝分支 `writeback.commit.check`，只输出白名单布尔值和受控原因码，不输出选区、模型正文、Key、URL、路径或窗口标识。
- 补齐日志编码白名单，避免诊断字段被静默丢弃；复用同一次 WPS 匹配结果作为决策和日志快照。
- 增加日志隐私回归，现有写回准入/一次性提交条件不放宽。

结论更新：**新构建产品的 WPS 读取与结果 UI 链路通过一次，产品 UI 写回现场失败且根因仍待明确；认证原子替换和独立插入继续未完成。** 临时截图仅用于本机验证，不提交包含桌面其它窗口的截图到仓库。

## 6. 迷你工具栏租约修复与源码产品闭环（2026-11-02）

### 6.1 根因证据与排除项

- 恢复时 `build/` 和 Debian 构建目录已不存在，重新执行 `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug`、`cmake --build build -j8`，不假定历史产物仍有效。
- 新运行使用持久前台 PTY、临时配置和独立 runtime 子目录，stdout/stderr 重定向到新的 `round-current.log`/`round-fixed.log`。一次启动命中旧实例仅完成日志激活，未计作产品运行；不使用旧 `app-new.log` 判断新行为。
- `available=false` 不等于 Bridge 未运行。真实服务 `org.deepin.AISelection.FcitxBridge1` 已注册；短暂启动的合成 Bridge 夹具不能代表 WPS，已退出，现场成功轮只使用实际 Fcitx5 服务。独立 Capture/Check 得到 `READY` 仅作机制对照。
- 日志观察到 `capture.ready → target.check blocked=false → capability available=true → ACTIVE_HOST_CHANGED`。X11 监视确认 WPS 选区迷你工具栏成为活动窗口；其 `_NET_WM_PID` 对应当前正文 `wps`，`WM_CLASS=wps/wps`，类型含 KDE override/normal、状态含 skip-taskbar，且没有 `WM_TRANSIENT_FOR`。它不是捕获的 `wpsoffice` host；这些辅助属性没有被当作 XRes 身份认证或新增目标授权。
- 旧 `drainXEvents()` 在该焦点变化下直接 `cancelFcitx()`，即使 UI 已收到能力可用。该路径复现了租约丢失条件，足以解释产品入口稍后被拒绝；没有把先前耗时约6分钟那次失败直接归因于 token TTL，也不声称新日志回溯证明了旧提交的每个子条件。

### 6.2 最小修复与回归

正式 Writer PRIMARY 路线的活动窗口变化只记录 `writeback.active.deferred`，不立即销毁原租约。不改变 `windowIsOurs()`、`pointerIsOurs()`、原 IC、host/document 身份、原选区与一次性 token，也不把同 PID 浮窗变成授权目标。外部点击、新选区、取消、隐藏、锁屏、策略变化、来源销毁/重父化/取消映射/身份改变继续撤销。最终提交仍必须在原 host/本应用活动窗口下发起，随后激活原 host、重验来源与 Bridge Check；其它窗口保持活动时拒绝，unknown 不重试。

新增两个代理用例先红后绿：旧逻辑 67 通过、2 失败，修复后 **69/69**；验证焦点变化保留租约但非 host 提交 `TARGET_CHANGED`，以及后续外部点击仍撤销。此为私有状态合成测试，不冒充 WPS 身份认证或真实选区变化检测。Controller 写回专项 **18/18**，真实 Fcitx5+Qt 宿主替换/撤销/密码拒绝/合成剪贴板哨兵不变通过。

### 6.3 真实 WPS 产品 UI 结果

使用同一独立 `/tmp/ai-selection-writeback-e2e/validation.docx`、回环模型夹具和无 Key 配置。产品为 `/home/wzx/ai-selection/build/ai-selection` 及同目录 Agent；未用直接 Bridge Commit 替代产品操作。

1. 15:24:33 重新拖选合成英文段落，正常识别 Writer PRIMARY，新鲜取词完成，`writeback.capability available=true`。WPS 工具栏活动变化只产生 deferred 日志，未取消租约。
2. 点击可见圆形入口、菜单“扩写”，15:25:16 本地假模型完成，结果面板显示“替换验证结果”，兼容写回按钮可用。
3. 点击“写回 / 替换”，确认框保持默认 No；主动点击“是”。15:26:23.754 Agent `writeback.finished code=COMMIT_SENT`，15:26:23.757 UI 收到同码。
4. 屏幕独立观察到原 WPS 合成英文选区被替换为 **“替换验证结果”**，未选中的段尾仍保留；结果面板提示提交不等于宿主编辑确认，写回按钮结束后不再可用。

原始截图 `fixed-anchor.png`、`fixed-result.png`、`fixed-confirm.png`、`fixed-after-yes.png` 及日志保留在临时验证目录，不将整桌面截图、选区正文或 token 写入普通日志/提交仓库。此次一次成功仅证明源码产品 UI 在这个合成 DOCX 的最小闭环，不证明多文档、PDF、全部 WPS 布局、原子替换、独立插入、真实模型质量或安装版验收。此前部分拖选仍出现 `PRIMARY_REVISION_UNCHANGED/CAPTURE_TIMEOUT`，不宣称取词稳定性问题全部消除。

### 6.4 最终构建与安装边界

- Debug 当前启用的 CTest **11/11**（9.91 秒），日志单测 **13/13**，设计校验 **59/59**，`git diff --check` 通过；不称为已启用全量桌面 CTest。
- 精确命令 `dpkg-buildpackage -us -uc -j8` 完整重建退出 **0**，包内 CTest **11/11**（8.82 秒）、设计 **59/59**。包内 GUI/Agent 与本轮 Debian 暂存二进制逐字节相同。
- 最终二进制包：`/home/wzx/ai-selection_0.1.15_amd64.deb`，SHA256 `e0e4af684088a13c2befca08c4c6f43bd20aa65937c1a4dedb24fc6931fc05d6`。
- 包内 GUI SHA256 `44d0dc1ae45225640aa46583ca4006770a65cef5d44269af5ac23df3c6bb9ef2`；Agent SHA256 `acffb3a12fb7eb3f8daf5ff0ea4b7fc9df3ff7ff0f13e26ad814934275ae618e`。相同版本号、可重复时间戳不能替代散列核对。
- native 源码归档保留既有禁止分发边界：归档清单还包含工作区未知未跟踪文件，不读取其正文、不纳入 Git 提交、不把 `.tar.xz/.dsc/.changes` 当作可分发产物；主 deb 使用明确安装清单，不包含该文件。本轮不顺带修复无关打包规则。
- `sudo -n true` 报告需要密码；随后正常 `pkexec /usr/bin/dpkg -i ...` 认证等待90秒未完成，超时退出 **124**，未执行成功安装，不绕过认证。系统仍显示旧的同版本 `0.1.15`；安装 GUI SHA256 `a600b19e68f827ee386e4ae563571754c12bf20b84604ad68ab576b9ce085cac`、Agent `95be07e798b40c97a0c195af39e2cd768a9841902f15c377d10f7d3aa1220c12`，均不同于新包。因此**新包未安装，安装版 UI 复测未完成**。

### 6.5 最终 deb 解包产物复测与清理

为验证真正交付的优化/strip 二进制，使用 `dpkg-deb -x` 解包新 deb，并从 `final-payload/usr/bin/ai-selection` 启动同目录 Agent；临时配置、runtime 和回环模型保持隔离。此不是系统安装。

- 15:49:37 新鲜合成选区读取完成，`available=true`；选区工具栏焦点变化保留原租约。
- 点击入口→“扩写”，15:50:43 模型完成；默认 No 确认框中主动点击“是”。15:51:28.738 Agent、15:51:28.740 GUI 收到 `COMMIT_SENT`。
- `payload-after-yes.png` 独立显示第二处合成英文选区变为“替换验证结果”，未选段尾仍在；第一处源码产品替换也仍可见。仅此 deb 解包产物的一次复测通过，不冒充安装验收。
- 已停止本轮产品、回环模型和 X11 活动窗口监视 PTY。使用窗口关闭操作退出临时 DOCX，未操作任何用户真实文档；关闭过程中 WPS 保存了合成临时文件（15:56:14），仅检查该临时 DOCX 的 `word/document.xml`，确认包含两处合成替换标记。用户桌面窗口清单已无该 WPS 文档。未停止系统 Fcitx 或 WPS 云服务后台进程。

下一步需要用户正常安装本轮新 deb，再核对 GUI/Agent 散列并从 `/usr/bin/ai-selection` 重跑合成 DOCX 产品链路。认证原子替换、独立插入、完整撤销认证及其它宿主仍未完成，不因两次最小正例宣称全量可用。
