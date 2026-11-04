# 内部基础版构建与逐宿主验证（2026-11-04）

设计依据：[27章](../design/27-basic-internal-build.md)。本次沿用0.1.15版本号，
不能只凭版本号区分旧包；以载荷哈希及下面的提交切片识别。

## 实现与审查

- fabac54：薄荷绿/湖蓝SVG及八档PNG，窗口/托盘/启动器共用资源。
- be2df6e：默认cloud、sectoken Responses及gpt-6.1-sol-pool；私有树外资源，
  用户Key优先、endpoint严格匹配、删除禁用内置、pending阻止抢用共享Key。
- e8ad0c5：后台不因无托盘弹设置；结果保留独立Window并跳过taskbar/pager；
  设置保留普通窗口及图标。模型设置字体留白与原生focus outline独立修复。
- 两轮凭据安全问题已修；最终只读安全审查三项通过，UI静态审查无严重阻塞。
  审查不替代测试，不声称包内资源加密：内部deb及调试产物均可提取共享凭据。

## 构建、安装与自动验证

按环境SELECTION_BUNDLED_KEY_FILE引用树外0600文件运行
`dpkg-buildpackage -us -uc -j8`，退出0，私有构建目录在源码树外。
包内构建CTest 13/13、设计70/70、两份desktop校验通过；无编译warning/error。
未安装lintian，未执行其检查。普通build最终CTest 13/13（19.67秒）、设计70/70。

首轮安装产物为`/home/wzx/ai-selection_0.1.15_amd64.deb`，SHA256：
`4147281fc752e610eec829814e79ef6b4c78d941c6b650a4ff3f3da45679c981`。
调试包同目录；两份deb权限0600、私有构建目录0700，禁止公开分发。
布尔扫描GUI含Key，Agent/主包其余文件/源码包无Key；源码包未含构建目录、
密钥源路径或被排除的无关未跟踪文件。扫描不输出Key或其哈希。

sudo非交互不可用；随后通过正常pkexec授权运行dpkg安装成功，退出0。
解包核对21/21安装文件内容匹配，不仅比较版本号。安装不等于运行进程已全部更新，
本次验收另起安装载荷私有进程，不重启用户已有WPS/Fcitx。

原始日志：`/tmp/ai-selection-private-dpkg-20261104-IkRZQ4.log`、
`/tmp/ai-selection-private-dpkg-20261104-IkRZQ4-containment.json`、
`/tmp/ai-selection-baseline-install-20261104.log`、
`/tmp/ai-selection-installed-baseline-20261104.json`。
源码包快照早于最后验收记录提交，生产代码一致；不为每次验收文字记录重建包。

随后为纳入UI切片changelog重建同版本包，构建再次退出0、CTest 13/13、设计70/70。
当前磁盘最终deb SHA256为
`da8158d4491ac7a4a23337f2b8853874ac5a681e7f10b716ebcf808ef4f09908`，
GUI/Agent/Bridge二进制均与前次已安装文件逐字节相同，最终包Key布尔扫描仍满足边界。
第二次pkexec安装等待45秒授权超时（exit124，无dpkg输出），不能称最终包已再次安装；
前次成功安装和五宿主复验仍有效，但最终包changelog/文档尚未同步到系统目录。
最终构建/载荷报告为`/tmp/ai-selection-private-dpkg-final-20261104.log`、
`/tmp/ai-selection-final-payload-20261104.json`、`/tmp/ai-selection-final-scan-20261104.json`。

## 五类真实宿主：普通build预验收

每次新私有HOME/显示/总线/IPC/网络，合成材料，不读取真实文档或用户剪贴板。
隔离Xephyr/KWin、真实宿主、生产GUI/Agent；模型是本地HTTP夹具，固定返回
SYNTHETIC_TRANSLATION_OK。证明取词→入口→技能→流式结果链路，不证明真实翻译质量。

| 宿主 | ROOT（均在/tmp/ai-selection-baseline-下） | 首次拖选入口/翻译结果 | 夹具请求 |
|---|---|---|---|
| deepin-editor | editor-2zeiihrq | 通过；另切Expand | 2 |
| Firefox ESR普通页面 | firefox-2_3i5a1i | 通过 | 1 |
| deepin-terminal输出 | terminal-rh4y385x | 通过 | 1 |
| VS Code文本编辑区 | vscode-jy5bn75_ | 通过 | 1 |
| WPS Writer DOCX | wps-glnigut2 | 通过；另切Expand并进入模型页 | 2 |

各ROOT内screenshots/selected.png、translated.png和gui.log留证，均实际查看结果。
editor副本早于最后focus修复，最终WPS副本含该修复，expanded-final.png无贴字蓝环，
settings-from-expand.png直达模型配置。浏览器仅Firefox此次普通页面，不等于所有浏览器。
兼容路径无确认模态框，内联风险提示保留。每个正式预验收ROOT stop后自身survivors=[]、
主服务集合完全相同。WPS第一次新配置停在其厂商许可页（wps-tsoldcyl，请求0），未算通过；
随后只复用既往隔离合成WPS配置，不替用户接受新条款，也未复制真实用户配置。

## 安装载荷复验

WPS：`/tmp/ai-selection-baseline-wps-lq5s0jw5`，独立合成DOCX首次拖选即显示入口，
Translate得到夹具结果。点击Fcitx写回，无确认框；保存后XML逐段核对12段，
目标选区精确替换一次、其余11段不变。writeback-check.json记录exact=true。
首轮XML检查误选WPS临时锁文件导致BadZipFile，改为AI_BASELINE*.docx后断言通过，
保留失败事实；不是产品写回失败，也不据此保证中文单步撤销或所有DOCX原子替换。

WPS停止时自身survivors=[]，但全系统main_services集合比较false：并行测试新增了
另一隔离Fcitx153789。原主Fcitx82216及WPS92470/92480/92517/92535的PID/start均保留，
没有为消除此全局审计波动杀其他会话。不能将集合false藏去或称全局清理审计全绿。
editor安装复验：`/tmp/ai-selection-baseline-editor-btsq6ozc`，真实选区→入口→翻译
→Expand→聚焦Model settings→Space直达模型页通过；实际查看07/08截图，文字无贴字蓝框。
共3次夹具请求，自身无残留、全局服务审计true。首轮editor-a_17_yet到时退出，
自身无残留但全局审计false，未覆盖该事实；随后另起会话显式stop通过。
terminal安装复验ROOT：`/tmp/ai-selection-baseline-terminal-wvjzo7ah`；
VS Code安装复验ROOT：`/tmp/ai-selection-baseline-vscode-07fxf4y6`。
两者均正确显示合成选区并得到夹具结果，各start/completed为1、failed为0；
实际查看04-translate-result.png，无确认弹窗。stop后survivors=[]且主服务审计true。
VS Code首轮vscode-rjnqx3cp第一次拖选无入口，第二次有入口但会话结束、SESSIONLOCKED，
请求0；后来独立轮成功，不能据此声称首次捕获稳定。
Firefox首轮firefox-kp_14kfr跟踪器竞态失败、0请求，原失败标记保留，独立复查残留0。
安装Firefox-mzjx8vrp虽有入口和夹具结果，但主协调者目视发现多元素跨行选区显示OBJ
占位而非正文，不能将模型HTTP200当作准确取词通过；单行复验另列如下。

Firefox只追加一轮单行复验：`/tmp/ai-selection-baseline-firefox-64bnmen8`。
16:21:28（北京时间）取词就绪、16:22:46模型完成；实际查看
screenshots/05-alpha-selected-result.png，Selected text正确显示Alpha01 synthetic
acceptance row 01。stop后无残留、主服务baseline不变。结论为单行准确取词通过，
多元素跨行OBJ异常仍保留，不能声明Firefox全部通过；后续应调查AT-SPI嵌入对象
占位与PRIMARY完整文本回退，不在本轮收尾中无调查扩大生产改动。

## 真实云端与边界

合成文本真实请求前轮直连DNS失败，已有代理TLS提前断开；不是接口HTTP错误。
安装后同OpenAIProvider临时探针重测：credential_present=true，CLOUD_UNAVAILABLE，
http_status=0，1715ms，仍未收到目标HTTP响应；未禁用TLS或替换endpoint绕过。
记录`/tmp/ai-selection-baseline-qt-probe/result-installed-recheck.json`。
因此默认配置和包内初始化已完成，当前环境“安装即真实云端翻译”尚未验收，
不能推断Key/模型无效或将本地夹具成功写成真实云端成功。

不覆盖Wayland、PDF、真实敏感材料、全宿主稳定性及主桌面Dock目视认证。
一次自动标题拖动中结果未消失但坐标未改变，仅验证未消失，不能标记拖动通过。
历史中文单步撤销缺口仍保留；本轮不扩展为无关写回重构。

## 收尾

所有本轮自有隔离会话已结束，未遗留GUI/Agent/Xephyr；用户主WPS/Fcitx保持。
五类宿主均有安装载荷合成单行链路证据；这不是全应用/任意选区准确率认证。
剩余门禁：真实云端DNS/TLS、Firefox多元素OBJ取词、主桌面Dock目视与真实拖动，
既有中文单步撤销、首次捕获时序及全宿主长期稳定性。生产代码不因这些未验收项
被记为全部完成。下一步优先修通网络并最小调查浏览器多元素占位回退。
