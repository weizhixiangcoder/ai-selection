# AI 划词 · 0.1.8 开发基线

C++17 / Qt6 Widgets / DTK6 的普通用户会话应用，当前只面向 DDE/X11，与输入法无关。
默认云端 GPT，本地 Ollama 可切换，登录桌面后台常驻。交互基线含PRD6.1四项横向菜单、更多分组、拖拽提示、结果面板与多轮追问；本轮按第8/9/10章补齐配置与交互。**替换/插入仍缺认证宿主事务，6.1及第8/9/10章尚未全部完成**；自动端云回退、加密历史、混合DPI和五类真实应用认证也未完成，不是完整首版。

## 当前划词改进

0.1.8按需求第8/9/10章逐项核对并补上菜单排序/显隐、技能Prompt编辑与恢复、翻译目标、润色语气、云端上传控制/可选确认/严格敏感策略、运行日志设置、入口淡入缩放、全局Esc关闭及超长提示。设置中点击“保存划词功能设置”生效；模型配置仍单独保存。默认四项与原交互保持不变，云端确认默认关闭。**这三章尚未全部完成**：未认证宿主的替换/插入、默认浏览器/WPS/PDF取词和真实模型质量验收仍有缺口。逐项结论见[章节核对与实现](docs/design/11-prd-chapters-8-10-audit.md)。

当前只处理 Xorg/X11。0.1.7 在鼠标按下时异步建立安全文本控件的范围基线；没有新鲜 AT-SPI 事件/PRIMARY 时，释放后只有同一控件范围发生变化才读取选中文字。不读取基线正文、不接受旧选区、不模拟 Ctrl+C。没有无障碍接口的应用仍无法通过此路径取词，不能据此承诺所有应用。实现与当前证据见 `docs/design/10-xorg-active-selection.md`。

0.1.6 采用 selection-hook 的 X11 原生路线：默认 XRecord 监听鼠标，Qt/DTK 展示入口，不引入 Electron/Node.js。XRecord 不可用时回退 DDE；`--selection-backend=dde` 可用于对照诊断，切换前须退出旧托盘进程。AI 入口不依赖模型或 API Key，但必须实际读到安全的新鲜选区，不会因普通点击伪造入口。

编辑器、显式强制无障碍的Firefox和Deepin Terminal的双击/拖选已通过隔离完整入口验证，密码框仍拒绝；0.1.7默认Firefox另测返回`A11Y_TARGET_UNAVAILABLE`，尚未解决，不能以强制配置通过替代默认可用。WPS 验证仍阻塞于临时配置的首次许可/隐私弹窗，Deepin Reader合成PDF安全目标不可用。不能承诺所有应用或所有可见文字均可取词。历史原生路线证据见 `docs/design/09-xrecord-selection-verification.md`，当前证据见10章。

安装本轮包请明确选择 `ai-selection_0.1.8_amd64.deb`，不要用通配符误装历史高版本号旧包；退出旧后台再执行 `ai-selection --settings --debug`。

## 快速使用与 API Key

安装后从托盘退出旧进程，再执行 `ai-selection --settings`。在云端模式填写你自己的 API Key，点击“保存模型配置”；成功后点击“测试已保存的云端配置”，再用鼠标重新选择文本，点击 AI 入口和技能。

保留0.1.5的浏览器异步选区修复：释放后同一候选最多等待1200ms，仍需本次新鲜选区和完整来源/隐私检查。DDE原生监听兼容源与编辑器视口修复保留；请明确安装`ai-selection_0.1.8_amd64.deb`，退出旧后台后重启。历史浏览器故障见[浏览器故障记录](docs/design/08-browser-selection-verification.md)，早期错包与编辑器问题见[划词故障验证记录](docs/design/07-selection-capture-verification.md)。历史0.2.4代码更旧但数字更高，不按通配符选包。

点击 AI 入口后默认横向显示“解释 / 翻译 / 总结 / 扩写”，更多菜单提供“润色 / 问 AI / 对此应用隐藏 / 更多设置”。最左侧手柄可拖动，悬停提示“拖拽移动划词窗口”。结果完成后可复制、重新生成或继续问 AI；输入问题后点击发送或 Ctrl+Enter，不自动发送建议问题。追问携带当前选区会话已完成问答；重新生成替换最近一轮，不累积旧版本。新选区或关闭面板即清空临时会话。

结果窗可通过原生标题栏拖动、最小化和任务切换；普通外部点击不再销毁当前只读结果。托盘或设置中的“恢复当前结果”可找回被遮挡、最小化或移出屏幕的窗口；显式关闭、新选区确认、锁屏或策略变更后不恢复旧会话。设置支持“跟随系统 / 简体中文 / English”，保存语言后退出并重启生效；隐藏应用列表显示应用名称及可执行路径，按路径逐项恢复。

取词优先 AT-SPI；缺少事件时可用同一安全控件的本次范围变化证据，或受限的 X11 PRIMARY 后备。PRIMARY必须是本次鼠标操作更新的 owner、PID 与前台同进程或子进程、AT-SPI 安全控件/祖先链检查通过；不读 CLIPBOARD、不模拟 Ctrl+C。Deepin Terminal 空坐标控件使用有界、唯一候选的只读适配；未知/密码控件及多候选失败关闭。并非所有终端、浏览器或 PDF 均已认证。

API Key输入框按用户要求明文显示，注意屏幕隐私；成功保存后清空输入框，不自动回显已存Key。云端地址填写完整Responses接口（默认 `https://api.openai.com/v1/responses`），模型名不能为空。仅填首页、`/v1`或`/chat/completions`不能用于当前Responses适配器；失败提示会指出具体字段与原因码，校验失败时尚未请求模型，不能据此判断Key有效性。

API Key 按用户要求保存为 `~/.config/ai-selection/credentials.json`（遵循 `XDG_CONFIG_HOME`），明文文件权限0600、目录0700，不再使用密钥环。界面输入框留空保留原Key，可在设置中删除。不要分享、提交或把该配置写入日志；同UID进程、root与备份仍可读取。不自动迁移旧密钥环数据，升级后须重新填写。

## 文档入口

- [文档总览与维护规则](docs/README.md)：后续开发者与 AI 的统一入口。
- [整体架构与详细设计](docs/design/README.md)：需求矩阵、设计约束、验收及风险。
- [实现状态与接手指南](docs/design/06-implementation-status.md)：当前真实完成范围、偏差和后续任务。
- [原始需求与交互原型](docs/reference/README.md)：随源码保存的输入基线。

## 构建与验证

当前环境需 CMake、Ninja、GCC、Qt6 6.8、DTK6、AT-SPI2/GIO、XCB/XFixes/XRes、Xlib/XTest/XFixes 开发包（新增 `libx11-dev`、`libxtst-dev`、`libxfixes-dev`）及 Qt LinguistTools（`qt6-l10n-tools`、`qt6-tools-dev`），无libsecret依赖。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j2
ctest --test-dir build --output-on-failure
python3 docs/design/validate_design.py
```

默认八组 CTest 不读取真实桌面，覆盖会话、菜单/结果界面、双语资源、模型协议和安全守卫。凭据测试仅操作临时目录合成数据，日志测试验证级别过滤、脱敏和请求生命周期。隔离桌面测试额外需要 Xephyr、dbus-run-session、Python3 和可连接的父 X 显示：

```sh
cmake -S . -B build -DSELECTION_ENABLE_DESKTOP_TESTS=ON
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

也可单独执行 `python3 tests/integration/run_desktop_checks.py --build build`。
安装 Deepin Editor、Firefox、Deepin Terminal、xdotool、gdbus、xprop 后可增加 `--real-hosts`，只在隔离显示中打开临时编辑器文档、本地网页与合成终端输出，验证实际选中文本；编辑器和Firefox额外通过产品代理/控制器检查可见的40×40 AI入口（不访问用户文档/浏览配置/终端）。
脚本只操作自动分配的嵌套 X 显示、私有总线和合成材料；私有总线仅允许启动 AT-SPI 服务，不自动启动桌面门户/FUSE。
真实宿主完整入口使用 XRecord 鼠标源，锁屏服务仍为合成替身；DDE 专项测试使用鼠标替身。AT-SPI、XCB、DTK 和子进程为真实库/进程，不能等同五类真实应用已兼容。
可用`--real-hosts --host editor --host browser --host terminal`限定宿主，增加`--hosts-only`仅执行指定宿主回归，不计作完整CTest通过。0.1.6终端合成材料的双击/拖选完整入口已通过，不以此前局部探针代替当前证据；默认全宿主兼容仍未验收。

可单独运行`python3 tests/integration/check_dde_monitor.py --build build`检查当前真实DDE的代理注册身份和注销：代理仅连接一个空的私有X显示，绝不在真实桌面生成输入或取词。若当前会话已锁屏，只检查阻断并明确跳过解锁态注册，不修改锁屏/全局无障碍设置。

## Debian 打包

打包文件位于 `debian/`，使用 debhelper 13、CMake/Ninja 和 `3.0 (native)` 格式，版本为 `0.1.6`，不能附加 `-1` 等 Debian 修订号。安装构建依赖后，在项目根执行 `dpkg-buildpackage -us -uc -j8`；仅构建二进制包可增加 `-b`。

安装包包含 GUI、配套代理、登录自启动项、设置启动器和手册页。设置可关闭自启动，不注册系统服务。DTK6 依赖需要目标 DDE 软件源。版权归属和许可证尚待确认，当前 `UNRELEASED` 包不能据此直接对外分发。验证边界见[Debian 打包说明](docs/packaging.md)。

## 手动运行

```sh
./build/ai-selection
```

## 问题定位日志

应用诊断日志默认关闭，使用 `--log-level off|error|info|debug` 或 `--debug`（等价于debug）开启。参数只在当前进程有效，不保存到配置、自启动项；两种写法不能同时使用。日志逐行JSON写入stderr，包含时间/PID/组件/事件和安全错误码，不含Key、选区、问题、回答、URL或模型名。

```sh
# 已有后台实例：直接调高或关闭原进程和代理的日志
ai-selection --log-level debug
ai-selection --log-level off

# 需要文件时：先从托盘退出旧实例，再启动新实例并复现
umask 077
ai-selection --debug --settings 2> ai-selection-debug.log
```

**第二次运行的重定向不能收集原后台进程日志**；它们仍写入原进程的stderr（若桌面启动器接入journal，可按PID查询）。文件由调用者管理，不自动旋转，定位后关闭日志。Qt/DTK自身消息不受本应用日志开关控制。错误码、事件及安全收集方法见[诊断说明](docs/diagnostics.md)。

## 运行行为

- 默认后台取词开启并持久化开关，`--background` 用于登录自启动，`--settings` 唤出现有实例；锁定或锁屏状态未知时暂停，安全解锁后恢复，不重放旧请求。
- 手动配置已经安装的 Ollama 模型名及本机 `http://127.0.0.1:11434/api/chat`；也支持 `[::1]`。不自动安装/下载模型，不把内网地址当成本机模型。
- 重新鼠标选择文本；点击 AI 入口和技能才向当前模式的模型发送引用。云端仅接受HTTPS Responses接口，默认 `https://api.openai.com/v1/responses`、`gpt-5-mini`，可能产生API费用。仅信任新鲜 AT-SPI 选区，无法读取时不模拟复制、不读当前剪贴板。
- 结果只允许完整成功后复制；密码目标拒绝读取，未认证目标始终无替换/插入。只读与可编辑选区都不因此获得写入能力。
- 单应用隐藏按可执行文件路径保存，可逐项恢复；普通设置不含正文，独立凭据JSON包含API Key；当前不保存历史。
- 关闭设置窗口不退出应用；再次运行 `ai-selection --settings` 或用托盘打开，使用托盘或设置里的“退出应用”退出。

`--diagnostic-only --quit-after-ms 800` 仅用于启动冒烟验证：不注册全局候选、不读取选区、不请求模型。
测试探针/夹具只在 `BUILD_TESTING=ON` 时构建，安装仅包含两个产品可执行文件。

## 实现结构与接手

- `src/app`：DTK 窗口、临时选区会话、设置与进程管理。
- `src/ui`：四项菜单、更多分组、拖拽与结果/追问面板。
- `src/selection-agent`：DDE/X11 候选、锁屏守卫、AT-SPI 工作线程，只读取词。
- `src/ai`：有界临时多轮会话、本机 Ollama NDJSON、云端 Responses SSE、限长、取消；完整自动回退 Router 尚未接入。
- `src/domain`、`src/ipc`：领域约束、回退守卫和私有长度前缀消息。
- `tests`：契约、IPC、本机 HTTP、隔离桌面回归，不调用真实模型。

设计变更与真实实现边界以 `docs/design/06-implementation-status.md` 为入口；修改产品行为时同步详细设计和对应验收用例。
不要把当前开发基线的临时简化固化为缩减首版需求。
