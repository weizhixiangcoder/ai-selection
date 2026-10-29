# UOS AI 的 Xorg 取词源码审查

2026-10-29补充：[PDF/WPS专项核对](uos-ai-pdf-wps-capture-audit.md)进一步区分PRIMARY自动划词、主动图片OCR、整份文档解析以及Fcitx写回；不据辅助模块存在认定PDF/WPS自动选区已兼容。

日期：2026-10-27。仅审查本地`/home/wzx/uos-ai`，固定提交`7d3d6af0cc1b2ca0bd656df8762ac173db8e96cd`；开始时工作区干净。不从名称推断上游最新版、发行版本或宿主兼容性。不修改该仓库、不启动应用、不操作用户选区、不调用模型。

本项目运行基线仍为0.1.9、提交`46bef8d`。本文是源码事实及设计推论，不是新一轮宿主验收；取词/写回的方案整合见[设计增强](../design/13-uos-ai-technical-enhancement.md)，写回专项见[写回审查](uos-ai-writeback-audit.md)。

## 1. 结论

1. Xorg自动划词实现位于`src/wordwizard/`，并不是`plugin-aibar/`的Dock入口。主程序创建`WordWizard`，选择`XClipboard`与`xEventMonitor`。证据：`/home/wzx/uos-ai/src/main.cpp:111`、`/home/wzx/uos-ai/src/wordwizard/wordwizard.cpp:91`、`/home/wzx/uos-ai/src/wordwizard/private/baseclipboard.cpp:20`、`/home/wzx/uos-ai/src/wordwizard/private/basemonitor.cpp:19`。
2. Xorg取词是**XRecord鼠标事件 + Qt PRIMARY变化 + 本地缓存 + 100ms时序汇合**，该自动入口链路不要求先取得AT-SPI Text接口。与本项目0.1.9的独立PRIMARY兼容路线方向一致，不是另一种能读取任意应用文字的秘密接口。证据：`/home/wzx/uos-ai/src/wordwizard/private/xclipboard.cpp:13`、`/home/wzx/uos-ai/src/wordwizard/private/xeventmonitor.cpp:75`、`/home/wzx/uos-ai/src/wordwizard/wordwizard.cpp:65`、`/home/wzx/uos-ai/src/wordwizard/wordwizard.cpp:254`。
3. 可借鉴点是两路事件的顺序汇合、鼠标命中窗口的身份线索及WPS非文本对象哨兵处理。不能照搬无条件读取、裁剪原文、清空宿主PRIMARY、弱来源关联、原文日志和输入法写回。是否解决WPS/PDF仍必须验证，不能根据源码里有WPS注释就认定兼容通过。

## 2. 调用链与证据

```text
main -> WordWizard -> BaseMonitor::instance -> xEventMonitor
                   -> BaseClipboard::instance -> XClipboard
XRecord ButtonPress -> 记录指针窗口WM_CLASS/PID -> onGlobalMousePress
                                                -> 清空本地clipText
PRIMARY selectionChanged -> Qt读取Selection -> 缓存clipText -> selectWords
XRecord ButtonRelease ----------------------------+ -> 100ms顺序汇合
                                                  -> onShowScribeWord
                                                  -> WizardWrapper显示入口
```

以上箭头只表示所审查源码的调用，不表示已有选区/来源事务认证。

| 环节 | 源码事实与证据 | 对本项目的意义 |
| --- | --- | --- |
| 后端选择 | `baseclipboard.cpp:20`与`basemonitor.cpp:19`在非Wayland分支选择XClipboard/XRecord | 可复用分层思路，本轮仍只处理Xorg，不引入其他会话后端 |
| 选区读取 | `xclipboard.cpp:16`连接`selectionChanged`，读取`Selection`并`trimmed()`；非空发`selectWords` | PRIMARY独立于AT-SPI成立，但不等于所有宿主都发布PRIMARY；我们继续用有界异步XCB |
| 非文本对象 | `xclipboard.cpp:20`过滤完整值U+0001或U+FFFC，注释指出WPS图片；随后清空系统Selection | 可研究对象占位符分类，但只能丢弃自己的候选，不能清空宿主PRIMARY；混合文本不得任意删字符 |
| 状态缓存 | `xclipboard.cpp:30`返回本地`clipText`；`clearClipText`只清本地字符串 | 需要区分此本地清理与上一行实际清系统PRIMARY；不能用缓存非空证明是本次选区 |
| 鼠标按下 | `wordwizard.cpp:313`记录坐标、排除自身浮层、清本地缓存；`xeventmonitor.cpp:147`同时记录WM_CLASS/PID | 借鉴按下时来源快照；不能仅靠WM_CLASS/PID缓存替代窗口、owner、新revision和进程启动时间 |
| 双事件汇合 | `wordwizard.cpp:254`处理先释放后选区通知，`:364`处理先通知后释放/双击；计时器`:65`为100ms | 借鉴事件汇合而非照搬100ms常量；本项目原60ms/80ms/1200ms预算不因此修改 |
| 来源窗口 | `xeventmonitor.cpp:186`查询指针child，`:200`递归查询PID，`:261`读取WM_CLASS | 作为补充线索，探索活动窗口、指针窗口与PRIMARY owner交叉核验；不可仅凭同名应用允许取词 |
| 应用隐藏 | `wordwizard.cpp:435`取缓存后检查禁用应用/进程，`:480`检查全局隐藏并显示入口 | 该顺序不是本项目的隐私标准；我们的隐藏/锁屏必须在正文读取前检查，并在异步返回重验 |
| 窗口展示 | `wizardwrapper.cpp:56`使用Tool/Frameless/X11BypassWindowManagerHint，`:364`处理显示位置和动画 | 有UI参考价值，但不证明不抢焦点；本项目已有不激活入口和独立结果窗，不整体替换 |

表格中的短路径均相对于固定基线`/home/wzx/uos-ai/src/wordwizard/`；`baseclipboard/xclipboard/basemonitor/xeventmonitor`在其`private/`目录，`wizardwrapper`在`wrapper/`目录。

## 3. 与AT-SPI相关代码的区别

仓库另有`src/utils/compliance/AtspiDesktop`与`QSelectionMonitor`，但不能把它们错误拼成上述Xorg自动入口的必经路径：

- `atspidesktop.cpp:115`处理焦点及窗口失活/销毁事件，`:206`缓存焦点Text/EditableText，`:334`读取该对象的第一个选区；不是本文XClipboard的前置隐私门禁。
- `qselectionmonitor.cpp:16`另连PRIMARY变化，`:30`把文本按所记焦点PID存入映射，`:51`只按`/proc/PID`存在清理缓存；`src/audiowizard/audioaiassistant.cpp:78`实例化该监视器。全局调用点检查未发现`getCurSelText/getSelectedContext`的其他实际消费者，不能仅因接口声明存在就声称自动划词已三级降级。
- 这种按PID长期缓存没有本项目的candidate/session/owner revision及进程启动时间绑定，不能拿来恢复旧选区或回写权限。上述消费者判断仅针对固定提交的可见源码，不推断外部闭源调用。

## 4. 不应照搬的实现细节

| 细节 | 证据 | 本项目取舍 |
| --- | --- | --- |
| 每次PRIMARY变化直接读正文 | `private/xclipboard.cpp:16` | 仅先接收元数据，在已允许的候选内读正文；隐藏/锁屏优先 |
| `trimmed()`存入选区 | `private/xclipboard.cpp:17` | 原文不可裁剪；有效性判断另用视图，保留代码缩进、首尾空白、换行与Unicode |
| 对象选择后清PRIMARY | `private/xclipboard.cpp:22` | 禁止修改宿主PRIMARY；不扩展为模拟复制或CLIPBOARD读取 |
| 所有按钮被折叠成同一鼠标信号 | `private/xeventmonitor.cpp:147` | 本项目保留左键候选、其他按钮失效规则和时间戳，不退化为任意鼠标操作触发 |
| 来源仅WM_CLASS/PID缓存 | `private/xeventmonitor.cpp:147`、`:261` | 保留XRes owner PID、进程启动时间、窗口身份及同次revision交叉检查 |
| 选中文字进入日志 | `wordwizard.cpp:717` | 禁止沿用；普通日志只允许固定状态和布尔/耗时等白名单 |
| 主屏缩放与多屏手工修正 | `wordwizard.cpp:62`、`:785`、`:804` | 不作为混合DPI正确性证据；沿用逐屏坐标空间专项验证 |

不能从“可读取PRIMARY”推出可识别密码控件，也不能从浮窗仍可见推出原选区仍有效。本项目0.1.9的未核实兼容标记、默认No模型确认及严格模式必须保留。

## 5. 可执行的后续研发验证

以下均为**拟开展**，不是本次已运行的桌面测试：

1. 用同一私有Qt夹具枚举PRIMARY先于/晚于release、owner重复/替换、取消、截止后到达，验证每代最多一次入口；在已有1200ms总截止内探索事件驱动唤醒，而不是轮询读取正文。
2. 在隔离DDE/Xorg中对照活动窗口、指针child/祖先窗口、XRes owner PID和进程启动时间，覆盖点击非活动窗口、跨窗拖选、嵌套窗口、瞬时菜单、同名进程、PID复用；冲突必须失败关闭。
3. 对WPS图片的U+0001/U+FFFC与纯图片、文本混合对象分类；证明不清PRIMARY、不裁剪文本、不新增写权限。
4. 本项目当前`PrimarySelection::request`只请求UTF8_STRING（`src/selection-agent/primaryselection.cpp:119`），而UOS委托Qt文本API。探索有界`TARGETS`及明确UTF-8文本目标协商，并分别记录“无owner/无新revision/无目标/编码失败/超时”；这是待验证的改进方向，不是已证实的WPS故障原因。
5. 用户合法完成WPS初始化后，用合成文档复测正文、只读、图片、表格；PDF分别验证文字层、扫描图像、表单。没有PRIMARY且无安全AT-SPI文本的场景仍不得凭鼠标动作伪造入口。

## 6. 方法与授权边界

通过本地源码与只读Git元数据定位上述路径，未运行uos-ai完整构建或宿主实验。Graphify启动检查因缺少uv不可用，本次未生成或使用知识图谱；结论来自直接调用链审查，不冒充图谱结果。

主项目根目录未见LICENSE/COPYING，`debian/copyright:1`仅有格式与项目名字段，不能据此确定可复制的许可证；第三方目录的许可证不自动适用于主项目。本轮只提炼机制并独立设计，不复制生产实现。缺少完整授权不等于断言代码一定禁止复用，具体复用须先核验权利来源。
