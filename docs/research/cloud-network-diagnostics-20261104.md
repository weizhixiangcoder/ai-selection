# 云端网络失败修正与验证（2026-11-04）

## 用户问题与边界

点击测试已保存配置得到CLOUD_UNAVAILABLE、HTTP0、网络错误3、10088ms。
本轮使用当前已保存接口和模型；Key仅由本机配置读入内存，不输出、修改或写入命令行。
真实请求仅合成文本`Reply with OK.`，不采集用户选区、文档或剪贴板。

## 证据与判断

- 当前配置的目标域名是sectoken.cn；系统getent查询失败；Google公共DNS接口查询
  返回Status=3，无A记录。这是当前观测，不代表域名永久状态或Key无效。
- 当前终端已有代理；该目标CONNECT200后TLS unexpected EOF，最终HTTP000；相同
  代理下example.com HTTP200、证书校验成功。不能把CONNECT成功当模型接口成功。
- 用本轮实际OpenAIProvider在systemd用户会话发合成请求，15192ms后HTTP0、Qt网络
  错误3，返回CLOUD_DNS_FAILED。Qt本机头文件将值3定义为HostNotFoundError。
  这不是原GUI点击事件抓取，也不是完整桌面代理环境相等的证明。
- 历史密钥环迁移会阻断有效JSON读取；当前已恢复JSON。前轮旧/新凭据读取与请求
  Authorization、地址、JSON字节对照相同；旧读取在当前网络同样失败，不能单靠回滚
  凭据模块修复外部解析路径，也不能据此否定历史成功事实。

## 最小修改

Provider区分DNS、代理、TLS、拒绝连接、网络超时，保留未知网络、HTTP鉴权/额度、
协议错误和整体deadline语义。代理错误优先于407，两个有/无正文错误路径一致。
设置页及结果页使用同一双语失败解释；DNS失败明确尚未验证Key/模型/余额。
不改系统DNS/hosts、不接管代理、不替换域名、不关闭证书验证、不自动重试模型请求。
不记录底层错误正文或原始网络errorString。

## 红绿验证

- 初次新增20组网络分类用例，旧实现18组失败（未知错误2组保留原码通过）。
- 设置双语8类原因16组，旧实现全部失败。
- 审查补充407代理认证2组，修改前失败；另将整体任务超时与网络连接超时区分。
- 全套初跑13组CTest中runtime-logging失败：旧用例仍断言DNS为CLOUD_UNAVAILABLE。
  已将该关联用例改为准确DNS分类，不修改日志字段或脱敏规则。
- 最终普通Debug完整构建成功，Provider41/41；双语原因及既有阶段反馈34/34，
  设置反馈33/33（临时配置、隔离D-Bus、offscreen，不写真实设置）。
- 最终常规CTest13/13、设计70/70通过。独立只读审查发现407优先级及任务超时文案
  两项问题，均已增加测试并修复；407额外覆盖无Qt网络错误枚举的有/无正文情况。
- 最终Provider复编后再次在桌面用户会话验证，15190ms、HTTP0、网络错误3、
  CLOUD_DNS_FAILED；Cloudflare公共DNS查询亦Status=3。没有云端成功结论。

日志位于`/tmp/ai-selection-dns-{provider-final,scope-final,settings-final,verified-ctest,verified-design,final-current-check}.log`。
临时证据不纳入Git，也不保证跨系统清理后仍存在；上述结论与边界以本文为准。

## 打包与安装边界

按已批准的源码树外私有Key路径执行`dpkg-buildpackage -us -uc -j8`成功，包内常规
CTest13/13、设计70/70；私有构建双语/阶段专项34/34通过。源码归档布尔扫描确认没有
私有Key，且不含私有GUI打包暂存目录。二进制包核验含新DNS分类及批准的私有资源，
Agent不含私有Key。包路径`/home/wzx/ai-selection_0.1.15_amd64.deb`，SHA256为
`c92cbfb92f8acaa6333736b2c4a2cc7cd78da16565851aad9b8e41106d479e6d`。
本轮未安装/重启主会话应用，已安装GUI与新包不同；本节仅为构建后审计记录，
不宣称新界面已在主会话生效。包及其调试包仍含可提取私有凭据，禁止公开分发。

## 未完成验收

DNS/代理故障尚未恢复，真实云端未收到目标HTTP响应，无法验证模型、鉴权或翻译。
需要服务方确认当前域名解析/服务状态，或用户提供该接口可用时的DNS/代理/VPN条件。
不得擅自从其他客户端读取凭据或将用户Key发往猜测的备用服务。
