# filetoggler

`filetoggler` 用于通过将文件移入禁用目录（默认 `.disable.d`）来快速启用或禁用文件，拆分为两个软件包：

- **`filetoggler`**（命令 `filetoggler` / `ft`）：纯命令行工具，无图形界面依赖
- **`filetoggler-gui`**（命令 `filetoggler-gui` / `ft-gui`）：BUI 图形界面程序；在命令行传入文件参数（`ft-gui FILES`）时也可直接切换文件而不启动图形界面，行为与 `ft FILES` 一致

## 主要特性

- **命令行与图形界面分离**：`ft` 仅命令行；`ft-gui` 无文件参数时启动 BUI 界面，带文件参数时直接命令行切换
- **灵活的禁用目录与命名规则**：支持自定义禁用目录（`-D`）、前缀（`-p`）与后缀（`-s`）
- **直接还原禁用文件**：支持对 `ft .disable.d/file` 直接切换并还原
- **Bash 自动补全**：同时为 `filetoggler`、`ft`、`filetoggler-gui` 与 `ft-gui` 提供选项、文件名与已禁用文件名补全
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
