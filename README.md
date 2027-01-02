# ColorFolder

版本：0.0.3

参考 Folcolor 实现的彩色文件夹与自定义图标工具。

- 单文件运行，无额外运行库依赖：32 位版本兼容 Windows 2000 及以后所有版本（PE `5.00`），64 位版本兼容 Windows XP x64 及以后所有版本
- 主界面单实例：重复启动只把已有窗口还原并置顶（并同步 `--folder` 目标目录）；右键快捷项与命令行动作执行完即退出，无托盘图标
- 自绘 Fluent / WinForms 风格现代界面，支持 DPI 缩放、最大化与手动调整窗口时控件随动

## 功能

- **40 种内置彩色文件夹图标**：20 色 × 2 样式（经典立体 / 扁平现代），图标为原创绘制
- **自定义图标**：支持 `.ico` / `.exe` / `.dll`；`.ico` 直接复制到 `custom\`，`.exe` / `.dll` 可按「图标序号」选择任意一个图标组，只提取该图标保存为 `custom\<名称>_<序号>.ico`（不复制整个程序，避免占用数百 MB），原文件移动或删除后仍有效；兼容老程序的 4/8/24bpp 非透明通道图标与纯单色图标
- **拖放支持**：把文件夹拖到窗口可直接设为目标目录；把 `.ico` / `.exe` / `.dll` 拖进窗口可直接选为自定义图标（拖入后仍需点对应「应用」按钮才会写入文件夹，不自动修改）
- **恢复默认**：清除 `desktop.ini` 中的图标设置
- **资源管理器右键菜单**：Win7+ 为与 Folcolor 一致的 16 项静态级联菜单（Windows 静态注册表级联菜单的硬上限）：14 个常用色色块一键设置 + 分割线 +「恢复默认」+ 分割线 +「启动 ColorFolder」；Win2000/XP/Vista 不支持 `SubCommands`，EXE 内嵌 `IContextMenu` / `IShellExtInit` 扩展，安装时自动释放到 `%APPDATA%\ColorFolder` 并注册（卸载时自动清理），提供带色块图标的真正二级菜单「彩色文件夹 ▶」（14 色 + 恢复默认 + 启动 ColorFolder），Win2000/XP 上会自动重启 Explorer 让菜单立即生效。分发只需单个 `colorfolder.exe`，无需另外携带 DLL。完整的 20 色 × 2 样式（40 个内置图标）、自定义图标与刷新图标均在程序窗口内
- **中英文界面**：可随时切换，配置保存在 exe 同目录 `colorfolder.ini`；自定义图标选择仅在当前会话有效，重启后默认回到内置图标
- **系统特殊文件夹保护**：桌面、文档、下载、图片、音乐、Program Files 等目录拒绝修改，避免破坏系统 `desktop.ini`

## 构建

需要 Visual Studio MSVC 工具链与 Windows SDK（先运行 `vcvarsall.bat x64` 或 `vcvarsall.bat x86`），在项目根目录执行：

```bat
nmake                          :: build\x64\debug\colorfolder.exe
nmake CONFIG=release           :: build\x64\release\colorfolder.exe
nmake ARCH=x86                 :: build\x86\debug\colorfolder.exe
nmake ARCH=x86 CONFIG=release  :: build\x86\release\colorfolder.exe
nmake clean                    :: 清理构建产物
```

> **32 位与 64 位条件编译**：`ARCH=x86` 定义 `CF_WIN2000`，把 EXE 与内嵌 DLL 的 PE 版本/子系统降为 `5.00` 并清零现代 `DllCharacteristics`，不静态导入 XP 才有的 `CommandLineToArgvW` / `CheckTokenMembership`，因此一个 `build\x86\release\colorfolder.exe` 即可从 Windows 2000 一直运行到 Windows 11；由于同一份 32 位程序还要在 XP~Win11 上保持完整功能，Win2000 与 XP+ 的差异由 `Util_IsWin2000()` 在运行时切换（字体、原生 hint、UAC 提权、注册表 WOW64 标志）。`ARCH=x64` 不定义 `CF_WIN2000`，**所有 Win2000 兼容分支在编译期直接剔除**（直接使用 `CommandLineToArgvW` / `CheckTokenMembership` / `KEY_WOW64_64KEY` / Segoe UI / `EM_SETCUEBANNER`），PE 保持 XP x64 以上的标准 6.0，体积更小、少一层运行时判断。内置图标与色块均带按 alpha 正确生成的 1bpp AND 透明掩码，色块使用 32bpp 而非调色板格式，避免 Win2000 下图标黑底与菜单色块颜色失真。

Makefile 使用 `/GS- /Gy /Zc:inline`，release 启用 `/O1 /GL /LTCG /FIXED /OPT:REF /OPT:ICF=2` 并合并只读节。构建时先生成 Win2000/XP/Vista 二级菜单扩展 `colorfolder_shell.dll`（作为中间产物放在 `build\<arch>\<config>\shellex\` 下），再以 `RCDATA` 内嵌进 `colorfolder.exe`，因此发布时只需要单个 EXE，不需要附带任何独立 DLL。

## 使用

### 图形界面

直接运行 `colorfolder.exe`：

1. 在「目标文件夹」选择或输入要修改的文件夹，也可直接把文件夹拖进窗口（或从右键菜单「启动 ColorFolder」带入当前文件夹）
2. 选择样式与颜色，或点「浏览图标...」/ 直接拖入 `.ico` / `.exe` / `.dll` 选择自定义图标；选择 `.exe` / `.dll` 后可用「图标序号」旁的 `<` / `>` 切换文件内的多个图标
3. 「悬停提示」直接在输入框内填写，空输入框显示灰色 hint 说明用途；留空则无提示，填写则显示提示文字。点「应用提示」或按 Enter 生效，「清除提示」移除提示，Esc 还原为当前已生效内容
4. 点「应用图标」生效所选图标，「恢复默认图标」只还原系统图标；图标与提示两组操作互不干扰
5. 底部「安装右键菜单 / 卸载右键菜单」管理右键集成，「刷新图标」通知资源管理器重读图标

### 命令行

所有动作执行完立即退出，适合脚本与右键菜单调用：

| 参数 | 说明 |
|---|---|
| `--folder=<路径>` | 指定目标文件夹；单独使用时打开界面并选中该文件夹 |
| `--index=<0..39>` | 直接应用内置图标（0..19 经典立体，20..39 扁平现代；同色按 20 色顺序） |
| `--custom=<图标路径>` | 应用自定义图标（`.ico` / `.exe` / `.dll`，自动部署到 `custom\`） |
| `--icon-index=<序号>` | 配合 `--custom` 选择 `.exe` / `.dll` 内的第 N 个图标组（从 0 开始，默认 0） |
| `--reset` | 恢复默认文件夹图标 |
| `--infotip=<文字>` | 设置文件夹悬停提示文字；留空则清除 |
| `--install` | 安装资源管理器右键菜单（HKLM，需要管理员权限） |
| `--uninstall` | 卸载右键菜单并清理 HKCU 旧项 |
| `--refresh` | 通知资源管理器刷新图标 |
| `--no-elevate` | 内部使用：提权子进程不再请求 UAC，防止递归 |

示例：

```bat
colorfolder.exe --install
colorfolder.exe --index=7 --folder="D:\MyFolder"
colorfolder.exe --custom="D:\icons\my.ico" --folder="D:\MyFolder"
colorfolder.exe --custom="C:\Windows\System32\shell32.dll" --icon-index=10 --folder="D:\MyFolder"
colorfolder.exe --reset --folder="D:\MyFolder"
colorfolder.exe --uninstall
```

### 右键菜单与 UAC

Win7+ 菜单注册在 `HKLM\Software\Classes\Directory\shell\ColorFolder`（Win11 新右键菜单不会展开 HKCU 下的 legacy 级联菜单；同时 HKLM 的纯级联父项不带 `command` 子键，与 Folcolor 一致）。Win2000/XP/Vista 则由 `--install` 从 EXE 内嵌资源释放扩展到 `%APPDATA%\ColorFolder\colorfolder_shell.dll`，调用 `DllRegisterServer` 注册 `HKLM\Software\Classes\CLSID\{8F3B1C2D-4E5A-4F6B-9A7C-1D2E3F4A5B6C}` 与 `Directory\ShellEx\ContextMenuHandlers\ColorFolder`，并在 `InprocServer32` 下记录 `colorfolder.exe` 的完整路径供 Explorer 回调；Win2000/XP 上随后重启 Explorer 以加载新扩展。安装/卸载时程序用 `CheckTokenMembership` 检测管理员组（Win2000 上动态解析，缺失时回退 `TokenGroups` 检测），XP+ 非管理员会通过 `ShellExecuteExW("runas")` 自动请求提权，并对所有 HKLM 访问使用 `KEY_WOW64_64KEY` 避免写入 `Wow6432Node`（Win2000 与 32 位 XP 拒绝时回退原生视图）。

修改文件夹图标或恢复默认时同样会自动以管理员身份执行（与 Folcolor 的 `requireAdministrator` 行为一致）。若用户取消 UAC，则退回当前权限继续尝试修改。提权子进程带 `--no-elevate`，防止递归弹窗。

> 若从受限环境（如某些内置预览面板）启动导致无法弹出 UAC，请从 Windows 资源管理器双击运行，或在管理员终端执行 `colorfolder.exe --install`。

### Win2000/XP/Vista 的二级菜单扩展 DLL

Win2000/XP/Vista 不支持 Win7 才引入的 `SubCommands` 静态注册表级联菜单，要实现带色块的二级菜单，Explorer 必须在自身进程内加载一个 COM 上下文菜单处理器（`InprocServer32` 指向的 `.dll`）。EXE 无法被 `LoadLibrary` 当 DLL 加载，因此这一步在 Windows 机制上无法绕过。

本项目的处理方式：

- 扩展代码（`shellex.c`）在构建时编成 `colorfolder_shell.dll`，并以 `RCDATA(200)` **内嵌进唯一的 `colorfolder.exe`**；分发、拷贝、升级始终只需要一个 EXE，无需单独携带 DLL。
- 仅在 **Win2000/XP/Vista** 执行 `--install` 时，程序把内嵌资源释放到 `%APPDATA%\ColorFolder\colorfolder_shell.dll` 并注册；**Win7 及以上从不释放、不注册、不加载该 DLL**，直接使用 HKLM 静态级联菜单。
- 执行 `--uninstall` 时，除清理注册表外，还会自动删除释放出来的 `colorfolder_shell.dll`（以及占用冲突时的 `colorfolder_shell_new.dll`），并在目录为空时移除 `%APPDATA%\ColorFolder`。Win2000/XP 上会先重启 Explorer 释放旧 DLL 映射再删除；Vista+ 若 Explorer 仍映射着该文件，删除会在其释放后或下次重启资源管理器时生效。
- Win2000 下无需 UAC：请以管理员身份登录执行 `--install`；32 位版本在 XP 及以上仍会按正常流程请求 UAC 提权。

## 实现原理

- 图标写入目标文件夹的 `desktop.ini`：`[.ShellClassInfo]` 的 `IconResource`（Vista+ 的 `路径,索引` 格式）与 `IconFile` / `IconIndex`（Win2000/XP 兼容格式）。写入后显式确保目录带 `FILE_ATTRIBUTE_SYSTEM`（部分 Windows 版本上 `PathMakeSystemFolderW` 不会设置该位，`desktop.ini` 将不生效）。
- 悬停提示写入 `[.ShellClassInfo]` 的 `InfoTip`，Win2000 ~ Win11 均有效；`desktop.ini` 统一保持 UTF-16 LE（带 BOM）编码，避免中文提示文字在记事本默认 UTF-8 无 BOM 情况下乱码。Vista+ 同时用 `FCSM_INFOTIP` 同步 Explorer 缓存，修改后立即生效。
- 不提供文件夹名称文字颜色与背景图片：`[ExtShellFolderViews]` / `[{BE098140-...}]` 的 `IconArea_Text`、`IconArea_Image` 仅在 Windows XP 有效，Vista 及之后的资源管理器已忽略这些字段。
- **Vista+ 通过 `SHGetSetFolderCustomSettings`（shell32.dll 序号 709，`FCS_FORCEWRITE` + `FCSM_ICONFILE`）设置图标**：这是资源管理器「属性 → 自定义 → 更改图标」使用的官方 API，会同步失效 Explorer 内部的文件夹设置缓存。直接手写 `desktop.ini` 会让该缓存保留数秒，造成「过一会才显示」的延迟；经序号动态解析，Win2000/XP 仍走直接写 `desktop.ini` 的兼容路径。
- 修改后执行强制刷新组合：`SHChangeNotify(SHCNE_ASSOCCHANGED)`（Folcolor 同款）→ `SHCNE_UPDATEITEM` / `SHCNE_UPDATEDIR`（`SHCNF_FLUSHNOWAIT`）→ 向所有 `CabinetWClass` 窗口与桌面（`GetShellWindow()`）发送 `WM_COMMAND 41504`（文件夹选项「应用」刷新）与 `28931`（视图刷新）→ 广播 `WM_SETTINGCHANGE`。无需重启 explorer.exe，一次性进程也不阻塞等待。
- 图标资源 ID：`1` = 应用图标，`2..41` = 40 个内置图标（Windows 图标索引 `ICON_INDEX(i) = i + 1`），`42..61` = 20 个色块（右键菜单用）。内置图标与色块均由 2048 画布超采样绘制，内置图标含 16/24/32/48、色块含 16/32/48 的 32bpp BMP 条目（均带按 alpha 正确生成的 1bpp AND 透明掩码），兼容 Win2000/XP 与高分屏小尺寸视图；另含 256×256 无损 PNG 条目供 Vista+ 高质量缩放。色块不使用 4bpp 调色板，以免 Win2000 菜单绘制时颜色映射失真。
- 自定义图标提取：`ExtractIconExW` 按图标组序号读取，并将 `HICON` 序列化为独立 32bpp `.ico`。老程序的 4/8/24bpp 图标不含 alpha 通道，透明信息保存在 `GetIconInfo().hbmMask` 的 1bpp AND mask 中；导出时以该 AND mask 为准并合成对应 alpha，避免把整张图标误判为全透明。多个图标组通过 `--icon-index` 或界面上的序号切换按钮选择。

## 目录结构

```text
Makefile          四配置 nmake 构建脚本
main.c / main.h   入口、命令行解析、DPI 感知、主消息窗口
ui.c / ui.h       主界面与响应式布局
theme.c / theme.h 自绘按钮控件与 Fluent 风格绘制
grid.c / grid.h   自绘图标网格
dlg.c / dlg.h     现代自绘消息框与共享模态框架
about.c / about.h 关于对话框与主页入口
folder.c / folder.h   desktop.ini 读写与资源管理器刷新
shell.c / shell.h     HKLM 右键菜单安装/卸载与 UAC 提权
shellex.c             Win2000/XP/Vista COM Shell 扩展源码（内嵌 RCDATA 到 EXE）
shellext.h            主程序与扩展共享的 CLSID / 命令 ID / 注册表路径常量
config.c / config.h   colorfolder.ini 配置读写
lang.c / lang.h       中英文案与颜色表
util.c / util.h       字符串/路径工具
main.rc / resource.h / icons.h  资源定义与图标索引映射
icons/            40 个内置彩色图标 + main.ico（应用图标）
swatches/         20 个多尺寸色块图标
```
