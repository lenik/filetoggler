# filetoggler

`filetoggler`（别名 `ft`）是一个双模式（GUI/CLI）文件切换工具，通过将文件移入禁用目录（默认 `.disable.d`）来快速启用或禁用文件。

## 主要特性

- **双模式运行**：无文件参数或非 TTY 环境下启动 BUI 图形界面，带文件参数时进入命令行模式
- **灵活的禁用目录与命名规则**：支持自定义禁用目录（`-D`）、前缀（`-p`）与后缀（`-s`）
- **直接还原禁用文件**：支持对 `ft .disable.d/file` 直接切换并还原
- **Bash 自动补全**：同时为 `filetoggler` 与 `ft` 提供选项、文件名与已禁用文件名补全
- **图形界面功能**：目录树、多视图模式、排序、多选、重命名、方案（Profile）管理与权限不足时自动提权

## 构建

```bash
meson setup build -Dbui_path=/path/to/BUI
meson compile -C build
meson test -C build
sudo meson install -C build
```

## 许可证

Copyright (C) 2026 Lenik <filetoggler@bodz.net>

采用 **AGPL-3.0-or-later** 许可。完整文本见 `LICENSE`。
