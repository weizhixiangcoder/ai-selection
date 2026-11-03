# 安装版 WPS Writer 写回验证（2026-11-03）

## 结论与验收边界

用户安装后，已核对 0.1.15 的磁盘文件，并以安装路径的 GUI、Agent、Fcitx 插件在隔离 Xorg 桌面完成真实 WPS Writer 产品入口验证。固定批次的 **10 次新选区中，9 次可见替换、1 次能力不可用且没有提交**；失败后重新独立划选该段成功，另有中文结果替换成功。不能把只统计已提交事务的 11 次 `COMMIT_SENT` 写成 11/11 无条件成功。

默认 No 取消路径通过。本轮已提交事务未观察到 `FOCUS_TIMEOUT`，不消除历史间歇失败。中文单次撤销不完整，ASCII 单次重做也不完整，**不满足原子替换或通用单步撤销/重做验收**。未验证独立插入、真实云模型、PDF 或全宿主兼容。

用户日常会话的 Fcitx Bridge 服务当前没有 owner。因此，隔离桌面的正例不能证明当前日常会话已经可写回；需要先由用户保存工作、完整退出并重新启动一次输入法，或注销后重新登录，再复核服务及普通会话。此次未重启或替换用户输入法。

## 1. 安装物与运行来源

源码基线为 `114ff54`，前序焦点恢复为 `5610804`。`dpkg-query -W ai-selection` 返回 `0.1.15`。以下已安装磁盘文件与本轮 deb 内容相符：

| 对象 | SHA256 |
| --- | --- |
| `ai-selection_0.1.15_amd64.deb` | `b9267099773a656ecc79e5a3196d80025025523dc60effd8507a25d532898f1f` |
| `/usr/bin/ai-selection` | `720ae58081cd9f69e77cf6d41979e2d7579f92d1d6efc55d87d6d9d9fb5e8b80` |
| `/usr/bin/ai-selection-agent` | `06a1ce1ad0ed3ea3748e8e6ae01534ac00c918ae52ef3b268dfc105b70e200dc` |
| `/usr/lib/x86_64-linux-gnu/fcitx5/libai-selection-fcitx.so` | `56fb9160d743ac7476a0d13ab06c85087db52581f984e52afa0d231f102c1c35` |

测试前无旧 AI 划词进程；随后显式从 `/usr/bin/ai-selection --background --debug` 新启动 GUI，派生安装目录中的 Agent。测试 GUI PID 为 21064、Agent 为 21100、私有 Fcitx 为 21049；私有插件映射为安装目录的库。应用设置 `PR_SET_DUMPABLE=0` 导致无法读取 GUI/Agent 的 `/proc/PID/exe`，所以这里只证明磁盘散列和显式安装路径新启动，不宣称独立读取运行映像并核对散列。

## 2. 日常会话阻塞：服务缺席，而非仍待安装

普通会话执行：

```sh
gdbus call --session --dest org.freedesktop.DBus \
  --object-path /org/freedesktop/DBus \
  --method org.freedesktop.DBus.NameHasOwner \
  org.deepin.AISelection.FcitxBridge1
```

返回 `(false,)`。会话 Fcitx PID 3400 自 2026-11-02 22:12:40 运行，早于 11 月 3 日此次安装；映射仍包含 `libai-selection-fcitx.so (deleted)`，旧 inode 656640 与当前文件 inode 656432 不同。**旧映射不证明内容必然不同，也不单独证明服务缺席的根因。**

插件已安装，动态依赖未见缺失。`GetAddonsV2` 中模块 `configurable=false, enabled=true, onDemand=false`：这些字段不能误读为 disabled、已成功初始化或尚未加载。当前确认的是正确会话总线上没有服务 owner。

`src/fcitx-bridge/bridge.cpp` 在注册对象或请求总线名失败时会退出初始化，没有重试；既有启动日志可见启动重叠。总线名竞争只是待验证假设，日志不足以确定实际根因。不要因隔离启动成功就宣称普通会话故障已修复，也不应先绕开目标守卫或自动重启输入法。

用户保存工作后应通过输入法菜单完整退出，确认旧进程结束，再启动一次；或注销/登录。重新检查 owner，仍为 false 时继续定位初始化，不重复安装相同 deb、不承诺重启必然修复。

## 3. 隔离验证环境与真实调用链

- Xephyr `:1`、1400×1050、私有 D-Bus、私有 KWin；未操作用户真实桌面文档。
- 使用安装的 `/usr/bin/fcitx5`，仅启用 `dbus,dbusfrontend,xcb,keyboard,ai-selection-bridge`，私有 Bridge owner 确认归属该进程。
- GUI/Agent 与插件均取自安装目录，不是 build 或解包替代物。`build/selection-fixture --desktop-services` 仅提供合成的未锁屏/桌面服务；这限制了对真实会话守卫集成的验收。
- 真实已安装 WPS Writer 打开独立合成 DOCX，十二段短句；仅保留既有 WPS 用户配置以避免首启协议，不接受新协议、不打开用户文档。
- 模型为回环 `127.0.0.1:18889/api/chat` 假 Ollama，配置和运行目录隔离；不读取或调用真实云端 Key，不评价模型质量或云连接。
- 实际路径为：双击选区 → AI 入口 → 菜单 → 扩写 → 完整结果 → 兼容写回 → 默认 No 确认 → 主动点 Yes → WPS 正文变化。没有用直接调用 Bridge Capture/Commit 代替产品 E2E。
- 没有模拟 Ctrl+C/Ctrl+V、粘贴、逐字删除；Ctrl+Z/Y 仅用于合成材料的宿主原生撤销/重做验证。

## 4. 批次与探索性结果分开统计

持久化结构化记录见 `assets/wps-installed-20261103/rounds.jsonl`。截图均为独立合成材料，不含用户正文。

| 样本 | 结果 |
| --- | --- |
| round 3–12，10 次新选区 | 9 次 `COMMIT_SENT` 且正文可见替换；round 6 首次能力不可用，没有提交 |
| round 6 重新独立选区 | 成功，不是重试旧事务 |
| round 2 独立中文结果 | 可见替换为“替换验证结果” |
| 总计已提交事务 | 11 次；均 `BRIDGE_CHECK_WAIT → COMMIT_DISPATCHED`，最终阶段耗时 11–33ms |
| 自动化完整轮次 | 约 3.6–4.7 秒，不能与上行 Agent 事务阶段耗时混淆 |
| 默认 No 后按 Return | 确认关闭、结果保留；没有新增激活请求或提交 |

整个探索会话共 17 次 `selection.ready`，14 次能力可用、3 次不可用、11 次 `writeback.finished=COMMIT_SENT`。三次不可用分别在准备阶段、上述固定批次 round 6、首次取消测试前置；后续新选区才完成取消验证。准备阶段另一次错误目标/工具栏交互后发生 `CAPTURE_TIMEOUT`，不混入固定批次，也不隐藏该探索性失败。

部分主动 Yes 记录 `FOCUS_GAP` 后，原 host 激活请求成功，最终通过 Check 并提交；没有放宽 host/document/IC、来源或隐私守卫。日志使用原因码和耗时，没有选区或模型正文。`COMMIT_SENT` 是提交发送状态，不是 WPS ACK；正文效果另由截图观察。

| 原生编辑验证 | 实际观察 |
| --- | --- |
| ASCII 替换后 Ctrl+Z | 恢复原段所选词 |
| 随后 Ctrl+Y | 仅恢复首字母 `R`，不是完整输出 |
| 中文替换后 Ctrl+Z | 仅留下“替”，未恢复原选词 |

代表截图：`assets/wps-installed-20261103/round12-document.png`（批次结果）、`assets/wps-installed-20261103/round02-document.png`（中文替换）、`assets/wps-installed-20261103/undo-chinese.png`（不完整撤销）、`assets/wps-installed-20261103/cancel-confirm.png`（取消前确认）。不能将 Fcitx 单次 commitString 等同宿主单一撤销单元。

## 5. 清理与下一步

测试 DOCX 关闭时选择不保存；与原始副本 `cmp` 相等，磁盘文档未改。私有 GUI/Agent/Fcitx/KWin/Xephyr 和假模型已停止。普通会话 PID 3400 及其原启动时间保留；清理后再次检查 Bridge owner 仍为 false。

本轮只提交验证文档、合成证据与状态，不修改生产代码或运行时守卫，不重打包相同二进制。后续顺序：

1. 用户安全重启输入法或重新登录，复核普通会话 Bridge owner 和初始化。
2. 在允许的隔离合成材料中继续普通会话集成检查，定位能力偶发不可用；新选区独立执行，不自动重试旧提交。
3. 分析 WPS 原生撤销/重做粒度。未获宿主原子编辑证据前保留兼容标签，不宣布认证替换完成。

文档回归：`python3 docs/design/validate_design.py` 为 59/59，`git diff --check` 通过，workflow YAML 与归档 JSONL 的分母核对通过。结构化合同新增隔离安装版有限证据；校验条件的反例检查确认，将9/10改成10/10、把普通会话或原生撤销/重做改为通过都会被拒绝。未因文档记录重复构建二进制或宣称重新执行完整运行时回归。

独立只读审查未发现阻塞项：复核计数、安装环境边界和4张合成截图/记录的隐私，没有把普通会话Bridge缺席或撤销失败写成通过。
