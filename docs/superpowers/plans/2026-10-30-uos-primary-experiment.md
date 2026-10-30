# UOS PRIMARY兼容实验实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 验证不以活动宿主/AT-SPI隐私检查阻断的PRIMARY优先路径能否稳定产生WPS DOCX入口。

**Architecture:** 默认关闭CLI显式传递到Controller与Agent，仅实验且开启PRIMARY兼容时直接汇合释放/新revision并读取；保留原绑定和协议守卫。只读快照不因焦点变化清除，实验全程禁止模型及写回，其他失效不变。

**Tech Stack:** C++17 / Qt6 / DTK6 / XRecord / XCB / QtTest / Debian。

**Spec:** `docs/design/17-uos-primary-experiment.md`

## Global Constraints

- 仅X11、WPS Writer DOCX；默认路径不变，实验显式标记隐私未核实。
- 禁止模型请求、Fcitx提交、CLIPBOARD读取、模拟复制粘贴、全文读取及正文日志。
- 仅合成材料、正常安装认证，不修改保存用户文档或重启WPS/Fcitx。

### Task 1: 默认关闭的完整取词实验纵切片

**Files:** Agent/main/Controller CLI与实现；agent_wake_tests和scope_controller_tests；17章、设计合同/矩阵/验证目录、状态及changelog。

- [x] 写实验与默认路径对照、协议/取消/源失效负例，确认旧实现红测（Agent5项、Controller2项）。
- [x] 显式传递开关；实验跳过AT-SPI前置/活动宿主相等，但保持原绑定/预算/取消；禁止模型和写回。
- [x] 运行定向与完整回归、设计合同校验，独立审查；Agent48、Controller18、独立guard7通过，完整Debug三次10/11失败保留。
- [x] 完整构建deb并正常安装，核对成员散列，先3+3后20+20有效DOCX试次，再20+20同入口采样超过2秒及菜单点击全部通过。
- [x] 更新设计/逐次元数据/changelog并纳入同一提交，不将失败或夹具通过标为宿主认证。
