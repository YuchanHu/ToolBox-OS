# 交给 Codex 的开发指令

请在 YuchanHu/ToolBox-OS 最新 main 基础上创建 feature/launcher-ui 分支，先解压 docs/launcher/ui/ToolBoxOS-Launcher-UI.zip 到仓库外的工作目录，阅读包内 README.md、TASK.md、PERFORMANCE.md、TESTING.md 和 qa 文件，验证原型校验和。以 prototype/ToolBoxOS-Launcher.html 为唯一视觉稿，使用现有 C++ / LVGL 实现。若主线已变化，先核对差异并保护已有改动。

按数字待机、指针表盘与样式选择、单项轮播、两级下拉的顺序完成开发，保留 A/B、应用排序、超时、亮度音量、Wi-Fi、充电状态、防烧屏和低内存回退。不要增加全部应用视图、数字秒数、秒环、Toast 或悬浮的首层状态条。保持相机、灯控和其他应用业务逻辑不变。

开始修改前建立基线。动效 60 FPS 是 P0 交付要求，须完成实板优化和逐轮判定。按 PERFORMANCE.md 完成 14 场景 × 3 轮，提交原始时间戳、判定结果和复测记录，单独验证静止功耗。禁止用桌面帧率、模拟数据、LVGL 定时周期或历史跑分证明达标。缺硬件时完成所有可做的开发、构建、回归和采样准备，明确写出待实板验证的项目及步骤，不得宣布验收通过。

完成后汇报代码变更、命令和结果、性能数据、耗电、遗留问题及硬件复测步骤。未经授权不刷写设备、不合并 main。
