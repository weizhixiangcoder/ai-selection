# 08 浏览器划词无入口验证（2026-10-26）

> 本章记录0.1.5异步等待修复。0.1.6默认鼠标源已改为XRecord，实际双击/拖选与密码拒绝再次验证；最新安装包和边界见 `09-xrecord-selection-verification.md`，本章旧包命令不作为当前安装建议。

## 现场与原因

用户安装0.1.4后，浏览器选中文字仍无AI圆形入口。现场包版本已是0.1.4，不沿用上轮“安装旧0.2.4”的结论；没有读取真实用户网页、选区、配置中的Key或模型内容，也没有结束用户浏览器/助手进程。

上轮Firefox仅验证`selection-probe`按点读到选区，**没有验证产品代理→控制器→可见入口**。本轮补上该链路后复现：鼠标Candidate已建立，60ms去抖后的读取返回`SELECTION_NOT_FRESH`，代理销毁候选；真正的`object:text-selection-changed`随后到达，无法再显示入口。一组隔离日志的首次读取为01:56:45.657Z，事件为01:56:46.102Z，晚约445ms。并非Key、模型或输入法问题。

## 实现与安全边界

- `src/selection-agent/agent.*`保留60ms首次读取，暂未就绪时80ms重试；仅允许三类原因码：`SELECTION_NOT_FRESH`、`SELECT_UNAVAILABLE`、`SELECTION_RANGE_UNSUPPORTED`。
- 截止固定为当前鼠标释放后1200ms，重试不延长。复核原候选、启用/锁屏状态、前台窗口、PID、进程起始时间，保留最初按下时间与PRIMARY revision基线。异步成功/PRIMARY返回也不得越过截止；超时`CAPTURE_TIMEOUT`，不接受迟到事件。
- 密码/未知角色/受限祖先链、身份不匹配和目标失效不进入重试；取消、新鼠标按下、锁屏、策略变化和来源失效仍停止等待。没有新鲜证据不读PRIMARY，不读CLIPBOARD，不模拟复制、不读全文，不增加浏览器插件。
- 日志只增加固定事件名、新鲜度布尔值和年龄/固定原因码；不记录选区、正文、网页、模型配置或来源路径。默认日志仍关闭。

## 验证方式

```sh
cmake --build build -j2
ctest --test-dir build --output-on-failure
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host editor --host browser
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host browser --hosts-only
python3 docs/design/validate_design.py
dpkg-buildpackage -us -uc -j8
```

`--hosts-only`跳过通用夹具套件，只用于定位所选宿主，不计作完整CTest。所有应用均在私有Xephyr/DBus、临时XDG目录中启动；Firefox使用独立profile和临时合成HTML，DDE鼠标/锁屏为私有替身，不改变真实全局无障碍、浏览配置或锁屏。

新增合成回归：释放后400ms才全选应成功；等待中取消后迟到事件不得恢复；1800ms才到达的选区不得越过1200ms截止。保留旧监听/原生优先、PRIMARY、源销毁与锁屏回归。真实Firefox双击和拖选检查产品`selection.ready`及40×40可见窗口；密码框坐标由测试专用AT-SPI角色/几何定位得到，不读密码正文，事件可见时`POLICY_BLOCKED`、事件被宿主抑制时`CAPTURE_TIMEOUT`均须无SelectionReady、无入口，不能误用上一轮选区。探针和定位入口只存在测试构建、不安装。测试探针使用父子管道明确等待合成手势完成，再有界等选区就绪，避免固定600ms在机器繁忙时先于鼠标完成读取。

最终实测数量与未覆盖项见[实现状态](06-implementation-status.md)。本机日志`/tmp/ai-selection-browser-*.log`仅为可再生产物，不是构建依赖。上轮终端最终复测失败仍保留，不将Firefox通过升级为全部浏览器、终端、办公/PDF或五类兼容已通过；也未认证混合DPI、入口P95或模型质量。

## 安装与现场复测

明确安装`../ai-selection_0.1.5_amd64.deb`，从托盘退出旧后台，再执行`ai-selection --settings --debug`。仅覆盖磁盘文件/再次打开设置不会替换旧进程。重新在非敏感临时网页选择文字；先出现AI入口，点击后才选技能，入口不依赖API Key。等待窗口是上限，不承诺固定延迟或所有网页都可读。现场真实用户页面未验收；保留日志原因码即可，不需要分享网页正文。
