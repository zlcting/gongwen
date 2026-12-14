# 公文排版助手 1.0.1 试用版

将普通 DOCX 排版为可编辑副本。面向 Windows 7 到 Windows 11，采用 Win32 x86 单文件程序和独立 C++17 内核。WPS 通过 DOCX 读写兼容，无需开启宏或安装插件。程序不调用联网服务，打开副本使用系统的 DOCX 默认应用。

## 使用

本仓库提供源码，构建步骤见下方“代码与构建”。生成的 EXE 和压缩包位于 `dist/`，不纳入版本控制。

1. 将 `dist/GongWen.exe` 放在本机。压缩包用户先解压，可仅复制 EXE。无需安装程序或申请管理员权限。
2. 拖入一个或多个 DOCX，或点击“添加文件”。旧版 DOC、WPS、DOCM 先在 WPS 另存为普通 DOCX。每份文件最大 100 MB，建议使用本地可写的短路径。
3. 选中文件，点“识别预览”。可修改标题、主送机关、落款等段落类型，或设为“保留原格式”。确认后回到队列。若源文件已改动，请重新预览。
4. “一键排版”处理整个队列。副本保存在各自的原目录，文件名追加“_已排版”，遇到重名自动编号。双击已完成的行可打开副本。双击失败的行查看原因。
5. 打开 WPS 的打印预览，检查首页标题、左右页码、落款与表格分页。请用无敏感内容的样稿先验证本机环境。

## 默认模板

- A4，四边各 2.54 厘米。保留原横向分节方向。标题方正小标宋简体二号，居中，固定 35 磅。
- 正文仿宋_GB2312 三号，首行缩进两字，固定 28 磅。按“一、”“（一）”“1.”“（1）”等文本前缀识别四级标题，依次使用黑体、楷体_GB2312、仿宋_GB2312、仿宋_GB2312。西文和数字使用 Times New Roman。
- 页脚为动态 PAGE 域，数字五号宋体（10.5 磅），两侧一字线四号。奇数页靠右，偶数页靠左，外侧留一字。已有自定义页脚或奇偶页眉冲突时保留并提示。
- 文档网格以 22 行、28 字为目标。默认优先固定行距，段落不强制对齐网格，实际行数、换行及分页受字体和排版软件影响。网格字距参考 [Microsoft OOXML 文档](https://learn.microsoft.com/en-us/dotnet/api/documentformat.openxml.wordprocessing.docgrid.characterspace) 计算。
- “检测字体”只检查本机字体。程序不附带字体，缺少字体仍会写入指定名称。字体由 WPS 在显示和打印时解析。
- 通过“模板与说明”导出模板 JSON，使用 UTF-8 保存修改后重新载入。字号和行距以磅为单位。当前仅支持 A4。导入仅在本次运行有效，默认模板编译自 templates/standard.json。

## 范围和限制

识别依赖文字、位置和部分样式。仅调整正文区域内可识别的普通段落，自动列表编号及多行标题可能要手动指定类型。保留原文已有的空格、空行和手动分页。识别常见版头文字，保留原红头标识，不新建机关标识或印章。发文机关署名相对日期的位置按文字宽度估算。版头、落款、联合行文等复杂情形需校对。

不改写表格单元格、文本框及含图片、域、修订等复杂段落的文字格式。图片锚点和表格位置可能随页面变化。跳过加密、受保护、启用修订、签名及严格模式等不支持的文档。程序不执行宏，也不清理原件内已有的链接和对象。

1.0.1 修复了 1.0.0 添加文件时可能闪退的问题。已在 Windows 11 上用中文文件名的 DOCX 验证添加文件、识别预览、生成副本及 WPS 打开副本。其余 Windows 版本尚未实机验证。程序未做代码签名。

## 代码与构建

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
