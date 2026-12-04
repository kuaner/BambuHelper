# BambuHelper P4 维护说明

维护前请阅读 [README](README.md) 和 [P4 安装与配网指南](docs/P4-INSTALL-AND-PROVISION.md)。修改显示配置、备份格式或刷写方式时，同步更新用户说明。

- P4 看板语言在设备网页 **Print screen → P4 dashboard language / 看板语言** 中设置，随显示配置保存、导入和导出。看板文案维护在 `src/p4_dashboard_text.h`，打印阶段编号和英文名称沿用 `include/bambu_state.h`。修改文案后检查两种语言的原生预览、P4 Sans 字形、自定义仪表标签和 12/24 小时制。
- 区分实板结果和桌面预览。发布后核对 CI 的最终结果、Release 状态和附件列表。

`v4.2.0` 的 47 项固件主机测试全部通过，包含 3 项新增的语言与字形测试。Rev1.3 和 Rev3.1+ 均已通过编译。设备上的语言切换和重启后恢复设置仍待实测。
