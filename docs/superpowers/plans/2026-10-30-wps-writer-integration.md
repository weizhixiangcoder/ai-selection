# 已批准WPS Writer接入执行计划

设计：`docs/design/18-wps-writer-primary-integration.md`。用户批准功能优先、暂缩小控件隐私验证范围；本轮不启用兼容写回。

- [x] 身份识别先红后绿：X11Source matcher精确安装路径/WM_CLASS/嵌入身份；非Writer和伪造类名拒绝。文件`x11selectionsource.h/.cpp`、`x11_source_tests.cpp`。84/84。
- [x] Agent先红后绿：本次Writer标记与实验共享PRIMARY-first机制，来源/新鲜度/取消保留，生成route和只读元数据，所有终态清标记。文件`agent.h/.cpp`、`agent_wake_tests.cpp`。67/67。
- [x] Controller先红后绿：Writer候选/快照不因迟到AT-SPI能力失效，正式AI复用已有持久同意/隐私策略，实验继续禁模型，只读硬禁写回；准确状态英文翻译。文件`controller.h/.cpp`、`scope_controller_tests.cpp`、英文ts。47/47。
- [x] 定向及完整回归、设计合同、独立审查；不修无关既有偶发AT-SPI失败。完整Debug复跑11/11，首轮失败保留；独立审查无阻断。
- [x] 完整构建/正常认证安装deb、核对散列，普通启动合成DOCX20拖选+20双击采样稳定入口，临时本地假服务验证技能/结果/追问。40/40，2126–2413ms，同入口8–9次采样，扩写和追问两次完整结果可见。
- [x] 更新D21/T38/ADR-031/R37、独立合同、状态、changelog及0.1.12版本，归档元数据并纳入本轮Git提交；不把假模型或模块识别标为完整宿主/云模型认证。设计校验54/54。
