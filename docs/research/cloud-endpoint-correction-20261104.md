# 云端接口更正与对照验证（2026-11-04）

## 授权与最小设计

用户确认将代码默认接口及当前本机配置改为`https://sectoken.cqcyht.com/v1/responses`，
保留原已保存Key和`gpt-6.1-sol-pool`模型。仅一次授权的本机配置更正，不为其他用户
实现静默跨域迁移。包内Key精确绑定新完整接口，旧域名及新域名变体均不得回退共享Key。
Key不进入源码/Git/日志/命令行；配置仍使用既有Credentials权限与原子替换流程。

## 关键对照证据

只读核对Codex选中provider和进程显式覆盖：基础地址是sectoken.cqcyht.com/v1，
默认模型gpt-6-sol-plus，无model/provider CLI覆盖；划词保存地址仍为sectoken.cn，
模型gpt-6.1-sol-pool。两个Key仅在内存比较，相等，不输出值/散列或复制Codex Key。
此前“完全相同配置”前提不成立，但用户提供的Codex成功线索促成实际定位。

复用当前项目实际OpenAIProvider库，在systemd用户会话发送`Reply with OK.`：

| 地址 | 模型 | 结果 |
| --- | --- | --- |
| 原保存sectoken.cn | 原划词模型 | 15195ms，HTTP0，网络错误3，CLOUD_DNS_FAILED |
| Codex实际sectoken.cqcyht.com | 原划词模型 | 23422ms，HTTP200，网络错误0，completed且输出非空 |
| Codex实际sectoken.cqcyht.com | Codex配置模型 | 31803ms，HTTP200，网络错误0，completed且输出非空 |

两条新域名测试仅使用划词已保存Key、临时探针显式目标，不修改持久配置，不打印回复。
没有关闭证书验证、改变代理、绕过DNS或使用假模型；成功证明当前请求实现与原划词
模型在该接口可工作，不代表五宿主翻译、长文本或写回已完成本轮回归。

## 红测试

修改默认常量之前：明确新默认地址断言失败，旧域名禁止共享Key回退断言失败。
新增域名变体覆盖HTTP、query、fragment、凭据userinfo及多余路径斜线，保留删除禁用、
用户Key优先、已有自定义配置不覆盖、诊断/实验不初始化等回归。

## 后续验证

使用当前实际Credentials实现从原绑定读Key，将同一个Key保存到新地址并回读比较，
再同步QSettings的cloud/endpoint，模型逐项比较保持。目录/文件权限仍0700/0600。
助手编译初次错误链接app-support（不含Credentials），在尚未同步配置时重启了旧GUI；
改为编译真实credentials.cpp及moc后同步成功并再次重启，不掩盖此前工具编译失败。

更新配置后，实际Provider读取保存配置请求HTTP200、错误0、3336ms completed且输出
非空；不再使用临时覆盖地址。随后在主会话对当前安装GUI53868，通过AT-SPI定位该GUI
自己的“模型配置”和测试按钮，真实鼠标点击“测试已保存配置”，观察到“云端连接成功，
可以开始划词。”。脚本跳过密码/文本输入控件，不读Key或模型正文，不接触其他应用。
此时安装的仍为旧默认值GUI：该验证证明本机配置修正生效，新默认值包安装另记。

默认值红→绿后，补充初始化/Controller保留旧域名的明确回归，最终默认值11/11、
Controller默认/保留/双语/阶段专项36/36、常规Debug最终CTest13/13通过。
独立只读审查确认补充用例关闭旧配置静默迁移覆盖缺口；设计70/70通过。
打包/安装结果继续按实际执行补记。

临时元数据日志位于`/tmp/ai-selection-endpoint-{red,green,saved-live,ui-live,ctest,design}.log`。
无Key值/散列或真实回复正文入日志；不能把连接测试成功扩大为五宿主完整翻译/写回认证。

最终执行`dpkg-buildpackage -us -uc -j8`成功，私有包SHA256为
`502d04a315283a94926c775cb9f5c35998a150b96475d40cb96152a5e3341e73`。包payload确认GUI
含新默认、不含旧默认，私有Key只在批准的GUI资源中、Agent不含；源码包边界验证仍通过。
因当前会话无非交互sudo授权，本轮未安装新deb，不把构建结果写成安装版验收；当前运行的
是已更新本机配置的旧安装GUI，后续需安装此包后再做启动和划词回归。
