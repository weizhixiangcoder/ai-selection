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
