# Fcitx共享DBus模块连接最小接入验证

日期2026-11-03；基线`c03031f`，版本保持0.1.15。用户确认继续后的有限生产改动：将已完成私有A/B的共享连接接入factory，Bridge借用Bus并显式释放自身服务/排队名称，取词和提交守卫不改。

## 设计与依赖

详见[14章](../design/14-fcitx-compatible-writeback.md)。不新增modules-dev构建依赖：已核对官方5.1.12的DBusModule::bus声明和本机公开AddonInstance模板，准确使用`callWithSignature`；不复制第三方头、不猜接口。dbus addon硬依赖及fcitx5-modules运行依赖明确。失败不回退独立Bus。

## 先红后绿与保护回归

先新增借用Bus fixture、同owner/销毁重建和caller回归；原实现不支持注入Bus，构建按预期失败。最小注入及生命周期实现后通过。再补存活连接的排队Bridge卸载、超过定时器周期无悬空回调、旧路径移除、Check后同program另一IC或cursor变化的Commit拒绝。所有目标守卫、默认No、一次提交、unknown不重试保持。

共享原生探针临时副本仅插入Capture读取点，不修改连接策略；实际模块owner相同。当前脚本不再提供历史独立A/临时共享B选项；历史证据和命令属于`c03031f`，不改写旧散列来伪造当前结果。

## 回归与构建结果

| 项目 | 本轮事实 |
| --- | --- |
| Bridge专项 | 13项通过，生命周期专项5项通过；QtTest数字含初始化/清理。覆盖跨caller Check/Commit拒绝与Cancel隔离、同owner销毁重建旧token无效、排队Bridge销毁后不得晋升僵尸服务、超过清理周期无悬空回调、Check后另一IC或cursor方向变化拒绝。 |
| Debug CTest | 12/12，11.51秒；最终重新执行12/12，12.30秒。包构建目录显式重建后再次12/12，11.15秒。 |
| 真实Fcitx/Qt合成宿主 | 实际factory加载、Bridge与前端unique owner相同、替换/撤销/密码拒绝及CLIPBOARD哨兵不变通过；私有Fcitx `-r` 后新owner再次通过。Controller专项10/10；这不是WPS撤销认证。 |
| 当前共享原生探针 | 2001次Capture，两个客户端拓扑每场景100次；可恢复排队循环全部READY，显式失焦/另一program/销毁仍拒绝，无Commit。 |
| 最终设计检查 | 补本轮证据门禁后64/64；校验当前源码绑定、逐场景分母、排队恢复先于Capture、WPS失败及未安装边界。临时反改已安装/真实会话/撤销修复/10次成功四种过度声明均被拒绝，随后恢复原证据并再次64/64。 |
| 打包 | 精确 `dpkg-buildpackage -us -uc -j8` 退出0，包内CTest12/12、设计63/63；后续 `-nc -F` 续打包的dh stamp未自动重跑全部build/test，因此另显式重建并执行CTest12/12后再续打包。不能称每次续打包都执行了回归。 |

原生探针manifest的 `production_changed=false` 表示**运行探针不修改生产源码**，不表示本轮未接入生产。其 `source_sha256` 为 `5849cf02014eb852e0b63b46a12748c39067524a7502e0ef2a9748cee27a988f`，绑定当前Bridge源码；历史A/B仍绑定基线源码，不用当前散列覆盖历史。Qt探针退出后的XIO提示来自隔离显示拆除，测试进程退出0，不当作全桌面回归结论。

## 隔离WPS整链路结果

使用Xephyr私有显示、私有会话总线与Fcitx、**包内GUI/Agent/插件**、临时配置及合成DOCX；回环假Ollama，不使用真实Key或云模型。锁屏/桌面服务由测试fixture合成，**并非用户实际会话服务**。插件maps指向已解包载荷，Bridge与Fcitx前端同owner；同环境实际Qt宿主3/3通过。

首次预定10次操作保留完整分母：第1–5、7、8、10次共**8次Capture READY、8次COMMIT_SENT，并在截图观察8处正文替换**；第6、9次因 `PRIMARY_REVISION_UNCHANGED` 在1200ms取词预算结束，尚未进入Fcitx Capture，没有提交。不能报告为10/10，也不能把已进入Capture的8/8冒充端到端成功率。这8次未观察到NO_CONTEXT，不足以证明历史真实会话问题完全修复；不得与前轮真实会话7/10合并分母或推断统计改善。

坐标与格式存在明确限制：提交后行距/字号发生变化，最初5次实际选中的是第2/3/4/6/7行，并非轮次编号行；中途按截图更正坐标，第10次选中第8行。部分英文替换吞并了后续空格，**未认证原格式保留**。第6、9次失败不重试、不删除。额外第11、12次原拟验证默认No，但坐标失准导致取词超时，均未进入确认框，故只能记录为**2次取消用例准备失败**，不能称本轮WPS默认No UI复测通过；默认No/一次提交仍由既有自动回归覆盖。

全会话合计8次Capture/8次假模型完成/8次发送、4次取词超时；中文和单步撤销本轮未测，历史中文撤销失败仍未关闭。COMMIT_SENT只代表桥接发送，截图证明有限可见变化，**均不等于宿主ACK、原子替换或单步撤销**。下一步应先在实际安装/加载新载荷后复测原上下文可用性，再把PRIMARY取词/坐标准备与中文撤销分别定位；本轮不追加其他生产修复。

## 包身份、安装门禁与清理

| 载荷 | SHA-256 / 状态 |
| --- | --- |
| WPS实际验证的deb | `3afb41900ad6c18f5654314b855ce4ce6327b81ad17292c5cf79a5d6370c2b3e`，临时保留为 `/tmp/ai-selection-shared-validated_0.1.15_amd64.deb`。 |
| 最终重建deb | `569cba55b052b94d0a89ca1453065f530fd9801fcbd6d47bd5c9aff29ef69683`，`/home/wzx/ai-selection_0.1.15_amd64.deb`。GUI/Agent与WPS验证包逐字节相同，插件.text逐字节相同，但插件全文件不同，不称为同一载荷。最终插件另作实际Qt宿主和私有Fcitx重启验证，结果见资产日志。 |
| WPS包插件 | `c38b7e5bc90cee8eb7fee59c9ff6c2820d6e3ecc68e892192157da104ef887cb`。 |
| 最终包插件 | `261a2be15df7b49a8dbd33116b0e2f1fbfd1c330395500e949cd4e476eb11ac0`。 |
| 当前系统插件 | 仍为旧 `f20ca02fbad62dd447c3bcf2df81773d398b722fbd02ad7ce89dc690f969eb5e`，不能标为共享生产版已安装。 |

`sudo -n`需要密码；正常Polkit安装尝试75秒未完成授权，退出124，**没有完成安装**。用户Fcitx3344（12:16:20启动）及AI后台3153（12:16:19启动）均未重启。待用户执行 `sudo dpkg -i /home/wzx/ai-selection_0.1.15_amd64.deb`，并自行重启Fcitx及AI划词，再进入实际会话安装验收。本轮包的最后证据/文档补录晚于构建，以Git仓库材料为最新，不声称这些补录已进入既有源码包。

验证关闭WPS时明确选择不保存，合成DOCX与初始副本cmp一致；本轮私有WPS/GUI/Fcitx/WM/Xephyr均已退出，没有改用户真实文档或模型配置。私有总线自动激活portal/gvfs时的FUSE权限警告不是用户系统挂载成功证据，也不据此放宽会话权限。

## 证据索引

仓库资产：[本轮证据](assets/fcitx-shared-bus-integration-20261103/manifest.json)、[逐次WPS结果](assets/fcitx-shared-bus-integration-20261103/wps-rounds.jsonl)、[内容过滤事件](assets/fcitx-shared-bus-integration-20261103/safe-events.jsonl)、[原生2001次](assets/fcitx-shared-bus-integration-20261103/native/manifest.json)、[专项](assets/fcitx-shared-bus-integration-20261103/bridge-guards.log)、[Qt宿主](assets/fcitx-shared-bus-integration-20261103/qt-package.log)、[私有重启](assets/fcitx-shared-bus-integration-20261103/qt-restart.log)、[最终包Qt及重启](assets/fcitx-shared-bus-integration-20261103/final-package-qt.log)与screenshots目录。仅合成材料截图，普通日志不包含正文/凭据/目标身份。原始临时构建日志在 `/tmp/ai-selection-shared-buildpackage.log`、`/tmp/ai-selection-shared-package-recheck-ctest.log` 和 `/tmp/ai-selection-shared-buildpackage-rechecked.log`，临时文件不是长期唯一事实源。
