# PDF / WPS 取词故障复核（0.1.11）

后续：2026-10-29用户授权操作已打开窗口后，已完成[Qt/XCB同次手势现场对照](live-pdf-wps-primary-comparison.md)。WPS首次初始化不再阻挡本轮取证：原生PRIMARY可读，实际失败来自来源绑定及临时浮窗；Reader现场高亮仍无新PRIMARY。以下保留2026-10-28隔离测试的历史结论，不表示最新现场仍被许可弹窗阻挡，也不表示产品已修复。

日期：2026-10-28。用户确认重启后TXT可以划词，PDF和WPS仍失败。本次仅诊断和记录，不修改运行代码、不声称问题已修复。

## 1. 现场日志能证明什么

读取用户显式重启并开启debug后提供的`/tmp/ai-selection-capture.log`，只分析固定事件、错误码、布尔值和耗时，不读取选区正文或凭据。

- 日志共37次鼠标候选，存在`BASELINE_READY`、`capture.ready`和`selection.ready`，说明并非代理整体失效。
- 失败候选常见组合为`SAFE_TARGET_UNAVAILABLE`或`A11Y_TARGET_UNAVAILABLE`，随后`PRIMARY_REVISION_UNCHANGED`、`SELECTION_NOT_FRESH`，最终`CAPTURE_TIMEOUT`。另有少量`PRIMARY_IDENTITY_MISMATCH`。
- 没有新鲜PRIMARY、没有安全AT-SPI基线及新选区事件时，代理不能读取正文。固定1200ms重试到期只报告超时，不代表模型慢或API Key错误。
- 日志刻意不带应用路径/标题/选中文字，无法把这些候选逐条归属PDF或WPS；不能据共同错误码断定两个宿主根因相同。

## 2. Deepin Reader 6.5.56：已取得缺失接口的实证

在私有Xephyr显示、私有D-Bus、临时配置下启动系统安装的`deepin-reader 6.5.56`。未操作用户已打开的阅读器和真实PDF。

材料为Ghostscript生成的文字层PDF：600×650pt页面，20pt Courier，字符串`SAFEPDFTEXT synthetic material`。窗口移动到原点并缩放至900×600；合成文字位于约y=260。双击及分步拖动分别尝试；拖动从(110,260)至约(345,260)，截图确认出现真实蓝色文本高亮。

| 检查 | 结果 | 边界 |
| --- | --- | --- |
| 文字层及鼠标选中 | **确认** | 不是扫描图片、不是没有选中、不是只按猜测坐标认定 |
| 双击后PRIMARY owner | **0（无owner）** | 用Xlib查询元数据，不读取CLIPBOARD |
| 实际高亮拖选后PRIMARY owner | **0（无owner）** | 证明该次可见选区没有发布到PRIMARY |
| AT-SPI树 | 正文容器为`Form_SheetBrowser`，内部为Form/滚动条 | 未暴露该正文选区的Text接口，不把搜索框/页码框等可访问控件等同正文 |
| 现有`--host pdf --hosts-only` | **失败** | 返回集合含`FRESH_SELECTION_UNAVAILABLE`、`POLICY_BLOCKED`；旧测试只按多个纵坐标双击，不能据此排除拖选，以上补充了可见高亮实证 |

本次私有点探针另出现无JSON输出，**不作为成功取词或明确拒绝的证据**。结论依据可见拖选、PRIMARY元数据、可访问树和对应宿主源码交叉核对，不把探针超时解释为宿主已返回正文。

### 对应源码核对

通过GitHub API读取`linuxdeepin/deepin-reader`标签`6.5.56`，树标识`516805365b0f58a3aa197e27ea864d93ecf32ebe`。仅审查，不复制或修改宿主源码。

- `reader/browser/SheetBrowser.cpp:mouseMoveEvent`在内部`BrowserWord`上更新选中；`mouseReleaseEvent`不把选区发布到PRIMARY。`selectedWordsText()`可在宿主内部取得选词，不能因此推断外部程序可以调用它。
- 同文件的复制菜单通过`Utils::copyText(selectWords)`显式复制。
- `reader/app/Utils.cpp:Utils::copyText`使用`QClipboard::Clipboard`，而非`Selection`。该复制路径还存在`_ZPD_`文档复制拦截；后续宿主适配不能绕过受保护文档策略。
- `reader/app/accessible.h`将`SheetBrowser`注册为Form，和现场AT-SPI树相符。

源文件以固定标签从GitHub Contents API核对；临时下载和截图不作为项目可编辑设计副本，也不纳入包。读取源码并不授权复制第三方实现。

**结论仅覆盖这个阅读器版本和这份合成材料**。增加PRIMARY目标编码协商、延长超时、切换云端模型或重启Fcitx，不能补出不存在的owner/正文Text接口。不能推广成所有PDF阅读器都不支持。

## 3. WPS 12.1.2.28080.AK.preread.sw：仍待正文实证

用户当前有WPS进程，既有测试出于安全会拒绝并行运行。本次另用bubblewrap隔离PID/IPC、`/tmp`、HOME及配置，再连接私有Xephyr和私有D-Bus，只创建合成RTF，不读取用户WPS配置或真实文档。

隔离实例成功启动，但仍出现“金山办公软件许可协议和隐私政策”。没有自动同意、没有越过弹窗进入正文，因此不能声称已验证WPS选区、也不能断言它与Deepin Reader根因相同。用户现场日志不能补足缺失的应用关联证据。

后续需用户合法完成专用测试配置的首次初始化，再对合成正文、只读、密码、表格/图片分别记录：手势、PRIMARY owner/revision/来源PID、AT-SPI目标/选区和实际入口。不能复制真实用户配置来默默绕过初始化，也不能为了测试停止用户WPS进程。

## 4. 下一步选择及禁止事项

当前方案不保证任意宿主的可见高亮都可取词。继续保持AT-SPI优先、新鲜同源PRIMARY后备、锁屏/隐藏/敏感拒绝；不能取消新鲜度或来源守卫去读取旧选区。

1. **宿主适配**：Deepin Reader可在宿主侧提供受保护策略约束的选区接口，例如合规PRIMARY发布或AT-SPI Text。需要修改/部署阅读器或受支持插件；不是只升级AI划词二进制就能保证解决。WPS需核实官方支持的接口，尚未证实。
2. **受控复制后备（待用户批准）**：若用户愿意调整“禁止模拟复制、禁止自动读取CLIPBOARD”的当前约束，可另行设计默认关闭、按应用启用的兼容模式。必须处理终端/敏感/受保护拒绝、同次来源与焦点、剪贴板owner竞争、超时和多格式恢复；不能承诺任意格式及动态selection owner都能无损备份恢复。未批准，不实现、不自动启用。
3. **OCR不纳入本轮**：像素识别不等于精确选区，且当前需求与设计未批准；不能用OCR静默扩大读取范围。

本记录只更新兼容性事实和研发阻塞，不改变隐私合同、风险同意、模型默认配置或Fcitx写回能力。
