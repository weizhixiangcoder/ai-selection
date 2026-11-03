# 临时预绑定身份观察工具归档

仅用于解释本轮实验，不是生产代码、稳定测试入口或安全沙箱。所有Python运行脚本都需
AI_SELECTION_ISOLATED_NATIVE_PROBE=1人工opt-in；probe.cpp本身不是可运行应用。
依赖/坐标限制继承前轮repro说明，仓库固定/home/wzx/ai-selection，显示固定:1。
运行前必须检查显示空闲、目录未用、所有PID仍属当前隔离会话；不可在用户显示运行。

batch-session读取/tmp/wps-prebind-probe.cpp，必须先将归档同名文件放到该临时路径。
该session固定写/tmp/ai-selection-wps-prebind-batch-20261103；rounds按1 40运行。
boundary-session固定写/tmp/ai-selection-wps-prebind-boundaries-20261103；boundaries脚本
创建同program合成IC观察UUID切换、销毁、密码和终端状态，不提交正文。
会覆盖临时配置/合成DOCX/日志，rounds追加旧文件；必须新目录，不能复用过期environment。

应将session与rounds置于同一受控shell，trap终止session并等待清理。独立后台启动可能
随执行器结束被清理。本轮先行8次即为中断批次，不能删除后只报告成功批。
SIGSTOP仅限测试GUI，finally尝试恢复；SIGKILL不能保证清理。用户服务不得重启。

临时Bridge源码在Commit入口直接返回EXPERIMENT_COMMIT_DISABLED；生产源码不改。
模型指向本地端口9不代表代码禁模型，必须不点击技能并核对原始日志零模型请求。
UUID只存内存并输出相等布尔值；敏感/终端字段是快照而非累计违规闩锁。
Begin只是实验时点，不是来源已认证的生产绑定。禁止把观察脚本吸收为正式租约实现。
