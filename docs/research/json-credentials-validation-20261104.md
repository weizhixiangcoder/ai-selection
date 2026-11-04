# 用户凭据恢复JSON验证（2026-11-04）

## 范围及约定

最新用户要求：API Key恢复既有JSON保存，设置界面不描述密钥环、JSON等实现。
本轮仅修改凭据后端、对应设置反馈、依赖与设计合同，不改变写回/取词及云端网络策略。
用户Key保存至`$XDG_CONFIG_HOME/ai-selection/credentials.json`，缺省`~/.config`，
格式仍为version=1、endpoint、api_key；明文0600文件/0700目录、原子替换、地址绑定。
不访问/迁移/删除旧密钥环，已有JSON原地读；仅存过密钥环需重新输入。
包内共享Key不自动导出，继续掩码、不回显、留空保持及删除禁用内置回退。

## 红绿及源码验证

- 新JSON round-trip测试在旧后端失败：Secret Service不可达时保存失败且没有JSON。
  去掉失效libsecret linker-wrap后确认预期行为红，而非编译失败充当红测试。
- 新后端凭据测试最终27/27通过：原格式、权限、重开读取、地址不匹配、显式改地址和新Key、
  幂等删除、异步读取/旧回调失效、旧JSON保留、非法输入/JSON/UTF-8超限及链接/FIFO/
  不安全父目录、原子替换无临时文件残留。仅临时目录与合成Key，DBus地址明确不可达。
- 普通常规CTest 13/13通过；设置隔离Xephyr/私有总线33/33通过，包含中英文模型页不出现
  存储实现说明，真实文件保存后重开读取、留空保持、更换地址需新Key及删除动作。
- 控制器启动定向3/3通过：合成JSON配置已读取，Agent启动握手与GUI定时器运行，
  已注册的延迟Secret Service未收到请求。初次夹具未配置a11y激活，Agent报AT-SPI
  总线缺失；补正常私有a11y激活后重跑3/3通过，无此前总线缺失/断言错误。该定向用例
  不代表长期Agent稳定性验收。
- 交叉检查发现既有0755目录仅保存时收紧、随包说明仍提密钥环。新增读取旧权限用例
  先红后绿，读取也收紧直接父目录0700；同步man/README.Debian/README.source。
  最终普通构建、CTest 13/13、设计70/70及差异检查通过；独立UI复验设置33/33、翻译8/8。

日志：`/tmp/ai-selection-json-{red,green,ctest,settings,startup}.log`。不包含真实Key，
未读取或改写用户文档/剪贴板，未向云端发送真实正文。`dpkg-buildpackage -us -uc -j8`
首次构建通过；为纳入评审修正及随包说明，再执行`-nc -F`增量全包构建。安装与载荷
验证结果完成后补记；此前HTTP0/TLS网络故障独立未解决，不能宣称恢复保存即云端翻译成功。

增量打包注意：debhelper构建戳可能使`-nc`跳过build/test，首次增量包尚未包含最后的
读取目录权限修正，未安装。显式重建源码树外私有构建目录并重跑CTest 13/13通过后，
再次打包并核验最终GUI载荷；不能把打包命令退出0当成源文件已重新编译的证据。
正常`pkexec dpkg -i`安装尝试60秒授权超时（124），未得到安装完成输出，不绕过授权。
本轮没有主动停止主会话GUI/Agent或Fcitx。最终检查未见GUI/Agent（原因未调查），
Fcitx3132保持；不宣称后台新版已运行。

## 最终产物与待办

- 对增量源码包补明确排除暂存`debian/ai-selection`、`debian/ai-selection-dbgsym`、
  `debian/tmp`和`debian/.debhelper`，再次增量打包通过；最终源码逐文件布尔扫描无私有Key。
- 最终deb：`/home/wzx/ai-selection_0.1.15_amd64.deb`，SHA256
  `47f106ec30c8ff45f43d12a1f05ff0746a4df808b9b5f9745530e16713a39494`。
  GUI/Agent与本轮安装暂存载荷匹配；GUI不链接libsecret；真实私有Key仅在生产GUI，
  不在Agent、测试程序或源码归档。中间含暂存GUI的源码归档已被最终无Key归档覆盖，未分发。
- 从最终deb解包后运行生产GUI，在私有Xephyr/总线/配置环境读取合成version=1 JSON成功；
  文件未迁移删除、权限正确、无模型请求。仅为最终包载荷验证，不是已安装版验收。
- 最终私有Release设置33/33、Debug/Release常规CTest各13/13、设计70/70。
  外部AT-SPI设置页面自动化未成功（有时仅暴露application节点，无法定位导航），
  未将该尝试算作保存/重启UI通过。存储保存/重开/删除由真实Credentials单测、设置
  集成用例及包内生产入口读取分别验证；完整跨进程鼠标操作仍待验收。
- 下一步用户执行`sudo dpkg -i /home/wzx/ai-selection_0.1.15_amd64.deb`，再退出旧版并
  启动新应用。仅密钥环中的Key需重新填写；已有JSON可直接用。不宣称安装或云端成功。
