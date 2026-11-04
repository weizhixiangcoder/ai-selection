# 默认开启与云端初始化复验（2026-11-04）

本次范围：正常启动鼠标划词默认开启、指定云端初始化，以及翻译下拉框交互。
默认云端沿用27章指定的sectoken Responses与gpt-6.1-sol-pool；真实Key仅保留在已批准
的源码树外私有文件，构建时注入生产GUI。本文不包含Key，不读取用户文档/剪贴板。

## 默认配置

原代码缺省值已为true/cloud，但旧capture/enabled=false仍会在重启后保留。
增加一次性capture/defaultEnabledInitialized迁移：新装和旧关闭配置首次正常启动开启；
随后用户手动关闭继续保留。只填缺失的模型配置，不覆盖既有本地模式或自定义云端配置。
诊断/实验不落盘初始化。初始化位于main取得单实例锁/监听及prctl之后、Controller构造
之前，不在任意Controller构造时迁移。最终未修改控制器夹具或其采集偏好。

红测试：空实现时新装及旧false迁移断言均失败（7通过/2失败）；初版单元9/9通过，
增加诊断/实验空配置与已配置全键快照后最终10/10通过。重读默认四项及迁移标记并检查
QSettings状态。日志：/tmp/ai-selection-defaults-{red,green}.log及clouddefaults-v4.log。
隔离生产入口跨进程验证：诊断/实验无新增配置、新装默认cloud及开启、随后关闭跨进程
保留、旧false无初始化标记迁移开启均通过；临时驱动startup-entry-check.py及同名日志
在/tmp/ai-selection-*，仅独立Xephyr/总线/XDG环境，不改变主会话配置或访问真实选区。

最终普通CTest 13/13、设计70/70通过；设置29/29、控制器定向10/10通过。
全控制器首批100通过/3失败/4跳过：optionalCloudConfirmation两例在异步凭据pending时
提前退出（原夹具直接写cloudKey未完成凭据门禁），旧布局断言要求skill宽度+60也失败。
后一全量重跑60s超时，不能声称完整桌面回归通过；最终未修改这些历史路径或断言。
设置首两批28/1的失败源于固定30ms等待凭据不充分，改等apiKeyStatus结束读取后29/29。
结果窗口原生鼠标矩阵/范围与缩放证据单列于translation-dropdown-20261104.md。

## 私有包与安装

使用SELECTION_BUNDLED_KEY_FILE树外文件和dpkg-buildpackage -us -uc -j8成功构建，
构建内CTest 13/13及设计70/70通过。正常pkexec授权dpkg安装退出0；全部21个安装文件
与本轮包payload匹配。安装版生产入口在私有显示/配置重新完成上述跨进程默认验证。
布尔检查确认GUI包含批准的私有凭据，Agent/测试/源码归档不包含；未输出Key或其散列。
本轮首次安装包SHA256：170307daee3b7ec5eb381bff4388283d0eb50e1b4ca0958a9ce59d8ddfa011b9。
后续仅changelog/文档归档重建会改变包散列，需与最终包分别记录，不混作同一包。
最终将两条独立修复changelog合入包，增量私有二进制重建及正常授权重装均退出0；
最终包SHA256：68c792ef93498003aa3e1158ce686b2fb7e15994c4d3d9d750f9c44f591f2f3a。
最终安装payload再核对21/21匹配；新增源码与UI载荷没有再变化，默认生产入口的隔离
验证仍对应同一二进制。日志/tmp/ai-selection-final-{package,install}.log。
安装不等同替换已运行进程：主会话旧GUI/Agent未强制终止，用户需从托盘退出后重新启动
或重新登录，才能使用新代码。以上只启动隔离安装版，不操作真实应用或主会话服务。

## 真实云端独立复验

重启后重新编译临时探针，链接本项目实际OpenAIProvider及默认地址/模型，运行时从树外
私有文件取Key，仅发送明确的合成翻译短句；不记Key/模型正文。2026-11-04当前代理环境下
实测validated→request_started→failed，1698ms、http_status=0、network_error=2、
CLOUD_UNAVAILABLE。无凭据curl同地址也只有代理CONNECT 200后TLS unexpected EOF。
CONNECT 200不是目标HTTP 200；当前未验证Key/额度或模型是否被服务接受，不能宣称真实
云端开箱可用，不关闭TLS校验、不换接口、不盲目重试。临时元数据：
/tmp/ai-selection-cloud-readiness/result.log；临时文件在重启后可丢失，以本记录为事实摘要。

## 18:27–18:37 主桌面安装版重启实测

用户明确要求代为重启并验证。本次不是隔离GUI：仅对原主GUI PID6236发送SIGTERM，
确认停止后以/usr/bin/ai-selection --background --log-level debug启动新PID24438，
自动子Agent PID24446，握手和enabled=true的PolicyAck均收到。旧Agent6252已退出；
主Fcitx5 PID3132未重启。主配置capture/enabled及defaultEnabledInitialized均为true，
cloud/指定model保留；安装GUI SHA256为
2b545714a1a65948f12480359b99f0553eb2709b0bc8fe9081080f7568b09a2a。

在主DISPLAY=:0中新建独立Qt文本测试窗口，仅放固定合成英文句子，不读原有文档、
选区或剪贴板。两轮真实鼠标拖选均达到selection.ready，实际可见AI圆形入口；点击
入口→翻译按钮打开安装版结果面板。实际鼠标展开源/目标语言，验证新增X11 popup可见，
点击源auto和目标英语均关闭popup并保留选项；没有用独立UI测试替代主程序交互。
源auto没有重复请求，目标改英语产生新请求。此处仅验Qt宿主，不声称重验五类应用。

三次真实合成云端请求全部失败（不是三次翻译通过）：请求1/2/3分别1592/1222/1212ms，
均CLOUD_UNAVAILABLE、HTTP0、network_error=2。无凭据curl重新探测也在代理CONNECT
200后TLS unexpected EOF（exit35），没有目标服务HTTP响应。配置/Key非空校验已通过并
发起请求，不能据此判断Key或模型已获服务接受。启动还记录KEYRING_MIGRATION_REQUIRED，
旧凭据未擅自迁移/删除；内置回退仍使合成模型请求可启动，不把该状态隐去。

早期自动化两次失败如实保留：首次用预期accessibleName定位下拉，实际Qt暴露名称为
当前选项而未找到；第二次遍历误计隐藏popup条目，且真实Agent把全局Esc作为整体关闭，
导致旧target引用不可用。最终改为当前选项定位、验证真实X11 popup出现/消失、鼠标选项
选择，native-dropdowns.py退出0。完整Agent环境的Esc关闭与独立ResultPanel测试应分开，
本轮未修改产品Esc行为，不以此宣称完整Agent弹出层Esc回归通过。

测试结果窗口已关闭、独立测试宿主已终止；主GUI/Agent保持运行。通过单实例日志命令
关闭主GUI和Agent临时debug，两端均收到logging.disabled，不继续积累桌面事件日志。
本轮没有生产代码变更或重新打包，仅追加证据与changelog。原始证据位于
/tmp/ai-selection-restart-20261104/{main-session.log,native-dropdowns.log,summary.json,tls-check.log}，
包含失败的verification.log/dropdown-verification.log；材料可随重启丢失，本节保存结论。
