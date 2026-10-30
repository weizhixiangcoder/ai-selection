# AI 划词开发约定

- 文档统一维护在项目内 `docs/`，不得另建源码外的可编辑设计副本。
- 接手先读根目录 README、`docs/README.md`、`docs/design/README.md` 和 `docs/design/06-implementation-status.md`，再读对应设计章节和源码。
- C++17 / Qt6 Widgets / DTK6，仅 X11；取词与输入法独立。用户最新批准可选Fcitx5桥接兼容提交，不模拟复制粘贴，不接入输入法按键/预编辑/逐字删除。
- 禁止将用户选区、问题、模型正文或凭据写入普通日志。
- 正式Writer例外见 `docs/design/18-wps-writer-primary-integration.md`（D21/ADR-031/T38）：用户批准功能优先，正常启动精确识别当前安装布局的WPS Writer，兼容开启时PRIMARY优先、无需AT-SPI隐私前置或活动宿主相等；保留原来源/新鲜度/取消等守卫，只读且不建写回租约，主动AI复用已有持久同意和模型策略。模块识别不是正文或隐私认证，可能本地采集密码；关闭兼容回严格路径。其他宿主不放宽。
- 实验例外见 `docs/design/17-uos-primary-experiment.md`（D20/ADR-030/T37）：显式 `--uos-compat-experiment` 默认关闭、不持久化；整个实验进程仍禁止所有模型请求和写回，不能因正式Writer接入而解除。17章记录历史最小实验，不覆盖18章最新批准。
- 实验可能本地采集密码/受保护控件的PRIMARY，禁模型/写回不能消除此风险；只观察鼠标及Esc，不保证其他键盘输入使快照失效；释放后单次PRIMARY可能不是最终选区。安装版在真实WPS独立合成DOCX完成拖选/双击各20次同入口采样超过2秒及菜单点击；仅最小实验通过，不是默认采用、全宿主或完整回归认证。证据见长程记录第7节。
- 0.1.11兼容取词使用可撤回的首次持久风险同意，不再逐选区弹窗；控件隐私未核实标记及来源/敏感守卫保持。关闭兼容清除同意，Fcitx写回确认独立保留，见docs/design/15-continuous-compatibility-capture.md。
- 新增功能必须同时更新实现状态、设计偏差及相应用例；不要把桩或夹具结果标为真实应用兼容。
- 设计调整同步 `docs/design/` 的相关章节、需求矩阵及结构化合同（涉及约束时）；原始需求和原型归档在 `docs/reference/`，不直接修改来掩盖冲突。
- 未认证宿主适配器不得启用认证替换/独立插入；Fcitx兼容按钮是单独能力，必须默认No确认、绑定原上下文、一次性提交，不得冒充原子事务或宿主编辑成功。除18章明确批准的只读取词例外外，不可省略隐私或目标守卫；详见docs/design/14-fcitx-compatible-writeback.md。
- 构建：`cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug`，`cmake --build build -j2`。
- 测试：`ctest --test-dir build --output-on-failure`；桌面测试只操作隔离显示中的合成材料。
- 设计校验：在项目根执行 `python3 docs/design/validate_design.py`，不依赖源码外目录。
- Debian 打包位于根目录 `debian/`，先读 `docs/packaging.md`；不得擅自指定未知许可证，或把包构建通过当作正式发行/真实桌面验收通过。
