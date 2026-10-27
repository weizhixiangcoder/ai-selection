# Crow Translate取词源码分析与隔离对照

后续状态：本文件保留0.1.8研究时点，不改写原始对照结论。0.1.9已独立实现受控PRIMARY兼容路径；当前生产策略、验证及WPS/PDF剩余限制见[修复记录](../design/12-crow-primary-compatibility.md)。

日期：2026-10-27。产品基线：ai-selection 0.1.8、提交`9ffba6b4f03cf403e3dbd10efc6126411a150225`。**本次是源码研究与诊断，不是取词功能已修复或发布。没有修改产品取词策略。**

## 1. 结论

1. **值得借鉴的是Linux/X11直接读取PRIMARY的路线，不是移植整个Crow应用。** 该提交的Linux分支没有模拟Ctrl+C，也没有AT-SPI取词器；调用`QClipboard::Selection`读取X11选区。Windows分支才模拟复制，不能混为Linux保底能力。
2. **默认Firefox已得到明确的新证据**：同一段新选择的测试文字，Crow原始Selection类读到15字符，本项目现有原生XCB PRIMARY读取器也读到相同15字符，安全取词探针却返回`A11Y_TARGET_UNAVAILABLE`。因此这个场景不是Qt/Xorg或本项目底层PRIMARY传输读不到，而是AT-SPI前置资格检查阻断了独立通道。
3. **WPS不能据此宣布修复**：临时配置仍被首次许可/隐私弹窗阻塞，没有实际进入文档选字。必须在已完成初始化的测试环境验证其是否导出PRIMARY。
4. **不能原样拿Crow读取函数替换产品守卫。** 它不负责本次鼠标手势、新鲜度、来源PID、密码控件、应用隐藏或锁屏判定；本次另一个owner持有合成哨兵时，Crow也返回该哨兵。手动快捷键翻译与自动浮层的安全/新鲜度需求不同。
5. **建议保留现有XRecord/Qt/DTK和XCB读取器，重新设计PRIMARY资格策略**，先区分“明确禁止的目标”与“AT-SPI无法识别的目标”。后者若要兼容读取，需要明确的应用适配/用户策略，不能默默把未知目标改为安全。尚无设计批准、源码实现或真实WPS成功证据。

## 2. 分析的是哪份源码

- `/home/wzx/crow-translate`，提交`3ee31549c37c3391d26e06bb2fd343079e8ad5e3`，提交日期2024-07-04；`CMakeLists.txt:3`声明2.11.1。开始/结束均未修改Crow工作树。
- `README.md:2`记载迁往KDE，但本报告不把此本地快照称为2026年的最新上游。网络核验未成功：Agent-Reach/Graphify固定启动器所需uv缺失，临时目录安装所需官方站点连接超时；未改用其他全局版本，未生成图谱。结论来自本地一手源码、许可证和隔离运行，不来自二手教程。
- 取词相关文件在`src/selection.*`、`src/mainwindow.cpp`；静态授权/依赖侧项另见[复用核查](crow-translate-reuse-notes.md)。不拉取缺失子模块，不修改浏览器真实profile，不接受WPS协议，不安装/停止用户后台程序，不请求模型。

## 3. Crow的实际取词调用链

```text
全局快捷键/QHotkey或应用命令触发translateSelection
  → MainWindow的选区翻译状态机
  → buildSetSelectionAsSourceState
  → Selection::requestSelection
  → Linux: getSelection
  → QGuiApplication::clipboard()->text(QClipboard::Selection)
  → requestedSelectionAvailable(text)
  → 设置翻译原文、显示翻译窗口/发起翻译
```

关键证据（下列Crow路径均以`/home/wzx/crow-translate/`为根）：

| 位置 | 源码事实 | 对当前项目的意义 |
| --- | --- | --- |
| `src/selection.cpp:41` | Linux直接调用getSelection；模拟Ctrl+C代码在`Q_OS_WIN`分支 | 不需要为Linux增加模拟复制；不能用Windows代码证明Linux有三级后备 |
| `src/selection.cpp:103` | Linux取`QClipboard::Selection`，不是`QClipboard::Clipboard` | 使用PRIMARY而非普通Ctrl+C剪贴板；不是OCR、浏览器扩展或DOM接口 |
| `src/mainwindow.cpp:104`、`src/mainwindow.cpp:882` | QHotkey连接选区翻译；状态进入时请求选区 | 本地快照没有提供与本产品相同的“鼠标一选中就弹AI圆形入口”取词/来源验证器，不能替换XRecord候选源 |
| `src/mainwindow.cpp:729` | X11先读选区再展示翻译窗；非X11分支等待窗口激活/选区事件 | 对Xorg有价值：不要先抢走源窗口焦点再读取；本轮不扩展Wayland |
| `src/mainwindow.cpp:505` | 自动翻译开关控制自身sourceEdit的编辑监听 | 不能把“自动翻译”误读成“全局鼠标选字监听” |

Crow还含截图/OCR，但不是上述PRIMARY读取的自动降级，也不纳入本次范围。它的Selection类直接依赖面很小：本次直接用原始`selection.cpp/.h`和本机Qt6编译、运行通过；并没有构建整个Qt5 Crow工程。

## 4. 当前项目为何有PRIMARY仍失败

当前生产链路不是两个完全独立的取词器：

```text
鼠标候选 → 检查PRIMARY是否新鲜
         → Accessibility::capture(..., primaryFresh)
         → 必须找到安全AT-SPI Text/祖先链或受限终端适配
         → 只有结果primary_safe=true才调用PrimarySelection::request
```

- `src/selection-agent/agent.cpp:67`在读取时计算PRIMARY新鲜度，却仍将控制权交给Accessibility；`src/selection-agent/agent.cpp:83`仅在`primary_safe`成立时申请PRIMARY正文。
- `src/selection-agent/accessibility.cpp:255`遍历可关联的AT-SPI应用；找不到返回`A11Y_TARGET_UNAVAILABLE`，不会给出PRIMARY资格。缺少AT-SPI时，两个渠道因此共享同一个失败点。
- `src/selection-agent/primaryselection.cpp:107`已有revision、服务器时间戳/单调时钟、owner PID关联检查；`src/selection-agent/primaryselection.cpp:120`负责XCB转换，`src/selection-agent/primaryselection.cpp:132`校验返回类型/大小/owner是否改变。

本轮默认Firefox的单独原生读取试验确认`PRIMARY_FRESH`且读到预期正文，进一步排除了“只能换Qt读取API才能成功”的判断。该探针使用现有类的单调时钟arm分支，不等同全部XRecord服务器按下时间戳门禁已认证，也不等同生产代理已显示AI入口。

**之前的实现是保守的共享AT-SPI资格门禁，不是真正独立的AT-SPI→PRIMARY降级。** 此策略能保持未知控件失败关闭，却无法满足缺少AT-SPI应用的覆盖目标；需要调整产品安全策略和宿主认证，而不是反复声称原生鼠标监听已解决所有取词。

## 5. 本轮实际验证

只在私有Xephyr/X11、私有D-Bus、临时应用配置和合成文档中运行。Firefox临时profile未设置`accessibility.force_disabled`，并移除了`MOZ_ACCESSIBILITY_ATSPI_ENABLED`；外层仍保留既有Qt夹具的无障碍环境。未声称这些条件等同用户当前真实桌面。

环境：Qt6 6.8.2；Deepin Editor 6.5.52；Deepin Terminal 6.5.35.2+scos1；Firefox ESR 140.10.2esr-1~deb13u1；Deepin Reader 6.5.56；WPS 12.1.2.28080.AK.preread.sw。包版本由本机`dpkg-query`实读，不表示其他版本兼容。

| 测试 | Crow原始Selection类 | 当前安全探针 | 结论 |
| --- | --- | --- | --- |
| Deepin Editor双击测试词 | 读到预期14字符 | 成功 | 两条路径均可读，非本轮新增产品认证 |
| 默认Firefox本地合成网页双击测试词 | **读到预期15字符** | **A11Y_TARGET_UNAVAILABLE** | 无需强制浏览器无障碍，PRIMARY已经有文本；当前安全门禁阻断 |
| 同一默认Firefox，直接调用现有原生PrimarySelection | Crow仍读到15字符 | 原生XCB读取器也读到15字符，PRIMARY_FRESH；完整安全探针仍失败 | 不必整体移植Crow或替换XCB传输即可具备底层读取能力 |
| Deepin Terminal双击测试词 | 正确坐标读到预期16字符 | 成功 | 选区坐标不命中时两者都可能空，不能仅凭鼠标手势认定有文字 |
| 前台应用未变，但由另一测试进程接管PRIMARY | 返回该进程27字符合成哨兵 | 本项只测Crow，不冒称本轮重测了产品拒绝 | 直接读取不校验来源；自动入口必须保留owner关联/新鲜度守卫 |
| WPS临时HOME打开合成RTF | 尚未进入文档取词 | 首次许可/隐私弹窗阻塞 | **未验证，不是成功，也不是证明WPS不导出PRIMARY** |
| Deepin Reader合成PDF，31个探测坐标 | 均为空 | SAFE_TARGET_UNAVAILABLE | 本次手势未取得预期文本；不能据此推广为所有PDF不可读，也没有Crow可修复此场景的证据 |
| 未设置隔离标志启动Crow试验探针 | 退出64，未连接桌面 | 不涉及生产程序 | 防止探针误读用户当前PRIMARY |

默认Firefox的核心结果已保留为无正文元数据：

```json
{"host":"browser","crow_raw":{"characters":15,"empty":false,"expected_text":true},"current_native_primary":{"characters":15,"expected_text":true,"status":"PRIMARY_FRESH"},"current_safe_capture":false,"current_error":"A11Y_TARGET_UNAVAILABLE"}
```

试验是调用原始Crow类的最小程序，并非安装完整Crow、调用翻译API或验证Crow的所有UI。对照用的是现有`selection-probe`和现有`PrimarySelection`类，并非将修改过的生产代理当作原版。复制并调整的宿主测试包装器只放在忽略目录，未削弱原始测试或让原始默认浏览器失败变绿。

## 6. 可复用与不建议复用的部分

### 优先借鉴

- PRIMARY应能成为独立的文本运输来源，而非只有AT-SPI成功时才允许运输。鼠标触发、选区有效性、文本运输、隐私资格应分层输出能力和固定失败原因。
- 读取前不激活AI窗口；选区保留按手势快照与异步请求取消。PRIMARY变化通知本身不能替代鼠标手势，也不能以有旧文本为理由显示入口。
- Qt读取实现还可作为TARGETS/MIME协商、INCR传输的对照。可在本地Qt源码`/home/wzx/code/qt6-base/src/plugins/platforms/xcb/qxcbclipboard.cpp:54`、`:856`看到TARGETS和INCR处理；本项目当前只接受有界UTF8_STRING且拒绝INCR。这是潜在运输兼容缺口，**不是本轮已证实的Firefox根因**，也未在真实WPS验证。该Qt源码树不等同已安装Qt二进制的精确修订。

### 不建议直接照搬

- 不将同步`clipboard()->text(Selection)`放到主UI线程代替当前有界异步读取器。Qt本地源码有5000ms等待常量（上述文件`:191`）；还须额外限定字节数、截止时间、取消、迟到响应和owner竞态。
- 不复制整套翻译引擎、Qt5主窗口、热键和OCR依赖。本项目已有Qt6/DTK入口、模型链路和原生XCB实现；取词问题不需要引入另一套应用框架。
- 不把Windows模拟复制搬到Linux；不读普通CLIPBOARD、不自动接受未知/密码目标、不启用回写、不放宽云端敏感内容禁令。
- 不把GPL-3.0-or-later文件当成无条件可复制代码。本项目授权尚未确认；若做源码合并，先做具体授权审查。当前建议是改进既有独立实现，详见[静态复用边界](crow-translate-reuse-notes.md)。

## 7. 建议的下一步，不等于已批准的新设计

1. **先补诊断/验收分类**：分别记录`AT_SPI_AVAILABLE`、`PRIMARY_FRESH`、来源匹配、隐私可确认和最后拒绝原因，不记录正文。不得将“拿不到控件类型”笼统输出为“没有选区”。
2. **定义独立PRIMARY资格策略**：明确密码/受保护/隐藏/锁屏的拒绝不可绕过；当AT-SPI不存在时，若允许PRIMARY兼容，应限制到明确的宿主适配或用户启用的应用策略，并保留新owner/revision/时间戳、来源进程、原始手势、长度、截止与取消守卫。**应用白名单和新鲜owner不能证明控件一定非密码，仍需明确隐私能力缺失时的产品取舍，不能称为与严格模式同等保障。**
3. **先在默认Firefox打通完整产品闭环**：合成网页的双击/拖选→代理SelectionReady→AI入口；同时测密码框、空白点击/旧选区、跨应用owner、同范围重选、异步取消和锁屏。通过后才能更新默认浏览器状态。
4. **再做WPS实证**：使用已完成初始化且获准的隔离配置，分别测正文/表格/只读/编辑状态及拖选/双击是否导出PRIMARY和owner关联。若没有PRIMARY，不能靠换Crow类解决，需另查宿主接口；模拟复制/OCR均不在当前批准范围。
5. 所有策略变更须同步ADR、D02/P01、结构化合同、R04/R13/R25/R34、宿主矩阵和回归。本轮不修改这些既有守卫，因此产品仍是0.1.8原取词行为；替换/插入也没有新增。

## 8. 执行记录与复测入口

一次性探针与包装器在本机`artifacts/crow-translate-review/`，不属于产品或CI依赖；元数据日志在`/tmp/crow-review-{raw-comparison,native-comparison,wps,pdf}.log`。两者均可能被清理；上述源码位置、测试条件、结果表和核心JSON是项目内长期证据，不依赖日志仍存在。

Crow探针构建方式（代码为试验包装器，仅调用原始类，不复制Crow实现）：

```bash
/usr/lib/qt6/libexec/moc /home/wzx/crow-translate/src/selection.h -o artifacts/crow-translate-review/moc_selection.cpp
g++ -std=c++17 -fPIC artifacts/crow-translate-review/crow_selection_probe.cpp /home/wzx/crow-translate/src/selection.cpp artifacts/crow-translate-review/moc_selection.cpp -I/home/wzx/crow-translate/src $(pkg-config --cflags --libs Qt6Gui) -o artifacts/crow-translate-review/crow-selection-probe
```

试验包装器检查`AI_SELECTION_SYNTHETIC_SESSION=1`后才创建QGuiApplication；订阅`requestedSelectionAvailable`，只输出字符数/预期文本是否命中/合成哨兵是否命中的JSON，再调用requestSelection退出。原生对照包装器直接编译现有`primaryselection.cpp`和`processidentity.cpp`，手势前arm、监听XCB事件、有界等待，通过既有新鲜度/来源检查后读取，不接AT-SPI资格层。复现包装器时应保留这些前提，不能把探针直接接入生产策略。

```bash
python3 artifacts/crow-translate-review/run_desktop_checks.py --build build --real-hosts --host browser --hosts-only --browser-a11y default
python3 artifacts/crow-translate-review/run_desktop_checks.py --build build --real-hosts --host wps --hosts-only
python3 artifacts/crow-translate-review/run_desktop_checks.py --build build --real-hosts --host pdf --hosts-only
```

后两项本轮均退出1：WPS阻塞、PDF未命中；不标PASS。原始`tests/integration/`文件和产品源码均未修改；没有新包或安装动作。本文仅支持继续研发独立PRIMARY兼容策略，**不支持“所有浏览器/WPS已经可用”的结论**。
