# AI 划词 · 0.1 开发基线

C++17 / Qt6 Widgets / DTK6 的普通用户会话应用，当前只面向 DDE/X11，与输入法无关。
这不是完整首版：**云端路由、加密历史、认证替换/插入、原型最终交互和五类真实应用认证仍未完成**。

## 文档入口

- [文档总览与维护规则](docs/README.md)：后续开发者与 AI 的统一入口。
- [整体架构与详细设计](docs/design/README.md)：需求矩阵、设计约束、验收及风险。
- [实现状态与接手指南](docs/design/06-implementation-status.md)：当前真实完成范围、偏差和后续任务。
- [原始需求与交互原型](docs/reference/README.md)：随源码保存的输入基线。

## 构建与验证

当前环境已有 CMake、Ninja、GCC、Qt6 6.8、DTK6、AT-SPI2/GIO 与 XCB 开发包。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j2
ctest --test-dir build --output-on-failure
python3 docs/design/validate_design.py
```

前面三组 CTest 不读取真实桌面。隔离桌面测试额外需要 Xephyr、dbus-run-session、Python3 和可连接的父 X 显示：

```sh
cmake -S . -B build -DSELECTION_ENABLE_DESKTOP_TESTS=ON
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

也可单独执行 `python3 tests/integration/run_desktop_checks.py --build build`。
脚本只操作自动分配的嵌套 X 显示、私有总线和合成材料；私有总线仅允许启动 AT-SPI 服务，不自动启动桌面门户/FUSE。
桌面测试的 DDE 鼠标源和锁屏服务为合成替身，AT-SPI、XCB、DTK 和子进程为真实库/进程，不能等同五类真实应用已兼容。

## Debian 打包

打包文件位于 `debian/`，使用 debhelper 13、CMake/Ninja 和 `3.0 (native)` 格式，版本为 `0.1.0`，不能附加 `-1` 等 Debian 修订号。安装构建依赖后，在项目根执行 `dpkg-buildpackage -us -uc -j8`；仅构建二进制包可增加 `-b`。

安装包包含 GUI、配套代理、设置启动器和手册页，不启用自启动或系统服务。DTK6 依赖需要目标 DDE 软件源。版权归属和许可证尚待确认，当前 `UNRELEASED` 包只用于打包验证，不能据此直接对外分发。文件说明、源码包命令和验证边界见[Debian 打包说明](docs/packaging.md)。

## 手动运行

```sh
./build/ai-selection
```

- 启动只显示开发设置，自动取词默认关闭，不安装自启动；锁定或锁屏状态未知时拒绝开启。
- 手动配置已经安装的 Ollama 模型名及本机 `http://127.0.0.1:11434/api/chat`；也支持 `[::1]`。不自动安装/下载模型，不把内网地址当成本机模型。
- 解锁后手动启用，重新鼠标选择文本；点击 AI 入口和技能才向本机推理服务发送引用。仅信任新鲜 AT-SPI 选区，无法读取时不模拟复制、不读当前剪贴板。
- 结果只允许完整成功后复制；密码目标拒绝读取，未认证目标始终无替换/插入。只读与可编辑选区都不因此获得写入能力。
- 单应用隐藏按可执行文件路径保存，并可逐项恢复。设置文件不含正文或凭据；当前不保存历史。
- 关闭设置窗口不退出应用；使用托盘或设置里的“退出应用”。若环境无托盘，可重新启动的设置激活尚未实现，建议不要隐藏设置窗口。

`--diagnostic-only --quit-after-ms 800` 仅用于启动冒烟验证：不注册全局候选、不读取选区、不请求模型。
测试探针/夹具只在 `BUILD_TESTING=ON` 时构建，安装仅包含两个产品可执行文件。

## 实现结构与接手

- `src/app`：DTK 窗口、临时选区会话、设置与进程管理。
- `src/selection-agent`：DDE/X11 候选、锁屏守卫、AT-SPI 工作线程，只读取词。
- `src/ai`：本机 Ollama NDJSON、限长、取消；完整模型 Router 尚未接入。
- `src/domain`、`src/ipc`：领域约束、回退守卫和私有长度前缀消息。
- `tests`：契约、IPC、本机 HTTP、隔离桌面回归，不调用真实模型。

设计变更与真实实现边界以 `docs/design/06-implementation-status.md` 为入口；修改产品行为时同步详细设计和对应验收用例。
不要把当前开发基线的临时简化固化为缩减首版需求。
