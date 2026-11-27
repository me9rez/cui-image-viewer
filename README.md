# 图片查看器（CUI）

一个用 [CUI](https://github.com/yappologistic/CUI) 写的 Windows 图片查看器：
打开一张图片后，自动列出它所在文件夹里的全部图片，左侧列表点击切换，
右侧查看器支持缩放与平移。**单文件 exe，零依赖，365 KB。**

![CUI](https://img.shields.io/badge/UI-CUI_1.5-blue) ![License](https://img.shields.io/badge/license-MIT-green)

![截图](docs/app-screenshot.png)

## 功能

- **文件夹扫描**：打开任意一张图片，所在目录的全部图片（png/jpg/jpeg/bmp/gif/tga）自动进入列表，显示文件大小
- **图片查看器**：滚轮围绕指针缩放、拖拽平移、双击切换适应/100%、透明图棋盘格背景，缩放平移带缓动动画
- **列表切换**：点击任意一项即加载；切换时销毁旧纹理，内存平稳
- **快捷键**：
  - `Ctrl+←/→` 或 `PgUp/PgDn`：上一张 / 下一张（支持长按连续切换）
  - `Home` / `End`：第一张 / 最后一张
  - `+` `-` `0` `1`：查看器缩放（0 适应，1 实际像素）
  - 方向键：查看器内平移（不与切换键冲突）
- **明暗主题**：顶栏一键切换，切换带过渡动画，选择持久化到 `viewer.state`
- **位置记忆**：最后查看的图片记在 exe 旁的 `viewer.state`，下次启动自动回到上次的位置和文件夹
- **原生文件对话框**：标准 Windows 打开对话框

## 构建

需要 CMake 3.20+ 和一个 C11 编译器（MSVC / GCC / Clang）。CMake 配置时自动从 GitHub 拉取 CUI v1.5.0。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

产物：`build\examples\...\image_viewer.exe`（约 365 KB）。

## 用法

```
image_viewer.exe            # 打开 exe 旁边的 sample.png（如有），或使用上次记忆
image_viewer.exe <图片路径>  # 打开指定图片并列出其所在文件夹
```

也可以启动后点“打开图片”选择任意图片。

## 代码结构

单文件应用（`image_viewer.c`，约 260 行 C99）：

- 文件夹枚举：Win32 `FindFirstFileA`（大小写不敏感扩展名过滤）
- 图片加载：`cui_image_load`（内置 stb_image，PNG/JPEG/BMP/GIF/TGA）
- 查看器：`cui_image_viewer`（缩放/平移/键盘全由组件处理）
- 列表：`cui_list_item`（图标 + 文件名 + 大小 + 选中态）
- 文件对话框：`cui_app_file_dialog`
- 位置记忆：单行文本文件 `viewer.state`
- 应用图标：`image_viewer.rc`（ID 1 的 ICO 资源，Win32 后端自动用作窗口/任务栏图标）

## 已知取舍

- 列表无缩略图（避免为几百张图解码全尺寸纹理；将来可加解码线程 + 缩略图缓存）
- 无 EXIF 显示、无编辑功能、GIF 取静态首帧
- 大图同步解码，首次打开可能有短暂卡顿

## 协议

MIT。UI 库 [CUI](https://github.com/yappologistic/CUI) 同为 MIT。
