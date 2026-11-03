# WPS手势前IC UUID连续性最小调查（2026-11-03）

## 问题与边界

延续[原生空窗40轮报告](wps-native-focus-validation-20261103.md)：判断手势前绑定的原IC是否
在选词后仍为同一UUID，而不是按program或对象地址猜测。基线8f0b121，版本0.1.15。
本轮为观察性spike，不是两阶段租约实现；生产源码、安装包、用户配置不变。
私有总线/私有Fcitx/隔离Xephyr显示/真实WPS合成DOCX，使用安装GUI及Agent临时配置。

临时探针在Control.Begin时记录当前实际聚焦且非敏感/非终端的wps IC UUID，之后只记录
UUID比较的布尔值，不输出UUID本身。Begin在激活WPS、单击合成行末并等待后、双击选词前。
这不是Agent原生按下事件，也不证明该IC已与host/document认证关联。
临时Bridge仍只单次Capture，不恢复、不重捕获；其Commit入口硬拒绝。
模型配置仅指向本地端口9，未启动模型服务且未点击技能；原始日志核对模型请求0、提交0。
端口配置不是代码级禁止模型，脚本不属于安全沙箱。

## 三批结果，分母不合并

### 先行中断批次

已记录8轮、8次READY，Begin/Capture均为同UUID。隔离session收到终止信号后退出，
第8轮恢复GUI后入口不可见，且Observe已见原IC销毁。外部终止来源未确定，不推断为WPS缺陷。
该批没有空IC样本、没有完整40轮，单列interrupted/，不纳入正式批次。

### 新目录固定40轮

| 组 | 选择尝试 | READY | 取词阶段超时 | NO_CONTEXT |
| --- | ---: | ---: | ---: | ---: |
| normal | 20 | 19 | 1 | 0 |
| gui_paused | 20 | 20 | 0 | 0 |
| 合计 | 40 | 39 | 1 | 0 |

round1取词超时，未到写回Capture；脚本capture_code字段沿用命名，但此处CAPTURE_TIMEOUT
实际来自取词拒绝，不是Fcitx reply，capture_request_id为空，native_capture_count=0。
剩余39轮各一次Capture且READY；40次Begin均有效，39次Capture及40次Observe均与Begin
UUID相同，观测点无foreign_focus/destroyed。正常组选词入口19次可见，暂停组恢复后20次可见。
本轮有原IC FocusOut/In循环，但**没有Capture恰好落入空窗**，不能认证空IC后原UUID恢复。
不与前轮35/40或中断8次合并，不把39/39条件成功率当40次选择全成功。

### 独立合成IC边界观察

boundaries/中8种原生观察（不是候选拒绝算法测试，不调用Capture/Commit）：

- 同UUID失焦再恢复：中途focused_same_bound=false，恢复后true。
- 同program另一个UUID：原IC仍存活，但focused_same_bound=false、foreign_focus=true。
- 原IC销毁后新建同program：bound_destroyed=true、bound_alive=false、foreign_focus=true。
- 绑定时密码、绑定时终端、绑定时无焦点：bound_known=false。
- 绑定后变密码或终端：同UUID仍聚焦，但对应状态快照为true，不能据同UUID放行。

foreign_focus与bound_destroyed是本轮累计闩锁；protected/terminal只是当前快照，
未测试敏感状态往返或全部能力事件。不能声称生产已具备不可逆失效处理。

## 结论与下一研发门禁

本轮支持继续研究预绑定：正常WPS选词时可以观察到同UUID跨FocusOut/In保持连续。
但未复现目标空窗，故“空IC恢复方案通过”结论不成立，尚不接入生产。
同program不同UUID明确可区分，不能用同program重选、last-used或自动重捕获替代。

剩余首要阻塞不是增加等待时间，而是生产触发时点和来源认证：

1. XRecord观察后经Qt排队，Agent::beginSelection才读取foreground并按坐标绑定host/document；
   见src/selection-agent/x11gesture.cpp:44、src/selection-agent/agent.cpp:777。
   时间戳不是按下瞬间IC冻结，也不与Fcitx焦点形成同一事务。
2. Bridge的Capture只收selection/program，不能验证IC属于Agent冻结的document窗口。
   Control.Begin的提前观察不能替代这种关联。见src/fcitx-bridge/bridge.cpp:63。
3. 更早时尚无最终选区，不得把现有Capture直接前移或用旧文本/占位选区创建可提交租约。
   若设计两阶段协议，应区分不可提交预绑定与最终选区租约，固定原UUID/owner/caller/候选。
4. 换IC、文档、销毁、敏感/终端、取消、新手势、锁屏、策略变更必须有界且不可逆终止，
   不能回到原UUID后复活。应先验证A→空→A、A→B→A和敏感往返等竞态。
5. 同UUID不证明同文档/同选区。默认No、双来源、最终host active、Check/Commit内重验、
   一次消费及unknown不重试均保留；COMMIT_SENT仍不等于ACK/原子替换/单步撤销。

因此下一步优先调查“生产按下时点与原IC/文档身份如何建立可验证关联”，再设计最小两阶段
实验；若没有可认证关联，则记录限制而不是反复增加Capture重试。本轮不修复中文撤销。

## 资产、清理与复核

[manifest](assets/wps-prebind-20261103/manifest.json)记录三批边界；batch/、interrupted/、
boundaries/分别含原生JSON和事件字段白名单，不归档会话地址、真实配置、原始堆栈日志。
两张截图只含合成材料；repro/是临时工具归档，禁止作为生产实现直接引用。
其中initial.png实际仍处于WPS文档加载页，不是就绪基线；round1超时发生在这一启动阶段，
但未建立加载耗时与超时的完整因果链，保留该失败而不剔除。final.png可见合成文档选区。
三目录合成DOCX均与original逐字节一致；私有进程已清理、显示:1已退出。
用户GUI2901/Agent3088/Fcitx3194保持启动时间19:28:47/49/50，不要求重装同一个包。

仅凭过滤日志不能独立证明被排除事件不存在；零请求/提交及清理同时依据原始检查和临时
Commit硬拒绝。结构化验证检查固定分母、原生UUID布尔关联、超时阶段和8种边界观察。

本轮收尾：设计校验69/69、既有build产物CTest 12/12（13.90秒）；没有重新构建生产或打包。
先行5项内存证据突变（夸大恢复结论、错误UUID、自由正文reason、把超时算Capture、轮次正文键）
均被拒绝。审查后补充旁批schema、manifest字段、请求唯一/时间绑定和全局Capture计数，
另7项突变（manifest未知token、两旁批正文、重复请求、额外Capture、清空中断原生、无绑定恢复）
均明确拒绝。复核再补Observe恢复点的bound_known/alive及未销毁前置，对两条Observe均
改成未知绑定的第8项审查突变也明确拒绝。磁盘证据保持原样。
临时C++探针已编译加载，不等于生产功能构建验收。
