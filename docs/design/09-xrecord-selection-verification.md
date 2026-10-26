# 09 XRecord 划词验证（2026-10-26）

## 目标与实现

0.1.6 的当前目标是先保证跨应用鼠标选中文本能够进入 AI 划词入口。实现参考 `selection-hook` 固定提交 `d8ac605db1b0a87f816f6fdfd880e054033737e5` 的 Linux 原生 X11 路线，但没有引入 Electron/Node，也没有复制其源码：`src/selection-agent/x11gesture.*` 用 Qt `QThread` 独立 XRecord 数据/控制连接监听 `ButtonPress`/`ButtonRelease`，把按钮、根窗口坐标、X11时间戳和单调观测时间按值传给既有候选状态机。

入口出现仍必须经过 AT-SPI 选区读取或安全 PRIMARY 后备，不因收到鼠标事件直接伪造。读取不访问 CLIPBOARD、不模拟 Ctrl+C、不读全文；密码、未知/失效角色、来源变化、锁屏、隐藏应用和陈旧选区仍关闭。默认 `--selection-backend=x11`；XRecord 初始化失败回退 `dde`，也可显式用 `--selection-backend=dde` 做兼容诊断。

PRIMARY 修复为同时要求本次按下后的 `revision > baseline` 和 X11 时间戳不早于按下时间；`CurrentTime`、旧 owner 和时间戳回绕错误被拒绝。终端回归曾暴露按下处理中同步查询/排空XCB先消费owner事件的问题，因此在这些查询之前建立基线，而不是删除revision守卫；修复后双击/拖选完整入口通过。浏览器的异步选区变化 `SELECTION_CHANGED` 在固定释放后1200ms内重试；defunct对象单独失败关闭。

## 验证记录

| 验证 | 结果 | 边界 |
|---|---|---|
| Debug 构建 | PASS：`cmake --build build -j4` | 未代表发布包已安装 |
| CTest | PASS：9/9 | 私有桌面用合成 DDE/锁屏服务，不是完整真实 DDE 安全验收 |
| 设计合同 | PASS：31/31 | 只证明文档和合同一致 |
| Debian 用户原命令 | PASS：`dpkg-buildpackage -us -uc -j8`，包内8/8 CTest，生成0.1.6主包/dbgsym/native源码包 | 未自动安装；源码包存在历史VCS归档问题，不得分发 |
| XRecord 生命周期 | PASS：初始化、坐标/时间、Button1-4批量、停止后无事件、立即停止、多轮启动 | 当前只测 X11；未覆盖混合DPI |
| XRecord 不可用回退 | PASS：私有 Xephyr 关闭 RECORD 扩展后，代理报告不可用并切换 DDE | DDE服务为合成替身；真实桌面服务另有专项检查 |
| Deepin Editor | PASS：临时文档实际选区，双击/拖选经 XRecord→agent→controller，出现40×40入口 | 私有 Xephyr/DBus；不等于所有编辑器 |
| Firefox | PASS：临时本地页面双击/拖选出现40×40入口；密码框无入口 | 不读取用户网页；不等于所有浏览器/PDF |
| Deepin Terminal | PASS：合成终端文本经受限 PRIMARY读取，双击/拖选出现40×40入口 | 非所有终端；PRIMARY适配仍只读 |
| WPS | BLOCKED：临时 HOME 启动出现“金山办公软件许可协议和隐私政策”窗口 | 没有自动同意，没有进入文档或宣称兼容 |
| Deepin Reader 6.5.56 | FAIL：临时合成PDF打开后，选区探针返回 `SAFE_TARGET_UNAVAILABLE` | 未能确认安全AT-SPI文本表面，不放宽角色守卫；不宣称PDF入口兼容 |

编辑器、Firefox、终端的真实宿主测试仅使用临时合成文档/网页/终端输出，并运行在私有 Xephyr、私有 D-Bus 和临时 XDG 目录。测试不操作用户已有应用，不读取用户数据，不保存文本或凭据。WPS 脚本在发现首次许可窗口时立即失败并明确阻塞，避免绕过用户协议。

## 可复现命令

```sh
cmake --build build -j4
ctest --test-dir build --output-on-failure
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host editor --host browser --host terminal --hosts-only
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host wps --hosts-only
python3 tests/integration/run_desktop_checks.py --build build --real-hosts --host pdf --hosts-only
python3 docs/design/validate_design.py
dpkg-buildpackage -us -uc -j8
```

其中 WPS 命令预期在首次许可窗口环境中报告 BLOCKED，不应通过自动点击协议来改变结果；PDF命令当前返回安全目标不可用，保留为待修复兼容性问题。PDF材料通过可选测试工具 `ps2pdf` 生成，不增加产品运行依赖。以上证据不能写成“所有应用均已兼容”；WPS、PDF、多屏混合DPI和写回事务仍是后续门禁。

## 包与现场复测

主二进制包 `../ai-selection_0.1.6_amd64.deb` 仅含两个产品程序及既有启动项/手册/说明，没有测试探针或凭据；运行依赖自动包含 `libx11-6`、`libxtst6`。当前仍有既有CMake未使用变量提示。native源码包实查包含 `.git/`，这是既有打包风险，本次未扩大范围修复，不得将该源码归档分发。公司版权/许可确认、真实DDE锁屏与五类宿主认证也不能因包构建成功而放行。

安装明确的0.1.6主包，从托盘退出旧进程，再运行 `ai-selection --settings --debug`。旧单实例激活不会替换正在运行的代理。重新选择非敏感临时材料，先观察AI入口，点击后才调用模型；入口不依赖API Key。设置可以单应用取消隐藏。默认日志关闭，调试也不得记录用户选区/URL/Key。
