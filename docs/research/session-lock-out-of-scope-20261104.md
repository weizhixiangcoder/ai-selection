# 0.1.17：取消本期锁屏依赖（2026-11-04）

## 授权、根因与选择

用户报告新系统已解锁但显示“锁屏状态未知，划词已暂停”，随后明确“目前不需要考虑锁屏场景”。
旧Agent只读取com.deepin.SessionManager；接口不存在时lockKnown=false，PolicyUpdate禁用取词。
开发机由旧版代理提供该服务，不能假定其他系统有同一接口。

本轮按缩小后的范围删除锁屏查询、订阅、owner监听和轮询，以及Controller的LockState暂停分支。
不加入更多锁屏接口、不伪造解锁，不改用户配置。默认开关仍开启，已有用户选择保留。
PolicyAck报告真实x11_available；X11断连仍撤销读取、候选、PRIMARY及Fcitx等待。
界面不再承诺锁屏暂停；需要该保护时请手动关闭划词或退出。见D27/ADR-037/R46/T44。

## 测试过程与证据

- 真正红测：配置私有AT-SPI服务后，旧Agent启动专项3行失败；无锁服务无法启用、解锁服务发生
  属性读取、锁定服务无法启用。第一次未配置AT-SPI的崩溃是测试夹具错误，不算红测证据。
  `/tmp/ai-selection-017-red-tests.log`。
- Controller旧代码在遗留未知LockState后清除入口：1失败，
  `/tmp/ai-selection-017-controller-red.log`。
- 新Agent两后端8种启动组合通过：无服务、返回锁/解锁、无X11，属性读取0；发信号、退出服务、
  等待2200ms均不改变已启用状态，用户禁用仍禁用。不向GUI发送LockState或假解锁。
- 首次完整desktop guards为14通过/1失败：选区deadline用例得到POLICY_BLOCKED而非CAPTURE_TIMEOUT。
  保留证据 `/tmp/ai-selection-017-guards-all.log`，没有放宽生产隐私或测试期望；独立重跑该生命周期
  为3通过/0失败。中间一轮完整guards为16通过/0失败，包括新增真实空白Xephyr终止后断连取消及拒绝
  重新启用，见 `/tmp/ai-selection-017-guards-final.log`。单次重跑通过不证明消除了原时序不稳定。
- 独立只读审查指出旧UI锁屏承诺、假解锁夹具及断连覆盖写回unknown提示。移除旧承诺/夹具，
  断连后保留检查原应用且不要重复提交提示；追加专项先得到2行失败，再修复。
  `/tmp/ai-selection-017-review-red.log`。
- 断连后紧跟的Capabilities会再次覆盖提示：新增两行回归均失败，修复为由SessionUnavailable
  负责终态提示。真实断连测试还发现notifier和100ms timer重复发送两次断连；新增唯一事件断言
  得到1失败后，改为notifier断连时同步停timer。未删除真实断连取消或降低断言。
  `/tmp/ai-selection-017-capability-red.log`、`/tmp/ai-selection-017-disconnect-red.log`。

## 守卫和验收边界

保留X11可用性、来源窗口/进程、隐藏、取消、诊断/实验模式限制、最终host及一次性写回守卫。
已经送达Bridge的提交不能保证撤销；终态警告不等于能阻止宿主已经生效的修改。
Controller断连测试包含合成事务与事件，不等于所有真实Bridge在途场景或全部应用验收。
真实X server断连用例覆盖DDE后端的xcb检测链；不据此宣称全部XRecord异常退出路径已认证。
没有读取真实Key、修改用户模型配置、对用户文档写回或重启主会话/Fcitx。
本轮包未自动安装，安装后的真实桌面验收需用户执行；无需为本次修复重启Fcitx或系统。

## 当前验证与交付

- 最终Debug完整构建退出0，标准CTest **13/13**，设计合同 **71/71**；两个Python脚本语法通过。
- 最终启动/真实断连/monitor专项 **15 passed / 0 failed**，断连只发送一次SessionUnavailable；
  `/tmp/ai-selection-017-guards-focused.log`。两种后端启动不依赖锁屏服务仍通过。
- 最终Controller范围专项 **15 passed / 0 failed**，包含两种写回状态及后继Capabilities不覆盖提示，
  Agent wake完整 **82 passed / 0 failed**。日志为`/tmp/ai-selection-017-controller-final2.log`、
  `/tmp/ai-selection-017-agent-final2.log`，不含真实选区/Key。
- 真实DDE monitor在空白私有X显示注册并匹配实际Agent PID，启用/干净退出两项通过；
  不发真实桌面输入、不读正文，不依赖锁屏，`/tmp/ai-selection-017-dde-final.log`。
- 完整desktop guards并非稳定全绿：第一次为14/1，中间16/0；最终两次均15/1，分别在
  deadline用例得到POLICY_BLOCKED、以及reparent后未收到SelectionReady。保留
  `/tmp/ai-selection-017-guards-final2.log`、`/tmp/ai-selection-017-guards-final3.log`。
  本轮启动/真实断连/monitor组均通过，长生命周期合成取词用例仍不稳定，不能隐去或将中间
  一次全绿当最终全绿。本轮未放宽来源/隐私/时序校验来迁就该失败，也未证明其完全无关。
- Controller全套 **132 passed / 3 failed / 3 skipped**；失败仍是旧版已独立复现的两行
  optionalCloudConfirmationCancelsWithoutRequest及panelReferenceExpansionAndRetryAfterTaskFailure宽度。
  前轮基线证据见[0.1.16记录](api-key-visibility-icons-20261104.md)，本轮记录
  `/tmp/ai-selection-017-controller-all-final.log`。未改旧云端确认策略或宽度断言。
- 2026-11-05完成`dpkg-buildpackage -us -uc -j8`，退出0；私有构建标准CTest **13/13**、
  设计 **71/71**，两个desktop入口文件校验通过。包为`/home/wzx/ai-selection_0.1.17_amd64.deb`。
  21个普通安装文件与最终暂存载荷逐字节一致；包内私有资源仅链接生产GUI，不进入Agent、
  Controller或设置测试程序。没有读取/打印私有Key正文。
- 源码归档路径检查不含私有Key文件、credentials.json、生成资源代码或CMakeCache；
  沿用的源码打包规则仍包括.git元数据，本轮未修改该无关规则，也未审计所有历史Git对象，
  因此这不等于历史秘密扫描。内部deb含可提取共享凭据，源码归档也不能未经审查公开分发。
- 完成记录后刷新源码/二进制包；本机检查脚本为`/tmp/ai-selection-017-package-check.py`，
  完整模式另比对归档内README、workflow-state和本记录与当前文件。
  未自动安装，不声称真实新系统或全部宿主安装后验收通过。
