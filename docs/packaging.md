# Debian 打包说明

## 1. 定位与约定

- 源码根 `debian/` 是唯一打包入口；设计 D11 已同步，不再使用 `packaging/debian/`。
- 原生包 `3.0 (native)`，源码与 Debian 打包共同维护，debhelper compat 13，CMake/Ninja，`Rules-Requires-Root: no`。标准基线为 Debian Policy 4.7.4；实际环境是当前 DDE/SCALEOS，而非已认证的 Debian 13.5 发行镜像。
- 当前包版本 `0.1.0`，对应 CMake 的 `0.1.0`；native 版本不能含 `-1` 等 Debian 修订号。分发目标 `UNRELEASED`，不声明已发布。
- `Maintainer` 和 changelog 签名身份来自当前 Git 配置 `weizhixiang <weizhixiang@hygon.com>`，不是另行确认的公司维护团队。正式发布前需确认并调整。
- 仓库没有明确项目许可证与版权归属；copyright 的 UNKNOWN 是显式待办，不是授权声明。源码、原始需求/原型及第三方依赖的授权均须确认，不因内部使用而跳过审核。

## 2. 文件清单

| 文件 | 用途 |
| --- | --- |
| `debian/control` | 源码/二进制包字段、构建依赖、运行依赖及真实能力描述 |
| `debian/changelog` | Debian 版本、分发目标、维护者及变更 |
| `debian/rules` | 可执行 make 入口、hardening、CMake/Ninja、测试和暂存安装 |
| `debian/source/format`、`debian/source/options` | native 格式、压缩选项及本地构建目录的 tar 归档排除 |
| `debian/copyright` | DEP-5 结构及尚未明确的版权/许可阻塞 |
| `debian/ai-selection.install` | 两个程序和 desktop 文件的显式安装清单 |
| `debian/ai-selection.docs`、`debian/README.Debian`、`debian/README.source` | 包使用说明及源码维护说明 |
| `debian/ai-selection.manpages`、两个 `.1` 文件 | GUI 与私有代理的命令手册 |
| `debian/ai-selection.desktop` | 打开现有设置的启动器；暂用主题通用图标 |
| `debian/tests/control` | 已安装布局及代理帮助的 superficial autopkgtest |

未伪造 Homepage、Vcs 或上游发布源，故没有 watch；不存在需维护的系统服务、配置迁移脚本或提权安装操作，故不创建空的 maintainer scripts、conffiles、dirs、init 或 service 文件。compat 通过 control 的 Build-Depends 声明，不另建 `debian/compat`。不添加 lintian override 掩盖问题。

## 3. 构建依赖与命令

在目标 DDE 软件源上安装 `debian/control` 声明的构建依赖。编译器和标准构建工具由 build-essential 提供；Qt 至少 6.8、CMake 至少 3.25，DTK6 开发包并非标准 Debian 软件源必然具备。

在项目根执行：

```sh
dpkg-checkbuilddeps
dpkg-buildpackage -us -uc -j8
```

该命令同时构建源码包与二进制包；仅需二进制包时增加 `-b`。构建产物出现在项目上一级；debhelper 工作目录为 `obj-<host-gnu-type>/`，不覆盖原有 `build/` 与 `build-release/`。默认执行三组不依赖真实桌面的 CTest、设计校验和 desktop 文件校验；清除传入的显示与会话总线环境，不调用真实模型或读取用户选区。`-j8` 指定八路并行，资源不足时可改用 `-j2`。

显式跳过测试：

```sh
DEB_BUILD_OPTIONS="nocheck parallel=2" dpkg-buildpackage -us -uc -b
```

此模式同时关闭测试目标编译和执行，不应记录为测试通过。`DEB_BUILD_PROFILES=nocheck` 同样关闭测试，并允许省去仅供校验的依赖。默认构建会编译测试夹具，但只安装产品目标；取词代理不会链接测试遍历器或 AI Provider。

## 4. 源码包

当前选择 `3.0 (native)`，源码与打包作为同一版本交付，不需要 orig archive。在项目根仅构建源码包：

```sh
dpkg-buildpackage -us -uc -S
```

生成 `../ai-selection_0.1.0.tar.xz` 及 `.dsc` 等元数据；归档包含 `debian/`、源码、项目内设计与原始输入。`debian/source/options` 使用可重复的 `tar-ignore` 排除 `build*`、`obj-*`、`artifacts` 和 `__pycache__`；`extend-diff-ignore` 不能用于排除 native tar 的内容。Git 元数据由 dpkg 默认排除。

此前的 `0.1.0-1` 带修订号，与 native 格式冲突，会在 `dpkg-source -b .` 阶段报 `native package version may not have a revision`，尚未进入编译。修复是使用无修订号的 `0.1.0`，而不是跳过源码构建掩盖问题。后续源码或打包变更应一并升级 native 版本，不静默替换已交付的同版本归档；敏感原始输入的分发权限仍须在发布前确认。

## 5. 安装与验证边界

- GUI `/usr/bin/ai-selection`，私有代理 `/usr/bin/ai-selection-agent`。当前代码按 GUI 所在目录定位代理，不能只改安装清单迁入 `/usr/libexec`。
- desktop 项只打开设置，自动取词仍默认关闭；不增加自启动、不注册 root/用户服务、不修改全局无障碍或锁屏状态。Wayland 暂不支持。
- 运行依赖用 `${shlibs:Depends}` 自动计算，另补充 AT-SPI、用户 DBus 和 Qt 平台插件；DDE 服务的真实可用性仍由应用守卫判断，不把通用 Debian 当作已经具备兼容 DDE 会话。
- 包内没有模型/推理引擎、云凭据、真实历史数据、原始需求文件或测试可执行文件。自动 dbgsym 由 debhelper 管理，不与主包混装。
- 不在用户系统上自动安装包或启动 GUI。验证可以先用 `dpkg-deb --info`、`dpkg-deb --contents` 和解包检查，再在隔离目标镜像运行 autopkgtest；superficial 检查不代表真实应用兼容。
- 发布前需补充 lintian、干净目标环境构建、安装/升级/卸载验证和真实五类应用验收；打包成功不消除 I03/I04 的未完成功能。

## 6. 历史 quilt 基线验证

以下为切换 native 之前的 quilt 基线记录，不代表当前格式已验证。全部构建均在 `artifacts/debian-validation/` 下的隔离源码副本执行，没有覆盖现有开发构建或安装到用户系统。

初始版本入库整理时已清除该目录及开发构建目录。下表保留的是此前实际执行的结果；包名与日志名仅标识当时的生成产物，不是仓库中可直接访问的证据文件。后续按本文命令重新生成并保存对应迭代的结果。

| 验证 | 结果与证据 |
| --- | --- |
| 构建依赖、changelog、quilt 格式 | `dpkg-checkbuilddeps`、`dpkg-parsechangelog`、`dpkg-source --print-format` 均通过 |
| desktop、man、autopkgtest 元数据 | desktop-file-validate、groff 渲染及 Dpkg::Control::Tests 解析通过 |
| 默认二进制包构建 | `DEB_BUILD_OPTIONS=parallel=2 dpkg-buildpackage -us -uc -b` 通过，主包与 dbgsym 均生成；见 `binary-build.log` |
| 构建内回归 | 三组 CTest **3/3 PASS**，总耗时 0.93s；设计约束 **23/23 PASS**；未开启桌面测试 |
| 包内容与安全标志 | 解包确认仅两个产品可执行文件；desktop/两份手册存在；两程序均含 PIE、GNU_RELRO、BIND_NOW；没有服务、自启动、原始输入或测试程序 |
| 源码包 | `dpkg-buildpackage -us -uc -S` 通过，orig、debian tar、dsc、buildinfo、changes 生成；见 `source-build.log` |
| 源码往返 | 由 dsc 解包成功，设计校验再次 **23/23 PASS**，不依赖原工作目录；见 `source-extract.log` |
| nocheck 重建 | 在解包源码上以 `DEB_BUILD_OPTIONS="nocheck parallel=2"` 构建成功；`BUILD_TESTING=OFF`，未生成测试程序；见 `nocheck/nocheck-build.log` |
| 尚未执行 | 当前未安装 lintian，未运行完整 autopkgtest、干净目标镜像安装/升级/卸载或真实桌面/模型验收，不记录为 PASS |

当时生成的验证主包为 `artifacts/debian-validation/ai-selection_0.1.0-1~internal1_amd64.deb`，现已随可再生成产物清理，不是发行产物，不覆盖许可证阻塞。构建保留 debhelper 注入的三个未使用 CMake 变量告警（package registry 与 FetchContent）；没有用屏蔽告警来冒充完全无告警。

## 7. native 格式修复验证

保留工作区已选择的 `3.0 (native)`，将不兼容的 `0.1.0-1` 修正为 `0.1.0`，并将源码排除规则从 `extend-diff-ignore` 改为 `tar-ignore`。本轮只修复打包约定，不修改产品功能、并行策略或用户暂存区。

验证均在 `artifacts/package-build-fix/` 下的隔离源码副本执行，未安装包或启动真实 GUI。以下结果对应修复后的打包配置；最后补录的验证文字不在本轮已生成的包中。

| 验证 | 结果与证据 |
| --- | --- |
| 原错误复现 | `reproduce.log` 记录版本修订号与 native 格式冲突，编译前退出255 |
| 用户原命令 | 在 `verify/` 执行 `dpkg-buildpackage -us -uc -j8`，退出0，源码包、主包、dbgsym、buildinfo 和 changes 均生成；见 `verify-build.log` |
| 构建内回归 | 非桌面 CTest **3/3 PASS**（1.20s），设计 **23/23 PASS**，desktop 文件校验通过；未跳过测试、未降低八路编译并行度 |
| native 源码归档 | 预置四类生成目录标记后检查 `source-contents.txt`，均未进入 tar；全部 Git 跟踪文件仍包含在源码包中 |
| 源码往返 | `.dsc` 解包成功；设计 **23/23 PASS**，原始 DOCX/HTML 的 SHA-256 与输入基线一致；见 `source-extract.log`、`roundtrip-design.log` |
| 二进制布局 | `package-contents.txt`、`package-executables.txt` 确认只有两个产品可执行文件，启动器与两份手册存在；两程序保留 PIE/RELRO/BIND_NOW |

主包为 `artifacts/package-build-fix/ai-selection_0.1.0_amd64.deb`。该目录已被 Git 忽略，属于可再生成验证产物。仍有此前的三个 CMake 未使用变量告警；未运行 lintian、完整 autopkgtest、安装/升级/卸载及真实桌面验收，不将它们记录为通过。
