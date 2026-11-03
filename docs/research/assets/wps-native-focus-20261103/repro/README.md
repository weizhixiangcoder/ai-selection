# 隔离原生WPS焦点诊断脚本

这两个脚本是2026-11-03实验操作的归档，不是生产功能、通用端到端测试或安全沙箱。
归档时只添加显式环境变量门禁；其他实验逻辑保持原样。依赖本仓库build/selection-fixture、
已安装GUI/Agent、Fcitx5开发包、WPS、Xephyr、kwin_x11、xdotool、python3-dbus及私有总线。

硬编码仓库为/home/wzx/ai-selection、显示为:1、工作目录为
/tmp/ai-selection-wps-native-validation-20261103。会覆盖该目录的配置、合成DOCX和日志；
不会清空旧rounds.jsonl，重复实验必须另行归档旧目录并修改路径。不得直接在用户显示上运行。
脚本运行WPS并非OS级隔离，不能据此保证第三方程序没有其他副作用。

1. 先人工检查显示:1空闲、工作目录无须保留、当前源码与manifest散列匹配，以及依赖齐备。
2. 只有确认隔离条件后，设置AI_SELECTION_ISOLATED_NATIVE_PROBE=1运行wps-native-session.py。
   它使用临时Bridge/探针、私有Fcitx/总线、合成锁屏服务和临时产品配置，不重启用户Fcitx。
3. WPS布局必须与initial.png一致并最大化。脚本使用固定坐标，布局变化必须重新确认合成文档。
4. wps-native-rounds.py接受起止轮次；本次先1 4，再5 40。偶数仅暂停测试GUI，finally恢复；
   Agent继续运行。不得点击AI技能/写回按钮；本轮无模型服务、未发模型请求、未提交正文。
5. 完成后终止session脚本，确认私有进程退出，并比较合成DOCX与original.docx。

SIGKILL或系统中断不能保证finally执行。暂停进程PID只来自本次临时environment.json，
旧目录含过期PID时不得运行rounds脚本。原始Fcitx/WPS日志不宜提交，需按报告的白名单归档。
截图只记录合成材料；final-document.png不是写回结果。复现结果不得补入本次40轮分母。
