# UOS AI 的 PDF/WPS 取词能力专项核对

后续动态验证：[已打开PDF/WPS的Qt/XCB对照](live-pdf-wps-primary-comparison.md)已在用户授权下完成。WPS新鲜PRIMARY可读，产品来源绑定/临时浮窗导致拒绝；Reader仍无新PRIMARY。以下保持本次源码审查的时点与范围，不用后续现场证据冒充UOS完整应用认证。

日期：2026-10-29。审查本地`/home/wzx/uos-ai`，固定提交`7d3d6af0cc1b2ca0bd656df8762ac173db8e96cd`，工作区干净；本项目运行基线0.1.11。本轮仅源码审查，不启动UOS AI、不读取用户文档/选区、不修改取词代码，也不进行新的真实宿主兼容认证。

本记录补充[已有Xorg审查](uos-ai-selection-audit.md)及[现场PDF/WPS复核](pdf-wps-capture-followup.md)。区分三种能力：**宿主当前选区、用户提供的图片OCR、用户提供的整份文件解析**；它们不是同一种授权和数据范围。

## 1. 核心结论

- UOS AI的Xorg自动划词依赖宿主发布PRIMARY，没有发现为Deepin Reader/WPS额外提供的通用“读取当前高亮正文”通道。WPS/PDF阅读器若发布文本PRIMARY，这条路径具备处理条件；若宿主不发布，它不能凭鼠标高亮获取原文。
- 源码确实有**图片OCR**和**PDF/Office文件解析**，可用于另一种主动入口；不能把这些能力当成自动划词已经兼容所有PDF/WPS。
- 对已验证不发布PRIMARY、正文无AT-SPI Text的Deepin Reader 6.5.56合成选区，直接换成UOS的`QClipboard::text(Selection)`，不能补出不存在的PRIMARY。这是调用链与上轮元数据证据的推论，不是本轮运行UOS二进制的实测结论。
- WPS存在图片哨兵兼容处理和输入法地址兼容注释，但不构成当前安装版本正文取词成功的证据。其正文实测仍受隔离测试配置首次许可弹窗阻挡。

## 2. 自动划词：XRecord + Qt PRIMARY + 100ms事件汇合

以下均为固定提交中的源码位置：

| 环节 | 源码 | 行为 |
| --- | --- | --- |
| Xorg后端选择 | `/home/wzx/uos-ai/src/wordwizard/private/baseclipboard.cpp:20` | 非Wayland分支返回`XClipboard` |
| 鼠标监听 | `/home/wzx/uos-ai/src/wordwizard/private/xeventmonitor.cpp:75` | XRecord观察按键/鼠标；不是从鼠标事件中提取正文 |
| 来源线索 | `/home/wzx/uos-ai/src/wordwizard/private/xeventmonitor.cpp:147` | 按下时查询指针child窗口，记录WM_CLASS与PID |
| 文字读取 | `/home/wzx/uos-ai/src/wordwizard/private/xclipboard.cpp:13` | 监听`QClipboard::selectionChanged`，读取`text(QClipboard::Selection)`并存入本地缓存 |
| 事件汇合 | `/home/wzx/uos-ai/src/wordwizard/wordwizard.cpp:65`、`:254`、`:398` | 单次100ms定时器协调PRIMARY变化与鼠标释放先后顺序 |
| 清缓存 | `/home/wzx/uos-ai/src/wordwizard/wordwizard.cpp:359` | 外部鼠标按下时清除自己的文字缓存，不是模拟复制 |
| 显示入口 | `/home/wzx/uos-ai/src/wordwizard/wordwizard.cpp:435` | 使用上述缓存和来源应用信息显示工具条 |

自动路径没有先查询AT-SPI Text的共同门禁，也没有在取词失败时自动发Ctrl+C。快捷键仍调用`onSaveClipText()`读取同一缓存（`wordwizard.cpp:693`），不是额外的正文读取技术。

### 与本项目的差距

本项目已有AT-SPI优先、有限错误白名单下的新鲜PRIMARY兼容读取（`src/selection-agent/agent.cpp:88`），并不是完全缺少UOS这条路线。

值得进一步对照的是：

1. UOS由Qt协商文本格式，本项目当前只转换`UTF8_STRING`（`src/selection-agent/primaryselection.cpp:120`）。宿主**已有owner和新鲜文本**却不提供此目标时，有界`TARGETS`协商可能有帮助；无owner/无新revision时无效，尚未证实当前WPS属于目标编码问题。
2. UOS按指针窗口取来源，本项目主要按活动窗口（`src/selection-agent/agent.cpp:391`）。首次点击非活动应用可做时序对照，但不能仅凭WM_CLASS放行。
3. 本项目要求owner revision/时间戳与同源PID（`primaryselection.cpp:107`）；`relatedProcess`接受同PID或source子孙进程（`src/domain/processidentity.cpp:5`）。多进程宿主若由兄弟进程持有PRIMARY，可能需要新的可验证来源关联。这只是待测假设；不能把旧日志里无法归属应用的`PRIMARY_IDENTITY_MISMATCH`直接判为WPS，也不能因此无条件放宽。
4. UOS基于100ms事件汇合，本项目为60ms消抖、80ms重试、释放后1200ms总预算。事件驱动唤醒可减少时序漏接；不能用事件协调制造宿主没有发布的文本。

## 3. WPS特殊代码：不等于专用选区提取

### 3.1 图片哨兵

`xclipboard.cpp:20`识别完整缓存等于U+0001（WPS图片选择）或U+FFFC，并抑制工具条。它是在已有PRIMARY文本之后排除图片，不是从WPS正文、表格或PDF中获取选区的接口。可借鉴对象过滤，但不得照搬其清空宿主PRIMARY和`trimmed()`改写原文。

### 3.2 Fcitx中的“except WPS”

`/home/wzx/uos-ai/plugin-fcitx/fcitx5/uosai.cpp:104`写入旧式输入法D-Bus地址文件，注释提到WPS；这是输入法连接兼容。导出`PaddingString/DeleteChar/SetPreEditOn/CommitToPreEdit`见`:150`，实际`commitText()`调用最后聚焦输入上下文的`commitString()`见`:344`。

这是输入/写回能力，不是供划词读取的“GetSelection”接口。InputContext接收`SetSurroundingText`也不能据此认定鼠标所选正文一定上报、自动划词已从此读取；本次追踪的`WordWizard`正文来自PRIMARY。Fcitx4中的`XTestFakeKeyEvent`位于`DeleteChar`且发送Backspace（`plugin-fcitx/fcitx4/bus.cpp:104`），不能误读成Ctrl+C取词后备。

### 3.3 应用名称与图标表

`src/utils/apputils.cpp:14`、`:17`及`:30`列出Reader/WPS/WPS PDF，属于名称/图标映射，不是宿主适配器或兼容测试记录。

## 4. AT-SPI辅助实现：仍需要宿主Text接口

`/home/wzx/uos-ai/src/utils/compliance/atspidesktop.cpp:334`的`getSelectedContext()`使用`atspi_text_get_selection`及范围`get_text`；前提是已有有效`m_AtspiText`。该文件`:207`从事件源取得Text接口，没有凭空读取绘制画布的机制。

本次在`src/`及头文件内检索该函数、`QSelectionMonitor::getCurSelText()`，未找到读取调用方。后者在`qselectionmonitor.cpp:30`仍监听PRIMARY并按PID缓存。不能把这些辅助类拼接成已接入自动划词的三级后备链，也不能把缓存视为本次新选区证据。

## 5. 图片OCR：确实存在，但属于主动图片输入

实际调用链：

```text
DBusInterface::launchAiQuickOCR(..., imagePath)
 -> ServerWrapper转发
 -> Application::onLaunchAiQuickOCR / launchAiQuickOCRDialog
 -> AiQuickDialog图片分支
 -> uos-ai-ocr-process --images <path> --language zh-Hans_en
 -> Dtk::Ocr::DOcr插件
 -> JSON single_result
 -> OCR文字进入引用/模型请求
```

证据：`src/dbus/dbusinterface.cpp:163`、`src/wrapper/serverwrapper.cpp:65`、`src/application.cpp:301`与`:437`、`src/wordwizard/gui/aiquickdialog.cpp:715`、`:1835`、`:1850`、`:1958`，以及`ocr/ocr_process.cpp:59`、`:150`。

仓库另有截图入口，`src/gui/chat/private/eaiexecutor.cpp:3364`调用`com.deepin.Screenshot.CustomScreenshot`。截图入口与接受imagePath的OCR入口必须分别核对；不能只因二者存在就断言“普通鼠标划词失败会自动截图OCR”。本次自动划词调用链未见该失败后备。

OCR在产品上可以成为PDF/扫描图像/WPS画布的另一种主动识别入口，但不保证精确还原现有文本选区、格式和原生偏移。识别质量、DDE截图与DOcr插件在目标环境的可用性未在本轮测试。当前项目未批准OCR；如采用，需要单独评审交互/隐私范围、取消和临时图片清理，不能静默扩大读取或提供认证替换权限。不能复制UOS将OCR正文输出日志的行为（`aiquickdialog.cpp:1877`）。

## 6. PDF/Office文件解析：确实存在，但不是当前选区

- `src/gui/parsers/pdfparser.cpp:50`和`officeparser.cpp:71`接受文件路径并调用`DocParser::convertFile`。
- `src/gui/parsers/parserfactory.cpp:24`注册两类解析器；Office解析器列有docx/xlsx/pptx/doc/xls/ppt/wps等扩展。
- `plugin-aibar/aibar.cpp:75`、`:87`、`:94`处理用户拖入文件/文档动作，调用文件摘要/翻译等功能。

文件支持列表和转换调用证明有文件输入能力，**不证明任何特定文档都可解析**，更不提供宿主未保存内容、当前选区边界或原位写回权限。禁止为修复“划词”而静默读取整份PDF/WPS文件。

## 7. 借鉴结论及下一步证据

| 方案 | 借鉴价值 | 是否直接解决现有问题 |
| --- | --- | --- |
| XRecord + PRIMARY事件汇合 | 高，现有实现已有大部分基础 | 有新鲜同源PRIMARY时可优化；无PRIMARY时不能 |
| 指针/活动/owner身份交叉核对 | 高，适合定位多进程及时序差异 | 待具体WPS元数据证据，不能承诺 |
| 有界文本目标协商 | 中，借鉴Qt格式协商思路 | 只适用于已有可读文本owner；当前故障未证实 |
| WPS图片哨兵过滤 | 可完善非文本选择处理 | 不解决正文读取失败 |
| 用户主动图片OCR | 有，但为新的产品能力 | 可识别像素文字；不等于精确自动划词，待批准/验证 |
| 用户主动整份文档解析 | 有，但为另一输入入口 | 不解决现有鼠标选区提取 |
| 输入法提交文本 | 仅写回能力的启发 | 不能据此取得Reader正文选区 |

建议先对合法初始化的WPS合成文档做同次手势A/B验证：Qt PRIMARY与本项目XCB读取对照，并只记录owner、revision、时间、PID关系、目标类型及固定错误码。只有Qt成功而本项目失败时，才有依据修正事件/目标协商/来源关联；若两者都无文本，应走宿主接口适配或另行批准主动OCR/受控复制，而不是简单照搬UOS的宽松来源规则。

本轮没有启动或认证UOS完整应用，没有改变当前禁止模拟复制/OCR的约束，没有新增PDF/WPS“已修复”声明。沿用独立实现原则；主项目许可信息仍不完整，不能把本地可读源码视为整套实现已获复制授权。

## 8. 方法边界

Graphify固定运行时准备在15秒超时内未完成（仍下载Python），未生成或使用图谱；以上结论来自本地源码检索、行号核对与调用链审查。上一轮Reader合成选区/PRIMARY元数据证据保留原日期，不冒充本轮重新运行。参考仓库保持未修改。
