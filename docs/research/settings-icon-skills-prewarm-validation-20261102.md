# 设置图标与技能页预热验证（2026-11-02）

## 范围

验证设置窗口首次打开体验和独立 AI 划词图标资源，不读取真实 API Key，不调用云端模型，不操作用户剪贴板、WPS、浏览器或 PDF。

## 实现

- `Selection::applicationIcon()` 从 Qt Resource 返回 16/24/32/48/64/128/256/512 多尺寸统一图标。
- `main()` 设置应用级图标和 desktop file name；Controller 设置窗口与托盘图标。
- CMake 安装 SVG 及 16/24/32/48/64/128/256/512 像素 hicolor PNG；Debian 显式安装 `usr/share/icons/hicolor`。
- 设置窗口显示后的空闲事件预创建 `FeatureSettings`；关闭窗口会停止预热、失效当前页计时周期，避免后台无意义初始化或旧回调污染新打开周期。
- 技能页记录选择、首次绘制、绘制后事件循环检查点三个阶段的固定事件和耗时；最后一个事件名为 `settings.page.ready`，不等同真实输入延迟或合成器呈现。
- 自启动系统文件与用户级自启动生成器使用同一图标；窗口隐藏停止预热并递增计时revision，析构先移除全局事件过滤器，防止窗口销毁时访问已析构计时器。

## 证据

构建命令：

```text
cmake --build build --target settings-feedback-tests ai-selection -j2
```

专项命令使用临时 `XDG_CONFIG_HOME`、`XDG_DATA_HOME`、`XDG_CACHE_HOME`、`AI_SELECTION_SYNTHETIC_SESSION=1`、Qt offscreen、Fusion 和私有 D-Bus 会话运行：

```text
build/settings-feedback-tests settingsHaveDedicatedApplicationIcon autostartUsesDedicatedApplicationIcon skillsPrewarmOnlyAfterSettingsAreShown closingSettingsCancelsPendingPrewarm closingSkillsPageInvalidatesReadyCallback cachedSkillsPageReportsPaintAndReady
```

结果：`Totals: 8 passed, 0 failed, 0 skipped, 0 blacklisted`；完整设置回归另通过 `28 passed, 0 failed`，完整 CTest 通过 `11/11`。

专项8项及完整设置28项均包含QtTest初始化/清理。当前CTest注册的11组不包含完整隔离桌面/AT-SPI或Controller专项，不覆盖已有历史失败。设计校验59/59、两份desktop文件校验和`git diff --check`通过。

### 红灯与修复过程

本轮审查补充测试先复现大尺寸QIcon不足、自启动旧图标及关闭后旧ready事件；最小实现后专项8/8通过。全设置回归又暴露预热旧语义断言和自启动测试文件清理问题，按新批准语义调整测试并隔离文件。新增Hide过滤触发一次真实析构段错误：`DMainWindow`成员晚于计时器析构，应用级事件过滤器仍访问计时器；在Controller析构入口移除全局过滤器后完整设置28/28通过。失败未计作通过。

### Debian与隔离X11

- 原命令`dpkg-buildpackage -us -uc -j8`初轮成功；审查追加修复后同命令重建被外部SIGTERM终止（143，未见编译错误）。用`dpkg-buildpackage -us -uc -j8 -nc -F`保留构建目录续跑成功，未跳过包内11/11测试。
- 最终包为`/home/wzx/ai-selection_0.1.15_amd64.deb`；核对包含8个PNG、1个SVG及两份新图标启动器。不自动更改用户此前指定的版本号。
- 解包最终deb，在临时配置/数据/缓存/runtime、私有D-Bus与Xephyr上运行包内`ai-selection --diagnostic-only --settings --debug`；未安装或激活真实后台。
- 稳定窗口属性：`WM_CLASS(STRING) = "ai-selection", "ai-selection-dev"`；`_KDE_NET_WM_DESKTOP_FILE(UTF8_STRING) = "ai-selection"`；`_NET_WM_ICON`显示16/24/32/48/64/128/256px。512px已由QIcon测试和包内资源确认，本次未证明X11属性发布512px。最初窗口定位失败与对全部8尺寸的X11断言失败属于探测/范围假设问题，不计为通过。
- 在合成空配置概览页完成预热后，鼠标点击技能导航进入真实生产控件：本次初始化24ms、选择至首绘14ms、至绘制后检查点43ms，只初始化一次。不是多次统计或真实DDE主题性能承诺；立即直达技能页仍可能承担创建成本。
- 临时证据目录：`/tmp/ai-selection-package-final-2pbl0s8l`，含安全诊断日志和xprop输出，不提交临时原始文件。

## 限制

专项测试与解包运行验证资源、生命周期、日志和隔离X11窗口属性，不等同真实 Xorg/DDE 任务栏现场验收。安装本轮deb后仍需确认Dock窗口归组及托盘显示同一图标。真实DDE主题、WPS、浏览器、PDF和云端请求不在本轮范围内。最终验证记录补入后需刷新源码包，避免把早轮归档当作最终文档。
