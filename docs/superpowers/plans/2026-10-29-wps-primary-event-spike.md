# WPS PRIMARY事件最小实验计划

**目标：**验证UOS AI的选区变化/释放汇合机制是否减少本项目在WPS DOCX中的取词延迟，不修改展示生命周期。

**设计：**见`docs/research/uos-wps-docx-long-run.md`第2节；用户授权长程最小实验循环，不意味着放宽安全合同。

1. `PrimarySelection`增加无正文owner变化通知，新增合成新revision/重复/伪造事件测试，先红后绿。
2. `Agent`只在当前候选释放后、截止前唤醒既有读取；单个在途AT-SPI或PRIMARY，变化在途只记唤醒，不并发抢读。完成、取消和失效清理在途状态。
3. 定向PRIMARY/代理守卫及全量CTest；更新事件驱动设计/合同，不改变privacy/owner/时限断言。
4. 构建安装deb并核对散列，使用合成DOCX做小样本安装版观察，再据证据决定扩到20次或返回分析。
5. 更新长期记录、实施状态、changelog与workflow-state；只提交证据相符的片段，不把夹具通过当宿主通过。
