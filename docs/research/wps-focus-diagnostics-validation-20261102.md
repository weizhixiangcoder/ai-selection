# WPS兼容写回焦点分阶段诊断（2026-11-02）

## 1. 范围与依据

承接焦点恢复提交 `5610804`。上一轮真实WPS的一个独立新选区出现 `FOCUS_TIMEOUT`，另一个选区可见替换；仅有终态不能判断是在等待X11 host还是Fcitx原IC。当前 `pollFcitx` 两条既有等待路径共享1500ms预算，READY迟到还会返回 `TARGET_CHANGED`。因此先增强可观测性，不把一次失败当成放宽焦点、扩大窗口身份或延长预算的理由。

此轮只修改Agent诊断状态与日志、合成回归和文档；没有改生产Bridge协议、Controller时序、原IC捕获方式或模型路由。默认日志仍关闭。所有新增日志只复用固定 `code` 与数值 `elapsed_ms` 白名单，不记录选区、回答、token、窗口ID、路径或凭据。

## 2. 阶段定义

| code | 实际观测或动作 |
| --- | --- |
| HOST_ACTIVE_WAIT | 原host未活动，但当前仍为本应用窗口，沿用既有条件轮询 |
| BRIDGE_CHECK_WAIT | 初次Check，或从host等待重新进入Check |
| ORIGINAL_IC_WAIT | Check返回TARGET_NOT_FOCUSED；继续检查冻结的同一IC，不重新Capture |
| CHECK_DEADLINE | READY回调到达时已超过原截止，沿用TARGET_CHANGED且不提交 |
| COMMIT_DISPATCHED | 开始一次兼容提交调用；不是编辑完成、宿主ACK或原子替换 |

`writeback.focus.wait` 只记阶段变化，结束时 `writeback.focus.final` 记最后阶段和累计耗时，随后 `writeback.finished` 仍记原终态。最后观测阶段只能说明未通过的条件，不能直接证明宿主/窗口管理器的唯一故障原因。取消后或旧事务回调不会更新阶段、发新Check或自动重试。

## 3. 红绿验证

测试使用私有Xephyr/总线、独立合成X11宿主，以及独立D-Bus连接上的可控Qt桥。第一次测试夹具的同连接延迟回复受到Qt本地调用限制；改用独立连接后，6个场景均只因缺少 `writeback.focus.final` 失败（既有行为断言通过），Agent为69通过6失败。这才作为有效红灯，不把编译错误或夹具限制算成功复现。

实现诊断后连续两轮Agent75/75、Controller18/18通过，覆盖host等待/IC等待超时零提交、IC恢复只提交一次、未知结果不重试、迟到READY零提交、取消后迟到回调不提交；验证终态恰好一个、阶段日志不按50ms刷屏、累计毫秒非负且不含合成私密标记。真实Fcitx5插件+Qt夹具的替换/撤销/密码拒绝/CLIPBOARD哨兵不变也两次通过。

独立只读审查未发现阻塞问题，提出三项非阻塞补强：阶段序列/累计耗时、跨事务迟到回调、NOT_WAITING兜底说明。随后补齐：逐项断言等待阶段序列和事务内耗时非递减，超时耗时至少1000ms，结束后诊断状态清空且零新增Check；第7个场景取消A后启动B、挂起B的Check，再回A的READY，验证B仍pending且零提交，最后仅回B时提交一次。增补后Agent76/76、Controller18/18和真实Fcitx5+Qt夹具通过。生产代码没有因审查补强而变化。

独立增量复审确认上述三项均已覆盖，未发现阻塞问题。此结论不替代安装版宿主验收。

完整源码构建通过；当前启用的非桌面CTest11/11、焦点专项6/6、设计59/59通过。日志编码用例增加固定阶段/耗时保留和敏感字段过滤。完整桌面套件没有重新放行，不把合成Qt撤销通过替代WPS撤销验收。

验证命令：

```sh
cmake --build build -j8
python3 tests/integration/run_desktop_checks.py --build build --writeback-only
python3 tests/integration/run_desktop_checks.py --build build --focus-only
ctest --test-dir build --output-on-failure
python3 docs/design/validate_design.py
```

本轮原始临时日志位于 `/tmp/ai-selection-writeback-resume/`，它不是长期设计依赖；旧会话临时证据目录重启后已不存在，旧验证事实仍以仓库已提交记录为准。

## 4. 交付与边界

首次完整 `dpkg-buildpackage -b -us -uc -j8` 已通过（包内CTest11/11、设计59/59）；审查增补测试后再跑相同命令刷新最终包，不跳过测试。系统GUI/Agent仍为焦点修复前的上一安装切片；不将本轮源码回归写成安装版WPS通过。`sudo -n true` 返回1并要求密码，未尝试绕过认证。版本保持用户指定的0.1.15。完成打包后通过正常管理员认证安装，核对磁盘及新进程映像，再进行独立合成DOCX完整产品入口的多轮验证。

最终相同命令退出0，包内CTest11/11、设计59/59。发布构建 `obj-x86_64-linux-gnu` 另跑写回专项Agent76/76、Controller18/18、真实Fcitx5+Qt夹具及焦点专项6/6通过，没有依靠Debug二进制代替发布构建回归。

交付包 `/home/wzx/ai-selection_0.1.15_amd64.deb` SHA256：`b9267099773a656ecc79e5a3196d80025025523dc60effd8507a25d532898f1f`。解包GUI SHA256：`720ae58081cd9f69e77cf6d41979e2d7579f92d1d6efc55d87d6d9d9fb5e8b80`；Agent：`06a1ce1ad0ed3ea3748e8e6ae01534ac00c918ae52ef3b268dfc105b70e200dc`。两者与Debian暂存文件逐字节一致；主包清单无测试夹具、未知未跟踪文件或用户配置/凭据。没有构建/发布源码归档。

系统当前GUI/Agent SHA256仍分别为 `44d0dc1ae45225640aa46583ca4006770a65cef5d44269af5ac23df3c6bb9ef2`、`acffb3a12fb7eb3f8daf5ff0ea4b7fc9df3ff7ff0f13e26ad814934275ae618e`；不能以相同版本号推定映像一致。安装需用户正常执行 `sudo dpkg -i /home/wzx/ai-selection_0.1.15_amd64.deb` 并认证，之后退出旧AI划词后台重启；本轮未重启系统输入法或操作用户文档。

真实WPS历史上单次Ctrl+Z没有完整恢复原选区；此轮未操作WPS、未验证撤销粒度或消除间歇失败。下一步根据新阶段日志定位失败条件，分别调查窗口激活或原IC恢复；不得重新绑定IC、自动重试未知结果或用删除/粘贴模拟绕开守卫。
