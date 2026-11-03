# 修复包安装并重启后的真实会话桥接与 WPS 验证

日期：2026-11-03；代码修复基线 `e6003fc`。本轮为安装后的验证，不新增生产代码，不更改用户模型配置或重启用户输入法。

## 1. 结论

**服务缺席问题在本次安装/重启后已恢复。** 用户重启的 Fcitx PID 37404 同时持有控制器与 Bridge 服务，当前插件散列匹配修复包。使用此真实会话 Bridge 和实际未锁屏服务，安装版 GUI/Agent 在隔离 Xorg 显示中的真实 WPS Writer 完成产品 UI → 假模型 → 确认 → 正文替换。

固定批次10次新选区为 **8次可见替换、2次能力不可用且未提交**；不能写成10/10，也不能与前轮私有总线9/10合并。额外中文替换1次、对原失败段重新独立划选2次均成功，全程共11次 `COMMIT_SENT` 并观察到正文变化。默认No取消通过；中文单次撤销仍只留下首字“替”，不是恢复原词。

所以：安装与当前会话服务恢复已验证，代表性兼容写回有真实证据；稳定性、宿主单步撤销、认证原子替换、独立插入、真实模型与全应用兼容仍未通过。窗口在Xephyr内、临时配置与假模型不代表用户所有日常启动条件；本轮不是在用户真实桌面文档上写入。

## 2. 安装与归属

| 核对对象 | 结果 |
| --- | --- |
| dpkg版本 | `0.1.15`，版本沿用用户管理值 |
| deb SHA256 | `79eb11c69f553996778cbb848b3f89fc68c9ecf135a9810ebab97e2e021ce1e2` |
| 安装插件 SHA256 | `c51b43d950268fcabe72a859e7982f2e1bd6555ade82d211e000907d1f90efda`，与新包相同 |
| GUI SHA256 | `720ae58081cd9f69e77cf6d41979e2d7579f92d1d6efc55d87d6d9d9fb5e8b80` |
| Agent SHA256 | `06a1ce1ad0ed3ea3748e8e6ae01534ac00c918ae52ef3b268dfc105b70e200dc` |
| 用户Fcitx | PID 37404，2026-11-03 10:49:01启动 |
| Bridge和控制器owner PID | 均为37404；Bridge introspect可见Capture/Check/Commit/Cancel |
| 插件映射 | 当前安装路径，inode656637，无deleted标记 |

复核使用`NameHasOwner`、`GetConnectionUnixProcessID`、磁盘散列和插件maps；未调用真实Bridge提交来修改用户文档。GUI38159/Agent38180从安装绝对路径新启动；`PR_SET_DUMPABLE=0`仍限制`/proc/PID/exe`，不宣称独立读取其运行映像散列。测试前没有旧AI划词实例，清理后两进程均退出。

## 3. 与前轮的关键区别：真实会话服务，隔离显示窗口

- Xephyr `:1`，1400×1050；所有xdotool输入、CLIPBOARD哨兵、截图均在该显示，不发送到用户主显示。
- GUI、Agent、Qt宿主和WPS保留当前实际会话D-Bus地址，直接使用用户已经重启的Fcitx37404。没有再启动私有Fcitx，没有Bridge代理/转发。
- Agent读取实际`com.deepin.SessionManager.Locked=false`，日志确认`known=true, locked=false`；本轮没有合成桌面服务夹具。产品进程没有`AI_SELECTION_SYNTHETIC_SESSION`或实验模式。
- 仅隔离显示的KWin在自己的私有总线上运行，避免与用户窗口管理器服务名冲突。它不提供产品锁屏服务或Bridge，也不替换用户窗口管理器。
- AI划词配置/运行目录临时隔离，PRIMARY兼容同意和Fcitx开关显式开启。模型为回环`127.0.0.1:18890/api/chat`假Ollama，不使用云端Key，不评价模型质量。
- 真实安装WPS打开独立合成DOCX，保留既有WPS配置以避开首启协议；未接受协议、未修改用户文档。WPS使用其自带Fcitx Qt输入模块。

## 4. Qt合成宿主：实际Bridge可提交且守卫有效

发布构建的`fcitx-host-tests`在隔离显示运行，连接实际会话Bridge；其测试环境标记仅用于测试程序断言，不用于产品进程或会话服务模拟。

首次准备时，窗口管理器尚未完成窗口映射，测试在`xdotool windowfocus`遇到`BadMatch`，未到Capture/Commit；保留`qt-preparation-map-failure.log`。将该独立Qt夹具放在启动隔离KWin之前执行后3/3通过（含初始化/清理）：原上下文捕获、切到另一输入框时拒绝、切回后写入、原输入框文本相等、其他框无写入、重复提交拒绝、原生撤销、密码拒绝和隔离CLIPBOARD哨兵不变。未为该测试修改生产代码。

## 5. 安装版 WPS 产品入口样本

每轮为新选区，经真实AI圆形入口 → 扩写菜单 → 完整假模型结果 → 兼容写回按钮 → 默认No确认框 → 主动Yes → 原host激活/Bridge Check → 正文观察。没有直接Capture/Commit调用替代产品链路，没有模拟复制/粘贴或逐字删除。

| 样本集合 | 结果 |
| --- | --- |
| 固定round1–10 | round2–9共8次替换；round1和10能力不可用，未发起写回 |
| 额外round11 | 中文“替换验证结果”可见替换 |
| 重新独立选择round1/10 | 两次成功；不复用旧token或自动重试旧事务 |
| 已提交事务合计 | 11次发送有事件记录；批次8次英文由round09截图、中文由round11截图、额外两次重选由reselected-document截图分别佐证，不把COMMIT_SENT视为宿主ACK |
| 发送事务焦点诊断 | 均进入BRIDGE_CHECK_WAIT → COMMIT_DISPATCHED；Agent最终阶段17–44ms，非完整用户链路耗时 |
| 默认No后Return | 确认框关闭、结果保留，无新增激活请求或提交 |
| 中文结果后单次Ctrl+Z | 仅留下“替”，未恢复Alpha11，不通过单步撤销 |

全会话15次selection.ready、13次能力可用、2次能力不可用、11次writeback.finished=COMMIT_SENT。除13次有编号取词外，另有取消验证和一次清理交互产生的Ready；不要把它们都当提交样本。整个会话还记录两次CAPTURE_TIMEOUT，发生于非编号的撤销/关闭交互，单独保留，不混入固定批次或抹去。固定失败的能力事件为UTC02:56:37.480与02:59:45.786（本地10:56:37.480与10:59:45.786）。

本轮未见已发送事务FOCUS_TIMEOUT，但不消除历史间歇故障。正文截图的round9展示8次英文替换，round11展示中文替换，undo-chinese展示中文撤销失败；reselected-document是此后额外两次重选的结果，中文行已处于撤销后的残字状态，不与round11的生成结果混淆。

## 6. 剩余问题与下一最小诊断

持名正确不等于Capture调用当刻的IC正确。当前`FcitxWriter::capture`把owner查询失败、Capture超时/错误、空/非法token折叠为false；Bridge又把IC缺失、无焦点、program不匹配、有效surrounding选区不匹配及保护拒绝等合并为空token。现有证据不能确认两次false的唯一原因；跨显示焦点竞争仅是假设，不能凭重新划选成功就认定根因。

下一切片应先加无正文的分阶段诊断，分开owner查询、Capture通信失败与Bridge正常拒绝，并关联IC存在/焦点/program匹配及surrounding有效/匹配布尔量；严禁选区、token、凭据及用户路径。不要先增延时、自动重捕获、放宽原IC或敏感守卫。中文撤销粒度另作宿主语义问题调查，不与服务注册问题合并。

## 7. 清理与证据

测试DOCX经明确“不保存”关闭，`cmp original.docx installed-validation.docx`相同。未截取WPS最近文档页。私有GUI/Agent、假模型、隔离KWin/Xephyr已停止，用户Fcitx37404保持原启动时间，Bridge仍归属37404；未由代理重启输入法。

持久证据在`assets/fcitx-installed-session-20261103/`：`rounds.jsonl`保留固定分母及额外样本，`safe-events.jsonl`只保留原因码/布尔值/阶段耗时等无正文事件，`actual-bridge-qt.log`及准备失败日志、`cancel-run.log`保留实际执行结果，五张截图均为合成材料。普通原始日志含既有GLib source_unref告警，不属于该报告的修复结论；没有据此顺带修改无关代码。

本轮回归：当前启用CTest11/11、设计59/59、`git diff --check`通过；结构化核对固定8/10和额外样本、11次发送、15次Ready及归档字段白名单通过。校验器反例确认10/10、中文撤销通过或主显示全量验收通过等夸大状态会被拒绝。本轮只更新证据、设计状态与changelog，不重新打包相同生产二进制；现有修复包散列保持不变。

独立只读审查核对计数、截图隐私与实际会话/主显示边界，要求区分各组截图证据；补齐额外重选截图及对应措辞后复核闭环，无剩余阻塞项。审查通过不覆盖本轮保留的能力失败和中文撤销失败。
