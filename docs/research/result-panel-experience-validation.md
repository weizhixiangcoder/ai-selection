# 结果面板体验改进验证（2026-10-30，0.1.13）

## 范围与证据边界

基线`867bca8`，用户批准按差距审查下一步改善面板与常用交互。对应[19章](../design/19-result-panel-experience.md)。本轮不修改取词/Agent/Fcitx桥接，不读取真实Key，不请求真实模型，不操作用户文档。隔离Qt窗口及本地假模型证明请求和交互，不认证真实模型质量或WPS写回。

## 先红后绿

- 新增控制器用例先因`resultSkill/resultTranslationTarget/resultPolishTone`缺失失败两项；实现后参数进入请求、任务隔离、追问、失败重试及生成/提交在途禁用通过。
- 新英文目录测试先因新增“英语”仍显示中文失败，补齐ResultPanel翻译并保留中文技能ID。
- 复制反馈测试先因状态仍为“已完成”失败，补齐剪贴板成功提示；正文及空白保真仍按原测试验证。
- 菜单关闭独立用例先红后绿，测试不抢焦点、原关闭信号、更多与拖拽；实际英文目录另由`interface-tests`验证，不仅依赖测试翻译器。
- 隔离生产控件截图发现技能下拉显示省略号、英文问答框被挤到一行：分别补充宽度和输入高度红测，再修正本地化宽度、窗口尺寸、短建议文案和滚动内容。首次问AI隐藏空回答及结果操作另有红测；发起请求后才显示，避免初始空白挤压输入。不能只用“控件存在”的测试代替视觉检查。

## 构建、回归与安装

首轮完整Debug：11/11，93.35秒。中间尺寸修改后的回归有一轮10/11，AT-SPI `changedNonemptyRange`与`overlongSelectionsReturnContentFreeReason`返回POLICY_BLOCKED，保留原失败记录；未修改取词实现或放宽断言，最终复验另记。旧0.1.12的WPS20+20不作为本轮界面验收成绩。

最终代码完整Debug：11/11，97.17秒；其中Controller54/54、UI15/15、英文4/4、Source84/84、Agent67/67。设计55/55、38需求/39验收组，`git diff --check`通过。独立审查无阻断；已修正尺寸问题、按建议在内容布局构造完成后设置滚动容器。跨屏实时重排与真实事务期间点击仍不是本轮全面验收声明。

使用现有生产`ResultPanel`与合成文本生成临时截图，人工检查中文翻译和英文问AI均460×560基准；英文首次问答不显示空回答、输入和发送可见，短建议不截断。截图为offscreen控件检查，不冒充DDE真实宿主视觉验收。

完整deb首次构建期间仍有后续视觉修正，因此初包不用于安装/交付。最终执行`dpkg-buildpackage -b -us -uc -j8`完整清理重建（非`-nc`），退出0；包内10/10、3.31秒，设计55/55。最终包`/home/wzx/ai-selection_0.1.13_amd64.deb`通过正常Polkit认证安装，退出0；`dpkg-query`为0.1.13，`cmp`核对系统GUI/Agent与包成员完全一致。

SHA-256：

| 对象 | 散列 |
| --- | --- |
| 最终deb | `2a27c1445f505e2a57dd6d955829f2a405f55c5778f8c4c1852cbb5fb2c84251` |
| GUI | `e45b81144b2347444ee46971ecf1c5d90872766e799067fa0acee004a946bc5a` |
| Agent | `9a035b2a29589fcd3c3137b69877de409dff61ffeb6ed3e498e4ad6fd3087922` |

安装版检查在Xephyr隔离显示、私有总线及空临时配置下执行`/usr/bin/ai-selection --version`、`--diagnostic-only --settings --quit-after-ms 1200 --debug`：版本0.1.13，GUI启动/定时退出0，无模型请求或正文。退出后仍记录既有`AGENT_PROCESS_ERROR`（子进程清理），不声称日志完全无错误，也不在界面任务中修改代理退出逻辑。

最初两次临时检查脚本中版本查询不在限定总线上，启动了临时portal，导致临时目录清理失败；两次应用本身退出0。脚本修正为版本查询和启动检查都在限定私有总线，最终脚本整体退出0。这是验证脚本修正，不是产品代码修复。

没有退出用户正在运行的旧版后台、重启WPS/Fcitx或操作真实文档。用户需在托盘退出旧AI划词后重新启动，安装本身不会替换内存中的旧界面。本轮安装检查不是真实WPS取词/写回或真实云端质量验收。安装后的证据文档补记没有改变已验证二进制；deb内说明是构建时的版本，源码记录为最新验收事实。

## 复验入口

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DSELECTION_ENABLE_DESKTOP_TESTS=ON
cmake --build build -j4
ctest --test-dir build --output-on-failure
python3 docs/design/validate_design.py
dpkg-buildpackage -b -us -uc -j8
```

隔离桌面用例依赖已有Xephyr及父Xorg显示；不得用真实用户选区替代合成夹具。

## 剩余差距

本轮不是网页原型逐像素还原，仍保留原生窗口。更多语言/源语言、设置分类、Writer认证替换和独立插入、自动端云回退、持久化历史、第13.7节增强重新生成、真实模型质量和全面兼容/性能验收不在本轮交付声明。
