# 已打开PDF/WPS的PRIMARY现场对照

日期：2026-10-29；产品源码基线：`40305a0`，运行版本0.1.11。用户授权在已经打开的PDF/WPS中进行后续验证。本记录完成上一轮提出的同次手势Qt PRIMARY/XCB对照，**不是产品修复或完整宿主验收**。

## 1. 范围与方法

- 实际环境为DDE/Xorg，`DISPLAY=:0`；Deepin Reader 6.5.56、WPS 12.1.2.28080.AK.preread.sw。沿用已打开的程序，不重新初始化配置或接受许可弹窗。
- 开始时无AI划词GUI/agent驻留。临时启动构建目录的真实agent，使用私有socket握手和实际桌面锁状态，只启用选区读取；策略显式关闭Fcitx写回，没有GUI控制器、模型请求或用户模型配置读取。
- 临时Qt探针监听实际XRecord按下/释放及XFixes PRIMARY事件，复用产品`PrimarySelection`，在同次新鲜同源手势中将Qt `text(Selection)`与XCB UTF8_STRING结果在内存比较。只输出owner/PID/活动窗口、固定错误码和非空/相等布尔值，不输出正文、长度、哈希、文档标题或文件路径。
- 不模拟Ctrl+C/V，不读取CLIPBOARD正文，不OCR、不读整份文件、不编辑/保存/关闭文档、不重启宿主。CLIPBOARD仅查询owner元数据；owner不变不是全部格式和正文完全不变的证明。
- 为定位现有正文区域，窗口图像只在内存用于布局/选区颜色检查；临时预览经过模糊处理，不加入仓库。PDF蓝色高亮用正文区域像素计数核实，不凭坐标假定选中。临时探针为诊断性试验代码，未安装、未并入产品或测试套件。
- 一次直接激活WPS嵌入子窗口失败，手势落在其他窗口，该轮排除，不作为WPS或剪贴板安全证据。随后先激活并验证实际受管理外壳窗口，再执行有效对照。

## 2. WPS：底层可读，产品来源绑定误拒绝

### 2.1 同次手势结果

北京时间14:56，在已打开WPS正文区域拖选，同时运行Qt/XCB对照和真实产品agent：

| 检查 | 现场结果 |
| --- | --- |
| PRIMARY owner | `0x7200004`，XRes本地PID `123233` |
| 对照器按正文PID判定 | `PRIMARY_FRESH`，有本次revision/时间戳 |
| Qt PRIMARY | 非空 |
| 产品XCB UTF8_STRING转换 | 非空 |
| 两份正文内存比较 | 完全相等，不输出内容 |
| CLIPBOARD owner元数据 | 对照期间未变化，未读取或写入其正文 |
| 产品agent实际结果 | `Candidate`之后`TargetInvalidated`，无`SelectionReady` |

agent的普通日志仅有固定原因码：

```text
14:56:07.648 capture.gesture.press
14:56:07.702 capture.atspi.baseline A11Y_TARGET_UNAVAILABLE
14:56:08.137 capture.gesture.release
14:56:08.203 capture.primary.freshness PRIMARY_REVISION_UNCHANGED
14:56:08.292 capture.primary.freshness PRIMARY_IDENTITY_MISMATCH
```

这些时间由日志UTC时间转换为Asia/Shanghai；`TargetInvalidated`来自私有IPC的元数据观察，不冒充新增的普通日志事件。

### 2.2 为什么两个读取器都成功，产品却失败

| 窗口角色 | XID | 声明PID | 关键关系 |
| --- | --- | --- | --- |
| 受窗口管理器管理的WPS外壳 | `0x6e00012` | `123213`，wpsoffice | 初始`_NET_ACTIVE_WINDOW`；leader `0x6e00008` |
| 指针下的实际文档子窗口 | `0x7200005` | `123233`，wps | 位于外壳的实际X11子树，经过多个容器；leader `0x7200007` |
| PRIMARY owner | `0x7200004` | XRes PID `123233` | 与正文同进程，不是外壳进程的子孙 |
| 选区后出现的临时浮窗 | `0x7200062` | `123233`，wps | 334×62，激活时有SKIP_TASKBAR；leader `0x7200007`，未声明WM_TRANSIENT_FOR |

PID/XID是本次现场快照，不应硬编码为适配规则。指针窗口链确认外壳`0x6e00012`到正文`0x7200005`存在真实嵌入关系，后者不是根据同名窗口猜测得到。正文与临时浮窗的`WM_CLASS=wps`只作诊断标签，不作授权证据。仅尺寸/leader/同PID也不能证明浮窗属于原文档。

现有代码的两个独立阻断：

1. `src/selection-agent/agent.cpp:391`的`foreground()`只用活动外壳的`_NET_WM_PID`建立来源。它将本次来源固定为外壳PID `123213`，而真正PRIMARY owner为正文PID `123233`。`src/domain/processidentity.cpp:5`只允许同PID或来源子孙，故`primaryselection.cpp:107`返回`PRIMARY_IDENTITY_MISMATCH`。这次已能把该错误与WPS关联，不再只是旧日志中的猜测。
2. `agent.cpp:572`的`drainXEvents()`在活动窗口离开原窗口时失效。正文选择后WPS临时浮窗可成为活动窗口；`agent.cpp:69`及`:88`也要求完全相同PID/窗口/启动时间。于是候选被取消。即使仅修正正文PID，仍不能据此宣称入口已经恢复。

现有AT-SPI基线没有找到WPS正文目标；本轮AT-SPI注册应用列表也未见上述WPS正文/外壳PID。**不据此推断所有WPS版本都不支持AT-SPI**。

结论：这次WPS不是UTF8_STRING不支持，也不是只能模拟复制；已有原生PRIMARY数据，根因在跨进程嵌入窗口来源和选区浮窗生命周期。换成Qt取词或移植UOS的100ms定时器，单独都不能修复产品守卫的来源模型。

## 3. PDF：高亮存在，但没有发布本次PRIMARY

在已打开Deepin Reader正文文字行内进行拖选，核实前后活动窗口均为Reader `0x500000b`，PID `200947`。正文区域蓝色像素从0增加到3987，确认确有可见文本高亮，不是只移动鼠标。

| 检查 | 结果 |
| --- | --- |
| 新PRIMARY owner/revision | 没有；仍为上次WPS owner `0x7200004` / PID `123233` |
| 新鲜度 | `PRIMARY_REVISION_UNCHANGED` |
| Qt/XCB正文比较 | **未执行**；来源不符且不新鲜，探针不读取旧WPS正文来冒充PDF选区 |
| Reader AT-SPI元数据 | 已注册，正文可见路径为Form等容器，没有对应正文Text接口；与上一轮源码及隔离材料证据相符 |
| CLIPBOARD | 只查owner，拖选前后owner未变；未模拟复制 |

这与前次隔离合成PDF中PRIMARY无owner的具体状态不同：现场存在旧WPS owner，正确行为是拒绝旧内容。不能将两次状态都写成“PRIMARY为空”，更不能声称本次Qt读取返回空字符串。结论仅覆盖此次Reader版本/文档/手势；不推广到所有PDF程序、所有PDF或WPS PDF。

## 4. 下一步修复设计：待评审，不放宽现有守卫

本轮获批的是现场取证。新发现涉及跨进程来源和焦点失效合同，运行实现仍未修改；以下是[13章来源交叉核对](../design/13-uos-ai-technical-enhancement.md)的具体化草案，须评审后TDD实现：

1. **分离两种身份**：受管理宿主窗口负责激活/失效；鼠标命中的正文子窗口负责读取来源。按本次手势坐标建立真实X11祖先链，用XRes本地PID交叉验证正文窗口，而不是放开`relatedProcess()`到任意兄弟进程。原宿主、正文PID及启动时间必须分别保持有效。
2. **保留隐私守卫**：在读取前对宿主和正文可执行程序同时检查隐藏策略；来源冲突、锁屏、取消、进程退出/复用、正文脱离原子树均终止。PRIMARY仍要求本次revision/时间戳、正文同源PID、固定总截止及回包重验；明确AT-SPI密码/受保护拒绝不能被覆盖。
3. **单独处理临时浮窗**：不能直接把“同PID/同leader/同WM_CLASS/SKIP_TASKBAR/靠近鼠标”视为原文档。现场WPS浮窗没有WM_TRANSIENT_FOR，必须建立可验证的宿主专用关联，或保持拒绝并如实报告局限。覆盖同进程另一文档及另一个WPS窗口；未证实前不得承诺通用支持。
4. **只授予读取能力**：该兼容来源路径保持隐私未核实标记、首次风险同意和严格模式；不得因取词改动获得Fcitx租约、认证替换或插入权限。窗口激活/快照字段调整不得悄悄改变写回目标。
5. **先负例后现场验收**：私有显示的合成嵌入外壳/正文/浮窗测试先覆盖上述两个阻断，再覆盖跨应用、伪造PID属性、同进程其他文档、旧PRIMARY、销毁/重父化、锁屏/隐藏、取消和超时。随后在获准现场复查真实agent→控制器→可见入口，不能用本次探针成功替代完整产品验证。

PDF仍需宿主发布合规选区接口，或另外评审主动受控复制/OCR；本次授权没有覆盖后两项，不实现、不自动启用。Fcitx属于写回，不解决Reader选区读取。

## 5. 交付与局限

本轮只有现场诊断及文档更新，生产源码、配置、隐私合同和版本号不变。WPS是“已定位，待修复”，Reader是“当前接口不足，未解决”，均不标为产品通过。临时probe/IPC脚本属于一次性实验，不进入安装包；保存到本文的是不含正文的证据摘要，不依赖临时文件才能理解结论。

构建基线核查`cmake --build build -j8`通过（Ninja无工作），说明现场agent来自当前构建目录，不是完成了新的修复构建。Graphify固定启动器仍在下载Python并于15秒超时，未生成或使用图谱；结论来自本地源码、X11/AT-SPI元数据及动态对照。

交付检查：设计一致性及文档链接36/36通过，changelog解析为0.1.11，`git diff --check`通过，协调状态YAML及引用文件解析通过。生产/测试源码未变，本轮没有重跑完整CTest或Debian包构建，不沿用历史通过结果声明新的回归通过。
