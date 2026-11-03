# Fcitx原生焦点顺序与共享总线最小A/B验证

日期：2026-11-03；生产代码基线`490f389`，版本保持0.1.15。延续[安装后诊断](fcitx-diagnostics-installed-validation-20261103.md)，本轮仅新增测试探针和证据，不修改生产Bridge、Agent、GUI或已安装包。

## 1. 结论

**在私有总线/真实Fcitx5前端/合成输入上下文中，复现了不同服务端连接导致的焦点应用顺序差异；临时共享DBus模块连接消除了本轮相同刺激下的空窗拒绝。** 这证明一个可修复机制，不证明真实WPS历史失败已归因，不代表生产修复、宿主替换验收或中文单步撤销通过。

每个变体各2001次Capture：两种客户端连接拓扑，各10个场景，每场景100次；另1次销毁负例。A=生产独立Bus，B=仅临时副本共享DBus模块Bus。两者均不调用Commit；成功租约由同caller立即Cancel。

| 场景，每列分母100 | A同客户端 | A分客户端 | B同客户端 | B分客户端 |
| --- | --- | --- | --- | --- |
| FocusIn应答后Capture | 100 READY | 100 READY | 100 READY | 100 READY |
| 稳定失焦 | 100 NO_CONTEXT | 100 NO_CONTEXT | 100 NO_CONTEXT | 100 NO_CONTEXT |
| In完成后Out完成 | 100 NO_CONTEXT | 100 NO_CONTEXT | 100 NO_CONTEXT | 100 NO_CONTEXT |
| Out完成→Capture→In | 100 NO_CONTEXT | 100 NO_CONTEXT | 100 NO_CONTEXT | 100 NO_CONTEXT |
| 另一program的IC聚焦 | 100 PROGRAM_MISMATCH | 100 PROGRAM_MISMATCH | 100 PROGRAM_MISMATCH | 100 PROGRAM_MISMATCH |
| 排队In→Capture | 100 READY | 100 READY | 100 READY | 100 READY |
| 已聚焦，排队Out→In→Capture | 100 NO_CONTEXT | 100 NO_CONTEXT | 100 READY | 100 READY |
| 排队In→Out→In→Capture | 100 READY | 100 READY | 100 READY | 100 READY |
| 不阻塞，异步In→Capture | 100 READY | 100 READY | 100 READY | 100 READY |
| 不阻塞，异步Out→In→Capture | 24 READY / 76 NO_CONTEXT | 45 READY / 55 NO_CONTEXT | 100 READY | 100 READY |

另销毁目标IC后Capture，A/B各1次均NO_CONTEXT。表中拒绝按最先命中守卫，不意味着其余权限均已认证。不同program负例不是同program不同IC的完整认证；owner交接、租约跨caller、敏感/终端/选区等共享变体回归仍未完成。

## 2. 可直接复核的原生序列

`native-events.jsonl`由Fcitx进程统一递增sequence；`CAPTURE_READ`直接保存生产方法内首次`lastFocusedInputContext()`返回值，不是总线filter或事后复读。原生Focus事件在Default watcher记录即时状态，不能把阶段名解释为D-Bus方法完成屏障。

A的`queued_cycle`全部200次观察到：

```text
NATIVE_FOCUS_IN(target) → GATE_ENTER → GATE_RELEASE
→ NATIVE_FOCUS_OUT(no focus) → CAPTURE_READ(no focus)
→ NATIVE_FOCUS_IN(target) → cleanup FocusOut → BARRIER
```

B相同200次刺激：

```text
NATIVE_FOCUS_IN(target) → GATE_ENTER → GATE_RELEASE
→ NATIVE_FOCUS_OUT(no focus) → NATIVE_FOCUS_IN(target)
→ CAPTURE_READ(target) → cleanup FocusOut → BARRIER
```

因此“FocusIn已发送/已被daemon路由”不能保证独立Bridge连接读取时已应用。原独立连接的`queued_burst`也展示另一风险：Capture可位于第一次In之后、队列后续Out/In之前；READY本身不认证所有已排队生命周期事件均处理完毕。

无Gate的异步循环对照也出现同类空窗，但仍是合成IC/探针环境，不称真实WPS自然复现。A、B分别运行，调度受机器负载和探针影响，比例不是产品失败率或性能基准。此前20次、100次探索分母不混入本表。

## 3. 实验构造与最小变更

- 系统`fcitx5`为`5.1.12-2deepin5+scos1`，实际加载dbus、dbusfrontend、keyboard和临时测试addon。没有用手写focus模拟器替代真实前端。
- 自建dbus-daemon，空自动激活目录；临时XDG配置/数据/缓存/runtime，移除DISPLAY、Wayland、会话管理及辅助总线地址。只在私有地址申请服务名，不使用replace，不接触用户Fcitx。
- 同客户端场景由同一发送连接创建IC、发Focus和Capture；分客户端场景仅Capture换连接，Focus仍来自IC创建者。内存核对Bridge与前端的unique owner：A不相等，B相等；只保存布尔结果。
- 测试Control.Gate有5秒失败上限，阻塞私有事件循环；父进程先排队焦点方法，再排队一次Capture，同一发送流后置daemon GetId正常应答后释放pipe。分客户端先对Focus发送流做daemon屏障，再发送Capture。这证明daemon处理过发送流，不冒称目标连接已读取。
- `BEGIN`/`GATE_ENTER`/`BARRIER`按round匹配，有绝对事件截止；每轮收齐Capture应答及原生事件再进入下一轮。BARRIER自身不作为多连接全局屏障。
- 热路径只内存保存固定事件、sequence、单调时间和匿名相等布尔；同步输出只在就绪、Gate握手、轮末与退出。仍有分配/格式化扰动，不作性能测量。日志无正文、token、路径、UUID、unique owner或键盘输入。
- 脚本只读生产`bridge.cpp`，要求唯一读取点匹配，在临时副本插入观测；B另将临时`bridge.h`的Bus值成员改引用，通过官方`IDBusModule::bus()`初始化，其他Capture/Check/Commit/Cancel方法及Queue标志不改。探针与临时Bridge使用同一份头，避免类布局不一致。
- 官方头来自Fcitx仓库tag `5.1.12`的`src/modules/dbus/dbus_public.h`，SHA256 `d523af758dc8110f85e63424d69cee5bb119ee8f8a044718916838ce9df0bf69`。本机匹配版本开发包镜像不可达，下载停止；没有安装系统包。上游头不是deepin打补丁源码的完全一致证明，但本机模块接口调用及真实前端实验已成功。

## 4. 重现与自动验收

依赖已有C++/Fcitx开发环境、Python dbus、pkg-config、dbus-daemon。测试脚本自行编译临时addon，不安装或重建生产包：

```sh
python3 tests/integration/run_fcitx_focus_order.py --output /tmp/fcitx-order-A --repetitions 100
python3 tests/integration/run_fcitx_focus_order.py --output /tmp/fcitx-order-B --repetitions 100 \
  --shared-bus-header /tmp/verified-fcitx-5.1.12/dbus_public.h
```

输出目录必须不存在；共享头由操作者先行核对，不静默下载依赖。脚本验证事件字段白名单、sequence连续、时钟单调、每轮恰好一次Capture读取、确定性正负例、实际读取/回复对应以及恢复事件；失败退出且manifest标记`completed=false`。异步场景允许观察到不同结果，不硬编码调度比例。

长期证据在`assets/fcitx-native-focus-order-20261103/{independent,shared}/`，均含manifest、rounds及原生事件。共4002次Capture不等于4002次写回。生产源码SHA256见两manifest，保持一致。测试代码不加入运行安装组件。

## 5. 下一步边界

本轮结果支持下一最小生产候选：复用DBus模块连接、明确模块依赖和对象槽生命周期，保持现有服务名Queue、原IC/来源/caller/owner/敏感/选区守卫；先补共享实现的owner交接、跨caller、取消及原IC负例，再编译安装并在隔离WPS合成DOCX复核。**现在没有迁移生产实现，也不要求重复安装旧包。** 若真正Capture发生在尚无FocusIn发送的空窗，共享连接不能补造焦点；不据本实验增加重捕获、last-used IC或固定延时。

原IC提交恢复超时及中文撤销仍是独立未修复项。真实WPS历史样本未观测原生内部事件，不能事后定论其全部来自本机制。

## 6. 回归与清理

既有构建无新增编译工作，启用CTest12/12通过（10.38秒），设计62/62通过；五个将生产修改/WPS归因/自动重试/放宽守卫/撤销修复置true的过度声明反例均被拒绝。归档与正式A/B输出逐字节一致，离线重验各2001轮、12409事件通过。独立只读审查复核原始计数、实际轨迹及生产源码无差异，无阻塞；未重跑桌面或CTest，不冒称二次宿主认证。保留两个非阻塞项：自动校验对精确cycle偏序/全部固定分组的约束弱于人工原始复核，manifest未完整记录生成二进制/编译器身份；未来不能仅凭completed标志免除证据复核。初期embedded Instance缺静态keyboard工厂，改用实际系统Fcitx加载临时addon；脚本曾误用不存在的get_id并退出，已改显式GetId，准备失败不计正式分母。

私有进程均由持有句柄停止，临时目录自动清理，无桌面输入/模型/文档/提交；用户后台3153与Fcitx3344原启动时间保持。普通生产日志未增加探针事件，当前已安装载荷不变。
