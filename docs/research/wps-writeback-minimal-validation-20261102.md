# WPS Writer 写回/替换最小验证（2026-11-02）

## 1. 验证范围

本轮验证当前 Xorg/DDE 环境下的“写回 / 替换”最小能力，区分三层结果：

1. Fcitx5 桥接和真实 Qt 输入宿主能否完成一次 `commitString()` 替换；
2. AI 划词 Controller 的确认、延迟、失效和一次性提交守卫是否有效；
3. 已安装产品从真实 WPS 选区、结果面板到写回按钮的完整 UI 链路是否能在本轮现场完成。

本轮不读取、输出或使用真实 API Key，不调用云模型，不写入当前用户打开的文档，不保存 WPS 修改，不读写用户桌面的 `CLIPBOARD`，不模拟复制粘贴。Qt 宿主夹具只在私有显示中写入合成剪贴板哨兵，核对写回前后该哨兵不变。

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
