# 翻译下拉框调查与隔离验证（2026-11-04）

主会话独立复验：xcb完整73/73通过，实际私有Debian Release构建中的同源UI测试
原生dxcb聚焦35/35通过（32鼠标行+guard+生命周期）；不是安装GUI的手工点击认证。
日志/tmp/ai-selection-dropdown-final.log及installed-dxcb.log。安装payload与包21/21
匹配，默认入口跨进程验证另见startup-defaults-dropdown-validation-20261104.md。

## 边界与当前状态

- 本轮仅允许修改 `src/ui/resultpanel.cpp/.h`、`tests/unit/result_visual_tests.cpp`
  （必要时 `tests/unit/scope_ui_tests.cpp`）和本记录。不得提交或改 changelog/controller。
- 不读取密钥、未跟踪 `scale@192.168.137.157`、真实文档或剪贴板，不操作主进程；
  不更改用户 capture 配置，不进行云端请求或把夹具回答称为云端成功。
- 系统已重启，上一轮 `/tmp/basic-ui-20261104` 等材料不存在，不作为本轮证据。
- 阶段：根因调查、红测试、最小修复、原生 X11 回归和人工截图检查已完成。
  本轮没有提交、改 changelog/controller 或扩写实现状态文档。

## 已确认事实

- `resultSkill`、`resultTranslationTarget` 和 `resultPolishTone` 为 `ResultComboBox`。
- 修复前 `resultSourceLanguage` 为 `QLabel`，没有下拉模型或鼠标交互。
- 设计 19/20 明确当前只支持自动源语言；域模型与请求参数没有手动源语言接口。
  本写集不能假装接入手动源语言。计划源语言下拉仅提供实际支持的“自动检测”，
  选择此项不得触发重复请求；新增手动源语言需要另行批准扩大写集。
- 生成中或 Fcitx 写回在途时禁用参数属于既有安全约束，不能用解除禁用作为修复。

## 验证方法

1. 使用 `tests/integration/run_desktop_checks.py` 中的隔离方法重建 Xephyr、私有
   D-Bus、独立 XDG 目录，只运行 UI 测试，不启动主程序/Agent/真实宿主。
2. 原生 `xdotool` 鼠标分别点击文字区和箭头区；验证可见 popup、鼠标选项选择、
   任务信号次数及当前参数、旧结果失效、无意外关闭或拖移。
3. 记录先红后绿日志、真实 Qt6/DTK6 xcb/dxcb 验证及未覆盖边界。

## 红测试与修复进度

- 新构建仅生成 `result-visual-tests` / `scope-ui-tests`，配置时明确 unset
  `SELECTION_BUNDLED_KEY_FILE`，未读取或打包凭据。
- 最初原生鼠标测试过早获取 WM/DTK 窗口坐标，产生额外技能/目标点击失败，
  `/tmp/translation-dropdown-20261104/red-dxcb.log` 不作为这些控件产品缺陷证据。
- 显示激活后等待 250ms 稳定窗口位置，连续两批只剩源语言失败：
  `red-stable-dxcb.log`、`red-popup-escape.log` 均为 **8 passed / 2 failed / 0 skipped**。
  失败为 source-text/source-arrow 找不到 `QComboBox`；技能、目标、润色的文字区/
  箭头区打开、选项选择通过，popup Esc 不误关面板也通过。
- `red-guards.log` 为 **2 passed / 1 failed**，源语言缺少交互控件，生命周期之外
  的失败是 `translationDropdownsRespectTaskAndWritebackGuards`。
- 最小实现：把源语言 `QLabel` 替换为 `ResultComboBox`，仅提供真实支持的 `auto`
  （自动检测），取消旧标签专用样式；纳入既有 busy/writebackPending 禁用循环。
  不新增源语言请求接口、不连接重复任务信号，技能/目标/语气原生处理保持。

## 最终验证结果

环境为 Qt/QtTest **6.8.2**、DTK Widget **6.7.42**、Chameleon、Xephyr **1280×900**
与私有 KWin/D-Bus。每批测试单独分配 displayfd、XDG config/cache/data/runtime；
复用仓库桌面脚本的 `terminate`、Xephyr 参数及 `session-bus.conf` 模板，未调用其
主程序/Agent/真实宿主测试入口。私有 D-Bus 的服务目录为空，不连接真实密钥环。

以下路径均相对本轮新建 `/tmp/translation-dropdown-20261104/`。统计含 QtTest 生命周期。

| 项目 | 结果 | 证据 |
| --- | --- | --- |
| 最终 result-visual，原生 dxcb | 73 passed / 0 failed / 0 skipped | `final-dxcb.log` |
| 最终 result-visual，原生 xcb | 73 passed / 0 failed / 0 skipped | `final-xcb.log` |
| scope-ui，原生 dxcb | 21 passed / 0 failed / 0 skipped | `final-scope.log` |
| 2 倍缩放串行复核，原生 dxcb，点击矩阵+状态守卫 | 35 passed / 0 failed / 0 skipped | `verify-scale-2.log` |
| 1.25 倍缩放补充矩阵（增加 activated 断言前，同一产品修复） | 34 passed / 0 failed / 0 skipped | `green-scale-1.25.log` |
| 最终编译及空白检查 | 编译退出 0；git diff --check 退出 0 | `build-final.log`、`final-diff-check.log` |

新增原生矩阵为 4 控件 × 2 点击区域 × 2 界面语言 × 2 调色板，共 **32 行**。
真实鼠标由私有 DISPLAY 内的 `xdotool` 注入；不是 `.showPopup()`、`.click()` 或
`setCurrentIndex()` 绕开输入。高 DPI 将 Qt 逻辑坐标换算为该隔离单屏原生坐标。
验证包括：

- 文字/箭头点击后 popup 可见，打开本身不发任务，不意外拖移面板。
- 鼠标点选后 popup 关闭、`activated` 恰好一次、数据值匹配。
- 技能选“扩写”、目标选 `en_US`、语气选 `formal`：每次恰好一个 taskRequested，
  旧回答清空、旧复制不可用；只验证 UI 信号，不启动实际 AI 请求。
- 源语言选唯一真实支持的 `auto`：确有 activated，但任务信号为零，保留原回答，
  没有虚构手动源语言传递或云端翻译成功。
- popup Esc 只关闭 popup，不误关结果面板；随后面板 Esc 仍请求关闭。
- begin/失败/完成/写回在途与恢复期间，各下拉禁用/启用符合既有守卫。

`scope-ui` 的复制用例只先写入其内置合成字符串，再检查**隔离 X 显示**的剪贴板，
未读取宿主真实剪贴板。其余本轮新增用例不操作剪贴板。所有显示与 WM 子进程已清理。

### 保留的失败和边界

- `final-scale-2.log` 保留一次四批并行运行时 **34 passed / 1 failed**：
  `target-zh-light-text` 未观察到 popup。未改产品代码、未重试点击来放宽断言；
  同一最终测试串行重跑为上表 35/0。未确定其时序根因，不宣称全面高 DPI 稳定性验收。
- `final-xcb.log` 有一次 `org.a11y.Bus` ServiceUnknown 警告：隔离 bus 明确不提供
  该服务。不是测试失败，也不表示主桌面无障碍状态已验收。
- 稳定隔离 ready 状态下，既有技能/目标/语气没有复现产品缺陷；本轮修复的是已证实的
  源语言标签无交互。若用户指的是请求长期在途时技能/目标禁用，那属于 busy 状态及
  云端诊断，不通过解除安全禁用或改 controller 修复。
- 主会话的初始化、云端诊断、controller 历史 optionalCloud/布局/超时问题与打包，
  不属于本轮结果。不运行真实云端，不声称请求质量/模型成功或全产品回归通过。
- 设计 19/20 的“源语言显示自动检测”在本轮仅改变交互表现：现在可展开并选唯一 auto，
  功能能力仍是自动检测。手动源语言/新增语种需另行扩大写集并评审。

## 路径和复现

本轮产品改动：`src/ui/resultpanel.cpp`、`src/ui/resultpanel.h`。
回归改动：`tests/unit/result_visual_tests.cpp`；未修改 `scope_ui_tests.cpp`。
文档新增：本文件。工作树其他文件由主会话维护，不归入本轮改动。

```sh
env -u SELECTION_BUNDLED_KEY_FILE cmake -S /home/wzx/ai-selection \
  -B /tmp/translation-dropdown-20261104/build -G Ninja \
  -DBUILD_TESTING=ON -DSELECTION_ENABLE_DESKTOP_TESTS=OFF
cmake --build /tmp/translation-dropdown-20261104/build \
  --target result-visual-tests scope-ui-tests -j2
python3 /tmp/translation-dropdown-20261104/run-isolated.py final-dxcb dxcb result-visual-tests
python3 /tmp/translation-dropdown-20261104/run-isolated.py final-xcb xcb result-visual-tests
python3 /tmp/translation-dropdown-20261104/run-isolated.py final-scope dxcb scope-ui-tests
QT_SCALE_FACTOR=2 python3 /tmp/translation-dropdown-20261104/run-isolated.py verify-scale-2 \
  dxcb result-visual-tests dropdownsOpenAndSelectWithNativeMouse translationDropdownsRespectTaskAndWritebackGuards
```

`run-isolated.py` 为本轮临时驱动，下次重启后不假设仍存在；应依仓库
`tests/integration/run_desktop_checks.py` 的隔离方法重新生成，只运行上述 UI 测试。
不可直接在真实 DISPLAY 设置 `AI_SELECTION_SYNTHETIC_SESSION=1`。

最终截图位于 `final-dxcb-screenshots/`、`final-xcb-screenshots/`：
每个数据行包含 popup 和 `*-panel.png`。已人工检查源语言唯一自动检测、目标三选项、
技能六选项及英文暗色截图；截图仅为合成材料。`evidence.sha256` 留存日志、临时驱动和
最终关键截图散列；原始 /tmp 材料不承诺跨重启保存，本文件保留结论与限制。
