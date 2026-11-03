# Capture诊断包安装并系统重启后的WPS复核

日期：2026-11-03；代码基线`8b37acb`。本轮完成安装后验证和焦点事件调查，没有修改生产代码、重启用户Fcitx、延长超时或增加捕获/提交重试。

## 1. 结论与固定分母

**新诊断插件已正确安装并加载，服务可用；WPS偶发能力不可用仍存在，现在能定位到Capture当刻没有焦点输入上下文。** 固定首批10次独立新选区均出现AI入口，8次Capture成功，其中7次经完整产品链路可见正文替换、1次提交前原IC恢复超时；另外2次返回`CAPTURE_NO_CONTEXT`，未提交。不是7/8或10/10，也不能与前轮8/10合并计算。

| 分组 | 结果 | 证据文件 |
| --- | --- | --- |
| 固定round1–10 | round1/6为NO_CONTEXT；round9为FOCUS_TIMEOUT；round2/3/4/5/7/8/10共7次正文替换 | `rounds.jsonl`、`round10-document.png` |
| 额外round11中文 | COMMIT_SENT且正文可见，假模型文本含尾换行，替换后形成新段落 | `round11-document.png` |
| 额外round12默认No | Capture成功，确认框按Return，无激活/提交；结果保留后关闭 | `rounds.jsonl`、`cancel-default.png` |
| 独立仅划选20次 | 20次READY，不开菜单/模型/写回，不称20次替换成功 | `probes.jsonl` |
| 完整UI/默认No对照10次 | 7次READY/取消，3次NO_CONTEXT；均无提交 | `trace-ui-rounds.jsonl` |
| 增加X焦点观察后另10次UI/默认No | 9次READY/取消，1次NO_CONTEXT；均无提交 | `xtrace-ui-rounds.jsonl` |

各组独立计数，不把单纯划选混入完整写回成功率。整个正式会话52次SelectionReady/owner查询全部成功，46次Capture READY、6次NO_CONTEXT；32次假模型完成，8次COMMIT_SENT（首批7+额外中文1），1次FOCUS_TIMEOUT。此轮没有Capture通信超时、LEGACY回复或模型失败；不据有限样本消除历史风险。中文单次Ctrl+Z仍只留下“替”，未恢复Alpha11，原生单步撤销不通过。

## 2. 安装、运行环境与边界

| 核对项 | 结果 |
| --- | --- |
| deb SHA256 | `0d889b6a570fddb128debf09b0b7647cdad9fc30339bba4bf521ba2e1fef8758` |
| 安装Agent SHA256 | `6403356f0001b6be4ee6474120cce00bca85127e937cbcbf41b4e43053c9d1e8` |
| 安装Bridge SHA256 | `f20ca02fbad62dd447c3bcf2df81773d398b722fbd02ad7ce89dc690f969eb5e` |
| 安装GUI SHA256 | `bb64022ef631a1b91359316f021e11c4482ddba3a772a639931f25a79c53ec64` |
| 用户Fcitx | PID3344，2026-11-03 12:16:20启动；Bridge和控制器owner同PID |
| 插件运行映射 | 安装路径inode661983，与磁盘一致，无deleted标记 |
| 用户自动启动后台 | PID3153，12:16:19启动；本轮保留不退出、不修改其配置 |

测试新启动安装绝对路径`/usr/bin/ai-selection`和其Agent，使用临时XDG配置/运行目录，显式PRIMARY兼容同意及Fcitx开关、英文UI；不是诊断模式或实验模式。产品GUI7775/Agent7806保留真实用户会话D-Bus，直接使用用户Fcitx3344和实际`com.deepin.SessionManager.Locked=false`，不模拟锁屏或Bridge服务。产品`PR_SET_DUMPABLE=0`仍有效，只核对磁盘载荷并从安装路径新启动，不冒称读取运行映像散列。

所有输入、截图和测试窗口限定Xephyr`:1`、1400×1050；KWin仅自身用独立私有总线。真实WPS打开独立合成DOCX，沿用既有WPS首启许可状态，不接受新协议、不打开真实用户文档。模型仅回环假Ollama，无云端Key、真实模型或网络质量认证。实际用户后台和主显示不作输入操作。共享真实Fcitx与隔离显示的条件不同于单显示日常使用，不宣称主显示或全宿主验收完成。

真实会话Bridge另经发布构建Qt合成宿主3/3（含初始化/清理）通过：原IC替换、切另一框拒绝、切回提交、一次性、原生撤销、密码拒绝和隔离CLIPBOARD哨兵不变。该测试在KWin启动前运行，不是WPS认证或本轮WPS撤销通过。

## 3. 新诊断提供的定位

首批失败request1和6：owner均READY，Capture分别10ms/11ms正常返回NO_CONTEXT，故不是插件缺席、owner查询失败或500ms超时。UI入口及模型仍可用，写回按钮不展示，未绕过能力门禁。当前Bridge在`lastFocusedInputContext()`为空时返回该码，只表示**读取焦点IC的这一刻为空**，不能反推应用未接入Fcitx、程序身份不符、PRIMARY错误、焦点永久丢失或保护状态。

首批round9：Capture READY之后、确认提交时已进入`BRIDGE_CHECK_WAIT`，随后`ORIGINAL_IC_WAIT`，1521ms最终超时，原文本Alpha09仍在；这与Capture失败不同，不能靠首次Capture诊断修复或当作已发送事务。前轮未复现提交超时不代表已消失。

## 4. 无正文的焦点事件对照

仅对本轮隔离WPS和Agent解析sender归属并留在内存，使用`dbus-monitor --profile`精确过滤FocusIn/FocusOut/DestroyIC/Capture的方法头，不读取消息体。持久化仅固定事件名、时间及“是否与最近FocusIn同IC”的布尔量；不保留D-Bus unique name、IC对象路径/UUID、程序路径、token、正文或用户窗口标题。若没有同一次FocusIn基准，布尔false不代表有已知不同IC。2ms间隔X11只读观察仅保存焦点/active的固定匿名类别，不保存窗口ID。监视同样可能改变调度，属于诊断样本而非性能基准。

完整UI对照三次NO_CONTEXT中，request36：同IC FocusOut在7538761ms、Capture头7538776ms、拒绝7538782ms、后续同ICFocusIn7538843ms；request38/41的Capture也先于线上后续FocusIn。该组支持瞬时焦点空窗，而不是永久没有输入法上下文。只划选20次全部成功，仅为对照，不证明UI是原因。

加入X焦点观察的request52更重要：X11在7776109ms已是WPS_DOCUMENT/active WPS_DOCUMENT；FocusOut7776111ms，FocusIn/Out/In头到达7776120ms，Capture头7776123ms，NO_CONTEXT回复7776127ms。X焦点直到7777281ms显示模型结果后才变PRODUCT。**至少该样本不支持“AI入口抢走X焦点”假说**，也否定“所有失败的Capture在线上都先于FocusIn”的过度概括。

本项目Bridge使用独立`fcitx::dbus::Bus`，UOS参考实现在`uos-ai/plugin-fcitx/fcitx5/uosai.cpp`复用`IDBusModule::bus()`。不同连接在原生事件循环中的处理顺序可能不同于监视器看到的总线到达顺序，这是后续应验证的假设，**不是已证实根因或已批准的共享总线迁移**。本轮没有记录Fcitx内部已应用的FocusIn/Out/IC清理序列，不能仅凭方法头证明哪个IC已进入状态机或连接竞争必然发生。

## 5. 下一最小验证与修改门槛

1. 在私有Fcitx/合成IC中添加只含固定事件、单调时间和匿名相等关系的输入上下文生命周期观察，关联Capture实际执行点，区分“FocusIn尚未处理”与“处理后又失焦/清理”。只在隔离环境，不启用正文或键盘日志；先用真实失败序列形成可重复断言。
2. 优先验证是否需要与输入前端统一事件分发/总线顺序；共享Fcitx DBus模块连接仅为候选，先调查当前开发依赖及对象/服务生命周期，验证旧owner排队、caller绑定、原IC与多显示不回归。不要直接从UOS拷贝当前上下文或更换program值。
3. 若证实需延迟完成同一次Capture，应保持**一次请求、有界截止、原来源与原IC绑定、策略/取消代际和敏感检查**；事件驱动等待与自动重新捕获不是同一承诺，需先明确设计，不能从同program任取上下文或换成last-used IC。当前代码不实施此候选。
4. 单独保留提交阶段原IC恢复超时及中文撤销问题；不能以修复Capture顺序替代这两项验收。没有因果证据前不盲加固定sleep、超时、重试或放宽守卫。

本轮确认现有拒绝是按安全边界工作，因此不凭假设提交生产“修复”。历史前轮两次能力失败没有当时原因码，不能事后断言也是NO_CONTEXT。

## 6. 复核、准备阶段与清理

本轮当前启用CTest12/12通过（13.25秒），设计/证据校验61/61通过；将主显示验收/历史原因已解释/原生顺序已验证/共享总线已实施/守卫已放宽置true，或固定成绩改10/10，六组反例均被拒绝。事件字段白名单与workflow历史保留核对通过，`git diff --check`通过。独立只读审查无阻塞项，复跑61/61，确认计数/合成截图/因果边界一致；它未重跑桌面或CTest，不冒称二次独立桌面认证。未改变二进制，不重新构建/要求安装相同载荷。

准备阶段假模型漏`done_reason=stop`产生1次INCOMPLETE_OUTPUT；修正的是临时测试服务，退出该准备会话后重新创建正式文档和产品进程，失败不混入正式32次完成/52次Capture。早期Python过滤监视启动后未持续运行，未用其空文件推断无事件；有效焦点证据来自精确sender过滤的profile模式。原始准备日志只在临时目录，无正文抓包或用户截图。

正文截图由合成材料人工核对，COMMIT_SENT不等于宿主ACK；英文替换同时覆盖所选单词后的空格，最终显示`Replacementsynthetic`，这是本轮选区语义而非保留所有空白的认证。中文假模型尾换行造成独立段落，不归为自动格式保持通过。最后明确选择WPS“不保存”，`cmp`原DOCX和测试副本一致；所有私有GUI/Agent、WPS、KWin、Xephyr、模型服务和只读观察进程已退出。用户后台3153与Fcitx3344仍保留原启动时间。

持久证据：`assets/fcitx-diagnostics-installed-20261103/manifest.json`、分组rounds/probes、白名单safe-events、无身份focus/X-focus事件、Qt日志及合成截图。临时工作目录`/tmp/ai-selection-live-20261103`不作为长期依赖。新诊断已安装/加载的事实覆盖前一报告的“待安装”，但不覆盖其未修复边界。
