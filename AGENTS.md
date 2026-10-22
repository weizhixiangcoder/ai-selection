# AI 划词开发约定

- 文档统一维护在项目内 `docs/`，不得另建源码外的可编辑设计副本。
- 接手先读根目录 README、`docs/README.md`、`docs/design/README.md` 和 `docs/design/06-implementation-status.md`，再读对应设计章节和源码。
- C++17 / Qt6 Widgets / DTK6，仅 X11；不引入输入法或模拟复制粘贴。
- 禁止将用户选区、问题、模型正文或凭据写入普通日志。
- 新增功能必须同时更新实现状态、设计偏差及相应用例；不要把桩或夹具结果标为真实应用兼容。
- 设计调整同步 `docs/design/` 的相关章节、需求矩阵及结构化合同（涉及约束时）；原始需求和原型归档在 `docs/reference/`，不直接修改来掩盖冲突。
- 未认证宿主适配器不得启用替换/插入。不可为演示省略隐私或目标守卫。
- 构建：`cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug`，`cmake --build build -j2`。
- 测试：`ctest --test-dir build --output-on-failure`；桌面测试只操作隔离显示中的合成材料。
- 设计校验：在项目根执行 `python3 docs/design/validate_design.py`，不依赖源码外目录。
- Debian 打包位于根目录 `debian/`，先读 `docs/packaging.md`；不得擅自指定未知许可证，或把包构建通过当作正式发行/真实桌面验收通过。
