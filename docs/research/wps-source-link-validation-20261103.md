# WPS IC来源进程关联最小验证（2026-11-03）

## 结论

本轮找到并验证了比program basename更强的关联：原生IC UUID → 已通过frontend sender检查的
FocusIn消息发送者 → 总线连接PID → XRes嵌入式wps来源PID。不是IC→XID映射，亦不是DOCX
文档身份认证。两批各20轮，严格FocusIn批也通过；生产源码/协议/包/用户配置未修改。
两批自然出现空Capture后同一Begin UUID恢复，但没有实现等待恢复算法，也没有模型或写回。

## 官方源码与本地机制依据

官方fcitx/fcitx5标签5.1.12：src/frontend/dbusfrontend/dbusfrontend.cpp中DBusInputContext1
公开多继承InputContext、dbus::ObjectVTable；FocusIn方法先CHECK_SENDER再focusIn。
src/lib/fcitx/inputcontext.cpp:272及:297、inputcontext_p.h:40触发原生事件。
本地公开头ObjectVTableBase::currentMessage明确限注册回调范围内使用；探针在同步原生
FocusIn回调中cross-cast事件所属IC，立即复制sender；来源缓存仅存UUID→sender，不存Message指针。
事件观察的latestFocusIn/target辅助裸指针在IC销毁回调清理，不作为来源缓存或长期授权。
不能从Bridge的currentMessage读取，它代表Agent而非WPS。官方源码散列见manifest。

宽接口批只核对message interface；严格批还限定member为FocusIn。仅严格批可支持此精确
调用路径的机制结论；两批不是A/B性能比较。公开API可达不代表跨版本/frontend的语义保证。
若cast失败、无有效消息或不是认可的方法，应标关联不可用，不回退最近sender或同program。
临时Verify固定当前聚焦IC UUID，从UUID→sender缓存经GetConnectionUnixProcessID查PID，
与参数比较；总线查询失败和不匹配分别返回PID_UNAVAILABLE/PID_MISMATCH。
每次查询上限100ms且为同步，会扰动时序；生产必须另行设计非阻塞/代际/期限处理。

## 实验环境与结果

基线bf59740，0.1.15；私有DBus/Fcitx/锁屏服务、Xephyr :1、安装GUI/Agent、真实WPS合成
DOCX。两批不同目录，固定20次双击，不暂停GUI。临时Bridge在Commit入口硬拒绝；无模型
服务/真实请求，端口9仅是临时配置而非代码禁模型。没有修改或保存用户文档。

XRes取PID分别使用可见合成host和唯一wps嵌入窗口。起初把X11 focus窗口当document会不匹配，
树检查确认它是wpsoffice外壳，随后按嵌入wps窗口区分；不据此给任意窗口新增授权。
本轮辅助工具未复用完整Agent父链/坐标/startTime守卫，只证明两个进程身份的等值关系。

| 独立批次 | 次数 | document划词前/后PID匹配 | host/无关PID不匹配 | Capture READY | NO_CONTEXT |
| --- | ---: | --- | --- | ---: | ---: |
| interface_only | 20 | 各20 | 各20 | 17 | 3 |
| strict_focus_in | 20 | 各20 | 各20 | 19 | 1 |

20轮各一次原生Capture；Verify每轮四次，不是Capture重试。原生空IC事件如下（整数μs）：

| 批次/轮次 | FocusOut早于Capture | 下一FocusIn晚于Capture |
| --- | ---: | ---: |
| interface_only/6 | 121 | 1815 |
| interface_only/15 | 2715 | 15917 |
| interface_only/16 | 9091 | 5258 |
| strict_focus_in/14 | 4252 | 13047 |

这四次Capture为空时Begin绑定IC仍存活，下一FocusIn的UUID与Begin相同，没有夹入另一IC
FocusIn/Destroy。这补上前轮“无空Capture样本”的观察证据，不是某个等待算法成功提交。
两批均保留失败不合并历史分母，不以19/20对17/20推断方案提高成功率；探针本身增加了调用。
宽接口批正式编号前还发生一次取词超时拒绝（启动/探索阶段），另列未编号，不计入20轮。

同进程反例：每批都用同一D-Bus连接创建两个program=wps但UUID不同的合成IC，逐一FocusIn，
两个都PID_MATCH。说明PID/sender无法选择原IC，不能取代原UUID，也不能证明同一DOCX。
它是合成IC反例，不是两份真实WPS文档的验证。

## 下一步最小研发路线

1. 先设计“当前Capture附加原IC来源进程校验”，不直接上线早绑定恢复：使用事件所属UUID的
   sender证据，只接受与Agent冻结并复验的document进程一致，host仍负责活动/嵌入守卫。
2. 缓存归属事实与提交租约分离。销毁、sender消失、总线重连/插件重载清理，sender异常变更
   不静默迁移旧授权；迟到查询复核UUID/owner/caller/代际/candidate及进程startTime。
3. 再评审不可提交预绑定→同UUID最终选区确认；无原IC或无关联时拒绝，不能用占位选区建
   可提交租约。换IC、文档、敏感/终端、取消、新手势、锁屏/策略变化须不可逆失效。
4. 原IC与嵌入进程关联不等于内部文档ID；兼容提交可保持既有受限承诺，不能因此升级认证
   编辑。默认No、双来源/最终host active、Check/Commit重验、一次消费、unknown不重试保留。

生产接入需独立设计评审、测试与真实宿主闭环；本轮未批准生产API调整，不复制临时工具。
COMMIT_SENT不等于宿主ACK/原子替换/单步撤销；中文撤销仍延期。发现关联路线可行不意味着
应跳过来源校验直接等待任意wps IC，也不意味着因缺少语义文档ID就完全不能做兼容提交。

## 资产与清理

[manifest及资产](assets/wps-source-link-20261103/manifest.json)按两批归档source-rounds、
native-events、safe-events及same-process反例；只输出布尔/固定状态码，不输出PID、XID、
UUID、sender、正文或凭据。repro为带opt-in的实验工具，说明见其README。
原始日志不提交；零模型/提交同时依赖原始日志检查与临时Commit拒绝，不仅靠过滤记录。
两批私有进程均停止、合成DOCX与original逐字节相同，显示:1已退出。
用户GUI2901/Agent3088/Fcitx3194启动时间仍19:28:47/49/50，未重启；不需安装相同deb。

本轮收尾校验：设计70/70、既有build产物CTest 12/12（13.60秒），无生产重编/重打包。
6项内存证据突变（生产修复夸大、文档身份夸大、来源不匹配、恢复UUID变更、自由正文键、
抹去同进程反例）均明确拒绝；磁盘原始证据未修改。临时C++探针已编译加载。
审查后补Begin/Capture/Observe及空窗事件顺序、外来FocusIn/销毁闩锁一致性和跨日志
owner→原生Capture→reply单调时间绑定（容许1ms量化）。另3项内存反例（交换Begin/Observe、
插入异UUID FocusIn并隐瞒闩锁、reply平移一天）均明确拒绝；无须重跑桌面实验。
