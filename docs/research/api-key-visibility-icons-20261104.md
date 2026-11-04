# 0.1.16 Key 显隐与浅蓝图标验证（2026-11-04）

## 范围和批准

用户确认允许显式查看已保存Key，并要求默认隐藏、输入框后增加按钮、图标浅蓝、
每次独立修改升版本/更新changelog/提交。本轮只修改该UI与图标，不改云端接口、模型、
凭据后端、取词或写回。设计入口为27章最新覆盖节。

## 测试驱动证据

先增加`scope_controller_tests.cpp`显隐/边界/预览语义/受限模式用例，未改Controller时
隔离运行得到2 passed（初始化/清理）、6 failed，均因缺少显隐按钮；证明红测试命中缺失。
实现后同命令8 passed、0 failed。图标资源专项3 passed、0 failed（含初始化/清理）。
独立审查发现请求等待期间重新显示Key，异步成功/失败终态未重新掩码。新增4行延迟
合成信号回归先得到4 failed（Normal不等于Password），补终态hideApiKey后通过；最终
显隐专项合计12 passed、0 failed。模拟Provider信号只证明UI合同，不证明网络链路。

使用合成Key和独立`XDG_CONFIG_HOME`、私有D-Bus、offscreen；没有读取用户真实凭据，
没有向真实云端发测试。已保存测试用非法endpoint在Provider本地预检得到CONFIG_INVALID，
证明显式预览不被误报KEY_NOT_SAVED，不把测试通过理解成云端请求成功。

## 覆盖合同

- 中/英默认密码模式、空输入；Show/Hide按钮正确，能查看已加载Key。
- 未编辑预览隐藏后清空；新草稿和用户真实键盘编辑的预览内容隐藏后保留，内存有效Key不变。
- 切页、本地模式、窗口隐藏/关闭、取消/重置后恢复掩码；本地模式连同显隐按钮整行隐藏。
- 预览后保存不触发Credentials::saved（不导出内置Key）；变更地址仍要求新Key。
- 预览后可测试已保存配置；新草稿仍拦截。诊断/实验/读取未完成不能显示已加载Key。
- 既有设置反馈测试覆盖保存失败保留草稿、成功清空和删除；设置不暴露存储实现。
- 英文说明/按钮/无障碍名称；八档PNG资源正确尺寸、透明角及浅蓝背景。

## 图标

SVG只改色，保留选区四角与星芒。全部PNG用`rsvg-convert`重新渲染。
已生成浅/深背景合成图进行目视检查；八档RGBA且四外角透明，重渲染逐文件一致。
应用、托盘、配置继续通过`applicationIcon()`共享资源，不变更现有任务栏可见性。

## 完整验证记录

- Debug完整构建退出0；标准CTest **13/13**；设计校验 **70/70**。
- 显隐专项 **12/12**，设置反馈完整测试 **33/33**。后者包括显式预览后保存失败/成功及
  删除的掩码、键盘Space，以及中/英×亮/暗×880/700宽度的cloud输入/按钮布局。
- `QT_SCALE_FACTOR=1.5`布局专项 **6 passed、0 failed**（含初始化/清理）。合成设置截图
  位于本机`/tmp/ai-selection-016-settings-screenshots`及`/tmp/ai-selection-016-settings-hidpi`，
  已目视检查中文亮色、英文暗色模型页。没有真实Key进入截图。
- Controller离屏全套 **127 passed、3 failed、3 skipped**。失败为
  `optionalCloudConfirmationCancelsWithoutRequest`的ordinary/wps-writer两行，及
  `panelReferenceExpansionAndRetryAfterTaskFailure`的技能控件宽度断言。以
  `git archive 180f623`在独立临时目录编译旧版同目标，三个用例同样失败（2初始化/清理
  passed、3 failed），确认非本次引入，未改旧策略/宽度或降低断言；跳过为X11专用项。
- 独立只读代码/安全审查发现的异步终态P2已修复并复核无新增阻断；主会话绿回归12/12。
- `dpkg-buildpackage -us -uc -j8`退出0，私有包标准CTest13/13、设计70/70。审查修复后
  显式重建私有目录并重跑13/13，再用`-nc --build=full`刷新源码及二进制包，不依赖-nc
  隐式重编译。用户批准的私有文件仍只由原生产GUI资源链读取，不新增凭据拷贝逻辑。
- 最终deb解包后GUI/Agent与最终暂存载荷逐字节一致，SVG/八档PNG与源码资源一致。
  源码归档不含私有Key、credentials.json、生成资源代码或暂存GUI；生产GUI保留
  private_cloud资源初始化符号，Agent及Controller/设置测试程序均无该初始化符号。

包为`/home/wzx/ai-selection_0.1.16_amd64.deb`，内部敏感包不得公开分发。
安装后真实桌面主题/DPI/托盘缓存尚需单独验收；未自动安装/重启用户程序，本轮不宣称
五类宿主、云端生成或写回重新通过。打包后补录的验收文字以Git文档为准。
