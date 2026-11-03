# WPS原生FocusOut空窗最小验证（2026-11-03）

## 目标与环境

定位共享Bus接入后WPS DOCX偶发CAPTURE_NO_CONTEXT，不提前假定AI入口抢焦点。
基线c45b7c2，版本0.1.15。生产源码、安装载荷和用户配置均未改；不是修复交付。
本报告替代[准备检查点](wps-native-focus-checkpoint-20261103.md)的“尚未采样”状态，
不覆盖[实际用户会话9/10报告](fcitx-shared-installed-validation-20261103.md)的历史证据。

环境为私有DBus/私有Fcitx/合成锁屏服务/Xephyr :1/真实WPS合成DOCX，使用安装GUI与Agent及
临时配置。不是实际用户会话总线，也不是主显示日常使用验收。只双击选词，未验证拖选全场景。
临时Bridge副本只在lastFocusedInputContext读取点插桩；复用原生fixture，program改为wps，
记录CREATE/FOCUS_IN/FOCUS_OUT/DESTROY/CAPTURE_READ、时间、轮次和布尔量。
没有正文、token、凭据、窗口或IC标识；不是用D-Bus方法头顺序推断原生处理顺序。

## 对照与固定分母

预定40轮，先运行1–4检查，再运行5–40；不是一次连续批次。每轮恰好一次Capture，不重试。
奇数正常GUI；偶数仅SIGSTOP测试GUI，Agent继续，取得Capture结果后SIGCONT。
每轮Control.Begin标号并用Barrier刷新原生事件。暂停组Capture后的恢复前检查入口均不可见，
恢复后入口均可见。暂停GUI可能改变其他时序，不能把两组的小样本差异当成功率提升/退化结论。

| 分组 | 次数 | CAPTURE_READY | CAPTURE_NO_CONTEXT |
| --- | ---: | ---: | ---: |
| normal | 20 | 18 | 2 |
| gui_paused | 20 | 17 | 3 |
| 合计 | 40 | 35 | 5 |

5次失败原生Capture读取为空，均夹在WPS FocusOut和下一次WPS FocusIn之间，无Destroy。
以下使用归档JSONL的整数微秒，不从四舍五入值重新生成证据：

| 轮次 | 分组 | FocusOut早于Capture（μs） | FocusIn晚于Capture（μs） |
| --- | --- | ---: | ---: |
| 2 | gui_paused | 34479 | 1521 |
| 3 | normal | 30151 | 24815 |
| 4 | gui_paused | 1930 | 8505 |
| 14 | gui_paused | 422 | 574 |
| 27 | normal | 1038 | 8743 |

35次READY读取到聚焦WPS IC，5次NO_CONTEXT没有IC。40次产品reply与原生Capture及轮次
逐条关联；每轮均有selection.ready，说明这里调查的是写回上下文捕获，并非取词失败。
本轮模型请求0、Commit0、没有写回文档；截图不是替换验收，也没有重测默认No或中文撤销。

## 可以得出与不能得出的结论

1. 本次私有环境确实出现原生FocusOut → Capture读空 → FocusIn空窗，不只是跨连接排队推测。
2. 暂停组入口尚未展示仍失败，因此入口展示不是本环境失败的必要条件；不能只归因于入口抢焦点。
3. “先Capture完成再SelectionReady”不足以作为充分修复，不能据此直接修改生产或宣布已解决。
4. 布尔记录不能证明下一FocusIn恢复的是同一原IC，更不能证明原文档/原选区仍有效。
   无Destroy不等于同一原IC恢复。禁止空IC后等任意同program、last-used回退或自动重捕获。
5. 没有解释历史全部真实会话失败；35/40不是生产可靠性认证，中文单步撤销仍独立延期。

## UOS AI对照与下一设计门禁

本地UOS源码：src/wordwizard/private/xclipboard.cpp:16读取PRIMARY，不建立写回IC lease；
src/wordwizard/gui/aiquickdialog.cpp:931在用户点写回时提交；
plugin-fcitx/fcitx5/uosai.cpp:344届时取lastFocusedInputContext并检查焦点。
本项目src/selection-agent/agent.cpp:226先SelectionReady后Capture，
src/selection-agent/fcitxwriter.cpp:51还有异步owner查询。
晚绑定更接近UOS体验，但不能证明原目标，不能在现有原IC承诺下直接照搬。

下一候选只进入设计/最小可行性调查：能否在更早、且可验证原目标的时点预绑定IC，
再在同一事务内仅等这个IC恢复。尚未实现、尚未批准为生产修复。应先证明：
原IC不变、双来源/caller-owner约束不变；销毁、换IC/文档、取消和敏感状态立即终止；
无可认证原IC时拒绝；一次提交、unknown不重试。不得以本轮统计替代此门禁。
COMMIT_SENT仍不等于宿主ACK、原子替换或单步撤销。

## 拒绝边界回归与清理

另行运行现有run_fcitx_focus_order.py --repetitions 10，输出见negative/。
两拓扑各10场景各10次，加一条销毁，共201次Capture；显式失焦、另一program及销毁均拒绝，
Commit0。它是合成IC机制回归，不是额外WPS样本，不能加到40轮分母。

私有session12367/Fcitx12405/GUI12485等已停止；合成DOCX与original.docx逐字节一致。
用户GUI2901、Agent3088、Fcitx3194未重启；归档时仍在运行，启动时间19:28:47/49/50。
因此历史“主显示后台初检未见”不是当前事实，但常驻稳定性仍未认证。

## 可复核资产

资产根目录：[wps-native-focus-20261103](assets/wps-native-focus-20261103/manifest.json)。
manifest记录分母/结论边界/源码散列；rounds.jsonl为逐轮结果；native-events.jsonl仅原生JSON行；
safe-events.jsonl仅事件及字段白名单。negative/包含201次回归的manifest/rounds/native-events。
initial.png、final-document.png只含合成DOCX；repro/归档实验脚本和隔离操作限制，
未归档可能含路径/调用栈的原始日志、真实配置或会话地址。归档脚本仅增显式运行门禁。

在仓库根执行python3 docs/design/validate_design.py可检查样本、reply绑定、原生空窗、
暂停对照、日志白名单和拒绝边界。必须保持失败结论，不得修改原需求来掩盖功能缺口。

## 本次收尾校验

- 设计校验68/68；新增3项覆盖本次编号证据、空窗/隐私边界和201条独立合成回归。
- build目录CTest 12/12（11.06秒），obj-x86_64-linux-gnu目录CTest 12/12（10.88秒）。
  这是既有构建产物上的本轮回归，不宣称重新构建或重新打包；本轮无生产源码改动。
- 审查指出原校验仅总数/键名白名单不足，已补逐轮selection时间绑定、四份JSONL精确schema、
  固定负例场景矩阵及Capture原生状态/顺序关联。内存替换证据的11项负向校验均拒绝：
  重复轮次、暂停入口可见、生产修复夸大、同原IC恢复夸大、未知日志键、自由reason、
  两份轮次文件混入正文、原生未聚焦仍READY、重复selection、移除销毁场景。
  磁盘原始证据未修改。归档白名单不能独立证明被排除事件不存在；零请求/清理结论同时依据原始检查。
- 负例归档三文件与本轮临时结果逐字节一致；原生JSON与原始日志筛出行一致；
  原始产品日志无model事件及writeback.finished；归档脚本仅做语法检查，未重复运行实验。
- 独立只读复核重新执行审查提出的6个绕过例，均被明确拒绝；本次定向范围无剩余阻塞项，
  不扩大为生产修复、全量审查或真实桌面验收结论。
