# Fcitx 重启后 Bridge 缺席：复现与最小修复

日期：2026-11-03；延续[安装版 WPS 验证](wps-installed-writeback-validation-20261103.md)。此次没有扩大写回权限或替换语义。

## 1. 用户重启后的现场复核

用户已重启 Fcitx。新进程 PID 30060 从本地时间 10:04:55 开始，`org.fcitx.Fcitx5` 的 owner PID 相符，映射的是当前安装插件 inode 656432，没有旧的 deleted 标记；但 `org.deepin.AISelection.FcitxBridge1` 的 `NameHasOwner` 仍返回 false。这排除了“只要重启就一定恢复”和“仅旧映射导致故障”的判断。

既有 Fcitx 日志显示 10:04:37 先加载 Bridge，10:04:55 Fcitx 控制器服务被另一实例替换，随后旧实例卸载 Bridge。Bridge 使用独立 D-Bus 连接，其服务名释放不与控制器名称替换同步。

## 2. 故障机制与红绿证据

旧构造函数只调用一次 `requestName(None)`；若旧实例仍占名，申请失败，接着 `releaseSlot()` 并返回。插件对象创建成功，故日志可显示 Loaded addon；但没有对象接口、没有后续申请，即使旧实例随后退出，新的 Bridge 也永久缺席。

新增 `BridgeLifecycleTests` 使用同一私有总线中的两个真实 Fcitx Instance：

1. 第一实例持名并建立租约。
2. 第二实例启动，不能抢占第一实例，旧租约仍 READY。
3. 第一实例退出后，要求服务 owner 变为第二进程。
4. 旧 token 在新进程必须 LEASE_INVALID，新选区可以建立独立租约并一次提交，第二次拒绝。
5. 另验排队实例提前退出时不抢占或遗留服务。

旧实现第3步稳定失败，其他已有 Bridge 用例8/8通过；最小修复后已有用例8/8、生命周期4/4（含初始化/清理）连续三轮通过。当前系统 Fcitx5Utils 的独立私有总线探针也确认 `Queue` 排队时返回 true、不抢占旧 owner、释放后提升新 owner；排队成功不能误写成已持名。

现场日志不足以回溯每次启动的全部 D-Bus 消息；这里证明了与现场时序一致的确定性故障机制及其修复，不声称排除了所有初始化失败。

## 3. 最小方案与不变约束

生产代码仅将 `RequestNameFlag::None` 改为 `Queue`。保留连接、vtable 和租约清理计时器，由总线在旧 owner 退出后自动提升，不强抢服务、不轮询、不自动重试写回、不迁移租约。析构关闭连接时撤销持名或排队资格。

不放宽来源身份、原 IC、密码/终端、默认 No、一次提交、未知不重试守卫。旧 owner 不退出时仍不能持名；不增加总线断线重连、任意服务占名抢占或自动重启用户输入法。排队连接的 unique name 不是权限门禁，既有调用者/上下文校验保持。

## 4. 真实 Fcitx 重启与合成宿主

桌面专项增加真实 `/usr/bin/fcitx5 -r` 重叠重启：隔离显示/私有总线先完成真实 Fcitx 插件与 Qt 输入框写回，再启动替换实例，要求旧实例退出、新 Bridge owner PID 匹配替换进程，再验证合成 Qt 写回/撤销、密码拒绝和 CLIPBOARD 哨兵不变。此验证不操作日常输入法、不修改用户文档，不能代替真实 WPS 普通会话或撤销粒度验收。

同一桌面测试先使用旧已安装插件副本：初次Qt写回通过，但`-r`后失败于`Replacement Fcitx did not acquire Bridge service`。新源码插件通过，再用新deb解包的发布插件及发布测试程序验证也通过，Controller专项10/10。这是同环境的新旧对照，不冒充系统安装。

## 5. 最终回归、构建与安装边界

- `ctest --test-dir build --output-on-failure`：当前启用11/11通过，未执行完整桌面全部宿主回归。
- `python3 docs/design/validate_design.py`：59/59通过；结构化合同新增Queue、不抢占、不迁移租约，对抢占或租约迁移的变异反例检查拒绝；`git diff --check`通过。
- `dpkg-buildpackage -b -us -uc -j8`：完整重新构建，包内11/11、设计59/59通过，没有跳过测试或复用旧build-stamp。
- 新包仍使用用户管理的版本`0.1.15`：`/home/wzx/ai-selection_0.1.15_amd64.deb`，SHA256为`79eb11c69f553996778cbb848b3f89fc68c9ecf135a9810ebab97e2e021ce1e2`；包内插件SHA256为`c51b43d950268fcabe72a859e7982f2e1bd6555ade82d211e000907d1f90efda`，不同于旧安装插件。
- 尝试正常`pkexec dpkg -i`授权，75秒超时退出124；未绕过管理员认证。复查已安装插件仍为旧SHA256 `56fb9160d743ac7476a0d13ab06c85087db52581f984e52afa0d231f102c1c35`，普通会话Fcitx仍为用户重启的30060、Bridge仍无owner。因此本轮**新修复尚未系统安装，普通会话恢复未验收**。
- 两轮独立只读审查无阻塞项。保留非阻塞改进：生命周期测试异常清理可缩短等待并增加kill兜底；桌面复测失败可附更多捕获诊断。它们不改变本次已实证的新旧成功/失败条件。

持久合成证据在`assets/fcitx-bridge-restart-20261103/`：`red.log`、`repeat-3.log`为桥接红绿，`real-desktop-red.log`/`real-desktop-green.log`为旧插件/源码修复的真实Fcitx重启对照，`release-desktop.log`为新deb发布插件复测。日志仅合成数据和测试路径，无用户正文或凭据。

后续由用户安装上述新包，保存工作后安全重启一次Fcitx，先复核Bridge owner与当前插件映射，再继续普通会话集成。不要重复要求用户仅重启旧包；不自动结束输入法、不重放旧写回、不把前轮WPS9/10和中文撤销问题写成已解决。
