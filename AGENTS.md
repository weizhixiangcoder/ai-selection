# AI 划词开发约定

- 2026-11-04 最新用户范围：目前不考虑锁屏场景。0.1.17删除锁屏服务查询/订阅/轮询及未知状态暂停，不伪造解锁、不保证锁屏自动暂停；本条覆盖下文历史锁屏必需守卫。保留X11连接、来源、隐藏、取消、诊断/实验和最终写回守卫；断连清理后保留可能已提交的检查提示。实现/验证见27章及session-lock-out-of-scope-20261104.md；不得恢复旧锁屏依赖。

- 2026-11-04 用户明确批准显式查看已保存Key，覆盖下文“不回显”的旧约束：默认Password且不自动回填；显示按钮可预览内存有效Key，未编辑预览不算新草稿，不导出到JSON、不绕过endpoint变更重填；切页/隐藏/关闭/本地模式/保存/测试后恢复隐藏，用户已编辑的新草稿仅掩码。应用/托盘/配置图标统一浅蓝。每次独立修改均升版本、更新changelog、验证并git提交；不得泄漏真实Key。见27章及本轮验证记录。

- 2026-11-04 用户确认云端默认接口更正为`https://sectoken.cqcyht.com/v1/responses`，模型仍为`gpt-6.1-sol-pool`。新装使用新地址，包内凭据仅绑定新完整地址；不得自动重写其他用户已保存的旧/自定义地址。本机既有JSON及QSettings按此次明确授权同步更正，保留原Key/模型；不读取/导出Codex Key。见27章及云端地址验证记录。

- 2026-11-04最新用户要求覆盖下文密钥环及禁止用户JSON的旧约束：用户API Key恢复`XDG_CONFIG_HOME/ai-selection/credentials.json` version=1格式保存，0700/0600、原子替换、endpoint绑定、异步读取；不访问/迁移/删除系统密钥环。设置界面不描述JSON/密钥环等存储实现，继续掩码、不回显、留空保留及删除禁用内置回退。只有用户输入Key写入JSON，不将包内共享Key自动导出。Key不得进入Git/源码包/日志，详见27章。

- 2026-11-04基础版用户已确认：docs/design/27-basic-internal-build.md覆盖旧模型与包内凭据约束。指定模型gpt-6.1-sol-pool；仅内部私有构建可从源码树外密钥文件注入生产GUI资源，包内Key不得进入Git/源码包/日志/测试程序或自动导出JSON。内部deb及其GUI构建产物视为敏感、可提取，不公开分发；用户Key优先，endpoint严格限定，删除后禁用内置回退。结果窗口跳过任务栏，配置窗口正常显示图标；每个独立修改验证后更新changelog并提交。

- 2026-11-04最新用户要求见docs/design/26-startup-and-ready-defaults.md：兼容默认开启并同意，不再弹首次取词/写回确认，写回按钮为显式动作；仍校验来源/owner/最终host且不重试提交。本条覆盖下文默认No及首次同意。Agent私有启动并有界恢复；启动密钥环读取不阻塞GUI。云端默认sectoken Responses，真实Key仅本机密钥环，不入源码/包/Git。

- 2026-11-04 用户新批准见 docs/design/25-current-writeback-keyring.md：精确 Writer 不再提前绑定 IC，仅固定 Bridge owner/预检接口，默认 No 确认并恢复原 host 后 CommitCurrent。当前IC不等于原IC/DOCX认证；普通应用原UUID租约不变。本条覆盖下文 Writer 必需提前租约及“下一步先增强Capture”的历史顺序。API Key 改 libsecret/Secret Service、掩码不回显、不写新JSON，旧文件成功迁移后删除，无明文后备。

- 文档统一维护在项目内 `docs/`，不得另建源码外的可编辑设计副本。
- 接手先读根目录 README、`docs/README.md`、`docs/design/README.md` 和 `docs/design/06-implementation-status.md`，再读对应设计章节和源码。
- C++17 / Qt6 Widgets / DTK6，仅 X11；取词与输入法独立。用户最新批准可选Fcitx5桥接兼容提交，不模拟复制粘贴，不接入输入法按键/预编辑/逐字删除。
- 禁止将用户选区、问题、模型正文或凭据写入普通日志。
- 正式Writer例外见 `docs/design/18-wps-writer-primary-integration.md`（D21/ADR-031/T38）：用户批准功能优先，正常启动精确识别当前安装布局的WPS Writer，兼容开启时PRIMARY优先、无需AT-SPI隐私前置或活动宿主相等；选区capture仍只读，认证writeback仍为false；仅独立配置允许正常模式精确Writer建立`compatibility=true` Fcitx lease。host=`wpsoffice`、document=`wps`双身份必须同时通过valid/XRes/父链/坐标守卫；Capture program使用document basename `wps`，active/激活使用host窗口。200ms隐藏只是UX时序，不保证焦点，最终Agent必须Check并执行host active guard。普通embedded/read_only、实验进程和其他宿主仍拒绝；unknown不得重试。模块识别不是正文或隐私认证，可能本地采集密码；关闭兼容回严格路径。其他宿主不放宽。
- 实验例外见 `docs/design/17-uos-primary-experiment.md`（D20/ADR-030/T37）：显式 `--uos-compat-experiment` 默认关闭、不持久化；整个实验进程仍禁止所有模型请求和写回，不能因正式Writer接入而解除。17章记录历史最小实验，不覆盖18章最新批准。
- 实验可能本地采集密码/受保护控件的PRIMARY，禁模型/写回不能消除此风险；只观察鼠标及Esc，不保证其他键盘输入使快照失效；释放后单次PRIMARY可能不是最终选区。安装版在真实WPS独立合成DOCX完成拖选/双击各20次同入口采样超过2秒及菜单点击；仅最小实验通过，不是默认采用、全宿主或完整回归认证。证据见长程记录第7节。
- 0.1.11兼容取词使用可撤回的首次持久风险同意，不再逐选区弹窗；控件隐私未核实标记及来源/敏感守卫保持。关闭兼容清除同意，Fcitx写回确认独立保留，见docs/design/15-continuous-compatibility-capture.md。
- 新增功能必须同时更新实现状态、设计偏差及相应用例；不要把桩或夹具结果标为真实应用兼容。
- 最新来源进程关联见`docs/research/wps-source-link-validation-20261103.md`：原生FocusIn公开ObjectVTable消息sender→总线PID→XRes嵌入wps进程匹配，两批20轮严格19/1、接口17/3；四次空Capture后同Begin UUID恢复可观察。不是等待算法/生产接入，也不认证XID或DOCX。下一步先设计Capture附加来源进程校验；归属缓存不能替代租约、PID不能选IC。下面上一轮“未复现空Capture”为历史，不与本轮合并分母。
- 最新手势前UUID观察见`docs/research/wps-prebind-validation-20261103.md`：新40次选择39READY、1次取词超时未发Capture，未复现空Capture，不能认证恢复方案。Begin不是生产Agent认证时点，原IC与document身份关联仍是门禁；先行中断8次和8种合成观察分列，不与历史分母合并。生产未改，不同program或同program不同UUID均不能替换原目标。
- 最新原生WPS诊断见`docs/research/wps-native-focus-validation-20261103.md`：私有环境40轮正常18/20、暂停测试GUI17/20 READY，5次FocusOut/Capture空IC/FocusIn；入口未展示仍失败，生产未修复。不得将仅延后入口当充分修复或推断同原IC恢复；下一步仅调查更早可认证原IC预绑定，不能同program回退/重捕获。当前用户后台2901/3088/Fcitx3194已运行，下面历史“未见后台”不是当前事实；常驻稳定性仍未认证。
- 设计调整同步 `docs/design/` 的相关章节、需求矩阵及结构化合同（涉及约束时）；原始需求和原型归档在 `docs/reference/`，不直接修改来掩盖冲突。
- 正式Writer的主动AI仍复用已有持久同意和模型策略；兼容写回独立配置为`writeback/fcitxEnabled`，关闭即撤销租约。最新共享连接包已安装并由用户重启Fcitx，34444映射新插件且Bridge/frontend同owner；实际会话/隔离显示/假模型固定10次为9次正文替换、1次CAPTURE_NO_CONTEXT且不提交，默认No通过、中文单步撤销仍失败，见`docs/research/fcitx-shared-installed-validation-20261103.md`。Fcitx3344诊断7/10、前轮真实会话8/10及私有服务9/10均为历史，不合并分母；主显示AI后台初检未见，未认证常驻。共享连接未消除全部真实WPS空窗；方法头顺序不是原生IC处理顺序，不能据此放宽守卫或自动重试。不得把有限样本、取词或桥接直调宣称主显示日常启动、原子替换或全宿主认证。
- 未认证宿主适配器不得启用认证替换/独立插入；Fcitx兼容按钮是单独能力，必须默认No确认、绑定原上下文、一次性提交，不得冒充原子事务或宿主编辑成功。除18章明确批准的取词与精确Writer兼容租约例外外，不可扩大权限或省略其余隐私及目标守卫；详见docs/design/14-fcitx-compatible-writeback.md。
- 构建：`cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug`，`cmake --build build -j2`。
- 测试：`ctest --test-dir build --output-on-failure`；桌面测试只操作隔离显示中的合成材料。
- 设计校验：在项目根执行 `python3 docs/design/validate_design.py`，不依赖源码外目录。
- Debian 打包位于根目录 `debian/`，先读 `docs/packaging.md`；不得擅自指定未知许可证，或把包构建通过当作正式发行/真实桌面验收通过。
