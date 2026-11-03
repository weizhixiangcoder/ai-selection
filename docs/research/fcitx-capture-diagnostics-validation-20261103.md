# Fcitx Capture分阶段诊断验证（2026-11-03）

后续安装事实已更新：[系统重启后实际会话WPS复核](fcitx-diagnostics-installed-validation-20261103.md)。本记录“尚未安装”仅为此切片交付时的历史，当前新插件已加载；后续固定批次7/10并定位NO_CONTEXT与原IC超时，未宣称故障修复。

## 范围与实现

承接安装后真实会话固定10次WPS新选区8次替换、2次能力不可用的证据。本轮只补齐诊断，不把跨显示焦点竞争当成已证实根因，不改默认No、来源/双身份、原IC、敏感/终端、选区和一次性提交守卫；不加等待、探测或自动重捕获。

真实桥接`Capture(ss)->s`成功返回32位小写hex，原空拒绝改为固定原因码。Agent复用`info/debug`开关输出`writeback.capture.owner`和`writeback.capture.reply`、本地attempt ID、每阶段单调耗时，两个500ms预算不变。语义白名单之后才送入原日志字段白名单，未知回复/错误文本不记录。新旧组合与过期回调语义见[14章](../design/14-fcitx-compatible-writeback.md)。不新增D-Bus方法或改变提交次数；没有截图或用户文档/凭据进入本轮材料。

## 红绿与测试覆盖

先新增测试，旧实现正常编译：真实Bridge原因码断言2项失败；诊断套件23项失败（事件缺失），复现信息折叠。首个测试辅助函数误把生命周期owner缺席当致命错误，导致Qt崩溃处理停留；修正辅助函数、结束该测试进程后重新跑红灯，以上计数来自修正后有效运行，不当作生产故障。

实施后两处测试预期根据实测收敛：D-Bus字符串不支持内嵌NUL，Qt传输并未把原始字节无损送达，故删除该不成立的总线断言，不改生产NUL守卫；Fcitx夹具全部focusOut后`lastFocusedInputContext()`为null，实际应`CAPTURE_NO_CONTEXT`而非`CAPTURE_NOT_FOCUSED`，修正预期，不放宽代码。

- `fcitx-capture-diagnostics`：成功、10个拒绝码、旧空回复、未知大写串/畸形token/尾换行、服务无owner、Capture错误/500ms超时/错误签名、off及运行期启用、阶段ID/耗时、正文/token/原始错误不泄漏、owner阶段立即取消、Capture晚到token/原因码与新一轮隔离、writer销毁、名称换主后原unique owner取消。
- `fcitx-writeback`：真实桥接类/合成IC核对空/超长输入、保护/敏感/终端、程序basename、无IC、surrounding选区不符的原因码；旧客户端正则拒绝码且误Cancel不删除当前合法租约。原caller绑定、选区变化、无surrounding兼容、一次提交、未知不重试和名称排队生命周期保持。
- `--fcitx-only`：私有Xephyr/私有总线实际Fcitx5加载源码插件，经Qt宿主替换/撤销/密码拒绝/CLIPBOARD哨兵；私有`fcitx5 -r`换主后再次Qt验证。附带Controller默认No、晚到能力/失效隔离专项10/10。

未故障注入GetNameOwner超时、Bridge随机源失败、64并发caller租约耗尽或Fcitx“IC存在但hasFocus=false”的独立内部状态；相关客户端原因码识别通过伪服务覆盖，不宣称所有Bridge分支均被真实触发。NUL/非法UTF8为总线协议之外的内部防线，未额外造生产注入接口。

## 验证状态

本轮启用CTest12/12通过（新增诊断项，不能与历史11/11混写）；源码全量构建通过；诊断28/28、Bridge10/10、生命周期4/4（均含初始化/清理），隔离实际Fcitx/Qt及Controller10/10通过。设计60/60通过，另将合同中“日志含正文/额外Capture/放宽守卫/已解释历史失败”各置true、owner超时改501ms，五组反例均被新检查拒绝。临时原始日志在`/tmp/ai-selection-capture-*`，不承诺其长期存在；持续验收依据为仓库测试、设计合同与本记录。

独立只读代码/安全审查无阻塞项，并独立复跑上述私有总线42/42。非阻塞缺口如实保留：无严格500ms墙钟上界断言（调度可影响回调时刻）、未注入owner阶段超时、owner换主测试只断言Capture及Cancel而非Check/Commit；超时/销毁后的远端租约可按原5分钟TTL存在，不因诊断引入自动恢复。

完整`dpkg-buildpackage -b -us -uc -j8`退出0，包内CTest12/12通过（11.66秒），没有使用`-nc`或`nocheck`。随后Debug CTest再次12/12通过（10.71秒），`git diff --check`通过。版本仍0.1.15；包内未安装诊断测试/夹具。产物为`/home/wzx/ai-selection_0.1.15_amd64.deb`：

| 成员 | SHA256 |
| --- | --- |
| deb包 | `0d889b6a570fddb128debf09b0b7647cdad9fc30339bba4bf521ba2e1fef8758` |
| 包内`usr/bin/ai-selection-agent` | `6403356f0001b6be4ee6474120cce00bca85127e937cbcbf41b4e43053c9d1e8` |
| 包内`usr/lib/x86_64-linux-gnu/fcitx5/libai-selection-fcitx.so` | `f20ca02fbad62dd447c3bcf2df81773d398b722fbd02ad7ce89dc690f969eb5e` |

包构建后仅补记最终构建/散列证据及工作状态，不改变生产代码或changelog；包内文档为构建时快照，以源码本记录后记为准。用户Fcitx仍为37404、启动时间10:49:01，本轮未安装新包或重启该进程。

## 使用与下一步

正常安装本轮新包且用户重启Fcitx后，退出旧AI划词后台，运行`ai-selection --log-level debug`，或通过现有设置运行期启用日志。不要把启动第二实例当成替换旧进程；本轮不自动重启用户程序。新Agent配旧插件也可用，但正常拒绝只显示`CAPTURE_LEGACY_REJECTED`。

在新一轮隔离WPS合成DOCX的产品链路查同request_id的owner/reply：`OWNER_MISSING`先查插件加载/服务；`DBUS_TIMEOUT`定位通信阶段；`CAPTURE_NO_CONTEXT / NOT_FOCUSED / PROGRAM_MISMATCH / SELECTION_MISMATCH`分别指首个失败守卫，而非允许绕过它。成功后仍须Agent后续来源验证与最终Check，`CAPTURE_READY`不等于可提交/宿主ACK。

本轮未安装新插件、未重启用户Fcitx、未操作用户文档，未重新跑安装版WPS。历史2次失败不能事后补原因码；中文单步撤销仍失败，原子替换/全宿主/主显示日常验收仍未完成。下一步先验证新包加载，再用新日志采集新样本，根据证据选择最小修复。
