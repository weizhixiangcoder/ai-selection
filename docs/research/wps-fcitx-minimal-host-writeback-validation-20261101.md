# WPS Writer Fcitx兼容写回最小宿主验证（2026-11-01）

## 1. 验证目的与结论口径

本轮只验证一个问题：在当前 Xorg/DDE 环境的 WPS Writer DOCX 编辑区中，Fcitx5 `commitString()` 是否能产生与 UOS AI 相近的“把结果提交到当前选区”的实际效果。

本轮不是认证替换验收，也不开放生产写回门禁。验证分为协议机制、真实宿主可见效果和安全/事务边界三层；任何一层未验证，均不能写成“认证替换”或“独立插入”。

**结论：WPS Writer DOCX 的 UOS 风格兼容提交机制已验证可行；当前产品端到端写回、宿主事务认证和独立插入仍未完成。**

## 2. 环境身份

| 项目 | 本轮值 |
| --- | --- |
| 会话 | DDE、Xorg，`DISPLAY=:0` |
| 项目源码 | `/home/wzx/ai-selection`，HEAD `5f819e7` |
| 源码版本 | `0.1.15`，未安装到系统 |
| 系统安装版本 | `ai-selection 0.1.14` |
| WPS | `wps-office 12.1.2.28080.AK.preread.sw` |
| Fcitx | `5.1.12`，当前输入上下文程序名验证为 `wps` |
| 桥接服务 | `org.deepin.AISelection.FcitxBridge1` |
| 测试文档 | 当前 WPS Writer 中的未保存临时编辑状态；验证后关闭并放弃未保存修改 |

本轮未安装源码生成的 `0.1.15` 包，不能把源码版本的行为写成系统安装版验收。直接宿主实验调用的是已运行的 Fcitx5 桥接服务，绕过了 AI Selection UI 和 Controller 的只读门禁，因此只证明桥接机制与 WPS 宿主行为，不证明正常产品入口已经开放写回。

## 3. 验证方法

- 通过同一个 Python D-Bus 客户端调用 `Capture → Check → Commit`，避免不同 D-Bus caller 导致租约误判。
- 程序标识使用 `wps`；使用 `wpsoffice` 无法捕获当前 Writer 输入上下文。
- 只使用未保存、可丢弃的编辑内容；未保存或覆盖原始文件。
- 不调用模型，不读取或写入系统 `CLIPBOARD`，不使用模拟复制/粘贴，不使用 OCR。
- 每次提交后观察 WPS 文档可见内容；`COMMIT_SENT` 只表示 Fcitx 已接受一次提交请求，不表示宿主返回了 `Applied` ACK。

## 4. 分项结果

### 4.1 有选区时的实际替换：通过

操作：在 WPS Writer 文本区建立选区，使用同一 D-Bus caller 执行：

```text
Capture(selection, "wps") -> 32字节token
Check(token)             -> READY
Commit(token, output)    -> COMMIT_SENT
```

观察：WPS 文档原选区被单次提交文本替换，选区外内容未观察到额外插入。该效果与 UOS AI 通过当前 Fcitx 输入上下文提交字符串的行为一致。

证据：临时截图 `/tmp/ai-selection-validation-20261101/after.png`。

### 4.2 焦点切换保护：未通过本轮有效验证

同一 D-Bus caller 重测时，自动化切换到 Firefox 地址栏的前置条件未成立，活动窗口仍为 WPS；随后旧租约仍可返回 `READY` 并提交。因此本项为 **NOT VERIFIED**，不能把一次跨进程调用得到的 `LEASE_INVALID` 归因于焦点保护。

### 4.3 一次性 token：通过

同一 token 第一次提交返回 `COMMIT_SENT`，再次提交返回：

```text
LEASE_INVALID
```

说明 bridge 消费租约后不会允许重复提交。

### 4.4 Unicode、多行和缩进：部分通过

使用包含中文、emoji、换行和首尾空格的输出：

```text
中文🙂
  retained indentation  
```

结果：`Capture -> READY`、`Commit -> COMMIT_SENT`；WPS 中可见中文、emoji、换行和缩进均保留。尾随空格未通过可编程宿主读取接口独立确认，因此不宣称完整空白保真。

证据：临时截图 `/tmp/ai-selection-validation-20261101/unicode-after.png`。

### 4.5 选区变化后拒绝：未通过本轮有效验证

此前有一次跨 D-Bus caller 的 `LEASE_INVALID`，不能作为“选区变化拒绝”证据；本轮自动化重测的选区前置焦点未满足，也不能采信。当前 WPS 输入上下文没有提供可依赖的文档 revision/range 证据。

因此本项状态是 **NOT VERIFIED**，不是 PASS，也不是 FAIL。不能据此开放认证替换。

### 4.6 原生撤销：未验证

本轮没有把一次 `Ctrl+Z` 是否完整恢复原文作为通过条件，未宣称 WPS 原生撤销已验证。

### 4.7 无选区插入：仅观察语义，不计能力通过

`commitString()` 在没有有效选区时可能表现为 caret 插入。该行为符合 UOS 风格兼容提交的已知语义，但本轮不把它计为“独立插入功能通过”，因为当前协议没有保存并认证原 caret，也没有宿主事务确认。

## 5. 当前准入判断

| 能力层 | 结论 | 是否允许进入下一阶段 |
| --- | --- | --- |
| Fcitx bridge 合成测试 | 通过，`fcitx-writeback` 1/1 | 保持回归测试 |
| 真实 Fcitx5 + Qt 宿主 | 通过，含替换/撤销/密码/剪贴板不变夹具 | 保持回归测试 |
| 真实 WPS Writer DOCX 兼容提交 | 通过选区替换机制验证 | 可设计 WPS 专用兼容写回实验 |
| 正常 AI Selection UI 到 WPS 写回 | 未验证，当前 Controller 仍只读 | 暂不开放 |
| 认证原子替换 | 未完成 | 不允许开发完成声明 |
| 独立认证插入 | 未完成 | 不允许开发完成声明 |

继续开发前仍需产品明确接受以下风险：Fcitx `surroundingText` 在当前 WPS 场景不可依赖时，旧文档选区变化可能无法被发现；`COMMIT_SENT` 不是宿主 `Applied`；无选区时可能插入 caret；结果未知时不能自动重试。

若继续采用严格需求口径，下一步不是直接解除 `read_only` 门禁，而是寻找 WPS 专用宿主事务/文档接口，至少取得文档对象身份、选区范围、版本、只读状态、提交确认和失败结果。若接受 UOS 风格非原子语义，则应另立 WPS 专用兼容能力、风险提示、默认确认和失败提示，不能将按钮命名为认证“替换”。


## 6. 源码 0.1.15 安装版取词链路复核（2026-11-01）

使用 `dpkg-buildpackage -us -uc -j8` 生成并通过正常 Polkit 安装 `ai-selection 0.1.15` 后，在已打开的 WPS Writer 临时文档中运行安装版 `/usr/bin/ai-selection --background --debug`。真实日志依次出现 `WPS_WRITER_PRIMARY`、`PRIMARY_FRESH`、`capture.ready`、`selection.ready`，并报告 `writeback.capability available=true`；这证明源码安装版已能完成 WPS Writer 的只读取词、候选固定和兼容写回能力协商。

本轮自动化没有形成可信的“结果面板→确认→FcitxCommit→WPS可见替换”证据：第一次坐标落在空白行，第二次 WPS PRIMARY 更新晚于固定1200ms截止，后续自动化因 WPS 窗口焦点/键名环境不稳定未点击到入口。故安装版 UI 写回仍记为 **NOT VERIFIED**，不把 `writeback.capability` 或合成 Controller 测试替代真实写回验收。临时文档未保存，未使用云端 Key；保留截图与日志路径：`/tmp/ai-selection-wps-full-menu-20261101.png`、`/tmp/ai-selection-wps-live-20261101.jsonl`。

另：`dpkg-query -W ai-selection` 显示系统版本为 `0.1.15`，安装文件与构建暂存文件的 GUI/Agent SHA-256 一致。
