# 安装版中性界面与云端失败诊断验证（2026-11-02）

## 对象与安装核验

- 用户安装后的 `ai-selection 0.1.15`；对应代码提交 `bea1448`。
- `dpkg --verify ai-selection` 无差异。主程序、代理、Fcitx 插件、应用启动器及自启动文件与本次 deb 解包文件逐一 `cmp` 一致，避免同版本号旧包混淆。
- deb SHA-256：`6435b4c74665ec3fd9e95ef55b6da36f29bc2527fb04cb45f43b7fcab0e286b9`。
- `/usr/bin/ai-selection` SHA-256：`a1a02cc91c8f085438e5174e45753d566820d1da6c87761038688405e1779b2c`。
- `/usr/bin/ai-selection-agent` SHA-256：`d83b08a6cee053f5423f6f4cdbb2b505a05062e2efbd8e040aafab25c0492146`。
- Fcitx 插件 SHA-256：`6e31ffd1b82cb47930af05f2029a6ddbadaf1df1a779194a066fa00842fec331`；这里只核验文件，不重启输入法或认证写回。
- 核验开始时没有正在运行的产品主程序或取词代理；结束时隔离测试进程均退出，不保留测试配置实例。

## 验证方法与结果

使用系统 `/usr/bin/ai-selection --settings --log-level debug`，在独立 Xephyr/X11、私有 D-Bus/AT-SPI、临时 XDG 配置/数据/缓存/runtime 目录中分别以 `zh_CN` 和 `en_US` 启动。采用 Fusion 风格，不操作用户日常桌面窗口。

1. 两种语言均通过 X11 鼠标点击访问全部五个设置页，扫描 AT-SPI 可访问名称，未发现应用自带的 DDE/deepin 品牌文案；检查使用 `\bDDE\b|deepin` 大小写无关匹配，避免将 `Hidden` 误报为品牌。
2. 首页实际显示“已适配的 X11 桌面会话”及对应英文，已人工查看两种语言的首页截图。系统安装的应用启动器及包描述也为中性文案；内部技术标识不变。
3. 模型页显示保存和测试已保存配置按钮。每个临时配置均关闭全局取词，使用合成模型名和合成 Key，不读取或覆盖用户真实配置与凭据。
4. 为每次测试绑定但不监听一个本机随机 TCP 端口，临时配置 `https://127.0.0.1:<port>/v1/responses`，清除测试进程代理变量后点击测试。此场景预期连接拒绝，不是云端成功测试，也没有访问真实模型服务。
5. 模型页滚动后，使用真实 X11 鼠标点击测试按钮。界面中文为“云端测试失败（CLOUD_UNAVAILABLE）；阶段 测试失败（failed） · HTTP 0 · 网络错误 1 · 203 ms”，英文包含 `Cloud test failed (CLOUD_UNAVAILABLE); phase Test failed (failed) · HTTP 0 · Network error 1 · 214 ms`。
6. 两次日志均出现 `validated`、`request_started`、`failed` 阶段以及 `CLOUD_UNAVAILABLE`，不包含本次合成 Key；未出现高 DPI 初始化顺序警告。只验证本次合成凭据未泄漏，不能据此推断所有日志输入均完成安全审计。

最终脚本退出码为 0，输出：

```text
PASS zh_CN: five pages neutral, model controls, loopback failure diagnostic, no key in log
PASS en_US: five pages neutral, model controls, loopback failure diagnostic, no key in log
```

本次一次性验证工具为 `/tmp/verify-installed-neutral-ui.py`，复用 `/tmp/verify-installed-settings-xclick.py` 的隔离会话与 AT-SPI/X11 点击工具。现场日志和截图位于 `/tmp/ai-selection-installed-settings-i769t8o7/`（中文）、`/tmp/ai-selection-installed-settings-zhy9xjga/`（英文），汇总为 `/tmp/ai-selection-neutral-installed-results.log`。这些临时文件不随源码归档，清理后需按上述方法重新生成，不作为永久存在的仓库附件。

## 工具故障与验收边界

- 早轮脚本失败包括原工具45秒预算不足、将中文全角括号按英文半角匹配，以及未滚动到被裁剪按钮便按其坐标点击。补充逐页进度、调整工具预算、接受双语括号并滚动模型页后最终两种语言通过；没有为适应脚本更改产品代码。
- 截图可见模型页在当前窗口高度下需要滚动，这是原有可滚动页面布局，不以在裁剪区域点击失败认定按钮无响应。两种语言的最终失败提示均已取得截图，并与阶段日志对应。
- 隔离会话不提供真实桌面锁屏服务，因此日志中的锁屏未知及关闭测试显示产生的 X11 断开信息不构成真实会话兼容故障或通过证据。
- 本次只验收设置界面的中性文案、安装一致性及连接失败诊断；未验证真实云端成功、HTTP 响应头/流式阶段、真实桌面主题/窗口管理器、按钮按下态、完整结果面板或 WPS/浏览器/PDF 取词与写回。
- 不改用户配置、真实文档、剪贴板、模型访问策略或 Fcitx 会话。本次仅更新验证文档和结构化状态，不重新构建或替换用户刚安装的 deb。
