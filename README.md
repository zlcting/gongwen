# 公文排版助手

**[下载 Windows 绿色版 v1.1.0（ZIP，7.2 MiB，含三款公文字体）](https://github.com/zlcting/gongwen/releases/download/v1.1.0/GongWen-1.1.0-win32-portable.zip)** · [最新发布说明](https://github.com/zlcting/gongwen/releases/latest) · [SHA-256 校验文件](https://github.com/zlcting/gongwen/releases/download/v1.1.0/GongWen-1.1.0-win32-portable.zip.sha256)

面向 Windows 7 至 Windows 11，支持离线批量排版 DOCX。程序免安装，无需额外安装运行库或 WPS 插件。排版结果另存为可编辑副本，原件保持不变。

## 快速上手

1. 将 ZIP **完整解压**到本地可写目录，保留同级的 `fonts` 文件夹，双击 `GongWen.exe` 启动。
2. 打开右下角的**字体管理**，点击“重新检测”。若提示缺少字体，可选“临时加载”并保持程序运行，或点击“一键安装缺失字体”（需要管理员权限）。字体齐全可直接开始排版。
3. **拖入一个或多个 DOCX**，或点击“添加文件”。选中文件，点击“识别预览”，核对标题、主送机关和落款。可手动修改段落类型或选择“保留原格式”。
4. 确认后点击**一键排版**，程序会处理整个队列。例如，`通知.docx` 会在原目录生成 `通知_已排版.docx`，重名时自动编号。
5. 双击已完成的行，用系统默认应用打开副本。建议在 **WPS 打印预览**中检查标题、奇偶页码、落款和表格分页。

单个文件最大 100 MB。请先将 DOC、WPS 或 DOCM 文件在 WPS 中另存为普通 DOCX。若预览后修改了原件，请重新预览。处理失败时可双击对应行查看原因。

## 离线字体管理

绿色版 ZIP 的 `fonts` 文件夹包含方正小标宋简体（大标题）、仿宋_GB2312（正文及三、四级标题）和楷体_GB2312（二级标题及签发人姓名）。黑体、宋体和 Times New Roman 由本机提供。程序不会联网下载或自动安装字体。

如需单独补充字体，可从仓库的 [dist/fonts](dist/fonts/) 目录获取这三款字体，或使用其他来源可信、已获授权的字体文件。

1. 把常规字形的 .ttf 或 .otf 文件放进 EXE 同级的 fonts 文件夹，也可点“选择文件夹”指定本机或 U 盘上的目录。目录选择仅本次有效。复制文件后点“重新检测”。
2. 对照“字体包文件”一列核对匹配。按文件内部的字体家族名识别，改文件名无效。同名字体按文件名排序取第一个。没有匹配文件时，安装按钮灰显。程序会跳过已有字体和无关文件。
3. 点“一键安装缺失字体”，允许 Windows 的管理员请求，再核对清单并确认。安装面向所有用户，安装后自动复检。若 WPS 仍未显示新字体，请保存工作并重启 WPS。永久字体可通过 Windows 字体管理界面卸载。
4. 也可选择“临时加载”。请保持程序运行和字体目录可访问。在“字体管理”中点“卸载临时字体”或正常退出时，程序会尝试卸载。改为永久安装前请先卸载临时字体。

没有字体文件时，可勾选“缺失时自动使用可用的替代字体”。楷体_GB2312 可替换为楷体，仿宋_GB2312 可替换为仿宋，方正小标宋简体可替换为宋体。替代默认关闭，仅本次运行有效。只在生成新副本时写入已启用且本机可用的替代名称。模板、原件和已有副本保持不变。替代字体的字形与分页可能不同，要求指定字体的正式材料应使用原字体。

支持单层本地目录，每个文件最多 32 MB，建议单独准备字体包，每个目录最多 256 个候选文件、合计 512 MB。暂不支持 TTC 字体集合、压缩包、粗体或斜体专用文件。无法识别的文件会跳过。字体名称匹配和文件校验不能验证字体的来源或许可。

## 默认模板

- A4，四边各 2.54 厘米。保留原横向分节方向。标题方正小标宋简体二号，居中，固定 35 磅。
- 正文仿宋_GB2312 三号，首行缩进两字，固定 28 磅。按“一、”“（一）”“1.”“（1）”等文本前缀识别四级标题，依次使用黑体、楷体_GB2312、仿宋_GB2312、仿宋_GB2312。西文和数字使用 Times New Roman。
- 页脚为动态 PAGE 域，数字五号宋体（10.5 磅），两侧一字线四号。奇数页靠右，偶数页靠左，外侧留一字。已有自定义页脚或奇偶页眉冲突时保留并提示。
- 文档网格以 22 行、28 字为目标。默认优先固定行距，段落不强制对齐网格，实际行数、换行及分页受字体和排版软件影响。网格字距参考 [Microsoft OOXML 文档](https://learn.microsoft.com/en-us/dotnet/api/documentformat.openxml.wordprocessing.docgrid.characterspace) 计算。
- 版头标记和签发人姓名分别使用模板中的 mark 和 signer_name。未启用替代或无可用替代字体时，保留模板字体名称，显示和打印时由 WPS 解析。
- 通过“模板与说明”导出模板 JSON，使用 UTF-8 保存修改后重新载入。字号和行距以磅为单位。当前仅支持 A4。导入仅在本次运行有效，默认模板编译自 templates/standard.json。

## 范围和限制

识别依赖文字、位置和部分样式。仅调整正文区域内可识别的普通段落，自动列表编号及多行标题可能要手动指定类型。保留原文已有的空格、空行和手动分页。识别常见版头文字，保留原红头标识，不新建机关标识或印章。发文机关署名相对日期的位置按文字宽度估算。版头、落款、联合行文等复杂情形需校对。

不改写表格单元格、文本框及含图片、域、修订等复杂段落的文字格式。图片锚点和表格位置可能随页面变化。跳过加密、受保护、启用修订、签名及严格模式等不支持的文档。程序不执行宏，也不清理原件内已有的链接和对象。

1.1.0 新增离线字体管理。已在 Windows 11 上验证缺字识别、切换目录、重新检测、无匹配时禁用安装和切换替代选项。在 Windows 7 SP1 32 位虚拟机中，已用专用测试字体验证临时加载、卸载及永久安装后重启仍可识别，并用 WPS 2019 检查了排版副本。1.0.1 修复了添加文件时可能闪退的问题，并在 Windows 11 上验证了中文文件名、段落预览、生成副本和 WPS 打开副本。其他 Windows 版本尚未实机验证。程序未做代码签名。

## 代码与构建

本仓库提供 Win32 x86 界面和独立的 C++17 内核。生成的 EXE 和压缩包位于 `dist/`，不纳入版本控制。

- core/gongwen.h 提供 C ABI。调用 gw_format 传入 DOCX 字节与可选 UTF-8 JSON。返回码 0 表示成功，report 为 JSON，inspect 模式只返回段落摘要。使用 gw_release 释放结果。核心不依赖 Windows、WPS、文件系统和 UI。
- apps/windows 提供 Win32 界面、文件操作和字体检测。apps/cli 用于 macOS / Linux 本地测试。
- third_party 包含 pugixml 1.15、miniz 3.0.2 和 nlohmann/json 3.11.3 的源码与许可。Windows 许可文本嵌入 RCDATA 102。

在 macOS 或 Linux 安装 CMake、C++17 编译器和 Python 3 后可执行以下命令。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
build/gw input.docx output.docx
build/gw input.docx unused.docx '{"inspect":true}'
```

本版在 Apple Silicon macOS 上交叉编译。需要 Xcode 命令行工具、CMake、Ninja 和 Python 3。首次准备工具链需要联网，仅写入 .build。使用 Clang 编译，MinGW-w64 的 Win32 头文件与库，Zig 提供资源编译器和 LLD。Windows 程序本身无此构建依赖。

```sh
bash tools/prepare-macos.sh
bash tools/build-win.sh
python3 tests/pe.py dist/GongWen.exe
```

32 位 MinGW 下，Clang 和 GCC 12 对空迭代器标签的传参方式有差异。交叉构建通过 tools/mingw-string.h 让 Clang 同时编译字符串截取和构造函数，并检查链接映射，防止混用两种调用约定。

Windows 本机可用相容 Win7 的 x86 工具链通过 CMake 构建 GongWen 目标。更换工具链后需要重新核对导入表。测试样稿由 tests/sample.py 生成，需要 python-docx。
