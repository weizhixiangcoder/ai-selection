# IC来源进程关联临时工具

用于复核实验机制，不是生产功能、安全沙箱或自动验收工具。默认不运行；Python session/
rounds需AI_SELECTION_ISOLATED_NATIVE_PROBE=1。固定仓库/home/wzx/ai-selection、显示:1。
session读取/tmp下对应probe.cpp，先人工复制归档文件到该路径；helper需用xcb/xcb-res编译为
/tmp/wps-source-xres。需已安装GUI/Agent、build/selection-fixture、WPS、Fcitx开发包等。

link为仅interface批，strict为额外限定member=FocusIn批，不得混用探针或结果目录。
工作目录固定/tmp/ai-selection-wps-source-link-20261103和source-strict-20261103。
目录必须全新且显示空闲；脚本覆盖配置/DOCX/日志而追加rounds，不能复用过期PID/state。
应在同一shell启动session与rounds，并trap终止和wait；确认WPS加载合成文档、坐标正确后运行。
仅操作隔离显示的合成材料，不能用真实文档；不点击技能/写回，模型配置不是禁请求机制。
临时Bridge的Commit硬拒绝；UUID→sender仅存内存不落日志，IC销毁时清缓存。
GetConnectionUnixProcessID在Verify内同步调用，可能扰动焦点时序，不可作为生产实现照搬。

source-rounds只存固定状态码及host/document PID是否不同。same-process是两个合成IC，
不是WPS双文档。正常退出仍要核查私有进程、显示和DOCX一致；SIGKILL不保证清理。
Control.Verify参数PID来自本实验XRes，不是生产Agent认证的来源快照。
