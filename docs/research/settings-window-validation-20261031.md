# 0.1.15 配置窗口验证记录

日期：2026-10-31；设计D24/R40/ADR-034/T41。仅原生Qt6/DTK6设置界面和保存语义，不新增取词或写回能力。

## 实现与边界

- 880×640、最小700×500、190px左导航、五页独立滚动及固定底部反馈/操作。
- 草稿与运行策略分离；取消/关闭重置，应用不关闭，保存成功才关闭。页内保存、删除已存凭据、日志调整为独立即时动作，不承诺回滚。
- 保留既有明文Key配置、端点绑定、已保存配置测试、隐藏应用名称/路径和逐项恢复。多文件失败不承诺原子性。

## 验证状态

| 验证 | 实际结果 |
| --- | --- |
| Debug构建 | `cmake --build /tmp/ai-selection-wps-controller-build -j6` 通过 |
| 设置专项 | `run_desktop_checks.py --settings-only`，私有Xorg/DBus/临时配置，**13/13 PASS，进程正常退出**；含草稿、失败恢复、未变更凭据保留和凭据部分成功提示回归 |
| 缩放 | `QT_SCALE_FACTOR` 1、1.5、2分别运行设置专项，均**13/13 PASS**；检查880×640和700×500逻辑布局，不等同混合DPI真实屏幕适配 |
| 截图 | `assets/settings-window-20261031/` 共20张；只有合成应用/空Key/本地模式，无真实凭据或文档。完成原型并排人工核对及英文导航换行、暗色按钮对比修正 |
| 非桌面回归 | Debug **11/11 PASS**；含UI、翻译、凭据、会话、IPC、Fcitx守卫 |
| Controller专项 | 早轮**55/56**，新增运行态隔离和隐藏恢复等通过，失败为未修改的`panelReferenceExpansionAndRetryAfterTaskFailure`技能框宽度断言；末轮当前源码设置13/13通过后，Controller进程60秒超时，未得到完整计数，不能沿用早轮计数当作末轮结果 |
| 完整Debug | 末轮当前源码**11/12**，隔离桌面停在`ActiveSelectionTests::initTestCase`的`reply.isValid()`失败；前一轮为取消候选用例实际`TEST_TIMEOUT`而非`SELECTION_NOT_FRESH`。未到后续Controller/Fcitx全链路；不同失败不合并为单一根因，也未放宽守卫。末轮与打包并行，记录执行事实但不推断为纯负载原因 |
| 设计校验 | **57/57 PASS**；仅合同一致性，不等同57组产品运行验收 |
| Debian | 完整`dpkg-buildpackage -us -uc -j8`退出0，包内默认**11/11 PASS**，主包`ai-selection/0.1.15/amd64`；安装清单仅两个产品程序及原Fcitx插件/配置，无测试程序或用户配置 |
| 代码审查 | 两轮凭据/共享配置失败污染问题修复后，新增未变更凭据保留、部分成功提示和翻译器/调色板清理回归通过；未宣称真实DDE或完整桌面无阻塞 |

最终只读代码复审确认两项P2已关闭：普通配置失败不再清空未改动的运行Key；模型页不会覆盖部分成功警告，重试只恢复最终endpoint精确匹配的凭据。剩余覆盖限制是部分成功发生瞬间的云端拒绝未直接断言、文件故障夹具中途断言失败时未全面作用域恢复；后续测试位于临时配置内，不扩大为生产状态认证。三档缩放13/13的最终日志使用下列`final-scale`路径，旧`translator-scale`日志仍为早期11/11，不作最终证据。

日志：`/tmp/ai-selection-settings-retry-green.log`、`/tmp/ai-selection-settings-final-scale-{1,1.5,2}-20261031.log`、`/tmp/ai-selection-nondesktop-final-20261031.log`、`/tmp/ai-selection-controller-final-20261031.log`、`/tmp/ai-selection-settings-current-full-regression-20261031.log`、`/tmp/ai-selection-0.1.15-buildpackage-final2.log`。前轮取消候选失败见`/tmp/ai-selection-settings-final-regression-20261031.log`。临时日志不是长期唯一事实，结果和限制保存在本文件。

未安装本轮deb，未退出用户旧后台、未重启Fcitx或用户应用。安装和真实DDE主题验收留给用户明确执行；包构建通过不是完整发布许可。构建后同步本证据，最终使用`dpkg-buildpackage -F -us -uc -j8 -nc`刷新文档/源码归档，并与工作区核对，不把其称为第二次干净重编译；该刷新日志为`/tmp/ai-selection-0.1.15-document-refresh.log`。既有native源码归档VCS风险仍按打包文档限制分发，不把内容一致视作发行许可。

## 2026-11-01 设置按钮状态修复

用户反馈配置界面底部“取消 / 应用 / 保存”按钮悬停和按下时没有视觉变化。根因是设置根节点的 QSS 只定义了普通态/禁用态，保存按钮的局部渐变样式也没有覆盖 `:hover` 与 `:pressed`；按钮信号链正常。

- `src/app/controller.cpp` 为普通 `QPushButton` 增加主题感知的 `:hover`/`:pressed` 规则，为保存按钮渐变增加对应的亮化/按下状态，并显式定义保存按钮禁用态。
- `tests/integration/settings_feedback_tests.cpp` 在亮色/暗色合成主题下对三个按钮检查普通、悬停、按下和禁用截图状态，并保留原草稿操作专项。
- 已验证：设置专项 `15/15` 通过；构建目标 `settings-feedback-tests` 成功。
- 一次从全新不完整构建目录直接执行 `ctest` 未通过，原因是其他测试目标尚未构建，报告为环境/构建准备不足，不是本次按钮修复回归。

## 测试误运行说明

一次设置测试直接执行时未带临时XDG配置目录，覆盖了当前用户的普通QSettings配置为合成测试值；未修改凭据文件，随后已停止该执行。原普通配置未预先备份，无法声称已恢复，用户需要重新核对模型/端点、开关及技能设置。本轮增加启动前临时目录及合成会话检查，测试构建禁启动真实agent，后续均使用隔离目录/显示。此事件不属于产品自动迁移行为，不掩盖为验证成功。

## 未扩大验收

Fusion调色板/隔离Xorg截图不代表真实DDE主题、窗口管理器和混合DPI现场验收。上一轮AT-SPI回归失败保留；本轮控制器回归另遇未修改结果面板的宽度断言，未为设置任务更改无关结果面板。无真实云端请求、用户文档内容或WPS/PDF新增认证。

OpenSpec CLI检查发现当前未安装；未擅自全局安装、未伪造OpenSpec格式或写Jira。本次沿用已批准D24及现有项目设计合同实现，工具链启用另经用户确认。

本轮收尾复测发现英文视觉用例的翻译器生命周期会污染后续语言用例；现已改为每个视觉用例独立安装、卸载和销毁，并增加调色板作用域清理。专项复测为13/13且退出码为0。该修复避免了已观测的崩溃/污染现象，但不把Qt/DTK退出崩溃归因写成已被单独证明的根因。
