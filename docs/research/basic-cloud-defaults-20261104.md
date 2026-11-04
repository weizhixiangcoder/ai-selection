# 内部云端预置验证（2026-11-04）

设计源：27章。默认cloud/sectoken Responses/gpt-6.1-sol-pool；可选源码树外Key资源
仅加入生产GUI，测试与Agent不注入。原有用户配置不被覆盖；用户密钥环Key优先，包内Key
仅默认完整endpoint匹配时回退，点击删除立即禁用回退，即使密钥环操作失败也不复活。
缺Key/锁定密钥环不再自动打开配置打断后台。诊断/实验不加载内置Key。

红测试：新增cloud-defaults构建因缺clouddefaults.h失败；原默认模型为gpt-5-mini。
实现后cloud-defaults通过，覆盖新模型/模式、用户Key优先、endpoint变体拒绝和删除禁用，
普通测试二进制无内置资源。Controller定向7/7通过（含init/cleanup）：新默认、兼容默认
同意、缺Key不弹设置、用户Key优先、删除成功/失败均禁用内置；设置缺Key专项3/3。
Key值未放日志/命令行/源码/客户端JSON；仅写源码树外0600私有文件供用户批准的构建。

私有Release构建成功59步；只做布尔扫描确认生产GUI含注入Key，Agent/普通GUI/
cloud-defaults及Controller测试二进制不含该Key。资源不是加密，内部deb和含GUI的调试包
均含可提取凭据，不能公开分发。未声称密钥环加密保护包内资源。

真实云端合成文本测试：直连DNS为gaierror（15.64秒），使用已有系统代理后SSLEOFError
（1.52秒）；curl仅获得代理CONNECT 200后TLS提前结束，不是目标服务HTTP 200。
复用实际OpenAIProvider及同默认模型/资源的私有临时Qt探针返回CLOUD_UNAVAILABLE、
http_status=0，credential_present=true（1.869秒），未输出Key或回复正文。
原始元数据在/tmp/ai-selection-baseline-cloud-probe.json、
/tmp/ai-selection-baseline-qt-probe/result.json。不能证明Key或模型无效，
也不能宣称真实云端开箱可用；当前阻塞是未得到目标HTTP响应，后续仍需网络可达后验收。

独立审查指出并修复：读取完成前不得抢用包内Key；用credentialsPending门禁拒绝云端
测试和生成，读取失败状态不被fallback隐藏。诊断/实验均不启动秘密读取且回调拒绝Key。
私有CMake构建强制源码树外，Debian规则自动切同级私有构建目录，源码排除.qt/CMake
生成物，避免生成的rcc C++进入源码包。此前源码内私有构建目录是已忽略的敏感临时产物，
不能加入源码包；后续私有包只从树外构建。用户批准不等于可以在源码包分发Key。
首次删除测试直接发saved绕过点击导致1失败，已改真实删除按钮并用合成信号控制成功/失败。
最终Controller8/8通过（含init/cleanup），增加读取中拒绝和实验不取Key；不抹除前次红结果。

最终只读安全复查通过：saved成功/失败都先结束pending；源码/构建/密钥路径REAL_PATH
后检查树外，拒绝符号链接绕过；实验模式读取/保存/删除及异步回调全部守卫。源码内
构建和符号链接树内构建的合成sentinel配置均exit 1。普通最终build及CTest 13/13通过
（18.19秒），设计70/70通过；日志在/tmp/ai-selection-basic-final-{build,ctest,design}.log。
这些结论不覆盖真实云端、安装或全部桌面宿主验收。
