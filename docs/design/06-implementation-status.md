# 06 实现状态与 AI 接手指南

状态：0.1 开发基线，首批代码已落盘；不是完整首版。产品需求与首版发布门禁不因迭代开发而降低。

## I01. 工作区与阅读顺序

- 产品源码位于项目根，本目录 `docs/design/` 为唯一持续维护的设计与验收基线；本文的代码路径均相对项目根。
- 接手先读项目根 AGENTS.md、README、`docs/README.md`、本目录 README 和本文，再读详细设计 D01–D11。
- 不把源码外 `/home/wzx/ai-selection-validation/` 的旧 Python 夹具当作正式产品实现；该目录仅是原开发环境的历史证据，不是项目依赖。
- 每次修改同步本文件的真实实现范围、偏差、验证命令与剩余阻塞；产品行为变化还需修改对应 D/A/V 章节及结构化合同。

## I02. 当前实现映射

| 代码位置 | 对应设计 | 当前状态 |
| --- | --- | --- |
| CMakeLists.txt | D11 | Qt6/DTK6 双进程，CTest；Debug和Release编译通过，安装暂存目录仅两个产品二进制 |
| src/domain/contracts.* | D01/D04/D05 | 文本限制、敏感标记、本机 endpoint 校验、请求迁移与11项回退守卫；路由守卫已测试，完整 Router 尚未接入 |
| src/ipc/channel.* | D01 | socketpair、长度前缀 JSON、帧上限、异步消息、代理代次；实进程握手通过 |
| src/selection-agent/accessibility.* | D02 | C++ 独立 GMainContext 工作线程、选区事件与有限 Text 读取；只读，无 PRIMARY 后备/可写目标 |
| src/selection-agent/agent.* | D02/D10 | DDE 鼠标候选、来源 PID/进程起始时间/窗口校验、策略 ACK；锁屏未知/锁定阻断、自身窗口点击过滤、外部点击/滚动/活动窗口变化失效；真实 DDE 交互验证待完成 |
| src/app/controller.* | D03/D09 | DTK 设置窗、非激活入口/开发菜单、纯文本结果、按可执行路径隐藏与恢复；不是原型最终布局 |
| src/ai/ollamaprovider.* | D06 | 本机 Ollama NDJSON、取消、输出/事件限长；模拟 HTTP 测试通过，未验证真实模型质量 |
| tests/unit、tests/integration | V03/V07 | 领域守卫、分块解析、真实IPC、模拟本机HTTP、私有显示的AT-SPI/DTK/锁屏回归通过；不代表五类真实应用已兼容 |

## I03. 明确的实现边界

1. 开发构建默认关闭自动取词，每次启动由用户手动开启；不持久化启用状态，不安装自启动。这是开发安全措施，不改量产配置建议。非 X11 的非诊断启动当前直接返回65，尚未实现“打开设置并说明不支持”的最终交互。
2. 当前不支持云端、不保存划词历史、不开放替换/插入；界面须明确说明。它们仍为同一首版待实现功能，不能据此宣布产品完成。
3. 全部技能暂声明纯文本输出，raw_text 与 plain_text 相同；受限 Markdown ContentProjector 尚未实现，不能默默解析/剥除标点。
4. 问 AI 目前是显式发送单轮问题，不是完整多轮上下文管理；不能伪称追问会带上历史。
5. 当前捕获仅信任本次按下后、距读取不超过1500ms的 AT-SPI 选区事件；没有 PRIMARY 证据时宁可不支持。偏移未认证，不形成 TargetLease；敏感标记仅启发式识别，不能当作完整 DLP。
6. 几何定位使用显示时鼠标所在屏幕的 Qt 坐标，尚未严格锁定释放点，未认证混合 DPI；选区可见末端、多屏映射与拖拽后续实现。
7. 代理失败时停止取词、取消生成并提示重启；指数退避自动恢复尚未实现。
8. 当前本机 Provider 的网络超时简化为15s传输/闲置与60s总截止；独立2s连接预算、容量能力发现、探测界面和统一错误路由尚未完成。
9. 当前单实例锁防重复启动；再次启动的 DBus 激活/参数转发尚未实现。
10. 锁屏守卫使用当前环境已确认的 `com.deepin.SessionManager.Locked` 与 `LockedChanged`。状态未知/读取超时/服务 owner 变化均关闭；解锁不自动重启划词。没有新旧锁屏服务适配，其他环境保守禁用。
11. 当前来源切换/关闭会直接关闭整个结果会话；D02/D05 允许保留不可变引用的阅读模式尚未实现。这是更保守的开发行为，不应被当成最终交互。
12. 当前候选用 `candidate_id` 关联本次取词；关闭时取消未完成候选，避免晚到结果重新弹窗。`SelectionSnapshot` 是 D01 字段的开发子集，不生成 TargetLease。实际 IPC 子集与消息字段见 I06。

## I04. 下一步与发布阻塞

- 隔离 C++ AT-SPI 读取/密码拒绝/只读及候选链路已通过；下一步补真实 DDE 事件/焦点认证，再做五类应用逐项认证，尤其办公软件。当前尚未建立 AT-SPI 顶层对象与 X11 来源窗口的完整映射，多窗口同PID/浏览器多进程必须重点覆盖。
- 验证编辑器和办公宿主的条件事务桥；无可认证接口是发布阻塞，不用模拟粘贴或两步删除插入绕过。
- 补齐 ModelRouter、受控云凭据、端云回退、真实本地/云端评测。
- 实现完整原型菜单/拖拽/多轮问答、ContentProjector、加密历史、配置迁移及部署打包。
- 每个后续提交前构建并执行 CTest、设计一致性校验；不在真实用户桌面批量输入、读剪贴板或改文档。

## I05. 验证命令

以下命令统一在项目根目录执行。

下述结果来自初始开发验证。入库整理已清除 `build/`、`build-release/` 与 `artifacts/`；日志路径仅标识历史生成位置，复验需按命令重新构建，不代表这些文件随源码保存。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j2
ctest --test-dir build --output-on-failure
cmake -S . -B build -DSELECTION_ENABLE_DESKTOP_TESTS=ON
cmake --build build -j2
ctest --test-dir build --output-on-failure
python3 docs/design/validate_design.py
```

本轮最终结果：

| 验证 | 结果与证据 |
| --- | --- |
| Debug构建 | PASS；开启 `-Wall -Wextra -Wpedantic`，最终构建无编译告警 |
| CTest | **4/4 PASS**，最终一轮11.52s；`build/Testing/Temporary/LastTest.log`，生成日志不是发布兼容承诺 |
| 隔离AT-SPI | 合成可编辑与只读文本精确保留空白/中文/emoji；密码返回POLICY_BLOCKED且无正文 |
| 隔离桌面链路 | 真实AT-SPI事件→私有代理SelectionReady；候选关联、取消后释放不重开、来源切换/销毁失效；锁定拒绝启用、解锁不自启、再次锁定关闭、锁屏服务owner消失阻断 |
| DTK冒烟 | 私有显示上打开设置、启动诊断代理、定时退出；不启全局取词、不调用模型 |
| Release/无测试构建 | `-DBUILD_TESTING=OFF` PASS；暂存安装目录仅 `bin/ai-selection` 与 `bin/ai-selection-agent` |
| 代理符号检查 | `nm -C` 未发现OllamaProvider、Accessibility::probe、Backend::find；不把测试遍历器或模型Provider编入产品取词代理 |
| 设计一致性 | **23/23 PASS**；不是T01–T26产品验收 |

未调用真实本地/云端模型，没有改动真实应用文档、现有剪贴板、全局无障碍设置或系统锁屏状态。测试依赖 DDE 鼠标/会话服务替身，不把夹具结果记作真实 DDE 或五类应用通过；尚未执行的T01–T26仍保持待验收。

## I06. 开发协议与安全补充

- 主程序只链接 `selection-ai`，取词代理不链接 Provider；QtNetwork 仍用于 QLocalSocket。生产 `selection-accessibility` 不编入遍历测试探针，测试探针由独立编译目标及 `SELECTION_TEST_PROBE` 宏提供，均不安装。
- 信封实际必需字段：`version/type/message_id/agent_generation/payload`。会话代次放在 payload；尚未引入完整业务请求和租约字段，不能假定 D01 全契约已落地。
- Hello 回应代理 UUID；PolicyUpdate 携带 `enabled/hidden_executables/session_generation`，PolicyAck 返回实际 enabled，锁屏不允许时绝不 ACK 为已启用。
- Candidate 和 SelectionReady 均携带 `candidate_id/session_generation`；主进程仅接受当前代理、会话、候选全部匹配的结果。`CancelRead` 按这三项取消，不取消其他新候选。
- 失效消息 `OutsideClick/TargetInvalidated/SessionLocked`；`LockState` 携带 known/locked。开发版外部失效清会话；锁屏还清启用开关。
- XCB 保留单连接，监听 active-window 与来源销毁；补充100ms事件队列排空，避免同步 property reply 已将事件读入用户态但不再触发 fd 通知。当前属性读取仍为代理内同步调用，不承诺全部 IPC 已有独立截止。
- UI 延迟销毁浮层；长文本确认后的嵌套事件循环重新检查面板身份。Provider 仅接受200状态正文，重定向不跟随，取消旧 reply 后不会覆盖新任务。
- 代理入口验证 AF_UNIX/SOCK_STREAM、同UID与父PID的SO_PEERCRED，接收后重新设置CLOEXEC；IPC拒绝非法UTF-8、缺失信封字段和超限帧。私有socketpair仍不是同用户恶意进程隔离沙箱。

## I07. 本机环境事实与验证隔离

- 当前 `/etc/os-release` 为 SCALEOS Desktop v1.0，`/etc/debian_version` 实读为 **13.6**，不是最初约定的13.5镜像。当前构建结果不能替代 Debian13.5 发布镜像验证；产品目标仍为用户确认的平台范围。
- 已用工具链：GCC14.2、CMake3.31.6、Qt6.8.2、DTK6.7.42、AT-SPI2.56.2、XCB1.17.0。
- 桌面测试通过 Xephyr `-displayfd` 动态分配独立显示；不向父显示注入输入。配置、缓存、数据、runtime 均为临时目录，session bus 仅启用 AT-SPI 服务，DDE 鼠标/锁屏用合成服务。
- 早期完整桌面总线测试曾自动激活门户/FUSE，导致临时目录清理失败；现改用 `tests/integration/session-bus.conf` 限定可激活服务。没有修改用户系统总线、锁屏状态、真实文档或剪贴板。
- 系统 Qt/DTK 插件在冒烟中输出高 DPI 初始化顺序告警；目前未验证混合 DPI，不把该告警隐藏或当成已修复。测试中的前台窗口属性仅设置在嵌套显示。

## I08. 文档归档与交接约定

- 全套设计文档、需求矩阵、结构化合同与校验脚本已归入项目内 `docs/design/`，源码外旧设计目录已移除，不保留双份维护源。
- 原始 DOCX 和 HTML 的字节不变快照归入 `docs/reference/`；设计校验只依赖项目内文件，不依赖原开发工作区。
- 根 README、AGENTS.md 和 `docs/README.md` 提供统一阅读入口及同步更新规则；修改设计时在同一代码变更中更新本文件。
- 此次仅调整文档布局与校验路径，不改变产品行为；I05 的构建与桌面验证结果仍是先前开发基线记录，不声称本次重新运行了这些测试。
- 迁移后验证：从项目根、其他工作目录和只含项目文档的临时副本运行设计校验，均为 **23/23 PASS**；项目内 Markdown 文件链接有效，原始输入 SHA-256 与逐字节比较均一致，旧设计路径引用已清除。

## I09. Debian 打包基线

- 打包位于项目根 `debian/`，采用 debhelper 13、CMake/Ninja、`3.0 (native)`、非 root 构建及 dpkg hardening 标志，当前版本 `0.1.0`，无 Debian 修订号，发布目标暂为 `UNRELEASED`。
- 构建依赖按现有 CMake 目标声明，DTK6 需目标 DDE 软件源；运行依赖以 shlibs 自动推导，并补充 AT-SPI 会话服务、用户 DBus 和 Qt 平台插件。不将尚未实现的存储/云凭据依赖提前列入。
- 安装两个产品二进制、设置启动器、手册与说明；保持同目录代理定位，不安装测试探针、自启动、系统服务或模型，不修改系统无障碍配置。
- 默认包构建运行三组非桌面 CTest、设计校验与 desktop 文件校验；`nocheck` 关闭测试编译与执行。安装布局 autopkgtest 标为 superficial，不能代替真实桌面/模型认证。
- 包维护者初始值取自当前工作区 Git 配置，发布前需确认。上游版权归属、代码与文档授权尚未明确，`debian/copyright` 如实标注未知，不虚构开源许可；依赖许可和模型交付合规仍须独立审核。
- 命令、文件用途、源码包基线及实际验证记录统一见 `docs/packaging.md`。不把打包成功表述为完整产品或正式发行完成。
- 初始 quilt 基线在隔离源码副本完成默认二进制包、源码包、dsc 解包及 `nocheck` 二进制重建；默认非桌面 CTest **3/3 PASS**，设计 **23/23 PASS**，包安装布局和 PIE/RELRO/BIND_NOW 检查通过。没有安装到当前系统，未运行 lintian、完整 autopkgtest 或目标镜像安装回归。当前 native 格式的修复与验证单独记录，不用旧结果代替。

## I10. 初始版本入库整理

- 仅清除可再生成的构建目录、打包验证副本、包文件和缓存；保留产品源码、测试与合成夹具、完整设计、原始需求/原型和 Debian 打包文件。
- 构建目录、包产物及日志不纳入初始版本；`.gitignore` 覆盖常用 CMake、Debian 生成文件。历史验证结论保留，并明确生成证据已清理。
- 原始 HTML 自带空白告警，不为整理入库改写输入基线；`.gitattributes` 仅对归档 HTML 禁用换行转换与空白检查，DOCX 标为二进制，确保后续 Git 操作不改变校验散列。
- 本次整理不改变产品行为，不代替新一轮构建验收；没有提交、创建分支或调整用户已有暂存内容，初始版本由用户自行暂存并提交。

## I11. native 打包修复

- 工作区将源码格式改为 `3.0 (native)` 后，版本 `0.1.0-1` 的 Debian 修订号导致 `dpkg-source -b .` 拒绝构建，尚未进入编译。保留 native 选择，将版本修正为 `0.1.0`；源码与打包共同维护，不要求 orig archive。
- `debian/source/options` 使用 `tar-ignore` 排除本地构建、打包副本及缓存；原 `extend-diff-ignore` 仅对差异生效，不能阻止这些目录进入 native tar。README、D11 和打包说明同步更新，不修改产品契约或用户暂存区。
- 在 `artifacts/package-build-fix/verify/` 按原命令 `dpkg-buildpackage -us -uc -j8` 完整构建成功（退出0），主包、dbgsym 和 native 源码包均生成；非桌面 CTest **3/3 PASS**，设计 **23/23 PASS**，desktop 校验通过。
- 源码归档排除标记验证通过，所有 Git 跟踪文件保留；dsc 解包后设计 **23/23 PASS**，原始输入散列一致。主包仅含两个产品可执行文件，启动器/手册存在，PIE/RELRO/BIND_NOW 保留。日志与限制见 `docs/packaging.md` 第7节；未安装到用户系统，不扩大真实应用兼容或发布结论。
