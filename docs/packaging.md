# Debian 打包说明

## 0.1.19 CLI 安装清单修复

完整二进制构建原先在 `dh_missing` 失败：CMake 已把 `ai-selection-cli` 和
`docs/skill/SKILL.md` 安装到 `debian/tmp`，但 `debian/ai-selection.install` 漏列两项。
现将 CLI 和能力说明一起收入主包；普通 CMake 编译、标准 CTest 和设计校验仍需分别
验证。`dpkg-buildpackage -us -uc -j2 -b` 清理重建退出0，包内13/13 CTest、71/71
设计校验通过，`dpkg-deb -c` 确认 0.1.19 amd64 主包含CLI和压缩后的技能文件。
该包未安装，真实桌面仍需独立验收。

## 0.1.17 无锁屏服务依赖

版本/手册/changelog同步0.1.17，不再要求com.deepin.SessionManager或其他锁屏D-Bus接口。
新装仍默认启用鼠标划词；已有用户开关/模型配置保留。只需要可用X11桌面连接。
本期不提供锁屏自动暂停；需要时手动关闭或退出。来源和断连撤销守卫保留。
本轮不修改Fcitx桥接；安装后退出旧AI划词后台再重开，无需重启系统或Fcitx。
内部私有构建及包内凭据分发限制不变，不读取/打印私有Key。结果与待验收边界见
[0.1.17记录](research/session-lock-out-of-scope-20261104.md)。

## 0.1.16 图标与 Key 显隐

版本、手册与changelog同步为0.1.16；SVG及八档hicolor PNG统一浅蓝。用户已批准通过
显示/隐藏按钮显式查看已加载Key，默认隐藏、不自动回填；下文“不回显”约束已被
[27章](design/27-basic-internal-build.md)覆盖。凭据注入方式、私有包分发边界不变。
本轮没有修改Fcitx桥接，安装后退出旧AI后台并重开即可，无需为本次UI修改重启Fcitx。
验证记录以[本轮报告](research/api-key-visibility-icons-20261104.md)为准，构建不等同安装验收。

## 当前用户凭据后端（2026-11-04）

按最新用户要求恢复JSON文件，不再构建链接libsecret或要求Secret Service服务；删除
gnome-keyring测试依赖与运行时推荐。普通设置界面不说明存储实现；文件权限0700/0600，
原子写入、endpoint绑定、掩码不回显保持。旧JSON直接读取，旧密钥环不自动迁移或删除。
仅用户填写的Key写入配置，包内共享Key不自动导出。详见27章；下文旧密钥环要求已覆盖。
私有包增量源码打包另排除`debian/ai-selection`、`debian/ai-selection-dbgsym`、
`debian/tmp`和`debian/.debhelper`，避免暂存GUI进入源码归档。`-nc`不保证重新编译，
应显式构建/测试或使用正常清理全构建；最终同时核验载荷及源码凭据边界。

## 2026-11-04 内部私有基础版

用户批准[27章](design/27-basic-internal-build.md)：默认cloud、Sectoken Responses、
gpt-6.1-sol-pool。普通源码/默认构建不含Key；需要内部开箱即用包时设置源码树外私有文件：

```sh
SELECTION_BUNDLED_KEY_FILE=/absolute/private/default-cloud.key dpkg-buildpackage -us -uc -j8
```

文件应归构建用户所有、权限0600、只含Key；不要在shell参数/命令日志中写Key。CMake仅把
该文件作为生产GUI资源，测试/Agent不注入；不要将私有文件复制进源码树或git add。
生成的deb、调试包、GUI和构建目录包含可提取共享凭据，应只在内部授权范围分发，
不得把它们当无敏感数据的公开构建产物。用户保存的Key优先；更换服务要求新Key，
包内Key不发到其他endpoint，删除操作禁用内置回退。源码包不包含该文件。
构建通过不代表指定第三方模型可达；真实网络及逐宿主验收另记，失败必须如实保留。

## 2026-11-04 启动与无模态兼容修复

本轮仍使用0.1.15用户指定版本，见[26章](design/26-startup-and-ready-defaults.md)。GUI/Agent重启
逻辑、默认地址和兼容确认层改变；Bridge协议/二进制源码不变，安装后需退出旧AI后台再启动，
无需因本次改动重启Fcitx。真实Key不写包，不接受从包中分发共享付费凭据。
完整 `dpkg-buildpackage -us -uc -j8` 退出0，包内12/12与设计70/70通过；包散列/安装边界
见[验证记录](research/startup-ready-defaults-validation-20261104.md)。本轮尚未安装，不等同前次包。

## 0.1.15 共享连接已安装复核（2026-11-03）

用户安装并重启后，系统GUI/Agent/插件散列与最终包一致，用户Fcitx34444实际映射插件并持有Bridge，安装门禁已解除，不再重复打包/安装同一生产二进制。实际会话隔离WPS为9/10正文替换、1次NO_CONTEXT；默认No通过但中文撤销仍失败。主显示后台未观察到，不等于主显示常驻已验收，详见[本轮报告](research/fcitx-shared-installed-validation-20261103.md)。以下安装超时为历史。

## 0.1.15 共享Fcitx Bus接入（2026-11-03）

Bridge显式依赖dbus addon及运行包fcitx5-modules>=5.1.12，构建仍只需原Fcitx5Core开发依赖。通过公开`callWithSignature`使用已核对的DBusModule::bus，无第三方头副本或私有SDK。版本不变，正常安装并由用户重启Fcitx后才能加载新连接策略；代理不自动重启输入法或用户后台。生产factory加载、隔离宿主与实际安装分别记录在[本轮报告](research/fcitx-shared-bus-integration-validation-20261103.md)。

本轮原命令构建通过，后续增量包目录显式重建后CTest12/12。最终deb已生成且其实际插件另经Qt/私有重启验证；WPS8/10对应前一已验证deb，不谎称最终包逐字节相同。Polkit安装授权超时未完成，系统仍旧插件；包后证据补录以Git仓库为准。安装后须由用户重启Fcitx及AI划词才可验收，构建/解包运行不代替安装。

## 0.1.15 Capture诊断增量（2026-11-03）

版本号仍由用户管理，维持0.1.15。Capture签名及成功token不变，新插件拒绝返回固定原因码；新Agent兼容旧插件空回复，旧Agent安全拒绝新原因码，详见[14章](design/14-fcitx-compatible-writeback.md)。新增测试不安装到用户系统，无新运行依赖或配置键。要获得细分Bridge原因码，需要正常安装新deb后由用户重启Fcitx并重启AI划词；不由代理自动退出用户应用或重启输入法。安装前/未重启插件仅能得到LEGACY拒绝诊断。构建通过不代表新插件已加载或历史WPS问题已修复；包和实测来源见[本轮记录](research/fcitx-capture-diagnostics-validation-20261103.md)。

## 0.1.15 原型风格设置窗口（2026-10-31）

新增D24/ADR-034配置窗口布局与草稿保存语义，保持既有配置键和运行依赖。用 `dpkg-buildpackage -us -uc -j8` 构建 `../ai-selection_0.1.15_amd64.deb`；包内不安装测试程序、截图、用户配置或凭据。设置回归只允许临时配置目录和隔离显示，验证记录见[本轮记录](research/settings-window-validation-20261031.md)。不自动安装、退出用户后台或重启输入法，包构建不代表真实DDE主题或宿主认证。

## 0.1.14 原型浮动界面复刻（2026-10-31）

入口、浮动菜单和结果窗口按D23/ADR-033复刻为原生Qt/DTK控件；配置窗口延期。新增结果视觉回归和D23设计合同，未增加运行依赖、配置格式、模型协议或Fcitx插件协议。完整构建和安装验收以本轮验证记录为准。

## 0.1.13 结果面板体验改进（2026-10-30）

新增[面板内技能/参数交互](design/19-result-panel-experience.md)、引用展开、复制反馈和菜单关闭，仍使用已有Qt6/DTK6依赖，无新服务、配置格式或Fcitx插件协议。升级后退出旧AI划词后台并重新启动即可，不需要重启WPS或输入法。目标包`ai-selection_0.1.13_amd64.deb`，完整构建不使用`-nc`；构建、安装及证据分别见[验证记录](research/result-panel-experience-validation.md)。打包时不包含真实用户配置或凭据，不把0.1.12的Writer验证混作本轮UI验收。

已完成最终完整构建、包内10/10、设计55/55和正常认证安装；系统GUI/Agent与包一致，隔离安装版启动退出0。未退出用户旧后台；本轮不是新增WPS现场认证，Agent退出清理日志及临时脚本修正保留在验证记录。构建后只补记文档，二进制未再变更。

## 0.1.12 正常启动Writer接入（2026-10-30）

最新批准见[18章](design/18-wps-writer-primary-integration.md)：现有安装布局的WPS Writer在普通启动且兼容开启时PRIMARY优先，不再要求控件级隐私前置/活动宿主相等。用户主动AI复用原同意和模型策略，快照只读；原实验进程仍禁模型/写回。无新依赖、可执行文件、配置开关或自启动参数，包升级后需退出旧AI划词后台再启动，不要求重启WPS/Fcitx。

本轮明确包名`ai-selection_0.1.12_amd64.deb`，用完整`dpkg-buildpackage -b -us -uc -j8`重建，不使用`-nc`。构建、安装、散列、普通启动合成DOCX及本地假模型链路分别记录在[正式接入验证](research/wps-writer-normal-start-validation.md)，不要混用以下0.1.11历史实验数据。假模型不代表真实云端模型认证，PDF和Writer写回未扩大支持承诺。

已完成：包构建退出0，包内10/10（3.61秒）；正常Polkit安装0.1.12、GUI/Agent与包成员一致。普通启动初筛3+3及独立20+20均有效选区、自动Writer路由、同入口多次采样超过2秒且菜单可点击，真实菜单扩写和上下文追问使用假服务完成。包散列和成员散列见上述验证记录。源码运行逻辑在构建后未变，后补文档为本次验收证据，安装包README/changelog为构建时版本；接手以源码中的最新设计及状态为准。未重新把事后证据宣称为包构建时已知结果。

## UOS最小实验包的边界（2026-10-30）

[17章](design/17-uos-primary-experiment.md)/D20/ADR-030/T37仅批准默认关闭的 `--uos-compat-experiment`，不新增UOS运行/构建依赖或宿主桥；既有Fcitx随包能力不代表实验可用，整个实验进程禁止任何模型请求（含连接测试）、Fcitx租约及所有写回。不得将flag写入desktop、自启动项或持久用户配置；有旧实例时须退出后重启，不能把二次启动激活当开关生效。

仅PRIMARY兼容开启时采用无AT-SPI前置/允许活动窗口变化的实验读取；关闭兼容回严格取词，但进程级禁模型/写回仍在，退出并不带flag重启才完整回退。必须告知密码可能本地采集、其他键盘输入不保证失效及单次PRIMARY可能不是最终选区。

本轮完整`dpkg-buildpackage -b -us -uc -j8`退出0，非桌面10/10、设计46/46；正常Polkit安装退出0，系统GUI/agent与包逐字节一致。已在真实WPS独立合成DOCX完成带flag拖选/双击各20次同一入口采样超过2秒及菜单点击，全部通过。包及成员散列、默认对照、无选区基线重标定与完整Debug的三次10/11失败见[长程记录7节](research/uos-wps-docx-long-run.md)，不得混用E1/E1.1旧包证据；PDF不在本轮门槛，实验通过不是默认或正式宿主认证。

## 2026-10-30 E1来源诊断包

原E1包由用户安装并核对成功，DOCX实测未达到稳定取词门槛。本片完整重构建同版本诊断包，默认关闭日志且不改守卫；完整Debug复跑11/11、包内10/10、设计39/39通过。系统当前仍是原E1，不是新诊断包：正常认证请求未完成已取消，不宣称安装版新诊断通过。精确包/二进制散列与历史区分见[长程记录4.3](research/uos-wps-docx-long-run.md)。

恢复后诊断包已正常认证安装并核对散列，以上安装等待属于历史；安装版3+3有效灰高亮仍无稳定入口。E1.1只试验来源查询流水化，不新增运行依赖，测试wrap只链接x11-source-tests，不进入产品二进制；新包须完整构建再正常安装，不能以同版本号或旧诊断包的散列代替核对，见[长程记录4.5及5节](research/uos-wps-docx-long-run.md)。

E1.1已完整clean构建、正常安装并核对GUI/agent与包一致；包SHA256 `065d9586cf1d91a04ffe4365b7addd63458553bc1361961884176f752ef63e86`。包内10/10、Debug最终11/11、设计39/39通过，但强化空基线和保持鼠标不动的两批3+3均无稳定入口；这是性能实验检查点，**不是已修复WPS的发行包**。完整散列、既有回归偶发失败与架构重评条件见长程记录5–6节。

## 实验包避免复用旧构建

修改源码后用于宿主验证的包应执行`dpkg-buildpackage -b -us -uc -j8`完整构建。保留`debian/debhelper-build-stamp`时使用`-nc`可能只重新安装旧构建目录再打包；退出0和新时间戳均不能证明包含新代码。核对日志有实际编译与测试、包成员与安装文件散列一致，并确认变更程序区别于已知旧二进制。本轮曾遇到此陷阱，旧包不计E1证据，见[长程记录](research/uos-wps-docx-long-run.md)。

## 24. 0.1.11 WPS最小时间线验证

- 仅增加现有`--debug`的无正文时序日志和测试，不新增依赖、可执行文件、CLI、配置或插件。版本仍为0.1.11，需核对deb和安装文件内容，不能只看相同版本号。
- 构建采用`dpkg-buildpackage -b -us -uc -j8`；通过正常Polkit安装后，从`/usr/bin/ai-selection`使用无Key临时配置、Fcitx关闭实测已有WPS。结果及读取/展示门槛分别记录在[最小验证记录](research/wps-minimal-feasibility-validation.md)，未通过前不展开快照或完整重构；不以测试/安装成功替代兼容认证。
- 实际构建/安装均退出0，包内10/10、独立Debug11/11及设计38/38通过，安装GUI/agent与包内容相同；拖选20次仅1次被控制器接纳，双击20次尝试0次接纳，均无2秒入口。本包是诊断增强，不是WPS兼容修复；包散列及逐次证据见记录。

## 23. 0.1.11 PRIMARY派发顺序修正

- 用户明确要求实际系统安装后验证。已执行`dpkg-buildpackage -b -us -uc -j8`，系统开发依赖完整、包内CTest10/10通过；生成`../ai-selection_0.1.11_amd64.deb`。此命令为二进制构建，未将源码归档审计标为通过。
- 包含前一片X11嵌入来源及本片PRIMARY时间戳顺序修正；不新增模拟复制/OCR/全文接口，未关联WPS浮窗仍拒绝。安装需要管理员认证，不能把解包程序运行视为系统安装；dpkg状态、文件一致性及安装版宿主结果见[本轮记录](research/wps-primary-event-ordering.md)。
- 已用正常Polkit认证完成系统安装，退出0，版本由`0.1.0~dev1`升级为`0.1.11`；GUI/agent文件与deb成员散列一致。从`/usr/bin/ai-selection`复测WPS拖选/双击及已有Reader，均未通过稳定入口，详情及后续修复准入条件见记录第4–5节；不把安装成功表述为真实宿主验收通过。随包插件存在不等于已加载，本轮没有重启Fcitx。

## 22. 0.1.11 X11嵌入来源修复

- 不新增运行依赖；XRes/XCB沿用已有依赖。新增`x11-source-tests`仅在测试构建中生成，不安装到主包；快照附加capture_window，不改变用户配置和凭据存储。
- 版本仍0.1.11；本片构建与测试使用现有临时Fcitx SDK前缀，不把它标为`dpkg-buildpackage -us -uc -j8`原命令已通过。本片不自动安装包或重启用户应用；用户安装后需自行退出旧AI划词后台再启动。
- 来源绑定子集不等于WPS/Reader已恢复，现场限制及验证结果见[实现状态](design/06-implementation-status.md)。不因取词修复启用嵌入来源写回。

## 21. 0.1.11 连续兼容取词

- 依赖不变；首次风险同意只存用户配置`capture/primaryCompatibilityAcknowledged`，不安装配置或将旧版单选区同意迁移为长期许可；关闭兼容或在设置撤回会清除同意。
- 构建仍用`dpkg-buildpackage -us -uc -j8`，目标包`ai-selection_0.1.11_amd64.deb`。安装后退出旧后台重启；本轮仅取词交互变更，无须因此重启Fcitx。0.1.10插件尚未加载时仍按其说明操作。
- 暂存SDK构建、定向隔离与完整回归结果以06当前迭代为准，不把构建等同包安装或真实宿主认证。

## 20. 0.1.10 Fcitx5兼容写回

- 增加Build-Depends `libfcitx5core-dev (>=5.1.12)`及运行依赖`fcitx5`；其config/utils开发依赖由包管理器解析。命令仍为`dpkg-buildpackage -us -uc -j8`，缺少开发包应先安装依赖，不忽略依赖检查。
- 私有总线回归增加测试构建依赖`dbus-daemon <!nocheck>`，用于提供`dbus-run-session`；不能假定最小构建环境已有桌面会话总线工具。
- 主包新增`usr/lib/<multiarch>/fcitx5/libai-selection-fcitx.so`及`usr/share/fcitx5/addon/ai-selection-bridge.conf`，产品程序仍为GUI/agent；测试IC、探针及host测试均不安装。原生addon不依赖Qt5。
- 不安装用户配置/凭据，不自动重启输入法；安装后用户通过输入法菜单重启Fcitx5或重新登录，再退出旧AI划词后台重启。无插件/无匹配IC时仅复制，默认No确认及非原子提交提示不可省略。
- 本轮构建/测试/暂存清单证据见[实现状态](design/06-implementation-status.md)；不将SDK暂存构建视为原命令Debian全构建通过，不将合成输入框提交视为WPS/浏览器认证。既有源码归档/许可证风险保持。

## 19. 0.1.9 PRIMARY兼容取词

- 不新增产品依赖，不复制Crow源码；版本、应用和手册统一0.1.9。兼容开关保存在原用户配置，不安装用户设置或凭据。主包仍仅两个产品程序。
- 构建仍用`dpkg-buildpackage -us -uc -j8`，目标`../ai-selection_0.1.9_amd64.deb`；包内默认9组非桌面CTest，独立Debug另含私有桌面完整回归。不自动安装新包或停止旧后台。
- 当前验证与剩余WPS/PDF阻塞见`design/12-crow-primary-compatibility.md`。兼容路径无法验证控件隐私，必须保留逐选区默认No确认及严格模式；构建成功不等同全应用认证。既有native源码包VCS归档及许可证风险未纳入本修复，不对外分发源码包。
- 原命令退出0，包内CTest **9/9 PASS**、设计 **34/34 PASS**；Debug完整 **10/10 PASS**。主包核对为ai-selection/0.1.9/amd64，只有两个产品程序，解包后的产品二进制在私有显示中完成默认Firefox双击/拖选实际入口复测。最终记录通过`dpkg-buildpackage -F -us -uc -j8 -nc`刷新完整归档；显式`-F`避免`-nc`默认仅二进制，不自动安装。

## 18. 0.1.8 第8/9/10章补齐

- 无新增运行依赖。版本、程序、手册统一0.1.8；设置键在现有用户私有配置内，模型配置与功能设置分开保存。新增feature-preferences回归仅构建测试，不安装到主包。
- 原命令仍为`dpkg-buildpackage -us -uc -j8`，目标`../ai-selection_0.1.8_amd64.deb`；独立Debug包含隔离桌面，包内默认只跑非桌面用例。不安装或停止用户现有程序。
- 最终构建和包内清单结果见[章节审计](design/11-prd-chapters-8-10-audit.md)。认证替换/插入、真实宿主/模型验收和既有native源码归档/许可证风险仍保留，不能对外分发源码包。
- 完整原命令退出0，默认非桌面CTest **9/9 PASS**，设计 **33/33 PASS**；Debug完整测试 **10/10 PASS**。主包确认ai-selection/0.1.8/amd64，只含两个产品程序；没有安装本轮包或调用真实模型。默认Firefox复测仍失败，详见11章。

## 17. 0.1.7 Xorg 主动查询

- 不增加运行依赖；版本、应用与手册统一0.1.7。新增active-selection-tests只用于隔离测试，不安装到主包。范围基线不保存正文，不启用模拟复制或Wayland。
- 仍用`dpkg-buildpackage -us -uc -j8`，最终包与验证记录见`design/10-xorg-active-selection.md`；明确安装`../ai-selection_0.1.7_amd64.deb`，退出旧托盘实例再启动。
- 默认Firefox未暴露可关联AT-SPI应用的失败不能被包构建通过覆盖。WPS/PDF认证、模型质量和原native源码归档/许可证风险仍未解除；不对外分发源码包。
- 本轮原命令退出0，默认非桌面CTest **8/8 PASS**、设计 **32/32 PASS**；独立Debug完整CTest **9/9 PASS**。主包Package/Version/Architecture为ai-selection/0.1.7/amd64，`usr/bin`只含ai-selection与ai-selection-agent，无测试程序。没有安装到用户系统，默认Firefox负例仍然失败。

## 16. 0.1.6 XRecord 原生划词

- 新增构建依赖 `libx11-dev`、`libxtst-dev`、`libxfixes-dev`，运行库由 `${shlibs:Depends}` 自动计算；无Electron/Node，仍仅安装两个产品可执行文件。
- GUI与代理均支持 `--selection-backend=x11|dde`，默认XRecord，不可用回退DDE；变更后须退出旧后台。版本、手册、changelog统一0.1.6，明确选择 `../ai-selection_0.1.6_amd64.deb`，历史0.2.4不是更新代码。
- 构建命令仍为 `dpkg-buildpackage -us -uc -j8`；独立Debug的9组包含私有桌面，包内默认8组不操作真实桌面。包生成不能代替WPS/PDF/终端及模型验收，完整结果见 `design/09-xrecord-selection-verification.md`。
- 本轮原命令退出0，包内8/8 CTest与31/31设计校验通过；主包实查仅两个产品程序，无测试探针或凭据。未安装/停止用户旧进程、未调用模型。native源码包仍带既有 `.git/` 归档风险，禁止分发；不把构建成功当作发行许可。

## 15. 0.1.5 浏览器异步选区修复

- 代理增加固定1200ms捕获等待和安全终态，未新增运行依赖。Firefox用例补充实际产品入口和密码框拒绝，不安装测试探针/夹具；详细设计与验证见设计08。
- 现场当前已安装0.1.4，本轮生成目标为`../ai-selection_0.1.5_amd64.deb`；安装后仍需从托盘退出旧后台再启动，单实例激活不会热换代理。历史0.2.4的数字排序更高但代码更旧。
- `dpkg-buildpackage -us -uc -j8`退出0、包内CTest **8/8 PASS**及设计 **30/30 PASS**；Debug完整CTest **9/9 PASS**。主包只含两个产品程序及既有启动器/手册/说明，无探针/测试、凭据或VCS。未自动安装、读取用户真实选区、调用模型或停止用户进程。native源码包既有VCS归档问题仍未纳入此修复，源码归档禁分发；完整边界见实现状态0.1.5。

## 14. 0.1.4 无浮窗故障修复

- 原生DDE监听及区域ID校验、安全viewport命中与新增测试，无新产品运行依赖，仍只安装两个产品程序。完整产品入口测试的DDE服务是替身，另有只连接空私有X显示的真实DDE安全检查，均不需要真实API Key。
- 当前现场安装的历史0.2.4程序与旧包一致；仓库按0.1.x序列迭代。明确安装`../ai-selection_0.1.4_amd64.deb`后检查包/磁盘程序版本，并从托盘退出旧实例后重启；单实例激活或覆盖磁盘文件不能替换已运行映像。详见设计07故障记录。
- `dpkg-buildpackage -us -uc -j8`退出0，构建内CTest **8/8 PASS**、设计 **29/29 PASS**；Debug完整CTest **9/9 PASS**。包内版本0.1.4，只有GUI/代理两个产品程序，无测试/探针、VCS或凭据；新增验证脚本与故障记录进入native源码归档。下节所述既有native源码包携带`.git`问题仍未纳入本次取词修复，源码归档禁分发；主deb不受影响。未自动安装/降级、调用模型或停止用户实例。

## 13. 0.1.3 可用性修复

- 新增XFixes/XRes开发依赖（`libxcb-xfixes0-dev`、`libxcb-res0-dev`）及Qt LinguistTools（`qt6-l10n-tools`、`qt6-tools-dev`），运行库由shlibs计算，补充`qt6-translations-l10n`保证Qt内置控件中文翻译。英文QM嵌入程序，不依赖源码目录或运行时lrelease。
- 默认8组非桌面CTest；隔离桌面补充PRIMARY协议、双语、窗口恢复和DPI回归。可选`--real-hosts`仅操作私有显示中的Firefox/Deepin Terminal合成内容。
- 仍只安装GUI及代理，不安装探针/测试程序、模型、用户配置或凭据；历史验证编号保留，当前验证见实现状态0.1.3。
- 原命令`dpkg-buildpackage -us -uc -j8`通过，构建内CTest **8/8 PASS**及设计 **28/28 PASS**；Debug完整回归 **9/9 PASS**，可选Firefox/Deepin Terminal合成实际取词通过。0.1.3产物位于项目父目录；未自动安装到用户系统。
- 源码归档检查发现既有`debian/source/options`的显式tar-ignore未排除`.git`，因此本轮native源码包携带Git元数据；所有跟踪文件内容与工作区一致，build/obj/artifacts/用户配置未进入源码包。此既存打包问题不混入五项可用性修复，**源码包暂不可分发，后续须单独排除VCS并重验**；主deb不包含`.git`，不受此项影响。

## 12. 0.1.2 PRD 6.1 交互

- 版本统一为0.1.2；新增菜单/结果UI库、临时多轮会话与合成控制器用例。生产GUI和代理仍是仅有的安装程序，不安装测试目标或模型。
- 默认七组非桌面 CTest；显式开启桌面测试后另跑私有Xephyr/DBus，包括合成快照控制器接线。替换/插入仍未认证，本次打包成功也不能表述为6.1全功能或真实宿主验收通过。
- 本次 `dpkg-buildpackage -us -uc -j8` 退出0，构建内 CTest **7/7 PASS**；另在 Debug 配置运行完整 CTest **8/8 PASS**（含隔离桌面），设计合同 **26/26 PASS**，`git diff --check` 通过。产物为 `../ai-selection_0.1.2_amd64.deb`、dbgsym 和 native 源码包，主包只安装两个产品二进制及既有启动/文档/手册；源码包含新增模块/测试，不含构建目录、验证产物或用户凭据。
- 未安装生成包、访问真实 Key、请求真实模型或操作真实应用选区；现有 CMake 未使用变量告警保留，未运行 lintian 或安装/升级/卸载测试。以下0.2.3及更早测试数据为历史，不能替代本次结果。

## 11. 0.2.3 运行日志开关

- 默认关闭应用结构化日志，新增等级参数与debug简写，支持已运行后台实例和代理动态同步；日志写stderr，不自动创建日志文件、不修改自启动。手册同步命令、等级、隐私和原实例重定向限制。
- 版本0.2.3，Debug构建和非桌面CTest **5/5 PASS**、设计 **25/25 PASS**，隔离桌面参数/动态日志透传/设置/AT-SPI/锁屏回归通过。只使用合成材料，未安装或请求真实模型，原DTK/CMake告警保留。
- 原命令 `dpkg-buildpackage -us -uc -j8` 退出0，生成 `../ai-selection_0.2.3_amd64.deb`、dbgsym及native源码包；安装包只有两个产品程序和手册，无凭据/测试程序。源码包含诊断模块、文档和新用例；证据目录 `artifacts/runtime-logging/` 与构建目录未纳入源码包。

## 10. 0.2.2 Key输入与配置错误反馈

- 按用户要求明文显示新输入的Key；分开诊断地址与模型错误，保留HTTPS/凭据/查询参数/fragment/Responses协议边界，固定拒绝码可进入诊断但输入值不能记录。版本0.2.2。
- 进程58893的journal无配置或网络失败证据，旧提示仅表示保存前校验失败，不能归因为API Key。真实用户输入与Key未读取。
- Debug构建、CTest **4/4 PASS**、设计 **24/24 PASS**，隔离设置/AT-SPI/锁屏回归通过。`dpkg-buildpackage -us -uc -j8` 退出0，生成 `../ai-selection_0.2.2_amd64.deb`、dbgsym及native源码包，安装包无凭据文件或测试程序。
- 日志在 `artifacts/endpoint-feedback/`（Git忽略的可再生成产物），未安装/真实云端验收；已有DTK/CMake告警未隐藏。下方为历史记录，最后补录的文字不在已生成源码包中。

## 9. 0.2.1 凭据改为私有配置

- 用户明确要求取消密钥环，将Key写入配置。API Key改为用户目录JSON文件，0700/0600权限、原子写入、endpoint绑定；没有普通日志凭据，依赖移除libsecret和QtConcurrent。详细约束见 D08.2.1。
- CTest新增 `credentials-config`，只用临时目录合成Key；模型设置窗口增加滚动区域和操作反馈。版本升级0.2.1，避免静默覆盖此前0.2.0包。旧密钥环数据不自动迁移/删除，升级后需重新输入Key。
- 2026-10-22 Debug构建与 `dpkg-buildpackage -us -uc -j8` 完整打包成功；非桌面CTest **4/4 PASS**，设计 **24/24 PASS**，desktop校验通过，隔离桌面脚本中的AT-SPI/DTK/设置保存与测试反馈/锁屏回归均通过。
- 生成主包 `../ai-selection_0.2.1_amd64.deb`、dbgsym及native源码包；依赖检查无libsecret/QtConcurrent，安装包无测试程序或凭据配置，源码包无真实 `credentials.json`。构建日志、隔离测试及包清单位于Git忽略的 `artifacts/credentials-config/`。
- 尚未安装、登录升级验证或调用真实模型，不将合成连接错误反馈等同云端可用；保留已有DTK高DPI与CMake未使用变量告警。下方章节为此前版本记录，最后补录的验证文字不在已生成源码包内。

## 8. 0.2.0 自启动文件校验修复

- 故障：`debian/rules` 校验自启动项时，`desktop-file-validate` 拒绝 `OnlyShowIn=Deepin;DDE;` 的未注册名称 `Deepin`，导致 `dpkg-buildpackage -us -uc -j8` 退出2。
- 修复：移除包内 `debian/autostart/ai-selection.desktop` 及设置写出的同名用户自启动项中的 `OnlyShowIn`，不关闭 desktop 校验、不跳过测试。实际会话标识为 `Deepin`，不能为了校验直接改成其他桌面名导致自启动被过滤。
- 自启动仍执行 `ai-selection --background`，用户级 `Hidden=true` 可禁用同名系统项；应用原有 X11 检查、DDE 会话安全守卫保持不变。
- 2026-10-22 在项目根按原命令 `dpkg-buildpackage -us -uc -j8` 完整复验成功（退出0）：主包、dbgsym、native 源码包均生成；非桌面 CTest **3/3 PASS**，设计检查 **23/23 PASS**，两个 desktop 文件校验通过。日志为 `artifacts/autostart-validator-fix/build.log`，属于 Git 忽略的可再生成产物。
- 另在临时 `XDG_CONFIG_HOME` 中直接编译调用 `startup.cpp`：默认启用、写入禁用与再次启用均符合预期，生成文件均通过 `desktop-file-validate`，未修改真实用户自启动设置。解包检查确认主包包含两个产品二进制及 `/etc/xdg/autostart/ai-selection.desktop`，包内文件复检通过。
- 生成安装包位于项目父目录 `ai-selection_0.2.0_amd64.deb`。没有安装到用户系统、启动真实 GUI 或调用真实模型，也未验证登录/升级/卸载；保留既有 CMake 三个未使用变量告警，不把打包成功等同正式发行。本节仅跟踪此项修复，其余章节为此前版本的历史记录；最后补录的验证文字不在已生成源码包中。

## 1. 定位与约定

- 源码根 `debian/` 是唯一打包入口；设计 D11 已同步，不再使用 `packaging/debian/`。
- 原生包 `3.0 (native)`，源码与 Debian 打包共同维护，debhelper compat 13，CMake/Ninja，`Rules-Requires-Root: no`。标准基线为 Debian Policy 4.7.4；实际环境是当前 DDE/SCALEOS，而非已认证的 Debian 13.5 发行镜像。
- 当前包版本 `0.1.6`，对应 CMake 的 `0.1.6`；native 版本不能含 `-1` 等 Debian 修订号。分发目标 `UNRELEASED`，不声明已发布。
- `Maintainer` 和 changelog 签名身份来自当前 Git 配置 `weizhixiang <weizhixiang@hygon.com>`，不是另行确认的公司维护团队。正式发布前需确认并调整。
- 仓库没有明确项目许可证与版权归属；copyright 的 UNKNOWN 是显式待办，不是授权声明。源码、原始需求/原型及第三方依赖的授权均须确认，不因内部使用而跳过审核。

## 2. 文件清单

| 文件 | 用途 |
| --- | --- |
| `debian/control` | 源码/二进制包字段、构建依赖、运行依赖及真实能力描述 |
| `debian/changelog` | Debian 版本、分发目标、维护者及变更 |
| `debian/rules` | 可执行 make 入口、hardening、CMake/Ninja、测试和暂存安装 |
| `debian/source/format`、`debian/source/options` | native 格式、压缩选项及本地构建目录的 tar 归档排除 |
| `debian/copyright` | DEP-5 结构及尚未明确的版权/许可阻塞 |
| `debian/ai-selection.install` | 两个程序和 desktop 文件的显式安装清单 |
| `debian/ai-selection.docs`、`debian/README.Debian`、`debian/README.source` | 包使用说明及源码维护说明 |
| `debian/ai-selection.manpages`、两个 `.1` 文件 | GUI 与私有代理的命令手册 |
| `debian/ai-selection.desktop` | 打开现有设置的启动器；使用项目自带 `ai-selection` 图标及 `StartupWMClass` |
| `debian/tests/control` | 已安装布局及代理帮助的 superficial autopkgtest |

未伪造 Homepage、Vcs 或上游发布源，故没有 watch；不存在需维护的系统服务、配置迁移脚本或提权安装操作，故不创建空的 maintainer scripts、conffiles、dirs、init 或 service 文件。compat 通过 control 的 Build-Depends 声明，不另建 `debian/compat`。不添加 lintian override 掩盖问题。

## 3. 构建依赖与命令

在目标 DDE 软件源上安装 `debian/control` 声明的构建依赖。编译器和标准构建工具由 build-essential 提供；Qt 至少 6.8、CMake 至少 3.25，DTK6 开发包并非标准 Debian 软件源必然具备。

在项目根执行：

```sh
dpkg-checkbuilddeps
dpkg-buildpackage -us -uc -j8
```

该命令同时构建源码包与二进制包；仅需二进制包时增加 `-b`。构建产物出现在项目上一级；debhelper 工作目录为 `obj-<host-gnu-type>/`，不覆盖原有 `build/` 与 `build-release/`。默认执行八组不依赖真实桌面的 CTest、设计校验和 desktop 文件校验；清除传入的显示与会话总线环境，不调用真实模型或读取用户选区。`-j8` 指定八路并行，资源不足时可改用 `-j2`。

显式跳过测试：

```sh
DEB_BUILD_OPTIONS="nocheck parallel=2" dpkg-buildpackage -us -uc -b
```

此模式同时关闭测试目标编译和执行，不应记录为测试通过。`DEB_BUILD_PROFILES=nocheck` 同样关闭测试，并允许省去仅供校验的依赖。默认构建会编译测试夹具，但只安装产品目标；取词代理不会链接测试遍历器或 AI Provider。

## 4. 源码包

当前选择 `3.0 (native)`，源码与打包作为同一版本交付，不需要 orig archive。在项目根仅构建源码包：

```sh
dpkg-buildpackage -us -uc -S
```

生成 `../ai-selection_0.1.0.tar.xz` 及 `.dsc` 等元数据；归档包含 `debian/`、源码、项目内设计与原始输入。`debian/source/options` 使用可重复的 `tar-ignore` 排除 `build*`、`obj-*`、`artifacts` 和 `__pycache__`；`extend-diff-ignore` 不能用于排除 native tar 的内容。Git 元数据由 dpkg 默认排除。

此前的 `0.1.0-1` 带修订号，与 native 格式冲突，会在 `dpkg-source -b .` 阶段报 `native package version may not have a revision`，尚未进入编译。修复是使用无修订号的 `0.1.0`，而不是跳过源码构建掩盖问题。后续源码或打包变更应一并升级 native 版本，不静默替换已交付的同版本归档；敏感原始输入的分发权限仍须在发布前确认。

## 5. 安装与验证边界

- GUI `/usr/bin/ai-selection`，私有代理 `/usr/bin/ai-selection-agent`。当前代码按 GUI 所在目录定位代理，不能只改安装清单迁入 `/usr/libexec`。
- desktop 项只打开设置，自动取词仍默认关闭；不增加自启动、不注册 root/用户服务、不修改全局无障碍或锁屏状态。Wayland 暂不支持。
- 运行依赖用 `${shlibs:Depends}` 自动计算，另补充 AT-SPI、用户 DBus 和 Qt 平台插件；DDE 服务的真实可用性仍由应用守卫判断，不把通用 Debian 当作已经具备兼容 DDE 会话。
- 包内没有模型/推理引擎、云凭据、真实历史数据、原始需求文件或测试可执行文件。自动 dbgsym 由 debhelper 管理，不与主包混装。
- 不在用户系统上自动安装包或启动 GUI。验证可以先用 `dpkg-deb --info`、`dpkg-deb --contents` 和解包检查，再在隔离目标镜像运行 autopkgtest；superficial 检查不代表真实应用兼容。
- 发布前需补充 lintian、干净目标环境构建、安装/升级/卸载验证和真实五类应用验收；打包成功不消除 I03/I04 的未完成功能。

## 6. 历史 quilt 基线验证

以下为切换 native 之前的 quilt 基线记录，不代表当前格式已验证。全部构建均在 `artifacts/debian-validation/` 下的隔离源码副本执行，没有覆盖现有开发构建或安装到用户系统。

初始版本入库整理时已清除该目录及开发构建目录。下表保留的是此前实际执行的结果；包名与日志名仅标识当时的生成产物，不是仓库中可直接访问的证据文件。后续按本文命令重新生成并保存对应迭代的结果。

| 验证 | 结果与证据 |
| --- | --- |
| 构建依赖、changelog、quilt 格式 | `dpkg-checkbuilddeps`、`dpkg-parsechangelog`、`dpkg-source --print-format` 均通过 |
| desktop、man、autopkgtest 元数据 | desktop-file-validate、groff 渲染及 Dpkg::Control::Tests 解析通过 |
| 默认二进制包构建 | `DEB_BUILD_OPTIONS=parallel=2 dpkg-buildpackage -us -uc -b` 通过，主包与 dbgsym 均生成；见 `binary-build.log` |
| 构建内回归 | 三组 CTest **3/3 PASS**，总耗时 0.93s；设计约束 **23/23 PASS**；未开启桌面测试 |
| 包内容与安全标志 | 解包确认仅两个产品可执行文件；desktop/两份手册存在；两程序均含 PIE、GNU_RELRO、BIND_NOW；没有服务、自启动、原始输入或测试程序 |
| 源码包 | `dpkg-buildpackage -us -uc -S` 通过，orig、debian tar、dsc、buildinfo、changes 生成；见 `source-build.log` |
| 源码往返 | 由 dsc 解包成功，设计校验再次 **23/23 PASS**，不依赖原工作目录；见 `source-extract.log` |
| nocheck 重建 | 在解包源码上以 `DEB_BUILD_OPTIONS="nocheck parallel=2"` 构建成功；`BUILD_TESTING=OFF`，未生成测试程序；见 `nocheck/nocheck-build.log` |
| 尚未执行 | 当前未安装 lintian，未运行完整 autopkgtest、干净目标镜像安装/升级/卸载或真实桌面/模型验收，不记录为 PASS |

当时生成的验证主包为 `artifacts/debian-validation/ai-selection_0.1.0-1~internal1_amd64.deb`，现已随可再生成产物清理，不是发行产物，不覆盖许可证阻塞。构建保留 debhelper 注入的三个未使用 CMake 变量告警（package registry 与 FetchContent）；没有用屏蔽告警来冒充完全无告警。

## 7. native 格式修复验证

保留工作区已选择的 `3.0 (native)`，将不兼容的 `0.1.0-1` 修正为 `0.1.0`，并将源码排除规则从 `extend-diff-ignore` 改为 `tar-ignore`。本轮只修复打包约定，不修改产品功能、并行策略或用户暂存区。

验证均在 `artifacts/package-build-fix/` 下的隔离源码副本执行，未安装包或启动真实 GUI。以下结果对应修复后的打包配置；最后补录的验证文字不在本轮已生成的包中。

| 验证 | 结果与证据 |
| --- | --- |
| 原错误复现 | `reproduce.log` 记录版本修订号与 native 格式冲突，编译前退出255 |
| 用户原命令 | 在 `verify/` 执行 `dpkg-buildpackage -us -uc -j8`，退出0，源码包、主包、dbgsym、buildinfo 和 changes 均生成；见 `verify-build.log` |
| 构建内回归 | 非桌面 CTest **3/3 PASS**（1.20s），设计 **23/23 PASS**，desktop 文件校验通过；未跳过测试、未降低八路编译并行度 |
| native 源码归档 | 预置四类生成目录标记后检查 `source-contents.txt`，均未进入 tar；全部 Git 跟踪文件仍包含在源码包中 |
| 源码往返 | `.dsc` 解包成功；设计 **23/23 PASS**，原始 DOCX/HTML 的 SHA-256 与输入基线一致；见 `source-extract.log`、`roundtrip-design.log` |
| 二进制布局 | `package-contents.txt`、`package-executables.txt` 确认只有两个产品可执行文件，启动器与两份手册存在；两程序保留 PIE/RELRO/BIND_NOW |

主包为 `artifacts/package-build-fix/ai-selection_0.1.0_amd64.deb`。该目录已被 Git 忽略，属于可再生成验证产物。仍有此前的三个 CMake 未使用变量告警；未运行 lintian、完整 autopkgtest、安装/升级/卸载及真实桌面验收，不将它们记录为通过。
