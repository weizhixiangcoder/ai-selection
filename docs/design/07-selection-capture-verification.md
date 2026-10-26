# 07 划词无浮窗故障验证（2026-10-26 更新）

## 现场与结论

用户描述：编译安装后在文本编辑器选中文本，仍无AI入口。初次现场取证为2026-10-23，2026-10-26补充最终回归。本次没有访问真实用户文档、已有选区、模型凭据或云端模型。

1. **安装包不是最新代码**：现场`dpkg-query -W ai-selection`是历史`0.2.4`；`/usr/bin/ai-selection`的SHA-256为`a76eabc3906ff48c10f84ac3ce72e440e108d460e5844904005c9f4339c1af8b`，与10:59生成的`ai-selection_0.2.4_amd64.deb`内程序完全相同，与16:41生成的0.1.3程序不同。运行实例为`115289`，代理`115308`。进程禁止dump，未绕过`/proc/<pid>/exe`权限限制，故不宣称已读到运行映像散列；但安装路径确实仍是旧程序，且二次启动仍可复现旧DPI警告。
2. **存在独立于错包的代码故障**：真实旧接口`com.deepin.api.XEventMonitor.RegisterFullScreen`返回普通字符串`the areas has been registered`而非DBus错误。旧代码仅看`isError()`，将这串文本记为区域ID并报告ready；实际鼠标信号携带的是正常区域ID，始终不匹配，所以不会进入Candidate，更谈不上显示入口。诊断时旧代理区域归属代理PID `2101`，并非调用应用。
3. **真实原生接口可用**：现场introspection确认`org.deepin.dde.XEventMonitor1`、对象路径`/org/deepin/dde/XEventMonitor1`。用独立诊断客户端注册，返回有效区域ID，DebugGetPidAreasMap归属该客户端PID，UnregisterArea返回true。测试只注册/注销自己在原生接口上的区域，不撤销其他应用区域。旧接口的错误字符串尝试注销返回false，没有移除正常区域。
4. **最新代码在编辑器的点命中仍有缺陷**：隔离启动Deepin Editor 6.5.52及临时合成文档，原代码返回`SAFE_TARGET_UNAVAILABLE`。其AT-SPI component可先命中非文本空容器，文本对象又含非文本viewport；原算法遇到空子节点即返回，没有继续包含释放点的几何路径或安全Text祖先。修正后实际获得`SAFEEDITORTEXT`选区，未读取全文。

## 实现调整（0.1.4）

- `src/selection-agent/agent.*`：代理启动时优先原生已注册/可激活服务；原生不存在才用旧接口。区域ID必须为32位小写十六进制；DBus错误、空ID或其他字符串不能报告就绪。失败只输出固定原因码，日志不输出原始服务回复。原生注册失败不回退到已知可能丢身份的旧代理。
- `src/selection-agent/accessibility.cpp`：安全空容器允许继续按点几何查找；最深非文本viewport可回到安全Text祖先。密码/unknown/invalid/defunct、调用错误、预算耗尽向上传播阻断，不允许祖先回退或终端兼容绕过。仍限制128节点、1秒点命中及完整来源/祖先链验证。
- `src/app/controller.cpp`：非法ID也触发既有恢复定时器并在设置显示错误，不再假称鼠标源可用。
- 新增/扩展的探针与服务替身仅编入测试程序，不安装进产品；模型配置、输入法、回写能力与凭据存储未改动。

## 可重复验证

```sh
cmake --build build -j8
ctest --test-dir build --output-on-failure
python3 tests/integration/run_desktop_checks.py --build build --real-hosts
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host editor --host browser
python3 tests/integration/check_dde_monitor.py --build build
python3 docs/design/validate_design.py
dpkg-buildpackage -us -uc -j8
```

`--real-hosts`额外依赖Deepin Editor、Firefox、Deepin Terminal、xdotool、gdbus和xprop。所有宿主均启动在私有Xephyr/DBus和临时XDG目录；编辑器只打开临时合成文件，浏览器使用临时profile和本地网页，终端只打印合成输出。

`--host`可重复指定本轮要验证的宿主，不改变默认全宿主检查，也不把未选宿主记为通过。夹具选择目标时先聚焦再全选，避免焦点切换清除选区；宿主窗口按可见大窗口筛选，不依赖X窗口枚举顺序。编辑器连续手势之间清除旧选区并等待双击间隔，避免把下一次拖选解释成原选区拖放。

验证分层：

| 层级 | 本次证据 | 边界 |
| --- | --- | --- |
| 真实DDE服务 | 原生注册按诊断客户端PID归属，注销true；旧代理普通字符串错误已复现 | 不等于真实桌面鼠标全链路通过 |
| 编辑器实际取词 | 安装的Deepin Editor、合成文档、实际鼠标选区，经AT-SPI取得预期文本 | 只读普通文本；回写、复杂文档与混合DPI未认证 |
| 完整产品入口 | 产品`ai-selection`和真实代理、真实编辑器，双击/拖选分别到新`selection.ready`且找到40×40可见AI窗口 | DDE鼠标与锁屏服务是私有替身；未请求模型 |
| 安全回归 | viewport命中成功、密码点命中拒绝、旧代理错误/空ID失败关闭；现代与旧服务共存选择现代 | 不是所有控件/桌面环境认证 |
| 其他宿主 | Firefox实际AT-SPI选区通过；Deepin Terminal初次取词曾通过，最终复测返回`SAFE_TARGET_UNAVAILABLE` | 终端当前不记PASS，完整`--real-hosts`仍失败；没有放宽隐私守卫绕过。终端完整入口及五类认证未完成 |
| 真实产品代理注册 | 初次锁屏正确阻断且无残留；2026-10-26解锁态重跑，真实产品代理原生注册归属本进程PID，退出注销成功 | 只验证注册/守卫，不在真实桌面选取用户文本，未修改会话锁屏状态 |

`check_dde_monitor.py`继承真实会话总线，但将产品代理的DISPLAY指向全新空Xephyr，根窗口没有来源窗口属性，因此不从真实桌面取词；不生成真实桌面鼠标/键盘输入。脚本验证真实锁屏守卫，解锁态验证注册的实际代理PID与退出注销；锁屏态只验证阻断并明确报告SKIP，不能把SKIP计作解锁态通过。

最终构建、回归数量与打包结果见[当前实现状态](06-implementation-status.md)；可再生详细日志保存在本机`/tmp/ai-selection-editor-*`、`/tmp/ai-selection-terminal-check.log`和`/tmp/ai-selection-real-dde-monitor-complete.log`，不是构建依赖或长期唯一证据。

## 安装与现场复测

本次继续仓库0.1.x版本序列，**0.1.4代码比现场历史0.2.4更新，但Debian数值排序更低**。不能根据最高数字/通配符或“有包生成”推断已运行最新代码。

1. 构建成功后明确安装`../ai-selection_0.1.4_amd64.deb`，不要使用会选中历史0.2.4的通配符。用`dpkg-query -W ai-selection`确认磁盘包版本，用`ai-selection --version`确认新磁盘程序版本；`--version`不证明旧后台实例已被替换。
2. 从托盘“退出”旧实例，再执行`ai-selection --settings --debug`。单实例激活不是重启，覆盖磁盘二进制也不会自动替换进程内旧映像；不要为排查停止用户其他应用。
3. 解锁桌面并确认启用划词，在编辑器新建非敏感临时文档，重新拖选或双击文字后释放；应先出现AI圆形入口，点击再展开技能。入口出现不依赖API Key或模型连通。
4. 正常日志顺序包含`capture.monitor.ready`（`code=DDE_MONITOR_NATIVE`）、`selection.candidate`、`capture.ready`、`selection.ready`；日志不得包含选中文字、窗口标题、路径或凭据。完成排查后关闭诊断。

本次未自动安装/降级包或停止用户后台应用；真实DDE鼠标→现有用户编辑器完整交互还需上述现场复测，不把隔离通过写成已验收该场景。
