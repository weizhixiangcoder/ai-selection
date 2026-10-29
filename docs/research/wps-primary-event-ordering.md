# WPS选区时序与安装版验证

日期：2026-10-29；实现基线`b48c95e`，版本保持0.1.11。用户要求后续必须编译deb、安装到系统，再自行验证；不能只运行build目录或解包目录就声称安装版通过。

## 1. 已证实与未证实

### 1.1 确定性的跨通道顺序缺陷

XRecord从线程向agent排队派发鼠标事件；XFixes从另一个XCB事件循环更新PRIMARY revision。通知先派发、原始较早按下后派发时，旧arm将本次新revision当成基线。测试按下时间100、owner时间110，三组（正常、等时间、回绕）先失败后修复；并保留旧时间、未知时间、错误PID、重复arm/owner拒绝。

修正只将带原始X11时间的新手势、晚于前次arm的新revision、owner时间不早于按下这三种证据结合；不移除revision基线，不将本地派发先后等同物理事件先后。新增前次arm及cancel水位测试，防止取消后无新revision复用。没有修改AT-SPI优先、隐私守卫、1200ms固定截止或未关联浮窗拒绝。设计及合同见[D18/16章第6节](../design/16-x11-embedded-source-binding.md)，验证T35。

**这是独立存在并可复现的代码缺陷，不等于已证明本轮所有真实WPS失败都由它导致。**

### 1.2 同次真实手势的元数据对照

使用临时只输出时间戳、PID、XID及固定事件的观察器，同时观察实际XRecord与XFixes，不读取PRIMARY正文、CLIPBOARD或文档文件。产品使用无Key临时配置，关闭Fcitx；已有WPS未重启，不编辑/保存文档，不请求模型。

其中一次拖选记录：

| 事件 | X11 server时间 |
| --- | --- |
| 鼠标按下 | 241172797 |
| 鼠标释放 | 241173350 |
| 新PRIMARY selection_time | 241173350 |
| PRIMARY通知server_time | 241173451 |

PRIMARY owner由XRes验证为正文PID，约释放后100ms才通知；随后选区浮窗获得焦点并成为活动窗口。另一次同类拖选同样出现释放时间241474857、新selection_time241474857、通知时间241474962及之后的浮窗激活。数字仅是本次Xorg会话诊断值，不是产品适配常量。

这证明WPS能在释放后异步发布新选区，不能把前60ms的`PRIMARY_REVISION_UNCHANGED`当成最终“无选区”；现有有界等待仍必须继续。但异步AT-SPI检查/PRIMARY读取时活动窗口已经变化，仍会失效。修复通知先派发的单个竞态不能自动修复这个独立阻断。

浮窗与正文同PID、相同leader，二者均带`_XEMBED_INFO`，但浮窗没有`WM_TRANSIENT_FOR`且父窗口为根/窗口管理器框架，不在原正文真实父链。**这些仍不足以验证它属于当前文档**；不添加同PID/同leader/窗口类型例外。需要后续宿主文档标识/受验证IPC或真实关联证据，才能评审专用适配器；不能只延时等待或取消失效守卫。

### 1.3 修正后的开发目录复测

同样手势仍未通过稳定40×40入口验收；有新revision之前的等待和焦点切换失效，也有某些清选/手势无新revision最终超时。不把全部失败归为同一种情况。此项只用于定位，不是用户要求的系统安装版验收。Reader在该开发目录阶段尚未重测；后续安装版复测见第4节。

## 2. 下一步必须区分的工作

1. 先交付确定性的事件顺序修正，回归保持新鲜度及重放拒绝；不改有界总截止。
2. 用本次构建的deb执行系统安装，核对dpkg状态以及包内/安装后的GUI和agent内容一致，再从`/usr/bin/ai-selection`启动测试，临时配置不含Key，不影响用户模型配置。需要认证时必须由用户在系统窗口完成，禁止绕过权限或让AI接收密码。
3. 安装版分别验证WPS拖选、双击和实际可见入口，Reader单独记录；只读取词正例不等于写回/模型功能通过。
4. 若WPS继续被未关联浮窗阻断，先建立可验证宿主关联或评审新的只读快照生命周期，而不是凭同PID读取。未获评审前不修改该安全合同；Reader需要宿主选区接口或另行批准的后备，不用同一补丁假装解决。

## 3. 交付证据

较早Debug完整CTest11/11通过（72.75秒），包含私有Xephyr/D-Bus回归；PRIMARY聚焦19/19通过（报告含初始化/清理，业务展开17项）。设计检查38/38通过。`dpkg-buildpackage -b -us -uc -j8`实际成功，包内非桌面CTest10/10通过，依赖来自当前系统已安装的Fcitx5开发包，不再依赖上一轮临时SDK解包前缀来声称打包通过。仅二进制包构建，不等于已做源码发行审计。

**最终重跑不是全绿。** 收尾并行打包时完整CTest10/11通过，隔离桌面第2次生命周期重复中，预期`CAPTURE_TIMEOUT`却得到`POLICY_BLOCKED`（`desktop_guard_tests.cpp:333`）；打包结束后单独再跑完整CTest仍10/11，改为AT-SPI `changedNonemptyRange`准备未成功（`active_selection_tests.cpp:41`），没有执行到后续PRIMARY组。两次失败位置不同，根因未定，不能简单归为CPU负载，也不能用较早11/11覆盖。没有放宽断言或借本片修改无关守卫。随后独立私有显示重跑PRIMARY为19 passed、0 failed（837ms）；最新包内非桌面组仍10/10通过。原始日志分别为`/tmp/ai-selection-order-verified-final-ctest.log`、`/tmp/ai-selection-order-final-serial-ctest.log`及`/tmp/ai-selection-order-primary-final-focused.log`。完整隔离桌面不稳定也是后续质量阻塞，尚不能宣称整体验收通过。

生成`ai-selection_0.1.11_amd64.deb`，通过正常Polkit认证执行`pkexec /usr/bin/dpkg -i /home/wzx/ai-selection_0.1.11_amd64.deb`，退出0；`dpkg-query`确认`0.1.11 install ok installed`，覆盖此前的`0.1.0~dev1`。程序、私有agent和随包Fcitx addon有明确安装清单；测试/临时观察器不进入安装包，无用户模型配置或正文日志入库。

安装后逐个提取deb成员计算SHA-256，与系统文件相等：

| 安装路径 | SHA-256 |
| --- | --- |
| `/usr/bin/ai-selection` | `02570f4bc064e591dbde4a94a2635b99f3255b6bb868700401023565170a3847` |
| `/usr/bin/ai-selection-agent` | `733460de8774bd655da210ad376f0f2a1ca8d4c18a0afd78d693828a72e956ef` |

这只证明磁盘安装文件与被测deb一致；后续收尾文档刷新deb时仍须重装、复核，不把此前deb的散列用于新包。私有agent由GUI同目录绝对路径启动；产品禁用dumpability，普通用户读`/proc/PID/exe`被拒绝，因此不把该路径读取写成成功。另以同样临时配置启动安装版，读取无凭据的`/proc/PID/cmdline`首参数，确认GUI PID242710为`/usr/bin/ai-selection`、agent PID242717为`/usr/bin/ai-selection-agent`；检查后仅终止本次自建进程。

## 4. 系统安装版真实应用复测

2026-10-29，从`/usr/bin/ai-selection`启动，临时无Key配置、Fcitx关闭，不使用build/解包目录，不读取用户模型配置。启动后核对目标活动窗口，再执行安全清选及被测手势；各次使用独立进程与日志，不与隔离桌面测试并发。只统计内存高亮像素及产品事件，不保存新屏幕图像、正文或内容散列。

| 场景 | 安装版事实 | 结果 |
| --- | --- | --- |
| WPS正文拖选 | `EMBEDDED_DOCUMENT`绑定成功；一次被测手势出现`PRIMARY_FRESH → primary-compat → selection.ready`，随后`ACTIVE_HOST_CHANGED → TARGETINVALIDATED` | 未看到稳定40×40入口，未通过 |
| WPS正文双击 | 已绑定正文，但出现`OUTSIDECLICK`和`SOURCE_BINDING_UNAVAILABLE`；有可见选区，不能归为全部没有PRIMARY | 未通过 |
| WPS再次拖选+元数据观察 | 释放`242804236`，owner的selection_time相同，通知server_time为`242804336`；随后选区浮窗激活。产品在读取附近失效 | 再次未通过，不能认为延长等待即可解决 |
| 已打开Deepin Reader拖选 | 目标`0x500000b`、PID200947，正文蓝色像素从0到4860；AT-SPI为`SAFE_TARGET_UNAVAILABLE`，PRIMARY始终`PRIMARY_REVISION_UNCHANGED`，最终`CAPTURE_TIMEOUT` | 未通过；确有高亮但没有可用取词接口 |

Reader元数据观察中被测按下`242752463`、释放`242753181`，期间没有新PRIMARY通知，目标仍为Reader。没有读取旧WPS正文；此结论限当前版本、文档及手势，不泛化为所有PDF阅读器不支持。

临时原始诊断在`/tmp/ai-selection-installed-wps-drag.jsonl`、`/tmp/ai-selection-installed-wps-double.jsonl`、`/tmp/ai-selection-installed-wps-final.jsonl`和`/tmp/ai-selection-installed-reader.jsonl`，观察器文件为对应`*-metadata.jsonl`。这些不是可长期依赖的验收产物；本文已保留可复核的无正文摘要。窗口XID/PID仅是本次会话值，不能硬编码到适配器。

**本次结论：确定性的PRIMARY事件顺序缺陷已修复、deb已实际安装，但WPS/PDF入口问题尚未修复完成。**模型、写回和替换未参与本次验收，不据此宣称它们可用。

## 5. 下一步修复及准入条件

1. **WPS：先解决选区浮窗与原文档关联。** 当前父链/XRes绑定解决外壳与正文分离，但没有证据将选区浮窗归到某个文档。优先找宿主公开的当前文档/选区接口或可信IPC；在双文档场景证明浮窗属于原文档后，才能设计专用只读适配器。补原文档正例、同PID另一文档/浮窗负例、切应用/销毁/隐藏/锁屏/延迟回包负例；不能只加PID白名单。
2. 若宿主没有可验证关联，另行评审**只读选区快照生命周期**：需明确何时形成有效快照、是否允许它在焦点切换后展示以及失效规则。当前合同在源失效后撤销选区，不允许未经评审将快照复活；该方案仅是待评审备选，不是本次已实现的承诺。
3. **Reader：宿主适配而非继续微调PRIMARY超时。** 核实当前Reader版本是否有能对外暴露所选文字的接口；若没有，优先在Reader侧补选区文本与文档标识接口或AT-SPI Text支持，再接本产品。只在用户另行批准时评审主动复制/OCR后备；本轮不启用，也不把Fcitx提交文本误当取词接口。
4. 两条实现都必须先补可失败回归，再构建deb、系统安装、核对安装代码并使用同一批真实应用复测。WPS拖选/双击与Reader文本拖选均以**可见入口持续存在且可点击**验收，单次`selection.ready`、蓝色高亮或夹具通过均不足以判定成功。
