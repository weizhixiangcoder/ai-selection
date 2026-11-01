# 安装版设置交互验证（2026-11-01）

## 验证对象

- 系统包：`ai-selection 0.1.15 install ok installed`
- 验证二进制：`/usr/bin/ai-selection`、`/usr/bin/ai-selection-agent`
- 验证环境：独立 `Xephyr`、独立 D-Bus session、AT-SPI2、X11、临时 XDG 配置/缓存/数据目录
- 验证配置：禁用真实取词，使用本地合成模型配置；未读取用户配置、凭据或真实模型服务

安装包核对结果：`dpkg --verify ai-selection` 无差异；从 `/home/wzx/ai-selection_0.1.15_amd64.deb` 解包后的三个运行时文件与系统安装文件 SHA-256 一致。

## 通过项目

通过安装版设置窗口的真实 X11 鼠标交互验证：

1. 设置窗口启动并注册到 AT-SPI。
2. 五个导航页均可发现：`AI 划词`、`唤醒与兼容`、`技能管理`、`模型配置`、`隐私与数据`。
3. 首次进入时可观察到 `正在加载技能设置…` 占位内容。
4. 使用 X11 鼠标点击进入 `技能管理` 后，占位内容消失，技能设置控件完成创建。
5. 技能页出现默认菜单、技能参数、Prompt 模板和保存控件。
6. 使用 X11 鼠标点击进入 `模型配置` 后，`保存模型配置` 和 `测试已保存配置` 可见。
7. 安装版日志出现：
   - `settings.skills.init.start`
   - `settings.skills.init.completed`
   - `elapsed_ms=30`

验证脚本最终输出：

```text
INITIAL_PLACEHOLDER=True
PLACEHOLDER_AFTER_CLICK=False
PASS installed binary startup, settings navigation, deferred skills initialization, model controls
```

## 诊断与限制

- 早期脚本失败是测试工具问题：AT-SPI 注册存在启动竞态，导航项动作名为 `Toggle` 而不是 `click/press`，并且脚本曾使用错误的语言文本。修正为条件轮询和 X11 坐标点击后通过。
- 通过验证不代表真实 DDE 主题验收；本次使用的是隔离 `Xephyr` 和 `Fusion` 风格。
- 未调用真实云端模型，没有验证 API Key、网络服务或计费行为。
- 未操作真实浏览器、WPS、PDF 或当前用户桌面中的后台实例。
- 强制 `--quit-after-ms` 的诊断启动会在主进程先退出后留下 agent IPC 断开日志；这属于测试关闭时序，不作为正常运行故障证据。正常启动握手和安装版设置交互均已完成。
- 安装版启动仍会输出缺少 `zh_CN` qm 文件的提示；当前界面回退到内置中文文本，翻译资源打包问题另行处理。

## 结论

安装版 `0.1.15` 的设置窗口启动、导航、技能延迟初始化和模型设置入口在隔离 X11 环境中验证通过。云端真实请求、真实 DDE 主题以及 WPS/浏览器取词不在本次验证范围内。
