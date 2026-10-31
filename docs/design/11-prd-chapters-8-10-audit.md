# 11 PRD 第8/9/10章核对与补齐

成绩时间点：下文0.1.15的Controller 55/56为本轮早期记录；末轮当前源码Controller运行60秒超时未完成，完整CTest仍11/12且停在AT-SPI夹具初始化。早轮失败与末轮未完成分别记录，不视为全量验收。

日期：2026-10-27；源码版本：0.1.8。输入为项目内原始DOCX正文（不是目录），不修改需求快照。

2026-10-31更新：0.1.15配置窗口按D24/R40/ADR-034/T41实现，见[20章4.4节](20-prototype-visual-alignment-draft.md)。五导航为“AI划词 / 唤醒与兼容 / 技能管理 / 模型配置 / 隐私与数据”，880×640、最小700×500、左190，各页独立滚动及固定反馈footer。PRIMARY兼容开关与风险同意整体在隐私页，唤醒页放自动说明/Fcitx/日志/恢复/退出；隐藏恢复是底部应用/保存才提交的草稿。设置专项13/13、三档缩放各13/13、非桌面11/11、设计57/57和包内11/11通过；Controller55/56、完整Debug11/12未全过，最终边界见验证记录，不把专项或旧“配置已实现”认定为新窗口全量验收。

后续状态：本文保留0.1.8章节核对。0.1.9默认Firefox已通过独立PRIMARY兼容路线的真实产品入口验证；此路径控件隐私未核实、发送模型前需确认，可关闭。WPS/PDF及其余未完成项保留，当前证据见[12章](12-crow-primary-compatibility.md)，不要继续将下表历史默认Firefox失败当作当前结论。

## 结论与范围

**三章尚未全部完成，不能作为完整首版验收。** 原0.1.8切片完成不依赖宿主编辑事务的缺项，保留失败关闭原则。第8.10、10.4的“设备隐藏”按用户已确认的“对此应用隐藏、设置逐项恢复”实施；8.11旧配置能力由本轮D24重组，不扩展其真实能力。原0.1.8不接输入法的范围后来由D16限定Fcitx兼容提交覆盖；本次仍不新增输入法取词、Wayland、OCR或任意可执行插件。

实现、合成回归、真实应用验收是三个不同状态。下表“已实现”不等于五类宿主、混合DPI、真实模型质量或屏幕阅读器已验收。

## 逐项核对

| 章节 | 核对结论与本轮变更 | 实现及验证归属 | 状态 |
| --- | --- | --- | --- |
| 8.1 文本选区识别 | 原有AT-SPI优先、受限PRIMARY后备、缺事件范围基线；拒绝空白/标点/密码/未知/隐藏/禁用；5001–20000显式确认前5000字截断；本轮补>20000固定错误与提示，超大原生范围读取前拒绝 | `accessibility.cpp`、`agent.cpp`、`contracts.cpp`、`controller.cpp`；active-selection/feature-preferences/desktop-guard | 部分完成：默认Firefox、WPS、PDF仍有取词缺口 |
| 8.2 AI入口 | 原有40×40圆形入口、点击展开、屏幕避让、外部点击/重选/滚动失效；新增160ms淡入缩放及不抢键的全局Esc关闭 | `selectionanchor.*`、`x11gesture.*`、`agent.cpp`；scope-ui/x11-gesture/desktop-guard；真实宿主入口另测 | 已实现，混合DPI与真实DDE锁屏仍待验收 |
| 8.3 菜单 | 保持初始解释/翻译/总结/扩写与更多；手柄光标/提示、边界、当前选区内位置保留；新增恰好4个默认项排序与次级技能显隐 | `selectionmenu.*`、`featurepreferences.*`、`featuresettings.*`；scope-ui/scope-controller | 已实现，真实多屏拖动待验收 |
| 8.4 解释 | 系统语言、核心含义、不确定性、背景；补“不应过度扩写”提示约束 | `contracts.cpp`、`conversation.cpp`；conversation | 请求构造已实现，真实输出质量待验收 |
| 8.5 翻译 | 保留格式、只输出译文、auto中英互译；新增中文/英语明确目标选项，避免默认自动翻译指令冲突 | `featurepreferences.cpp`；feature-preferences/conversation | 请求构造已实现，真实术语/格式保真待验收 |
| 8.6 总结 | 短文一句、长文3–5点、不得编造 | `contracts.cpp`、`conversation.cpp`；conversation | 请求构造已实现，真实输出质量待验收 |
| 8.7 扩写 | 保持原意、不编造事实、可用正文 | 同上 | 请求构造已实现，真实输出质量待验收 |
| 8.8 润色 | 新增保持语气/正式/简洁/口语/商务/学术选项，保留原意只输出正文 | `featurepreferences.cpp`、`featuresettings.cpp`；feature-preferences | 请求构造已实现；替换能力未完成 |
| 8.9 问AI | 明确选区引用、建议问题仅填入、主动发送、多轮上下文、重生成替换最近轮；新增每轮模板保存，设置改变不篡改旧轮指令 | `resultpanel.*`、`conversation.*`；conversation/scope-controller | 已实现临时会话；真实质量待验收，不声称持久历史已实现 |
| 8.10 隐藏 | 按确认语义隐藏来源应用，即刻关闭、提示、按路径持久、显示名称与路径、逐项恢复 | `controller.cpp`；scope-controller/interface | 已实现应用级覆盖，不实现账号/设备同步 |
| 8.11 设置 | D24五页分类、独立滚动/固定反馈；兼容开关同意归隐私页，隐藏恢复为可取消草稿，底部应用/保存才更新hidden_及磁盘；模型页只即时保存模型，技能页即时保存技能+隐私并tooltip提示；即时仅页内保存/删Key/日志/模型测试/结果恢复；QSettings失败恢复提交前内存快照但不承诺磁盘多文件回滚，凭据已写而配置失败清cloudKey禁云，未变更凭据则保留原云端能力；凭据同步saved不称异步 | `featuresettings.*`、`featurepreferences.*`、`controller.cpp`；原feature-preferences/interface/scope-controller；T41 | 0.1.15聚焦验证完成，完整桌面未通过，设置专项13/13通过；Controller55/56及完整Debug11/12未全过；不宣称全量成功，自动端云回退仍未实现 |
| 9.1 结果结构 | 标题、原文引用、流式正文、加载/完成/失败、主动追问 | `resultpanel.*`、`controller.cpp`；scope-ui/scope-controller | 已实现只读结果 |
| 9.2 操作 | 已有复制、重生成/重试、继续问AI；**替换/插入未实现** | `resultpanel.*`、`conversation.*`；scope-controller | 部分完成，宿主事务阻塞 |
| 9.3 显隐 | 不支持/只读目标无写按钮，模型失败隐藏复制、重生成显示重试、仍可问AI；可编辑场景认证写入缺失 | `resultpanel.cpp`；scope-ui/scope-controller | 部分完成，隐藏写按钮不等于可编辑写回已完成 |
| 10.1 基础流程 | 安全选区→入口→菜单→加载→结果→复制/追问有合成闭环；替换/插入分支无实现 | agent/controller/selectionmenu/resultpanel；isolated-desktop | 部分完成，取词兼容与写回阻塞 |
| 10.2 更多流程 | 次级技能、应用隐藏、更多设置可达；功能与管理分组 | selectionmenu/controller；scope-ui/scope-controller | 已实现 |
| 10.3 拖拽流程 | 悬停提示与光标、按下拖动、限制边界、松开保持、不改变宿主 | selectionmenu；scope-ui | 已实现，混合DPI真实桌面待验收 |
| 10.4 隐藏流程 | 更多→隐藏来源应用→当前浮层关闭→提示→该应用后续拒绝→设置恢复 | controller/agent；scope-controller/desktop-guard | 已实现用户确认的应用级版本 |

路径如无目录限定，取词位于`src/selection-agent/`，UI位于`src/ui/`，领域与AI分别位于`src/domain/`和`src/ai/`。具体设置键/安全约束见D13及结构化合同`prd_chapters_8_10`，验收映射T29。

## 本轮配置与安全约束

- 只有6个内置技能ID，默认列表恰好4个无重复、更多列表可为空且不得重叠；管理入口不可隐藏。不增加任意新技能执行器。
- 模板1–4000 Unicode标量，非法设置拒绝保存。损坏的菜单/模板恢复默认时，单独读取的隐私设置不得随之放宽。
- 上传允许默认开、逐次确认默认关，符合先前无需逐次授权的决定；用户可主动启用确认，默认为No。禁止上传时在网络前拒绝。密码/未知控件不允许通过设置解禁；疑似密钥始终禁云端，可选同时禁本地。
- 模板不能覆盖系统安全指令、读取全文或授权写入。历史逐轮保留实际模板；重试不套用后来变化的模板，输入上限仍64KiB。
- Esc只观察事件，非Esc键元数据立即丢弃，不转换为文本、不记录、不转发、不抢占宿主。XRecord不可用时使用同一区域的DDE KeyPress。运行日志等级不持久，退出重置，不记录正文、模板、密钥或路径。

## 阻塞与后续研发

1. 替换/插入需要宿主认证的身份、版本、范围/光标及原子条件事务/撤销确认。通用AT-SPI两次delete/insert没有这种保障，不得为了打勾而接入；当前所有写能力仍`unsupported`。见D07、R15/R32、T15/T16/T25。
2. 默认Firefox辅助功能未暴露、WPS首次许可、PDF安全文本面仍是已知缺口。强制无障碍Firefox通过不等于默认浏览器通过，不修改用户profile或绕过隐私。
3. 本轮不使用用户API Key、不调用外部模型；模板、模拟NDJSON/HTTP流通过不能证明真实模型输出质量。端云同集质量、自动端云回退、持久加密历史、真实多屏/屏幕阅读器仍另行完成。
4. 构建、合成测试和隔离真实宿主结果在下节记录；打包通过不解除许可证、native源码归档或正式发行门禁。

## 本轮验证记录

本轮不安装到用户系统，不停止现有用户进程，仅在私有Xephyr/D-Bus内操作合成测试材料。2026-10-27执行：

| 验证 | 结果与边界 |
| --- | --- |
| Debug构建、完整CTest | **10/10 PASS，53.21秒**；含isolated-desktop 51.32秒。覆盖设置、模板、多轮、隐私拒绝、取消、取词长度与两条Esc路径；不是五类应用认证 |
| 编辑器/浏览器/终端真实安装程序 | Deepin Editor、**显式强制无障碍Firefox**、Deepin Terminal各自双击/拖选→产品代理/控制器→40×40可见入口→非焦点Esc关闭均通过；Firefox密码框无入口。锁屏服务仍为私有替身 |
| 默认Firefox单独启动 | **失败，退出1，A11Y_TARGET_UNAVAILABLE**；不设置force_disabled或MOZ无障碍变量。不以强制基线通过掩盖默认取词缺口 |
| 设计、语法、翻译 | **33/33设计检查PASS**；集成Python AST通过；英文159条全部完成，界面本地化回归通过；`git diff --check`通过 |
| Debian完整构建 | `dpkg-buildpackage -us -uc -j8`退出0；默认非桌面CTest **9/9 PASS**，设计33/33。目标`../ai-selection_0.1.8_amd64.deb` |
| 主包清单 | Package/Version/Architecture=ai-selection/0.1.8/amd64；`usr/bin`只有ai-selection与ai-selection-agent；无夹具、探针或测试程序，不包含用户密钥 |
| 未覆盖 | WPS/PDF本轮未重新认证（保留既有阻塞）；无真实模型请求、无真实写回、无混合DPI/屏幕阅读器完整验收；未安装本轮包 |

复测命令：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DSELECTION_ENABLE_DESKTOP_TESTS=ON
cmake --build build -j2
ctest --test-dir build --output-on-failure
python3 docs/design/validate_design.py
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host editor --host browser --host terminal --hosts-only --browser-a11y forced
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host browser --hosts-only --browser-a11y default
dpkg-buildpackage -us -uc -j8
dpkg-deb -f ../ai-selection_0.1.8_amd64.deb Package Version Architecture
dpkg-deb -c ../ai-selection_0.1.8_amd64.deb
```

以上默认Firefox命令预期仍暴露缺口，不应为了全绿删除。其他机器需要具备Xephyr、私有D-Bus和对应宿主依赖；不能去掉隔离包装器直接在用户桌面运行xdotool。临时原始日志位于`/tmp/ai-selection-prd810-{build-final,ctest-final,real-hosts,default-browser,design-final,package}.log`，不作为跨机器阅读本设计的依赖。
