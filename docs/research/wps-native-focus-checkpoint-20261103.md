# WPS原生焦点诊断续接检查点（2026-11-03）

> 历史准备检查点，已被[40轮原生验证报告](wps-native-focus-validation-20261103.md)接续。
> 下文“尚未采样”仅描述当时状态，不是当前待办；不要重复运行已有40轮实验。

基线`1e359fa`，本轮只完成源码比较与隔离环境准备，尚无编号样本、候选A/B或修复结论。生产源码、安装包和用户配置未改。

## 已确认

- 当前用户会话已与历史不同：AI后台2901、Agent3088、Fcitx3194，分别19:28:47/49/50启动；新插件散列仍为`261a2be15df7b49a8dbd33116b0e2f1fbfd1c330395500e949cd4e476eb11ac0`，Bridge/frontend同owner。历史“主显示后台未见”不再代表当前状态，但常驻稳定性仍未认证。
- 本项目`src/selection-agent/agent.cpp:226`先发送SelectionReady再发起Capture，其间异步查owner；入口不接受焦点不等于没有WM/宿主时序影响。
- 本地UOS对照：`/home/wzx/uos-ai/src/wordwizard/private/xclipboard.cpp:16`取PRIMARY，不捕获写回IC；`src/wordwizard/gui/aiquickdialog.cpp:931`用户点击写回才提交，`plugin-fcitx/fcitx5/uosai.cpp:344`届时取lastFocusedInputContext。不可直接照搬晚绑定，否则不能证明原IC。

## 已准备但尚未验证

临时脚本`/tmp/wps-native-session.py`创建`/tmp/ai-selection-wps-native-20261103`：私有总线/合成桌面锁屏服务/私有Fcitx/Xephyr/真实WPS合成DOCX/安装GUI与临时配置。复用现有native fixture，将目标program由合成名改为wps；临时Bridge副本只在Capture读取点插桩，不改生产文件。FocusIn/Out/Destroy记录及Capture读取点只含时间、轮次、布尔量，无正文、token或目标身份。

已编译并启动、拍摄合成文档初始截图；未做编号划选、模型调用或写回，不能把环境启动称机制验证通过。脚本尚有应清理的无效占位语句，当前不作为可交付测试代码；buffer需通过Control.Barrier及时刷新。临时材料可能随重启消失，若缺失应按既有`tests/integration/fcitx_focus_order_fixture.cpp`和`run_fcitx_focus_order.py`重建，不能只依赖/tmp。

用户要求压缩上下文时已停止私有session8742及其Fcitx8796、GUI8887等进程，合成DOCX cmp与初始副本一致。用户2901/3088/3194仍保留，未被重启；只读子代理结果已收集并关闭。

## 下一步

1. 重新核对当前服务及安装身份，重启隔离诊断环境，不动用户Fcitx。
2. 先采集固定数量正常入口组的成功/失败样本；Barrier刷新原生记录，关联鼠标释放、取词就绪、Capture及原生FocusIn/Out/Destroy，不将总线方法头顺序当原生顺序。
3. 候选对照可在**测试GUI**暂停时让Agent完成一次Capture以隔离入口显示影响，或仅在临时构建中将首次Capture完成移至SelectionReady之前。尚未实施或验证；必须保留单次捕获、原IC/双身份/敏感/取消守卫，不准把UOS晚取IC当同等安全方案。
4. 明确失焦/另一IC等负例仍拒绝；如未复现失败，报告未复现，不凭有限成功样本宣布修复。中文撤销独立延期。

下一轮开始前继续读06/14章与最新已安装9/10报告。未知未跟踪文件`scale@192.168.137.157`不读不动；版本0.1.15保持。压缩检查点不替代实验结果。
