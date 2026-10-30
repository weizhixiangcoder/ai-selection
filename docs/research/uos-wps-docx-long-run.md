# UOS取词机制吸收：WPS DOCX长程验证

日期：2026-10-29；起点`5115058`；用户明确授权分析、最小实验、构建安装、真实验证、失败后复盘再分析，直到成功。当前仅Xorg、WPS文字DOCX优先（DOC另列），PDF不作为门槛。独立逻辑角色在同一主会话协调，审查可委派但必须收集。

## 1. 源码事实与差异

本地`/home/wzx/uos-ai`固定提交`7d3d6af0cc1b2ca0bd656df8762ac173db8e96cd`：

- `src/wordwizard/private/xclipboard.cpp`构造中连接`QClipboard::selectionChanged`，立刻读取PRIMARY并缓存，非空后发`selectWords`；排除WPS图片标记。不是模拟Ctrl+C或调用WPS RPC，也不是AT-SPI优先。
- `wordwizard.cpp::initConnect`汇合PRIMARY变化和释放，`m_timer`为100ms单次计时；PRIMARY先到时等待释放，释放先到且计时有效时变化直接触发展示。`onGlobalMousePress`隐藏旧入口并清缓存；`onShowScribeWord`从缓存显示，包含应用禁用判断。
- Fcitx焦点用于可写状态，取词本身来自PRIMARY；本项目不复制其凭当前焦点提交写回。源码已有缓存展示不等于本项目可取消来源守卫，原实现trim/清系统PRIMARY/内容日志等行为不吸收。
- 本项目已有PRIMARY新鲜revision、原始时间、XRes来源、AT-SPI隐私判定及有界转换，但新revision未直接唤醒60/80ms重试，且已接纳内容与活动宿主一起失效。前者可先独立实验；后者须完整安全生命周期设计，不能简单忽略所有TargetInvalidated。

## 2. 本轮实验设计与停止边界

E1只吸收事件汇合：`PrimarySelection`产生不带正文的owner变化信号，Agent在释放且有活动候选时立即唤醒既有AT-SPI/PRIMARY链。仍走既有隐私/兼容白名单，禁止并行重复AT-SPI或PRIMARY请求，原1200ms截止不延长；拖拽未释放、旧revision、错源、取消、锁屏和迟到回复不得读取或复活。

先写可复现事件通知/去重/取消负例，再实现；记录失败测试，再跑聚焦和全量回归。每次真实实验先构建deb、正常认证安装、核对系统二进制与包内容。从无Key临时配置启动，Fcitx关闭、不调用模型、不编辑保存用户文档、不读CLIPBOARD/全文、不模拟复制粘贴。允许打开独立生成的合成DOCX，不重启既有WPS，不保存或关闭用户材料。

先做E1小样本判断是否增加有效来源内的最终接纳；若失败，重新分析阶段和假设，不直接叠加超时/同PID例外。若读取稳定而入口被之后的非用户焦点变化清除，才进入E2已验证快照/实时目标分离：必须保留原源销毁监视、所有外部输入清理、内部点击识别、会话/隐藏/IPC终态和立即撤销写回；未完成读取失焦仍取消。

最终必须真实DOCX拖选/双击各连续20次有效选区、入口至少2秒可见且点击打开菜单；没有可见选区的动作单列不凑次数；不点击AI技能以避免请求模型。源外/密码/锁屏/隐藏/销毁/新输入/迟到回包安全负例全部通过。任何一个门槛未满足都不能宣布成功。若同类改动连续三次失败，必须退回架构层分析，禁止盲目第四次补丁。

## 3. 材料与证据

- 此前真实窗口显示格式为`.wps`，不再冒充DOCX。已用pandoc从纯合成文字创建`/tmp/ai-selection-docx-validation.docx`，核对ZIP中有`word/document.xml`，通过既有WPS打开，未读/转换用户文件。
- 后续按E1/E2编号保存实验假设、失败阶段、安装散列和实际统计；历史失败保留，不用后一次成功覆盖。E1代码及初步回归已完成，但尚未完成安装版验证，不标为成功。

### 3.1 E1初步证据与复核缺口

- 新增代理场景先因缺少`capture.primary.wakeup`失败，初步实现后聚焦代理7/7、完整Debug CTest 11/11（72.97秒）。恢复时发现T36使用二级标题未被验收目录收录，修正为与其他用例一致的三级标题并计入36组；最终设计合同39/39通过。原始日志在`/tmp/ai-selection-docx-e1-{red,green,ctest}.log`。
- 独立审查指出：只断言wakeup日志及最终Ready不能证明立即安排读取，删除`debounce_.start(0)`也可能通过；需要补定时器安排的变异验证，以及在途合并、拒绝、取消和终态的确定性测试。此缺口未补前不把初步回归当充分证据。
- `dpkg-buildpackage -b -us -uc -j8 -nc`退出0，但复用了`debian/debhelper-build-stamp`，未重编译或重跑测试，包内仍是旧代理；**该包不计入E1构建或现场证据**。其deb SHA256为`633f57014e4a521355f2bd8fb3bac1500b6f21d6f6c17d1bd8a43a4017e14a48`，旧代理为`9739bc6c4856130d2a9b5538c034fd7db65d7145fd28a77fd6b27b8b323f6b75`。等待认证的旧包安装请求已取消，没有据此开展E1验收。
- 补证后必须不带`-nc`完整构建，确认日志实际编译及测试，然后正常Polkit安装并核对包成员与系统文件散列；新的代理须区别于上述旧代理。不能只比较包和安装文件相同而忽略它们都可能是旧代码。

### 3.2 E1确定性补证

`agent-wake-tests`直接编译产品Agent，使用私有X11/DBus合成控件和socketpair；测试访问私有状态，不添加产品测试开关。覆盖零延时安排并实际触发读取、AT-SPI在途时多revision合并、POLICY_BLOCKED终态、PRIMARY在途旧reply拒绝、排队/已安排后取消/禁用/源unmap/锁屏、旧回调不能清新候选状态、完成后不重复Ready。最终Agent 23/23、PRIMARY 20/20、desktop guard 7/7通过；Ready核对本次candidate/session、合成正文、capture_method、privacy_verified及unsupported写回。

分别移除零延时安排、破坏在途合并、把策略拒绝改重试、去掉freshness门禁的四个变异全部被测试杀死；已恢复产品源码。日志为`/tmp/ai-selection-e1-mutant-{timer,coalesce,policy,freshness}-red.log`，最终绿测为`/tmp/ai-selection-e1-{wake-final,primary-final,desktop-target}-green.log`。真实慢AT-SPI RPC取消、严格模式/密码释放后迟到revision及完整交错穷举仍是未覆盖项，不表述为全覆盖。

补证后首次完整Debug CTest为10/11，隔离桌面在既有`ActiveSelectionTests::cancelledAndWrongCandidateRejected`得到TEST_TIMEOUT而不是SELECTION_NOT_FRESH（18.43秒，`/tmp/ai-selection-docx-e1-final-ctest.log`）；该测试未编译本片Agent改动，但不能将它隐藏或仅凭推断声称已修复。此次与完整deb编译并行，后续在编译停止后复跑并分别记录，禁止增加宿主捕获截止来消除此测试失败。

### 3.3 E1完整构建通过，现场门槛等待安装授权

- 完整执行`dpkg-buildpackage -b -us -uc -j8`退出0，日志实际经过clean、162个构建步骤、包内CTest 10/10（3.26秒）和设计39/39，未使用`-nc`。日志`/tmp/ai-selection-docx-e1-deb-full.log`；包`/home/wzx/ai-selection_0.1.11_amd64.deb`。
- 新deb SHA256：`4f3273cd77d7851db5d50c1e206f9c42f953ed320291e54e92fb05aa28369591`。包内GUI：`629519e5f4d1ab7aa813aab7b44a55eb62c811133a3917830dea45465a271f95`；包内agent：`572fcfdf7158e8c08a8fcbf17e9bc6242dbcc444a26013cb1bfb559510d07cf1`，区别于已知旧代理。
- 编译停止后再次完整Debug CTest 11/11通过（74.11秒，其中isolated-desktop 71.32秒），日志`/tmp/ai-selection-docx-e1-final-ctest-idle.log`。不把这次通过写成此前偶发超时已修复。
- 正常`pkexec /usr/bin/dpkg -i ...`两次均退出127：`Not authorized`；第二次使用终端也被拒绝。未绕过权限。系统仍是旧GUI `748544f9ecab14548b245039f51c4b283a6cd27dd440366ad499860edaa6dc36`、旧agent `9739bc6c4856130d2a9b5538c034fd7db65d7145fd28a77fd6b27b8b323f6b75`；dpkg版本号相同不能说明已安装E1。
- 因此**E1真实DOCX验证尚未开始，不能判断E1成功或失败，不能进入E2**。需要用户在桌面正常授权安装或亲自执行`sudo dpkg -i /home/wzx/ai-selection_0.1.11_amd64.deb`，然后核对上述两个包成员散列与`/usr/bin`一致，再恢复现场闭环。构建目录/解包程序运行不能代替安装版认证。
- 已准备无Key、禁用Fcitx的现场脚本`/tmp/ai-selection-docx-series.py`，安装后先`EXPERIMENT=e1 TRIALS=5 python3 /tmp/ai-selection-docx-series.py`；检查当前WPS标签为独立合成`ai-selection-docx-validation.docx`且活动宿主正确，拖选x620→800/y403、双击x690/y403，清选区x1200/y403，截图只统计合成首行高亮像素，不落私有截图。2.1秒后查本测试GUI的40×40入口，点击仅入口并查菜单，不点击模型技能。若坐标/材料不再符合，先停止重新标定，不操作其他标签。
- 初筛通过才扩大到拖选/双击各20次有效选区；所有非高亮动作单列。未通过时依据来源/owner/读取/终态时间线重新分析，不重复安装旧包或放宽守卫凑成功。
- 最终独立只读审查未发现E1新增确定性运行或安全阻断；仍明确标注真实慢RPC、迟到revision严格/密码及转换计数的测试边界。当前提交是有回归的最小实验检查点，不是已验证的WPS兼容机制最终吸收；安装授权前没有启动下一轮现场动作。

### 3.4 安装等待期间补齐迟到revision隐私负例

再次核对系统仍为旧散列，没有重复申请权限或运行旧包现场手势。仅在私有桌面扩充`desktop_guard_tests.cpp`：严格模式不支持AT-SPI的合成控件、密码控件，均先释放90ms再发布新PRIMARY。断言wakeup确实发生、拒绝归属当前candidate/session且错误非空、密码明确POLICY_BLOCKED、无PRIMARY转换请求、无Ready。产品源码与`8e82fe3`相同，未绕过安装门槛进入E2。

定向7/7（14.618秒）、完整Debug CTest 11/11（75.63秒，隔离桌面72.91秒）、设计39/39通过，日志`/tmp/ai-selection-e1-late-privacy-{target,ctest}.log`。这关闭了上文历史记录中“严格/密码迟到revision未覆盖”缺口；真实慢RPC取消及全部转换计数仍未认证。原deb没有因测试/文档增补而重打，使用3.3节散列继续待正常管理员安装。

独立只读审查未发现此测试增量阻断项。无转换请求的日志断言覆盖至拒绝时刻，随后150ms检查无Ready，不将它表述为全部生命周期转换请求计数；新的测试不等于已运行真实WPS。

## 4. 2026-10-30安装版E1实测失败，返回定位

用户确认已安装后，核对`/usr/bin/ai-selection`与agent分别为3.3节新GUI/agent散列，deb仍为`4f3273...69591`，安装阻塞解除。既有WPS中的独立合成DOCX标签仍正确，首行位置未变；无Key临时配置、Fcitx关闭，只选区/点入口，不触发模型、不修改保存任何文档。

### 4.1 先纠正测量，再判定结果

最初5拖选+5双击的旧脚本仅数蓝色背景，实际WPS高亮为中性灰，全部blue=0不能作为未选中文字的证据，也不能计作10次有效选区。该批仍观察到拖选Ready 1次但2秒无入口、双击Ready 1次且2秒可见/点击菜单1次，其余失败；这不是连续成功。

合成正文截图只裁首行并确认灰色选区，改为中性灰背景150–220、通道差≤4的像素增量；空选区基线682，拖选6953，双击4310。修正后3+3全部有明确高亮增量，但**Ready/2秒入口/菜单全为0**。独立再做1+1亦全部有效高亮而无Ready/入口。长期元数据保存于[wps-docx-e1-gray-trials-20261030.json](wps-docx-e1-gray-trials-20261030.json)；其中历史字段blue_before/blue_after实际指标由highlight_metric明确为灰背景，不再将字段名解释为蓝色。

一次独立焦点元数据观察显示：WPS宿主PID123213，正文PRIMARY owner实际客户PID123233；选择后焦点转到正文客户的另一个顶层窗口，随后其成为活动窗口，无WM_TRANSIENT_FOR。该事实能解释部分明确ACTIVE_HOST_CHANGED，**不能把全部未细分失效归结为浮窗**。源码其他分支的readSourceCurrent失败尚无分项原因，不据此增加同PID/leader例外。

### 4.2 下一轮E1诊断，而非盲目改读取链

成功样本PRIMARY转换只耗1–4ms；wakeup到read.start有8–100ms，read.start之前还包含事件排空和来源复核，不能都算Qt队列等待。AT-SPI不可用探测也占短暂来源窗口；既往基线不可用不能当本次隐私已核实，禁止缓存负结果跳过密码检查。

独立源码审查建议先区分来源检查失败阶段，再考虑安全等价减少串行XCB往返。独立只读微基准调用当前产品X11SelectionSource：绑定30.116ms，10次valid为5.069–9.440ms、containsPoint为5.642–11.075ms；它不含其他代理工作且可能扰动桌面，不作为完整现场性能结论，也不能据此证明优化足以修复。

本片仅加默认关闭debug诊断：`capture.read.dispatch/drained`区分定时器入口和排空；`capture.source.check`只报告SOURCE_CURRENT、SOURCE_BINDING_INVALID、SOURCE_HIDDEN、SOURCE_POINT_CHANGED、SOURCE_HOST_CHANGED、耗时和成功布尔，不输出正文/标题/路径/XID。检查顺序和原布尔条件不变，不改超时、来源、隐私、快照或写回。4个诊断测试先因缺日志失败，再通过；代理27/27通过。需完整回归/打包/安装后再实测，E1稳定取词仍失败，E2不启动。

独立只读审查未发现守卫语义改变或泄露；四个诊断测试未覆盖POINT_CHANGED，清空绑定负例不代表所有身份失败子类。debug同步日志会扰动时序，drained耗时含dispatch日志写入，source.check是复核总耗时而非子步骤，均不宣称零开销测量。完整回归首跑10/11，既有ActiveSelectionTests::otherControlRejected基线未准备并报TEST_TIMEOUT（8.46秒）；未编译本片Agent的该测试失败仍保留，不擅自改超时或归因为修复。

### 4.3 诊断片段回归和新包

不修改源码/超时后复跑完整Debug CTest 11/11通过（84.35秒，隔离桌面80.82秒），日志`/tmp/ai-selection-e1-diagnostics-ctest-repeat.log`；不声称前次偶发失败已修复。完整`dpkg-buildpackage -b -us -uc -j8`退出0，包内10/10（4.31秒）、设计39/39通过，日志`/tmp/ai-selection-e1-source-diagnostics-deb.log`。

诊断deb已覆盖父目录同版本包：SHA256 `691c9c3af98adb75c954457e1f8d04ca85e1099668400149d60ada64a2b3c0ea`；成员GUI `4e3969b57bf8d44408483d97a7dd8c74ec96f277fee01b845b94c5293010663d`、agent `deadee51f747ed5b8b999efbbbbb354f6a5dd75e974d90a2c67888c58f0ae386`。上一E1原包备份到`/tmp/ai-selection-e1-20261030.deb`，此前现场证据仍对应旧包散列，不能混用。当前已发起一次正常Polkit安装认证请求，未获成功结果前不开展诊断片段的安装版手势。

该请求等待超过3分钟仍未认证，已取消自己发起的请求（进程退出143）；系统仍是已通过核对的E1原包，不是诊断包。**之前用户的安装确实成功，当前等待的是本轮新增诊断包的安装，不是重复质疑上次安装。**需正常执行`sudo dpkg -i /home/wzx/ai-selection_0.1.11_amd64.deb`后核对本节新散列，再运行不带SOURCE_WATCH的3+3诊断试次。没有管理员权限绕过、没有读取密码。

### 4.4 等待认证期间的只读来源探针（非安装版诊断验收）

为继续定位，临时探针直接编译当前产品X11SelectionSource，只对已确认合成DOCX的原宿主/正文路径复查valid、containsPoint及活动宿主数值是否仍相同；不请求任何选区正文或剪贴板。它不替代安装版agent，也不作为新的宿主验收。一次拖选/双击分别取得160/128个样本：两种检查持续为true，但host从true转false；同时E1产品仍无Ready。拖选开始已有灰色旧高亮（4310→6953），只作为诊断，不增加有效清基线验收次数。

探针并行时valid/point中位数约8.9/9.8ms（拖选）及10.3/10.5ms（双击），单次valid最高77.9ms。探针自身增加X查询并明显扰动时序，**不能把它当作产品真实耗时或将所有未知失效定性**。原始临时文件`/tmp/ai-selection-docx-e1-source-watch-{drag,double}-watch.jsonl`及`-trials.json`仅保存布尔与耗时。证据支持继续量化“原来源仍存在但活动宿主变化”的窗口，不支持同PID例外或跳过隐私。下一步仍先安装诊断包，依据产品自身source.check失败码/总耗时决定是否做保持全部条件的批量XCB查询最小优化；未开始E2。

### 4.5 恢复后正常安装诊断包及产品自身时序

2026-10-30通过正常Polkit认证安装4.3节诊断包，dpkg退出0；系统GUI/agent散列分别与该节`4e3969...0663d`/`deadee...ae386`一致，安装授权阻塞已解除。无SOURCE_WATCH、无Key、Fcitx关闭，在同一合成DOCX运行3拖选+3双击，全部有灰高亮增量（682→6953/4310）。拖选Ready 1/3，双击0/3，2秒入口及菜单均0/3，仍失败。临时证据`/tmp/ai-selection-docx-e1-diagnostics-{installed.jsonl,trials.json}`。

- 成功拖选：释放后171ms PRIMARY唤醒，222ms转换请求、224ms回复、239ms Ready；418ms收到ACTIVE_HOST_CHANGED，420ms撤销。读取成功不等于稳定入口。
- 另外两次拖选最终source.check均为SOURCE_HOST_CHANGED，分别在释放后176/156ms拒绝，复核总耗时50/62ms。双击也在原来源复核时报告SOURCE_HOST_CHANGED；第二次按下产生OUTSIDECLICK属于候选替换，不能把它误当最终失败原因。
- 本批source.check耗时约14–83ms，read.drained约0–1ms。总耗时不是各子查询独立归因，开启debug也会扰动；但足以限定下一片只实验现有来源查询的XCB流水化，不删任何条件、不缓存隐私、不延长截止、不放宽宿主身份。
- E2只读快照保留仍未实施。即使查询优化提高Ready比例，原宿主变更后入口撤销仍需单独设计，不能预先宣称20+20门槛可通过。

本次恢复后完整Debug回归首跑10/11，既有ActiveSelectionTests::overlongSelectionsReturnContentFreeReason在基线准备失败后得到TEST_TIMEOUT（8.43秒）；源码未调整，复跑11/11通过（79.61秒）。分别保留`/tmp/ai-selection-e1-diagnostics-resumed-{ctest,repeat-ctest}.log`，不把复跑通过表述为既有时序偶发已修复。

## 5. E1.1最小查询流水化实验

依据4.5节产品证据，限定只改X11SelectionSource：valid的全部已知路径Attributes/QueryTree先发送再逐一收回；containsPoint只将当前层TranslateCoordinates/Geometry成对发送，Attributes与XRes保持原序。bind、identity、原坐标、深度限制、隐私链、活动宿主最后复核、各回包复核和1200ms原始预算不改，不跨调用缓存。全部已发回复无论成功失败都消费并释放。流水化不是原子快照，动态事件失效链仍须拒绝unmap/remap、重父化和未关联浮窗，不声称解决TOCTOU。

先以测试链接器wrap仅计数请求/回复顺序（不改产品接口或加入产品测试开关），证明路径独立查询和坐标/几何在首次等待前已发出；该两项应先在旧实现失败。补销毁路径窗口后连续拒绝与下一绑定恢复，回归所有来源/隐私/取消/锁屏/浮窗/写回负例。之后完整打包、正常安装并按相同条件做3+3有效灰高亮，分别比较成功和失败复核耗时。性能收益不等于稳定入口；如果仍因宿主变化失败，不扩大例外或进入E2。

### 5.1 请求顺序及隔离性能证据

两项顺序测试在旧实现确实失败（16通过/2失败），最小改动后18/18通过；再补绑定后宿主/正文PID篡改两例。该测试使用GNU链接器wrap，仅截获被测产品对象发出的查询并透传真实XCB；不伪造服务器回复。销毁路径成员后32次拒绝再重新绑定可正常查询，不把它表述为全部资源泄漏或动态竞态证明。

独立合成Xephyr六层窗口，基线/实验各100有效成功样本、丢弃预热10次；AB顺序3轮再BA顺序3轮，共各600有效样本，无并行额外探针。6轮中5轮实验中位数更快，1轮更慢，保留波动。各轮中位数再取中位：valid基线1595.5µs/实验1021.5µs，containsPoint基线1752µs/实验1566µs；各轮P95再取中位分别5641.5/3093.5µs及8155/5897µs，**不是合并全部样本的P95**。这仅支持少串行等待，不是WPS复核或稳定入口认证。日志`/tmp/ai-selection-e11-isolated-benchmark{,-reverse}.log`。

全量Debug首跑10/11（7.21秒），既有ActiveSelectionTests::changedNonemptyRange基线准备失败；第二次仍10/11，另两项既有主动取词准备/超时失败。该目标不编译X11SelectionSource，但失败仍如实保留，不修改无关AT-SPI测试或增加产品截止来追绿，日志`/tmp/ai-selection-e11-ctest{,-repeat}.log`。继续独立运行本片来源/Agent/守卫目标，再决定包构建与现场实验。

随后定向来源20/20、Agent27/27、desktop guard7/7通过，守卫包含严格/密码迟到PRIMARY、嵌入来源和未关联浮窗等既有断言。首次单独运行desktop guard未带必需agent参数返回64，修正调用参数后通过，不把误用当代码失败或修复。最终完整Debug 11/11（82.37秒，隔离桌面78.92秒）通过，日志`/tmp/ai-selection-e11-{source,agent,guards}-final.log`及`-ctest-final.log`；不掩盖前两次失败。

独立只读审查无阻断项，按建议将QueryTree也纳入请求顺序计数；所有请求回复由产品代码消费释放，但测试不声称穷举资源/竞态。尚未运行安装版实验前，不宣称解决WPS失败。

最终只增强测试断言，单独要求至少两条QueryTree在首个Attributes等待前发送，避免较深路径仅靠Attributes数量误过；定向来源20/20再次通过（1475ms），`/tmp/ai-selection-e11-final-source-test.log`。此增强未改变产品源码或已安装二进制；完整Debug82.37秒和deb3.21秒结果对应增强前的测试断言，不伪称增强后全量重跑。

### 5.2 E1.1完整包构建

`dpkg-buildpackage -b -us -uc -j8`完整clean重构建退出0，包内10/10（3.21秒）、设计39/39；日志`/tmp/ai-selection-e11-deb-full.log`。新deb SHA256为`065d9586cf1d91a04ffe4365b7addd63458553bc1361961884176f752ef63e86`，包内GUI `52664cb12535dbe3d61b225e476f86a6f1bdaa7f5357fac2360d5eb91cc3a757`，agent `344de092620366461b0d2f821409da610664d18e96a42d3ee6946a8f21d2ebd0`。旧诊断包另存`/tmp/ai-selection-e1-diagnostics-20261030.deb`，不能混用现场散列。需正常Polkit安装成功且系统散列一致后，运行不带额外探针的`EXPERIMENT=e11 TRIALS=3 python3 /tmp/ai-selection-docx-series.py`；本节构建结果不证明宿主验收。

### 5.3 已安装E1.1仍未通过，强化清基线及鼠标位置对照

正常Polkit安装退出0，系统GUI/agent与5.2节成员散列一致；没有运行Xephyr或额外来源探针。首批3+3拖选Ready 2、可点击稳定入口1，双击Ready及入口各1；但第一拖选before=4310是旧选区残留，**该试次无有效清基线，不计验收**。不能用该批偶发成功声称修复。

现场脚本改为最多5次只对合成正文清选区，必须恢复已标定灰背景682才开始试次；无法清除则停止，不通过提高阈值掩盖。随后`e11-clean`3+3全部682→6953/4310，但Ready/2秒入口/菜单均0；再做`KEEP_POINTER=1`的`e11-stationary`3+3，释放后不移开鼠标，全部有效高亮但结果仍全0。由此排除“只有脚本选后移鼠标才失败”的解释，不推论所有鼠标/浮窗时序已穷举。

两批最终原因均为SOURCE_HOST_CHANGED或ACTIVE_HOST_CHANGED。clean批成功的来源复核（包含最终候选前的同手势双击第一下）19条，中位12ms、范围8–28ms；原诊断批15条为中位18ms、范围14–42ms。失败复核单列为20/53ms，不能混入成功复核后以较快拒绝冒充加速。样本/运行时段不同，不作严格统计或整体性能保证。PRIMARY新revision的服务器时间相对最近释放：clean批拖选0/0/0ms、双击8/8/18ms；stationary批0/0/0ms及15/13/9ms。**本批不支持“拖选期间总能提前读到PRIMARY”的假设**。

原始临时日志为`/tmp/ai-selection-docx-e11{,-clean,-stationary}-{installed.jsonl,trials.json}`；不含正文的长期元数据见[wps-docx-e11-trials-20261030.json](wps-docx-e11-trials-20261030.json)，原诊断对照见[wps-docx-e1-diagnostics-trials-20261030.json](wps-docx-e1-diagnostics-trials-20261030.json)。只操作独立合成DOCX、无Key/Fcitx关闭、不调用模型、不修改保存文档。本片验证了查询流水化机制和有限性能收益，**没有完成WPS功能认证或最终吸收UOS完整机制**，不扩展20+20凑次数。

## 6. 下一步退回架构分析，而非第四次时间参数补丁

**后续限定批准**：本节保留E1.1结束时的候选及约束；用户随后明确允许在显式实验中放宽AT-SPI前置及活动宿主检查，见第7节/设计17，不能把本节历史限制当作对最新授权的否决，也不能扩大到默认策略。

已明确分开两个缺口：读取完成前来源失效导致没有安全文本；少量完整读取通过后又因活动宿主变化撤销入口。E2只读快照/实时目标分离只能处理后者，不能把clean/stationary两批零Ready变成稳定取词，因此当前不实施E2，也不把同PID/leader当宿主关系。

再次核对本地UOS AI：`src/wordwizard/private/xclipboard.cpp:16`在PRIMARY通知里立即读取并缓存，`wordwizard.cpp:258`、`:398`汇合释放与缓存后显示；它没有本项目同样的异步隐私检查/活动宿主最终复核。只学它的100ms、缓存或连续展示不能自动继承本项目安全性质。不得照搬其trim、清PRIMARY或正文日志。

下一轮架构评审应先决定并验证安全读取通路：A. 在本次候选内准备隐私/读取事务、精确协调释放和PRIMARY通知，但不得复用旧隐私结论或在来源失效后接纳回包；B. 若时间窗口依然不足，调查可验证的WPS宿主选区事件/文档关联桥，先证明当前版本能附着已打开的合成文档并只读选区，不部署加载项或探测私有RPC来冒充可用。宿主桥新增部署/许可/进程边界需单独批准。仅安全读取稳定后，再评审E2及其源销毁、外部输入、锁屏/隐藏/IPC终态和写回撤销负例。以上为评审候选，不是已批准的新运行行为。

## 7. 显式UOS PRIMARY只读实验（2026-10-30）

### 7.1 已批准机制及先红后绿

用户允许在最小实验中不沿用原AT-SPI隐私前置/活动宿主相等条件。设计[17章](../design/17-uos-primary-experiment.md)/D20/ADR-030/T37将其隔离为默认关闭的`--uos-compat-experiment`：与PRIMARY兼容同时开启才走释放/新revision汇合后立即读取；原来源绑定、父链/坐标、owner/revision、取消/隐藏/锁屏、1200ms保留。Ready只读快照不因单纯焦点变化清除。整个带flag进程，包括关闭兼容后的严格读取，始终禁止模型请求、连接测试及写回。退出后不带flag重启完全回退。

这不是验证新活动浮窗属于原宿主，更不是密码保护等价实现。敏感控件若发布PRIMARY可能被本地采集；现有XRecord仅鼠标与Esc，普通键盘不保证失效；释放后首个PRIMARY可能不是最终选区。本轮不复制UOS源码、trim、清PRIMARY或增加CLIPBOARD/模拟复制/OCR。

私有Agent红测35通过/5失败，明确为AT-SPI等待、读前/Ready后活动变化撤销和两种事件顺序仍60ms。Controller两项红测表明模型/连接测试未被实验标记阻断。实现后初绿Agent40/40、Controller18/18；补齐实验/默认取消矩阵和独立租约门禁后Agent48/48、Controller18/18、独立desktop guard7/7通过。Agent可读断言使用合成PRIMARY，Controller仅假服务/合成数据，不代表真实宿主认证。

完整Debug CTest三次均10/11：第一次既有`cancelledAndWrongCandidateRejected`得到TEST_TIMEOUT；第二次`lockDisablesAndUnlockDoesNotEnable`得到POLICY_BLOCKED而非CAPTURE_TIMEOUT；第三次未改动的ActiveSelection目标`changedSelectionWithoutEventOrPrimary`未取得期望正文。前两种与此前记录一致，第三种本轮另记，不能宣称全部回归通过或已修复AT-SPI时序。隔离锁屏用例单独7/7通过，失败日志分别为`/tmp/ai-selection-uos-ctest{,-repeat,-final}.log`；不改无关用例或放宽超时来消除失败。

独立只读审查无阻断项；“非只读快照禁止建租约/预置匹配租约仍拒绝提交”已补测。零captured信号不能单独证明没有启动AT-SPI基线，按下分支跳过beginCapture由源码审查确认，不谎称该断言覆盖。设计46/46通过，仅证明文档合同一致。完整deb构建、正常认证安装及真实DOCX试次另列后续小节，当前不以源码/夹具推导现场成功。

### 7.2 完整实验deb

`dpkg-buildpackage -b -us -uc -j8`完整清理后编译退出0，无`-nc`，包内非桌面测试10/10、设计46/46通过；日志`/tmp/ai-selection-uos-deb-full.log`。本次仍为开发版本0.1.11，不能只用版本号区分旧包。

- 新包`/home/wzx/ai-selection_0.1.11_amd64.deb` SHA256：`544d47b1449f5f88a15bca8b96956cbd894c6822b2ab9c5aff1452b4bb983c36`。
- 包内GUI SHA256：`44b4d796ea0ad2dcf930e3051952d294d43706bfe5a07fe600d172f042028c79`。
- 包内agent SHA256：`40726338e640c23edf3ed715a0a229b11440a787450f984c9440d0783d577a59`。
- E1.1回退包保留`/tmp/ai-selection-e11-before-uos-20261030.deb`，SHA256为5.2节的`065d9586...`。退出实验、不带flag即可行为回退，不需要重装；只有要回到旧二进制才需正常认证安装旧包。

已发起正常`pkexec /usr/bin/dpkg -i`认证请求；认证成功及系统散列一致前，不运行新实验现场验收，也不把旧安装版当实验结果。

后续正常认证安装已退出0，系统两成员与包逐字节一致，见7.3/7.4；上述等待是打包完成时状态，不是当前阻塞。

### 7.3 已安装实验版：首批及20+20成功，默认模式对照

正常Polkit认证安装退出0，系统GUI/agent与7.2节包成员逐字节一致；没有重启WPS、Fcitx或`ai-selection-v2`。所有实验使用临时无Key配置、Fcitx关闭、既有窗口内独立合成DOCX；不点AI技能、不读取CLIPBOARD或保存/修改文档。

第一次沿用历史灰背景基线682，脚本在第一个试次前拒绝继续，**没有有效试次，不能计失败率或放宽阈值冒充清空**。截图仅含合成行，确认无选区；另外五次外点/Esc均得到精确806。因此本批明确重新标定无选区基线806，而非混用E1.1图形状态。随后每个试次仍强制before=806；拖选after=6529、双击after=4285，均有有效高亮，不能据灰像素推导正文内容。

带flag首批拖选3/3、双击3/3均Ready、2.1秒时存在40×40入口、点击显示真实菜单。随后连续拖选20/20、双击20/20全部有效高亮、Agent/GUI Ready、2.1秒入口及可点击菜单。原始日志/试次前缀分别为`/tmp/ai-selection-docx-uos-primary-smoke-calibrated`、`/tmp/ai-selection-docx-uos-primary-continuous`。这两批只在2.1秒末端检查入口，不谎称期间每一帧都观察到；下一批增加同一窗口多次采样。

同一安装版不带实验flag对照3+3：所有试次before=806且有有效高亮；拖选Ready/稳定入口0/3，双击1/3，仍不稳定，日志前缀`/tmp/ai-selection-docx-uos-default-control`。该小样本不做统计显著性断言，表明新默认路径没有悄然变成宽松实验。旧实例存在时带实验参数二次启动实际返回73，明确要求退出重启，未热切换。

### 7.4 同一入口持续采样20+20全部通过，最小方案结论

最后一批`MONITOR_ANCHOR=1 UOS_COMPAT=1 CLEAR_BASELINE=806 EXPERIMENT=uos-primary-monitored TRIALS=20 CAPTURE_MENU=1 python3 /tmp/ai-selection-docx-series.py`：拖选20/20、双击20/20，所有before=806并有有效高亮，Agent/GUI Ready。每次从入口首次观测起追踪同一window id，查询间歇目标100ms，但包含X11查询实际每次约8–9个采样跨越2.100–2.398秒；中途任一次找不到同一窗口即失败，不重置计时掩盖闪退。40次均成功并点击打开真实菜单，不声称采样之间每一帧都被观察。

没有并发Xephyr/来源探针，未调用模型或写回；三批带flag现场日志均无`model.request.start`/`writeback.*`事件。手动查看菜单截图（仅本应用菜单）确认不是其他窗口；临时路径`/tmp/ai-selection-docx-uos-primary-{smoke-calibrated,continuous,monitored}-{drag,double}-menu.png`。没有保存用户正文/文档标题/凭据或内容散列。

不含正文的[长期逐次元数据](wps-docx-uos-primary-trials-20261030.json)包括首批6次、末端检查40次、默认对照6次和同入口采样40次，以及安装散列、基线重标定和采样跨度；原始临时日志前缀为`/tmp/ai-selection-docx-uos-primary-monitored`。

**结论：**本地UOS式PRIMARY优先、绕过AT-SPI前置且只读快照与活动焦点分离，已在本机安装版真实WPS的合成DOCX通过最小入口验证；不再把调整时间参数当根治。实现已受显式flag隔离并保留原来源绑定/新revision，默认路径不变。该结论不等于验证其他DOCX内容/缩放/布局、DOC、PDF、浏览器、完整T37负例、密码隐私或Fcitx替换；正式默认采用、AI请求及写回恢复仍需下一轮设计评审，不能静默解禁。实验结束进程已退出，不把flag加入自启动；普通启动恢复原默认行为。
