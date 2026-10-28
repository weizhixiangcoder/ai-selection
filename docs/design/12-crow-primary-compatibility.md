# 12 Crow启发的PRIMARY兼容取词修复

**0.1.11交互覆盖**：以下0.1.9验证及逐选区确认是历史记录。用户最新批准连续使用后，改为首次默认No风险同意并持久化、设置可撤回、关闭兼容即清除同意，后续面板非阻塞提示；控件隐私仍未核实、取词及请求安全守卫不变。见[15章](15-continuous-compatibility-capture.md)与D17/ADR-028/T33。

日期：2026-10-27；版本：0.1.9。背景研究保留在`docs/research/crow-translate-selection-analysis.md`，固定Crow源码提交与原对照不改写为修复后的证据。实现决策见ADR-025，调用链见D14，验收见T30。

## 根因与改造

默认Firefox会更新PRIMARY，但不一定提供可关联的AT-SPI文本对象。旧实现虽已有可用的XCB读取器，却要求安全AT-SPI资格先通过，导致两条路径共同失败。借鉴Crow的Linux PRIMARY思路，复用独立实现的读取器，在接口缺失白名单下独立取词；不是引用Crow库、复制其源码或模拟Ctrl+C。

- `contracts.*`：共享兼容错误白名单，代理/探针使用同一判断，其他错误默认拒绝。
- `agent.*`：`requestPrimary`统一传输及返回守卫，兼容结果`primary-compat/privacy_verified=false`，明确隐私拒绝不得降级。
- `featurepreferences.* / featuresettings.*`：默认启用兼容，可关闭为严格模式；保存策略立即使旧会话失效。
- `controller.*`：兼容选区发送任何模型前默认No确认，当前选区内只确认一次，关闭/重选/策略/锁屏重置；接受后仍受原有敏感与云上传策略约束。
- `logging.cpp`：固定方式值增加`primary-compat`；不新增正文、路径、标题或凭据日志。

PRIMARY仍必须有本次revision和时间戳、同源或子进程PID、新鲜owner、有效UTF-8、≤160KiB、非INCR，并保持原1200ms截止、锁屏/隐藏/来源/候选守卫。AT-SPI主动基线和安全PRIMARY路径保持。替换/插入不启用。

## 风险与使用

缺失AT-SPI时，应用**无法核实控件是否敏感**；`privacy=Normal`不等于控件隐私已验证。用户可先查看本地引用并拒绝模型处理，严格隐私部署应关闭“启用PRIMARY兼容取词”。不能承诺所有应用、所有密码控件或没有PRIMARY的画布/PDF/WPS均可用。已识别的密码、未知角色和失效拒绝不能被兼容设置绕过。

安装新包后须退出旧托盘实例再启动，设置激活不会替换已驻留的旧二进制。不改用户浏览器配置或自动同意WPS许可，不使用真实Key/真实模型验证。

## 验证记录

所有桌面测试仅使用私有Xephyr、私有D-Bus和合成材料；宿主程序/产品代理/控制器真实运行，锁屏服务是替身。最终结果如下，不能扩大为五类应用认证或真实模型质量验收。

| 验证项 | 最终结果 | 证据边界 |
| --- | --- | --- |
| Debug完整CTest | **10/10 PASS**，56.62秒，隔离桌面54.90秒 | 含控制器确认/取消/失效、严格模式、明确密码拒绝及3轮代理/锁屏生命周期 |
| 设计一致性 | **34/34 PASS** | 30组验收目录、35条需求；不等于功能全部完成 |
| 英文资源 | **164 finished，0 unfinished** | 兼容开关、风险说明和确认提示均有英文；界面回归通过 |
| Deepin Editor 6.5.52 | **PASS** | 双击、拖选实际取词→XRecord/产品代理/控制器→40×40入口，Esc关闭 |
| Firefox ESR 140.10.2esr-1~deb13u1，默认profile | **PASS**，探针方式`primary-compat` | 不强制无障碍；双击/拖选完整可见入口，Esc关闭，合成密码手势无入口 |
| 同版本Firefox，显式强制无障碍 | **PASS**，探针方式`atspi` | 与默认profile分开执行，确认原AT-SPI路径保留 |
| Deepin Terminal 6.5.35.2+scos1 | **PASS**，探针方式`primary` | 双击/拖选完整入口与Esc关闭，不把安全PRIMARY等同未核实兼容路径 |
| WPS 12.1.2.28080.AK.preread.sw | **BLOCKED** | 临时HOME的首次许可/隐私弹窗；未自动同意、未进入文档、不能标为修复 |
| Deepin Reader 6.5.56 | **FAIL/未解决** | 合成PDF的31个坐标尝试未取得有效新鲜选区，探针结果集合`FRESH_SELECTION_UNAVAILABLE`；未完成产品入口验证，不能推断所有PDF均不支持 |
| 原命令Debian构建 | **PASS**，退出0 | `dpkg-buildpackage -us -uc -j8`，包内非桌面CTest **9/9 PASS**，设计 **34/34 PASS** |
| 主deb内产品二进制复测 | **PASS** | 解包到临时目录，不安装；包内GUI/agent对默认Firefox双击/拖选、Esc及合成密码负例通过，辅助探针/夹具来自构建目录而非安装包 |
| Python语法、`git diff --check` | **PASS** | 仅检查相关脚本及补丁，不引入新格式化工具 |

测试迭代中曾出现一次冷启动AT-SPI范围基线用例失败，重跑后最终全套通过；本轮未修改该基线算法，仍需持续稳定性验证。默认Firefox的原始失败、改造后的探针成功和完整产品入口分别留存，不能用后者抹去WPS/PDF缺口。不声称300ms P95、混合DPI、真实DDE锁屏或真实模型输出已验收。

产物为项目父目录`ai-selection_0.1.9_amd64.deb`及dbgsym/native源码包；主包已核对Package/Version/Architecture为`ai-selection/0.1.9/amd64`，`usr/bin`只有`ai-selection`和`ai-selection-agent`。未安装、未停止用户旧实例、未读取用户文档/真实选区、未使用真实Key或真实模型。native源码包既有VCS归档与许可证风险未在本修复中处理，不对外分发；测试后的文档记录以`dpkg-buildpackage -F -us -uc -j8 -nc`刷新完整归档，不改变产品二进制逻辑。`-nc`默认仅构建二进制，显式`-F`才同时刷新源码归档。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DSELECTION_ENABLE_DESKTOP_TESTS=ON
cmake --build build -j2
ctest --test-dir build --output-on-failure
python3 docs/design/validate_design.py
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host editor --host browser --host terminal --hosts-only --browser-a11y default
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host browser --hosts-only --browser-a11y forced
dpkg-buildpackage -us -uc -j8
```

WPS/PDF负例单独执行：`python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host wps --hosts-only`及相同参数的`--host pdf`，均非零退出，如实记为阻塞/失败而不是跳过后PASS。Firefox默认与强制模式、Debug完整回归、包内产品二进制均分别验证，`--hosts-only`不计作完整CTest通过。
