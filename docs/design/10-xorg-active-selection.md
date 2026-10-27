# 10 Xorg 主动取词与兼容边界（0.1.7）

## 目标与实现

2026-10-27按用户再次确认，仅聚焦DDE/Xorg，保持C++17/Qt6/DTK6；不新增Wayland后端，不引入Electron或模拟复制。selection-hook仍只参考X11原生方案，不直接依赖其源码或二进制。

旧实现优先新鲜AT-SPI事件，只在PRIMARY同时新鲜时主动点命中；“应用可查询选区，但不发事件也不更新PRIMARY”会失败。新增路径：

1. Agent按下时，在来源/隐藏/会话守卫之后，将candidate、PID、原始按下单调时间和根坐标送入AT-SPI线程。
2. 有界点命中同源安全Text控件，校验到APPLICATION的祖先链；只缓存对象引用及范围，0个选区记为-1/-1。此时不调用GetText，不读取旧选区正文、全文或其他控件内容。
3. 释放后保持60ms去抖、80ms重试与固定1200ms截止。优先新鲜事件；其次有新鲜PRIMARY时使用既有安全点命中；两者均无时，只允许同candidate/原始时间且同一对象的范围发生变化，再读该单一范围。读取后范围仍须一致。
4. 密码/未知/失效对象、身份/会话变更不得后备绕行；取消、完成、开关/策略变更和线程退出释放基线。PRIMARY仍须新revision、时间戳、XRes身份及安全AT-SPI表面；不改成无条件独立读取。

异步基线不保证赶在宿主处理按下之前；建立失败、选区已经更新、跨控件拖动、相同范围重复选择都可能没有新证据。这是保守失败，不是全部文本兼容方案，也不授予回写能力。

## 源码与诊断

- `src/selection-agent/accessibility.*`：Baseline/Changed读取模式，生产接口beginCapture/cancelCapture/capture，测试专用事件退订与基线完成通知仅在SELECTION_TEST_PROBE编译。
- `src/selection-agent/agent.cpp`：按下建立基线、生命周期清理、结果仍经原前台/代次/截止检查。
- `src/selection-agent/primaryselection.*`：将无owner、revision未变、时间戳陈旧、PID不可得/不匹配细分为固定原因码，不输出owner、路径、标题或正文。
- `tests/integration/active_selection_tests.cpp`：私有Qt夹具中取消事件订阅、不提供PRIMARY资格，调用真实主动取词实现；这是模拟“无事件/无PRIMARY资格”的底层回归，不是产品在任意真实宿主中的兼容认证。
- `tests/integration/real_host_checks.py`：临时Firefox默认不强制无障碍；显式`--browser-a11y forced`保留0.1.6对照条件。终端预置选择坐标移到另一处，避免把先前已经选择的同一词误当成新选区；没有新revision的重复选择仍是已知失败边界。

`capture.atspi.baseline`区分基线是否可用，`capture.atspi.active`区分主动查询；`A11Y_TARGET_UNAVAILABLE`表示预算内无可关联AT-SPI应用，`SAFE_TARGET_UNAVAILABLE`表示有应用但没有安全Text命中。不能只看XRecord或PRIMARY就绪即断言可取词。

## 验证与剩余问题

- 已执行最终Debug构建、完整CTest **9/9 PASS**（46.20秒）；其中主动查询7个测试场景覆盖空/非空范围变化成功及旧范围、跨控件、candidate/取消、密码、原始时间不匹配和禁用拒绝。设计校验 **32/32 PASS**，Python语法与`git diff --check`通过。
- **默认Firefox失败已复现**：私有Xephyr/DBus、临时profile与本地合成页，未强制无障碍，结果`A11Y_TARGET_UNAVAILABLE`。本测试条件下未找到可关联应用；不把它等同用户所有浏览器的唯一根因，也不把强制基线通过说成默认通过。
- 最终对照测试：Deepin Editor、显式强制无障碍的Firefox、Deepin Terminal分别实际读到合成选中文字，双击/拖选经XRecord→产品代理→控制器出现40×40入口；Firefox密码框无入口。终端首次对照发现预置手势与目标是同词重选、无新revision，改为另一处预置选区后独立复测与三宿主联合回归通过；不放宽新鲜度规则掩盖此限制。锁屏服务仍为替身，不升级为真实DDE或五类应用认证。
- WPS首次许可/隐私弹窗与Deepin Reader安全Text表面问题仍沿用09章未解决结论，本轮未自动接受协议或修改用户配置。Chromium系列尚无本轮证据。
- `dpkg-buildpackage -us -uc -j8`退出0，包内默认非桌面CTest **8/8 PASS**，设计 **32/32 PASS**。产物`../ai-selection_0.1.7_amd64.deb`的Package/Version/Architecture已核对，`usr/bin`只有两个产品程序，没有安装测试探针。未安装包、停止用户助手或调用真实模型；native源码包既有VCS归档及未定许可证风险仍在，禁止分发。
- 生成证据：`/tmp/ai-selection-active-ctest-final.log`、`/tmp/ai-selection-active-design.log`、`/tmp/ai-selection-active-default-browser.log`、`/tmp/ai-selection-active-forced-hosts-final.log`、`/tmp/ai-selection-active-terminal.log`及`/tmp/ai-selection-active-package.log`；日志为本机可再生成结果，不作为运行依赖或纳入Git。

复测命令（均在私有显示，仅操作合成材料）：

```sh
cmake --build build -j4
ctest --test-dir build --output-on-failure
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host browser --hosts-only
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host editor --host browser --host terminal --hosts-only --browser-a11y forced
python3 docs/design/validate_design.py
dpkg-buildpackage -us -uc -j8
```

默认浏览器测试失败必须保留，不能改为静默跳过/通过。后续优先调查实际浏览器的AT-SPI暴露与正常后台启动时序、WPS/PDF的安全表面；若要加模拟复制兼容模式，须另行确认并修改现有安全设计，不属于此次变更。
