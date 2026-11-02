# 安装后 WPS 写回复核与焦点恢复最小切片

日期：2026-11-02；Xorg / WPS Writer DOCX / Fcitx5。只操作 `/tmp/ai-selection-writeback-e2e/installed-validation.docx` 合成材料、独立临时配置和回环固定输出模型，不使用真实 Key 或用户文档。

## 1. 用户安装的切片确实生效，但仍有失败

安装版 GUI SHA256：`44d0dc1ae45225640aa46583ca4006770a65cef5d44269af5ac23df3c6bb9ef2`；Agent：`acffb3a12fb7eb3f8daf5ff0ea4b7fc9df3ff7ff0f13e26ad814934275ae618e`，两者均与上一轮 deb 成员一致。deb SHA256：`e0e4af684088a13c2befca08c4c6f43bd20aa65937c1a4dedb24fc6931fc05d6`。运行命令来自 `/usr/bin`；现场 `/proc/PID/exe` 只读链接被权限拒绝，未绕过该限制，以进程命令行、产品启动日志及文件散列交叉记录。

`round-installed.log` 显示 PRIMARY 取词、能力协商及完整模型输出通过。较早一次长操作超出5分钟，不作为新鲜租约证据；之后约12秒完整的新鲜操作仍 `TARGET_CHANGED`，不能全部归因于TTL。`installed-trial3-focus.log` 捕获确认窗 → 0 → 错误恢复结果窗，Agent 最初 active guard 正确拒绝。不能将旧“未安装”的状态沿用至本轮，也不能因为安装成功就宣布写回通过。

## 2. 先调查，再做最小改动

Qt6.8.2 上游 `qt/qtbase` 的 `src/plugins/platforms/xcb/qxcbwindow.cpp` 中 `QXcbWindow::requestActivateWindow()` 对 `!m_mapped` 仅设置 deferred activation；外部 `QWindow::fromWinId` 包装在本场景不能作为可靠激活手段。尝试该方法时一次现场成功，但私有回归仍出现活动窗口0；保留这些失败，不扩大可信窗口。

最终只改 Controller：Yes pressed 时确认本应用拥有 native active → 确认返回后原面板/会话/选区/能力重验 → 当前 active 只可为本应用、刚确认窗口、冻结 host 或此确认后的0空窗 → 关闭确认框及结果窗 → 与 Agent 一致的 XCB `_NET_ACTIVE_WINDOW` 消息请求原 host → 延迟约200ms发送一次原提交。

若第三应用已激活，不发恢复请求；缺失/异常 X11 属性不按0空窗放行。0只允许恢复请求，Agent 最终 active/来源双身份/原IC/Bridge Check/锁屏/隐藏守卫完全不改。日志只有固定原因码与请求布尔，不输出文本、token、Key、窗口ID或路径；`focus.request success` 不是实际焦点成功。

## 3. 可重复的合成回归

新增 `--focus-only`：私有 Xephyr、私有 D-Bus 和 KWin，独立进程合成宿主；检查 Yes 后冻结 host 实际成为 active、200ms单次提交，以及默认No/取消、确认失效、第三窗口切入不抢焦点。程序化 Qt 确认只是隔离状态测试，不冒充人工鼠标/WPS验证。

有缺陷的恢复调用移除后，保留其余日志与状态，确认正例实测 active=0、预期原 host，5通过1失败；恢复调用后6/6通过。原先仅监听 ClientMessage 的用例无法证明实际焦点，已改成实际 `_NET_ACTIVE_WINDOW` 加固定请求诊断联合检查。早期 Qt 包装失败和一次抓图空窗口导致的测试阻塞不计成功。

```sh
python3 tests/integration/run_desktop_checks.py --build build --focus-only
python3 tests/integration/run_desktop_checks.py --build build --writeback-only
ctest --test-dir build --output-on-failure
python3 docs/design/validate_design.py
```

## 4. 真实源码产品结果

18:17:48（本地时间）`round-xcb-final.log` 记录完整产品 UI → 合成模型 → 默认No确认 → 主动Yes → `COMMIT_SENT`。`xcb-final-after.png` 独立观察 Alpha 段原选区被“替换验证结果”替换，不是 Bridge 直调。之前 Qt 包装版本17:38:53也曾可见替换，但不替代最终 XCB 实现验证。

随后在该临时文档执行一次原生 Ctrl+Z，`xcb-final-undo.png` 只剩部分提交文字，并未完整恢复原选区，因此**原生单次撤销未通过**；不伪称原子替换、宿主ACK或完整undo。另有一轮取词成功但 Fcitx 能力不可用，不记写回正例。截图和合成正文留在临时目录，不提交整桌面图或正文日志。

## 5. 最终回归、打包与安装

最终完整构建退出0；焦点专项连续两轮各6/6；Agent69/69、Controller写回18/18、真实Fcitx5+Qt合成宿主的替换/undo/密码拒绝/CLIPBOARD哨兵不变通过；设置28/28、当前启用的非桌面CTest11/11、设计59/59通过。Python语法及 `git diff --check` 通过。私有显示关闭后有既有XIO清理输出，但设置runner退出0，不将其隐藏。独立只读审查无阻断；它们不替代真实WPS的完整撤销或全量桌面套件。

`dpkg-buildpackage -b -us -uc -j8` 完整二进制构建退出0，包内11/11、设计59/59；使用 `-b` 避免把既有未知未跟踪文件打进本轮源码归档，未读取/删除/加入该文件。包：`/home/wzx/ai-selection_0.1.15_amd64.deb`，SHA256 `949ef5fdf45d0b1aeeff643528a1b393c9813a07f7a71273462e28ed92b71311`。版本沿用用户设置的0.1.15，不擅自调整。正常 `pkexec dpkg -i` 90秒未获管理员认证，退出124；因此系统GUI/Agent仍是上一安装包，不能把本轮包称已安装。

本轮解包GUI SHA256：`6b798c941f4f6e0cbcc148c694ed42bc6c6f7ae2e70920621b2b448f5871344f`；Agent：`4642014bb2cdd8866b0310a5a799805ac1204f3f3173af130e523f303e7a6f3b`。它们已启动并于18:49:05完成一次 `COMMIT_SENT`，`xcb-payload2-after.png` 及取消遗留认证窗后的 `xcb-payload2-clean.png` 独立观察到末段选区替换；但18:47:03的另一新鲜选区遇到 `FOCUS_TIMEOUT`，按守卫保守拒绝。该拒绝意味着在预算内未通过焦点/Bridge条件，不足以单凭其原因码确认宿主IC或窗口管理器的唯一根因；现场还有本轮认证遗留窗，已取消清理，不把随后新选区正例当旧事务重试或抹去失败。不宣称解包包稳定全通过。安装必须正常管理员认证，不重启系统Fcitx，也不使用密码或凭据绕过。

当前用户安装的是本轮修复前切片；本轮新包尚未安装验收。不得把此前源码或解包正例填写成安装版E2E通过。

本轮产品/Agent、假模型与私有显示已停止；临时DOCX关闭时选择“不保存”，与打开前副本 `cmp` 一致。WPS云后台与系统Fcitx未停止。最终文档在包构建后补记发布版/认证/清理事实，二进制未再改动；包内文档为构建时版本，以仓库最新记录为准。
