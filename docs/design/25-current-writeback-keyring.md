# 25 点击时兼容写回与密钥环（2026-11-04）

凭据后端已被[27章最新要求](27-basic-internal-build.md)覆盖：恢复JSON文件保存，界面不
描述存储实现，不再依赖或访问系统密钥环。下文密钥环段落仅为历史，写回设计不变。

最新交互覆盖见[26章](26-startup-and-ready-defaults.md)：写回按钮直接提交，无默认No确认；
启动密钥环读取改后台非主动解锁，显式保存仍同步。下文确认层为实现历史，其余目标守卫不变。

## 批准与覆盖范围

用户确认本次方案：优先修复写回/替换，借鉴 UOS AI 的点击时提交；API Key
改用系统密钥环且界面不再显示 JSON/明文保存提示。本文覆盖 14/18 章针对精确
WPS Writer 的提前 IC 租约要求，以及 02 章旧明文凭据方案；历史验证不重新计为新实现验收。
普通应用保留原 UUID 租约路径。取词、模型策略、实验禁写回、密码/敏感/终端拒绝不扩大。

## 写回流程

1. 取词仍独立于输入法。精确 Writer 在 SelectionReady 后冻结原文及 host/document
   双来源，只预检当前 Bridge 的 CommitCurrent 接口并固定其 unique owner，不 Capture IC。
   此时按钮表示“可以尝试兼容提交”，不代表当前存在可写 IC。
2. 用户点击并通过默认 No 确认后关闭浮窗，请求恢复原 host；确认文案明确提交时选择
   当前 IC，无法认证同 DOCX/原选区，可能插入，不能保证原子替换或单步撤销。
3. Agent 仍检查当前 session/selection、完整结果、配置/锁屏/隐藏/来源存活、XRes
   双身份/父链/坐标和最终 active host；不能向第三应用抢焦点。1500ms 是宿主恢复截止，
   200ms 隐藏延迟不是 IC 焦点保证。
4. 仅 Writer 兼容分支调用 CommitCurrent(selection, program, text)。Bridge 在一个
   方法中获取 lastFocusedInputContext，校验 caller、输入 UTF-8/长度、当前焦点、非敏感/
   非终端、document program basename，以及有效 surrounding 的 selectedText，再 commitString。
   不搜索 IC，不按 PID/program 找回旧目标，不自动重试。无 surrounding 时不能证明选区未变。
5. Agent/UI 消费本次提交能力；重复点击和迟到能力消息不能复活。发送后通信错误为
   OUTCOME_UNKNOWN，不重发；COMMIT_SENT 仅为 Fcitx 调用完成，不是宿主 ACK。

轮询回调绑定本次 transaction，旧定时器不能驱动下一笔事务；发送中不重复进入 Check 或
Commit。异步确认 Bridge owner 后、真正发送前再次由 Agent 清空待处理 X 事件并复核
transaction、来源、策略、锁屏、active host 和截止时间；期间取消或切换宿主不发送。

与 UOS 一致的是点击时获取当前焦点 IC 并使用 commitString；保留的是本项目宿主来源
及策略守卫。明确放宽的是 Writer 不再要求取词时原 IC UUID 连续，不能继续声称它绑定
原输入框。program/同进程无法认证文档；即使来源窗口相同，同窗口内其他编辑控件仍可能接收。
普通应用 Capture/Check/Commit 不变。CommitCurrent 本身不是 caller 授权或桥端幂等接口，
客户端与 Agent 的一次性状态不能阻止同用户其他进程直接调用；不宣称防御同 UID 恶意进程。

## 凭据与迁移

- API Key 仅存 libsecret/Secret Service；endpoint/model 等非秘密选项保留 QSettings。
- 输入使用 Password 掩码，不回显已保存 Key；状态只显示是否配置，不显示文件路径或 JSON。
- 密钥环不可用/锁定/拒绝操作必须可见失败，不自动回退明文、环境变量或助手内部凭据。
- 旧 credentials.json 仅供一次性迁移：拒绝符号链接、错误属主、非普通文件及超限输入，
  Key 与 endpoint 必须匹配；存储成功后才移除旧文件。失败保留旧文件供重试但不把它作为
  运行凭据后备；已存在密钥环记录不被旧文件覆盖。删除操作应清理旧文件，防止下次复活。
- 显式保存也必须匹配现存旧文件的 endpoint；另一地址的新 Key 保存不能被误当成旧
  地址的迁移成功。冲突返回 CONFIG_ENDPOINT_MISMATCH，保留原文件及既有密钥环记录。
- 普通日志禁止 Key、正文、endpoint、sender/IC 标识；文件删除不承诺磁盘物理擦除。
- 密钥环与迁移文件不是跨存储事务：保存后的回读失败可能已写入密钥环，清除中途失败
  可能已删除部分记录；失败必须提示而不能承诺旧状态完全不变。已有密钥环记录优先时，
  非匹配或损坏旧文件可能保留，不把加载成功当成已删除所有旧文件。
- Secret Service 的加密、解锁和落盘行为由桌面密钥环实现，不宣称应用自有端到端加密。
- 当前凭据调用保持同步接口，桌面密钥环首次解锁/服务响应可能阻塞设置操作；未实现
  异步取消或硬超时，不能宣称解锁期间界面始终流畅。无服务、保存/验证失败均有固定码。

## 实施与验证

写集分为 Credentials/libsecret 与 Bridge/Writer 两个独立部分；Coordinator 整合 Agent、
Controller、翻译和设计合同。先运行失败测试，再实现并跑定向/完整 CTest、隔离桌面回归。
密钥环测试必须在私有总线与临时 runtime/data/config 下使用合成 Key，禁止读取用户密钥。
WPS 验证仅操作隔离显示中的独立合成 DOCX；区分 Bridge 夹具、真实 Qt 和真实 WPS。
安装和 Fcitx 重启分别记录，不能把构建成功或夹具通过当成安装后真实 WPS 已验收。
验收记录写入 research；中文撤销、文档级认证与全宿主兼容仍是独立缺口。

实际结果见[本轮验证](../research/current-writeback-keyring-validation-20261104.md)：
CTest12/12、设置28/28、Agent82/82、写回Controller18/18和真实Qt通过；WPS独立精确批
4/4替换、0/4单步完整撤销，早批失败不合并。完整Controller仍有一项布局失败。
用户安装重启后核对20个安装文件及主会话Bridge加载；安装映像在私有总线的完整产品UI
独立批4/4精确替换，默认No取消1/1；首批解析断言错误单列保留。新增中文撤销样本
一次不完整、两次恢复，未解决单步撤销。主会话AI后台在审计快照中未观察到，未认证主会话
端到端和真实密钥环解锁体验；不再把本次状态描述为待安装。
