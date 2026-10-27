# Crow Translate 本地源码复用核查

后续0.1.9只借鉴Linux PRIMARY路线，复用本产品独立XCB读取器，未复制Crow实现或引入其依赖。当前修复及边界见[12章](../design/12-crow-primary-compatibility.md)；本文件的授权静态证据保留。

本文件是授权/依赖静态侧项。取词算法、Qt6最小类编译及隔离真实宿主对照，见[取词分析与实证](crow-translate-selection-analysis.md)；主链路已经完成原始Selection类的Qt6编译和部分运行验证，不等同整个Crow或产品集成完成。

## 1. 范围、基线与结论

- 核查日期：2026-10-27；仅依据本地源码、许可证文本及只读 Git 元数据，不请求网络，不补拉子模块，不运行构建或桌面测试。
- Crow 路径：`/home/wzx/crow-translate`，`git rev-parse HEAD` 为指定提交 `3ee31549c37c3391d26e06bb2fd343079e8ad5e3`；其项目版本声明为 2.11.1（`/home/wzx/crow-translate/CMakeLists.txt:3`）。核查开始时 `git status --short` 为空。
- 目标路径：`/home/wzx/ai-selection`；核查时 HEAD 为 `9ffba6b4f03cf403e3dbd10efc6126411a150225`，开始时工作区干净。目标实际声明 C++17、Qt6 6.8、DTK6，依赖 X11/XCB/AT-SPI（`/home/wzx/ai-selection/CMakeLists.txt:3`、`/home/wzx/ai-selection/CMakeLists.txt:8`）。平台约束为仅 X11，不引入输入法或模拟复制粘贴（`/home/wzx/ai-selection/AGENTS.md:4`）。
- 本文是独立源码侧项，不调整产品设计或实现，不分析取词算法、浏览器失败原因，也不把静态阅读当作运行兼容性证据。本侧项不启动主项目构建、安装或桌面操作，主链路实测另见链接。

**结论：不能把该提交的 Crow 整项目或主窗口直接移入 Qt6/DTK6 工程并视为已可用。** C++17 相同，但 Crow 根构建明确要求 Qt5，并无 Qt6 选择入口；最小 `Selection` 类与整套翻译/OCR UI 的依赖面应分开判断。直接复制该类仍有 GPL-3.0-or-later 条件，不因文件小而免除；目标项目当前授权未确认，不能直接认定可发布。七个子模块均未实取，无法确认其锁定版本的许可证及 Qt6 支持。下文列出对应证据与判断边界。

## 2. 许可证：复制代码与借鉴方法不是同一件事

### 2.1 可核实的主程序授权

`Selection` 的头文件与实现文件均包含版权声明，以及“GPL 第 3 版或任意后续版本”的授权语句（`/home/wzx/crow-translate/src/selection.h:2`、`/home/wzx/crow-translate/src/selection.h:6`；`/home/wzx/crow-translate/src/selection.cpp:2`、`/home/wzx/crow-translate/src/selection.cpp:6`）。项目元数据明确写为 `GPL-3.0-or-later`（`/home/wzx/crow-translate/data/io.crow_translate.CrowTranslate.metainfo.xml:9`）；根目录附 GPLv3 全文（`/home/wzx/crow-translate/COPYING:1`、`/home/wzx/crow-translate/COPYING:75`）。因此这里不是仅有“GPLv3”打包标签的猜测。

同一元数据文件的 `CC0-1.0` 是 **metadata_license**，不是 C++ 程序的授权，不能用它覆盖紧随其后的 **project_license**（`/home/wzx/crow-translate/data/io.crow_translate.CrowTranslate.metainfo.xml:8`）。主程序授权也不能自动证明所有第三方库和图标均采用同一许可证；第三方来源另有独立声明，见第 4 节（`/home/wzx/crow-translate/.gitmodules:1`、`/home/wzx/crow-translate/README.md:185`）。

### 2.2 不同复用方式的条件

| 方式 | 本地许可证文本支持的判断 | 一手依据 |
| --- | --- | --- |
| 原样复制 Crow 源文件并向他人提供 | 必须保留适用的版权、许可证和无担保告知，并向接收者提供许可证副本；仅加一个来源链接不等于履行这些条件。 | `/home/wzx/crow-translate/COPYING:197`（§4） |
| 复制后改名、删减或改为 Qt6/DTK6，再分发形成的派生作品 | 修改本身不消除授权条件；§5 要求显著标记修改及日期、许可证告知，并对属于该条款范围的整个作品按 GPL 授权。不能只给被复制的文件加 GPL 标头，就假定其余组合代码一定不受影响。 | `/home/wzx/crow-translate/COPYING:84`（修改定义）、`/home/wzx/crow-translate/COPYING:208`、`/home/wzx/crow-translate/COPYING:222` |
| 分发上述受覆盖作品的二进制 | 还须按 §6 的适用方式提供机器可读的 Corresponding Source；实际采用哪种交付方式需另行落实。 | `/home/wzx/crow-translate/COPYING:245` |
| 只在本地制作、运行且不向他人提供受覆盖作品 | §2 区分不发生 convey 的情形，不能把本次本地核查说成已触发对公众发布源码的义务；也不能据此推导未来发行无条件合规。 | `/home/wzx/crow-translate/COPYING:99`、`/home/wzx/crow-translate/COPYING:164` |
| 只借鉴抽象方法、依赖划分或接口职责，用自己的表达独立实现 | 与复制/改编原作品不同。§0 的定义以“需要版权许可的复制或改编”为边界；若确实不包含受保护表达，不能仅因看过同类方法就认定新实现必须采用 Crow 的 GPL。**本地文本不能替代对具体新实现是否构成改编的审查**，也不能证明专利等其他权利不存在。 | `/home/wzx/crow-translate/COPYING:80`、`/home/wzx/crow-translate/COPYING:84` |

上表是依据仓库许可证文本给出的复用边界，不是对某个尚不存在的移植结果作最终法律认定。GPL 本身还区分独立作品的 aggregate 与组合形成更大程序的情形；不能反向断言“同包必然全 GPL”，也不能把“拆成单独文件/库/进程”当作自动免责结论（`/home/wzx/crow-translate/COPYING:235`）。

**目标工程的实际限制：** 其打包版权文件明确记载上游版权人和授权尚未确认、`License: UNKNOWN`，并要求确认后再分发（`/home/wzx/ai-selection/debian/copyright:4`、`/home/wzx/ai-selection/debian/copyright:10`）。这不是已证实与 GPL 不兼容，而是**没有证据批准把 GPL 派生代码直接纳入后发行**。如以后决定复制，应先由权利人确认目标授权、组合范围及对应源码交付；另一种可能是另行取得足够授权，但本次没有发现或验证此类授权，不能假定存在（GPL 另行授权保留见 `/home/wzx/crow-translate/COPYING:226`）。

## 3. Qt5/Qt6、C++17 与 DTK6

| 项目 | Crow 指定提交的本地证据 | 对目标工程的含义 |
| --- | --- | --- |
| C++ 标准 | C++17，必需且禁用编译器扩展（`/home/wzx/crow-translate/CMakeLists.txt:40`）。 | 与目标 C++17 对齐；这仅消除了语言标准这一项差异（`/home/wzx/ai-selection/CMakeLists.txt:3`）。 |
| Qt 主版本 | `find_package(Qt5 REQUIRED ...)` 明确要求 Widgets/LinguistTools/Concurrent、Unix DBus、Linux X11Extras；链接项为 `Qt5::Concurrent`、`Qt5::DBus`、`Qt5::X11Extras`（`/home/wzx/crow-translate/CMakeLists.txt:77`、`/home/wzx/crow-translate/CMakeLists.txt:234`、`/home/wzx/crow-translate/CMakeLists.txt:243`）。翻译资源调用 `qt5_add_translation`（`/home/wzx/crow-translate/CMakeLists.txt:120`）。 | 根构建没有 Qt6 分支；不是改一下外层目标链接就完成 Qt6 移植。README 的 Qt 5.9+ 是文档要求，不是已经做过 Qt6 适配的证明（`/home/wzx/crow-translate/README.md:177`）。 |
| Qt 附加功能 | README 还列 Network/Multimedia；主窗口直接包含 `QMediaPlaylist`、`QStateMachine`，播放器过渡类使用 `QMediaPlayer::stateChanged`（`/home/wzx/crow-translate/README.md:177`、`/home/wzx/crow-translate/src/mainwindow.cpp:46`、`/home/wzx/crow-translate/src/transitions/playerstoppedtransition.cpp:22`）。 | 这些是整 UI 迁移需单独核对的 API/模块面，不能用最小 `Selection` 类的简单性代表。本文没有 Qt6 编译证据，也不把所有 Qt5 时代出现的 API 一概断言为 Qt6 编译错误。 |
| Xorg/X11 | Linux 构建要求 XCB 与 Qt5 X11Extras；截图工厂和 portal 封装使用 `QX11Info`，截图选区 UI 还直接调用 `xcb_configure_window`（`/home/wzx/crow-translate/CMakeLists.txt:82`、`/home/wzx/crow-translate/src/ocr/screengrabbers/abstractscreengrabber.cpp:26`、`/home/wzx/crow-translate/src/xdgdesktopportal.cpp:28`、`/home/wzx/crow-translate/src/ocr/snippingarea.cpp:789`）。 | 与目标同属 X11 范围，但 Crow 的 Qt5 X11 接口仍须适配，不能据此证明可直接在 Qt6 上构建或满足目标现有接口。目标已有独立 X11/XCB 依赖声明（`/home/wzx/ai-selection/CMakeLists.txt:12`）。 |
| Wayland/构建工具 | ECM 必需；`WITH_KWAYLAND` 默认 ON，为真时查找并链接 `KF5::WaylandClient`（`/home/wzx/crow-translate/CMakeLists.txt:61`、`/home/wzx/crow-translate/CMakeLists.txt:63`、`/home/wzx/crow-translate/CMakeLists.txt:84`、`/home/wzx/crow-translate/CMakeLists.txt:250`）。 | 对仅 Xorg 的目标，无须因为参考 Crow 就引入 KF5Wayland。设为 OFF 只能去掉此条件依赖，不能去掉根构建的 Qt5、ECM、Tesseract 或无条件子目录。 |
| DTK6 与 UI | Crow 主窗口继承 `QMainWindow`，弹窗继承 `QWidget`；目标以 `Dtk::Widget::DApplication` 启动并链接 `Dtk6::Widget`（`/home/wzx/crow-translate/src/mainwindow.cpp:59`、`/home/wzx/crow-translate/src/popupwindow.cpp:37`、`/home/wzx/ai-selection/src/app/main.cpp:24`、`/home/wzx/ai-selection/CMakeLists.txt:44`）。 | Crow 源码不是 DTK6 集成的现成证明。不能断言每个 QWidget 都必须重写，但主题、窗口行为及目标现有 UI 集成没有在本次验证。 |

补充：`QDesktopWidget` 虽在源码中出现，却被 `QT_VERSION < QT_VERSION_CHECK(5, 10, 0)` 保护，不能仅凭检索命中就列为 Qt6 的必然编译阻塞（`/home/wzx/crow-translate/src/popupwindow.cpp:33`）。

## 4. 取词相关第三方依赖：区分最小类、入口与 OCR

### 4.1 最小 `Selection` 类

公开边界是 `QObject` 子类、请求槽和返回字符串的信号（`/home/wzx/crow-translate/src/selection.h:23`、`/home/wzx/crow-translate/src/selection.h:30`、`/home/wzx/crow-translate/src/selection.h:40`）。实现直接包含 Qt 的 `QClipboard`、`QGuiApplication`；Windows 专有头位于 `Q_OS_WIN` 条件内（`/home/wzx/crow-translate/src/selection.cpp:20`）。

**仅就这个类的直接源码依赖而言**，没有包含 QHotkey、QOnlineTranslator、Tesseract、DTK 或 XCB 头文件，不应把整个 Crow 的第三方依赖表强加给这个类。这里检查的是依赖边界，不展开其取词过程或有效性判断。可以把该类列为小范围 Qt6 编译评估候选，但不能据此宣布“已可直接复制/已兼容”；仍有文件授权、Qt6 实测和目标接口适配问题。目标本身已有分离的 `selection-core`、`selection-accessibility`、`ai-selection-agent` 和 UI 目标，不是 Crow 主窗口的同构替代品（`/home/wzx/ai-selection/CMakeLists.txt:14`、`/home/wzx/ai-selection/CMakeLists.txt:26`、`/home/wzx/ai-selection/CMakeLists.txt:33`）。

### 4.2 用户入口、翻译与完整应用的依赖

- **QHotkey**：用于全局快捷键，主窗口构造中包括选区翻译及截图入口的多个热键对象；不是 `Selection` 类自身直接包含的库（`/home/wzx/crow-translate/README.md:191`、`/home/wzx/crow-translate/src/mainwindow.cpp:62`）。
- **QOnlineTranslator**：翻译服务封装，由主窗口创建，不应等同于选区获取依赖（`/home/wzx/crow-translate/README.md:189`、`/home/wzx/crow-translate/src/mainwindow.cpp:75`）。
- **QTaskbarControl / SingleApplication**：分别承担任务栏进度与单实例职责，不是最小取词类的必需库；完整项目却无条件添加这些子目录并链接（`/home/wzx/crow-translate/README.md:192`、`/home/wzx/crow-translate/CMakeLists.txt:69`、`/home/wzx/crow-translate/CMakeLists.txt:234`）。
- **QGitTag**：用于发布信息，根构建仅在 Windows 添加并链接；不能将其列为此 Linux/Xorg 目标的必需取词库（`/home/wzx/crow-translate/README.md:190`、`/home/wzx/crow-translate/CMakeLists.txt:73`、`/home/wzx/crow-translate/CMakeLists.txt:255`）。
- **图标资源**：README 另列 Fluent 与 circle-flags；如只借鉴接口，无理由自动引入；如复制 UI 资源则须独立核查授权，不能套用主程序 GPL 或元数据 CC0（`/home/wzx/crow-translate/README.md:195`、`/home/wzx/crow-translate/.gitmodules:21`）。

### 4.3 OCR/截图功能的依赖，不等于普通选区接口的依赖

`Ocr` 的头文件直接使用 Tesseract，保存 `TessBaseAPI` 和 `QFuture`；实现包含 QtConcurrent（`/home/wzx/crow-translate/src/ocr/ocr.h:25`、`/home/wzx/crow-translate/src/ocr/ocr.h:64`、`/home/wzx/crow-translate/src/ocr/ocr.cpp:25`）。根构建**无条件**要求 Tesseract 并编入 OCR 源文件，不是已提供一个关闭 OCR 的最小构建目标（`/home/wzx/crow-translate/CMakeLists.txt:78`、`/home/wzx/crow-translate/CMakeLists.txt:164`）。

其查找模块进一步要求 Leptonica，并把 `Leptonica::Leptonica` 作为 Tesseract 导入目标的接口依赖（`/home/wzx/crow-translate/cmake/FindTesseract.cmake:34`、`/home/wzx/crow-translate/cmake/FindTesseract.cmake:57`）。当 Leptonica 被检测为静态库时，还会要求 GIF/JPEG/PNG/TIFF/ZLIB/WEBP；这是**条件依赖**，不是所有构建均无条件要求（`/home/wzx/crow-translate/cmake/FindLeptonica.cmake:61`）。

本次仅确认这些依赖的声明与引用关系。没有取得上述外部库的锁定源码、许可证原文、实际链接结果或 OCR 数据授权证据，不按惯常印象填入 MIT/Apache/BSD/LGPL 等名称，也不把 Crow 的 GPL 归给这些库。

## 5. 子模块是否实取：七个均未初始化

证据来自以下只读命令及工作树目录检查；Git 对象和命令输出没有源码文本行号，故不伪造行号。表内另给 `.gitmodules` 的准确声明位置。

```sh
git -C /home/wzx/crow-translate rev-parse HEAD
git -C /home/wzx/crow-translate ls-tree -r HEAD
git -C /home/wzx/crow-translate submodule status
git -C /home/wzx/crow-translate config --local --get-regexp '^submodule\.'
```

`ls-tree` 显示七项均为模式 `160000` 的 gitlink；`submodule status` 的七行均以 `-` 开头。逐目录检查均为空，没有子模块自己的 `CMakeLists.txt`、源文件或 LICENSE/COPYING；本地无 `.git/modules`，也无已登记的 `submodule.*` 本地配置。由此判断：**本次工作树只有锁定引用，没有实际检出子模块内容**，不是“已拉全但尚未编译”。没有执行 `submodule update`。

| 子模块路径（相对 Crow 根目录） | 父仓库锁定提交 | 本地声明证据 | 实取情况 |
| --- | --- | --- | --- |
| `src/third-party/singleapplication` | `aede311d28d20179216c5419b581087be2a8409f` | `/home/wzx/crow-translate/.gitmodules:1` | 空目录；状态前缀 `-` |
| `src/third-party/qtaskbarcontrol` | `d1b07c0fb06222a36a5631fd5079fdd22dd0000b` | `/home/wzx/crow-translate/.gitmodules:5` | 空目录；状态前缀 `-` |
| `src/qonlinetranslator` | `8541f9b78cbffa15f2aa3412fe1314ea37c7805e` | `/home/wzx/crow-translate/.gitmodules:9` | 空目录；状态前缀 `-` |
| `src/qgittag` | `06286f6514cf3c1b8d450d64544085012d0917c8` | `/home/wzx/crow-translate/.gitmodules:13` | 空目录；状态前缀 `-` |
| `src/third-party/qhotkey` | `eb7ddaba57b108f99c2fefcd4eb23cef9c0ed681` | `/home/wzx/crow-translate/.gitmodules:17` | 空目录；状态前缀 `-` |
| `data/icons/third-party/circle-flags` | `1c186db53b9cced6a9d2fd9e9aed77b2176ad347` | `/home/wzx/crow-translate/.gitmodules:21` | 空目录；状态前缀 `-` |
| `data/icons/third-party/fluent-icon-theme` | `2a80a5d8b0a4bdf91de5c9b55d37320614646191` | `/home/wzx/crow-translate/.gitmodules:25` | 空目录；状态前缀 `-` |

**影响：** 无法从本地核实这些精确提交的许可证、Qt5/Qt6 分支或传递依赖。也不能把当下其他版本的同名项目能力套到锁定版本上。完整 Crow 根构建无条件进入四个尚无内容的子目录，因此当前 checkout 不具备原样配置完整项目所需的全部源码输入；这项判断来自目录和 `add_subdirectory`，并非声称运行过 CMake（`/home/wzx/crow-translate/CMakeLists.txt:69`）。

## 6. 是否可以直接移植：分层判断

| 复用对象 | 结论 | 证据与限制 |
| --- | --- | --- |
| 整个 Crow 工程/主窗口 | **不能视为可直接移植。** | 根构建硬编码 Qt5；UI 直接耦合翻译、热键、任务栏、OCR 和播放器；子模块缺失。见第 3–5 节，尤其 `/home/wzx/crow-translate/src/mainwindow.cpp:62` 与 `/home/wzx/crow-translate/CMakeLists.txt:234`。 |
| 只复制 `selection.h/.cpp` | **依赖面较小，最小Qt6编译/运行已由主链路实测，但本次不直接合入或发布。** | 直接依赖主要在QtCore/QtGui边界，源码有GPL-3.0-or-later标头；目标授权未确认，没有产品接口集成证据。运行条件及局限见主报告，第2节与`/home/wzx/crow-translate/src/selection.cpp:20`说明静态授权边界。 |
| 复制热键/OCR/弹窗相关代码和资源 | **不能把“同为 C++17/X11”当作即插即用。** | 会扩大到第 3–5 节的库、Qt API、资源及许可证核查范围；当前缺少锁定第三方源码与实际测试。 |
| 仅借鉴“职责分离、请求/结果接口”的抽象组织方式 | **可作为独立实现时的参考，不是算法或兼容性结论。** | 接口边界可由 `/home/wzx/crow-translate/src/selection.h:30` 直接看到；是否确为独立表达须逐项审查，不能通过机械改写代码规避 GPL。 |

此旁路核查不向当前主链路增加“必须拉 Crow/必须移植”的前置任务。如未来选择代码复用，再独立处理授权、取得精确第三方版本并审计、Qt6 最小编译及目标接口验证；未完成这些工作之前，本文只提供静态证据，不声称已交付可用实现。

## 7. 未核实项与执行边界

- 未核实：七个子模块的许可证与 Qt6 支持、外部系统库和 OCR 数据的完整授权、Qt6/DTK6 实际构建与运行结果、最终组合作品的授权和分发方案。第 2–5 节分别说明缺证原因。
- 未分析：取词算法、浏览器失败主因、真实应用兼容性；不以任何源码观察替代用户正在进行的主链路判断。
- 未执行：网络请求、依赖安装、子模块初始化、构建/测试、系统配置变更、提交或 changelog 更新。两个仓库都没有现成 `graphify-out/`；为遵守单文件输出限制，没有新建图谱、缓存或研究副本。
- 本次唯一交付为本文件；引用的 Crow 源码和目标项目其他文件只读。
