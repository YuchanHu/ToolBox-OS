# ToolBox OS · 相机遥控 UI 改造

[完整任务包](ToolBoxOS-Camera-UI.zip) · [Codex 启动指令](CODEX.md) · [开发任务书](TASK.md) · [实板性能规范](PERFORMANCE.md)

解压 ZIP 后，从 ToolBoxOS-Camera-UI/README.md 开始。原型文件在 prototype/ToolBoxOS-Camera.html，提供 30 个场景。归档包含页面映射、测试命令、48 项验收用例、13 项实机检查和帧时间判定工具。单张媒体回看的删除按钮采用最终版 208 × 66 贴底布局。

**实板动画性能为 P0 验收项。** 目标 60 FPS，11 个场景各 3 轮。每轮有效帧率至少 57 FPS，P95 帧间隔不超过 20 ms，超过 33.333 ms 的间隔占比至多 1%，最长间隔不超过 50 ms。每项单独判定，任何缺测或未达标都不能签收。

当前提交交付开发任务和验收工具。相机固件实现与实板性能验证由后续开发完成。数值门槛、采集位置和复测要求见性能规范。
