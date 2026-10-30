# 2026-10-30 原型与Qt界面对照证据

设计及解释：[20章待评审方案](../../../design/20-prototype-visual-alignment-draft.md)。生产基线`4085f64` / 0.1.13，本目录不是复刻后的产品截图。

## 对照图

- `comparison-menu.png`：左当前菜单，右原型；原尺寸裁剪，不等比例放大伪装。
- `comparison-result.png`：左当前460×560，右原型420宽；右侧使用16号解除外层裁切辅助图，便于看清操作栏。
- `comparison-settings.png`：左当前680×780长表单顶部，右原型786×592响应式设置。不是把CSS880×610误报为本次截图尺寸。
- `prototype-contact-sheet.png`：16张原型状态缩略总览，不用于精确像素比较。

## 原型采集

使用本机Firefox ESR 140.10.2、独立临时profile、无用户登录会话，文件URL加载原型；1440×1000视口、devicePixelRatio=1。通过本地WebDriver BiDi执行原型现有函数/按钮，每状态等待1.1秒（原型固定答案650ms），移除采集夹具产生的“已重置”toast后截图。

| 文件 | 状态 |
| --- | --- |
| `01-anchor.png` | 模拟选中后仅入口 |
| `02-menu.png` | 点击圆点后的四技能菜单 |
| `03-more.png` | 展开更多分组 |
| `04-explain.png` | 解释完成态 |
| `05-translate.png` | 翻译原始完成态，底部被外层容器裁切 |
| `06-polish.png` | 润色完成态，也受外层裁切 |
| `07-ask.png` | 问AI固定演示答案，不含真实输入器 |
| `08-settings-switch.png` | 总开关 |
| `09-settings-wake.png` | 唤醒方式 |
| `10-settings-skills.png` | 技能管理 |
| `11-settings-model.png` | 模型配置默认本地卡片 |
| `12-settings-hidden.png` | 隐藏应用 |
| `13-settings-cloud.png` | 在线模型卡片 |
| `14-settings-smart.png` | 智能调度卡片，仅原型模拟 |
| `15-add-skill.png` | 新增技能弹窗，仅原型模拟 |
| `16-translate-unclipped.png` | 临时将`.desktop,.main`设为`overflow:visible`，展示完整原型卡；非原始布局截图 |

`measurements.json`记录每张原型截图对应操作及DOM rect/computed style，保留源文件绝对路径用于溯源；归档内容与原文件SHA-256一致，见20章。除16号辅助状态与临时toast移除外，不改原型元素或CSS；原HTML/归档文件始终未改。

## 当前Qt采集

`qt-anchor.png`、`qt-menu.png`、`qt-more.png`、`qt-translation.png`、`qt-translation-bottom.png`、`qt-ask.png`、`qt-settings-top.png`、`qt-settings-bottom.png`，共8张。

临时C++夹具链接`/tmp/ai-selection-wps-controller-build`内生产UI静态库与测试Controller对象。`AI_SELECTION_SYNTHETIC_SESSION=1`阻止测试Controller启动Agent；没有伪造UI布局。环境为`QT_QPA_PLATFORM=offscreen`、`QT_STYLE_OVERRIDE=Fusion`、独立HOME/XDG目录及只含空服务目录的私有D-Bus。未读取用户真实配置/Key，未保存或测试模型。

引用与回答为原型演示内容/合成英文结果，非用户选区。默认auto目标与原型默认英文不同，不据图评判模型质量；问AI抓取真实输入器初始状态。设置上/下两图是同一长表单两处滚动位置，不是两个页面；结果bottom同理。

Qt图不含窗口管理器装饰；offscreen/Fusion不代表真实DDE主题、混合DPI、窗口恢复或真实应用行为验收。临时夹具为激活调色板调用了已弃用`QApplication::setActiveWindow()`，编译存在弃用警告；未在生产代码引入此调用。Firefox临时profile存在图形/实验配方警告，不把本次截图采集表述为浏览器无警告认证。

本目录共28张PNG（16原型＋8当前Qt＋3对照＋1总览）；清单和图像完整性由本轮文档校验确认。临时浏览器profile、真实配置、二进制及运行日志不纳入仓库。
