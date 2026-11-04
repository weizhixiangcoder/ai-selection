# 点击时写回与密钥环验证（2026-11-04）

## 范围与结论

按用户已确认的[25章](../design/25-current-writeback-keyring.md)实施。UOS AI 本地参考为
`plugin-fcitx/fcitx5/uosai.cpp:344` 的 `lastFocusedInputContext()/hasFocus()/commitString()`，
以及 `src/wordwizard/gui/aiquickdialog.cpp:931` 的提交入口。本项目复用机制而非引入整个项目。
精确 WPS Writer 改为提前预检接口/固定 owner、确认并恢复原 host 后提交时选择 IC；普通
应用仍保留 Capture/Check/Commit UUID 租约。API Key 改用 libsecret/Secret Service。

**有限机制验证通过，不是安装后完整产品验收。** WPS 四次精确选区替换通过；单步撤销
四次均不完整，仍未解决。无原 DOCX/选区认证、无宿主 ACK，不提供已认证独立插入。

## 测试与审查

| 检查 | 结果 | 证据/边界 |
| --- | --- | --- |
| UI 掩码先红后绿 | Normal→Password 红测试复现；设置最终 28/28 | `/tmp/ai-selection-settings-red.log`、`/tmp/ai-selection-approved-controller.log` |
| owner 查询后发送前守卫 | 两个新增用例先失败，再通过 | `/tmp/ai-selection-send-guard-red.log`、`/tmp/ai-selection-send-guard-green.log`；取消/来源失效不发送 |
| Agent 事务轮询竞态 | 六个新增场景先失败；最终 Agent 82/82 | `/tmp/ai-selection-agent-poll-red-test.log`、`/tmp/ai-selection-approved-writeback.log` |
| 非桌面 CTest | 12/12，17.42秒 | `/tmp/ai-selection-approved-final-ctest.log`；包含密钥环迁移/失败/endpoint冲突与 Bridge 生命周期 |
| 设置专项 | 28/28 | 私有已解锁 gnome-keyring、临时配置和合成 Key，不读取用户密钥 |
| 写回 Controller 专项 | 18/18 | `/tmp/ai-selection-approved-writeback.log`；确认、迟到消息、unknown、断连等 |
| 真实 Fcitx + Qt | 通过 | 同日志；替换、撤销、密码拒绝、CLIPBOARD保持及私有Fcitx重启 |
| 完整 Controller | 87通过、1失败、4跳过 | `panelReferenceExpansionAndRetryAfterTaskFailure` 的技能宽度断言失败；未修改无关布局来凑通过 |
| 设计一致性 | 70/70 | `/tmp/ai-selection-approved-design-final.log` |

独立审查修复了旧定时器跨事务、重复 poll 误结束在途提交、owner异步查询后未复核host、
保存另一endpoint误删旧凭据四类问题。密钥环调用当前同步；写后回读失败可能已经变更记录，
清除不是跨存储事务，锁定/拒绝解锁仍缺定向桌面认证，不能声称所有故障已覆盖。

## 真实 WPS 最小验证

仅 Xephyr/私有 D-Bus/Fcitx/KWin/临时 HOME 中的独立合成 DOCX，使用正式 Bridge 与
FcitxWriter，无旧探针源码注入。正式 GUI/Agent 观察到 Writer 取词与 capability=true；
实际提交通过临时 FcitxWriter 客户端，不经过模型和最终产品确认按钮，故不是完整 UI 链路。
客户端使用 owner 查询后的最终 active host 守卫。构建目录二进制散列见资产
`artifacts.json`，客户端及源码版本散列见 `source-artifacts.json`；不是新 deb 安装映像。

证据目录：[current-writeback-keyring-20261104](assets/current-writeback-keyring-20261104/summary.json)。

- 初始探索批：三次选区提交都返回 COMMIT_SENT，但原先“只替 AlphaXX”的精确全文断言
  为 0/3；其中首次保存快照无变化、后两次正文变化。不得删除首次失败或改算成功。
  实际 WPS 双击 PRIMARY 包含尾空格，后两次原断言错误；首次无变化根因不作确定归因。
  同批另一次无选区插入的合成探针通过，但不代表产品新增独立插入入口。
- 前置 run1 因显示启动准备失败而中止，未发提交；这是准备失败，不计入成功分母。
- 重新独立固定批：先读取隔离 PRIMARY，实际四次均为 `AlphaXX `（含尾空格），按完整
  实际选区生成预期；每次只发一次 CommitCurrent，不重试，等待保存3.103–3.255秒。
  ASCII两次、中文两次，COMMIT_SENT 4/4、保存后全正文精确替换 4/4，NO_CONTEXT 0/4。
  两批分开保留，不能将后批4/4掩盖早批失败或宣称稳定性100%。
- 后批单次撤销 0/4完整恢复，撤销两次 4/4恢复。部分首字符会残留，说明 WPS 编辑撤销
  粒度未认证，不能用 Qt 单步 undo 正例替代 WPS 验收。
- `model-audit.json`：模型请求0；`cleanup.json`：隔离进程无存活，主会话 GUI/Agent/Fcitx
  PID及启动时间前后一致，未重启用户服务。未读用户 CLIPBOARD、真实密钥或真实文档。

## 交付与下一步

`dpkg-buildpackage -us -uc -j8` 已通过（包内 CTest12/12、设计70/70）；源码包显式排除
不属于项目的本地工作区文件。最终二进制包为 `/home/wzx/ai-selection_0.1.15_amd64.deb`。
安装前后散列与新服务加载仍待管理员安装后核对；`sudo -n true` 返回需要密码，当前未安装，
不应未经用户操作重启正在使用的输入法或应用。

安装后先核对 Bridge 的 CommitCurrent 签名，再在独立合成 DOCX 走真实结果面板确认/写回
链路，另记长程失败分母；不调用真实模型或写用户文档。原子替换、单步撤销、独立插入及
完整界面回归失败仍是后续缺口。当前完成的是本次批准兼容机制和密钥环改造，不是全部PRD。
