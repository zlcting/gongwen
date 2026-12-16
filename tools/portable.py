"""Package only the Win32 binary, licensed fonts, notices and help. Run from project root."""
from pathlib import Path
import hashlib, subprocess, tempfile, zipfile
from textwrap import dedent
dist=Path("dist")
stage=Path('.build/release-1.2.0')
stage.mkdir(parents=True,exist_ok=True)
name='GongWen-1.2.0-win32-portable'
out=dist/(name+'.zip')
fonts={
 'FangSong_GB2312.ttf':'仿宋_GB2312.ttf',
 'KaiTi_GB2312.ttf':'楷体_GB2312.ttf',
 'FZXiaoBiaoSong-B05S.ttf':'方正小标宋简体.ttf'}
exe=(dist/'GongWen.exe').read_bytes()
(dist/'GongWen-1.2.0.exe').write_bytes(exe)
def wintext(s):
    return (dedent(s).strip()+'\n').replace('\n','\r\n').encode('utf-8-sig')
readme=wintext("""
    公文排版助手 1.2.0  |  Windows 绿色版

    快速开始

    1. 解压整个 ZIP，保留 GongWen.exe 旁边的 fonts 文件夹。
    2. 双击 GongWen.exe，打开右下角的“字体管理”并点击“重新检测”。
    3. 若有缺失字体，可选“临时加载”，查看文档时请保持工具运行。
       如需长期使用，可点击“一键安装缺失字体”，在管理员提示后核对清单并确认。
       若 WPS 未显示新字体，请保存工作后重新打开 WPS。
    4. 拖入 DOCX，点击“识别预览”，检查各级标题和落款，再点击“一键排版”。
    5. 在原文件旁找到带“_已排版”的副本，用 WPS 打开打印预览，检查页码和表格分页。
       普通正文段首空格转为首行缩进两字符。默认标准字距，不强制每行字数。建议用原稿重新排版。排版文字不额外加粗。预览可选择“二级标题＋正文”，只让标题部分使用楷体。

    排版设置

    主界面右上角点击“排版设置”。正文默认三号，固定行距 30 磅。主标题固定 35 磅。
    字间距以磅为单位，输入 0 使用标准字距，负值紧缩，正值加宽。网格会暂停正文手动字距。
    一至四级标题可取消“行距跟随正文”，再单独设置行距。效果示意仅供参考，实际分页以 WPS 为准。
    点击“保存并应用”记住设置，修改模板名称可另存新模板。在主界面下拉框切换已保存模板。
    “恢复默认”重置当前编辑内容，点“保存并应用”后生效。“取消”放弃编辑。
    启动配置保存在程序目录的 config.json，各模板保存在 templates 文件夹。
    目录不可写时改用当前用户的本地应用数据目录，点击“说明”可查看实际路径。
    升级时保留 config.json 和 templates 文件夹，也可以在设置窗口导出、导入 JSON 模板。

    程序离线运行，面向 Windows 7 至 Windows 11。程序本身无需安装，未做代码签名。
    仅支持普通 DOCX。请先将 DOC 或 WPS 格式另存为 DOCX。
    默认 A4 纸，四边页边距 2.54 厘米，页码居中，数字为五号宋体，正文中的中文标点跟随中文字体。
    字体不会随程序启动自动安装。已安装到系统的字体不会随绿色版目录删除。
    黑体、宋体和 Times New Roman 由本机提供。
    字体说明见 fonts/README.txt，程序第三方组件许可见 licenses.txt。
    项目地址 https://github.com/zlcting/gongwen
""")
helptext=wintext("""
    公文排版助手 1.2.0  |  离线字体

    FangSong_GB2312.ttf      仿宋_GB2312，正文和三、四级标题
    KaiTi_GB2312.ttf         楷体_GB2312，二级标题与签发人姓名
    FZXiaoBiaoSong-B05S.ttf  方正小标宋简体，大标题

    程序按字体内部名称匹配。请保留 fonts 文件夹与 GongWen.exe 的相对位置。
    已安装的字体会被跳过。没有匹配的缺失字体时，安装按钮不可用。
    “临时加载”只在本次运行中生效，退出程序时会尝试卸载临时字体。
    如需改为永久安装，请先卸载临时字体。永久安装需要管理员权限，适用于所有用户。
    可在 Windows 字体管理界面卸载永久安装的字体。

    字体文件中的版权标注
    仿宋_GB2312、楷体_GB2312  (C) Copyright GreatWall Computer Co. 1994
    方正小标宋简体  Copyright(c) Founder Corporation.1997
    字体与程序组件分别授权，请按各自许可使用。
""")
data={'GongWen.exe':exe,'README.txt':readme,'licenses.txt':Path('apps/windows/licenses.txt').read_bytes(),'fonts/README.txt':helptext}
for dest,source in fonts.items():
    path=dist/'fonts'/source
    raw=path.read_bytes()
    assert raw[:4] in (b'\x00\x01\x00\x00', b'OTTO')
    data['fonts/'+dest]=raw
with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as z:
    for k,v in data.items():
        z.writestr(name+'/'+k,v)
with zipfile.ZipFile(out) as z, tempfile.TemporaryDirectory(dir=stage) as tmp:
    assert z.testzip() is None and z.namelist()==[name+'/'+k for k in data]
    z.extractall(tmp)
    unpack=Path(tmp)/name
    for k,v in data.items():
        assert (unpack/k).read_bytes()==v
    subprocess.run(['python3','tests/pe.py',str(unpack/'GongWen.exe')],check=True)
    subprocess.run(['.build/native/font_test',*sorted((unpack/'fonts').glob('*.ttf'))],check=True)
sha=hashlib.sha256(out.read_bytes()).hexdigest()
(dist/(name+'.zip.sha256')).write_text(sha+'  '+out.name+'\n',encoding='ascii')
checks=dist/'SHA256.txt'
names=['GongWen.exe','GongWen-1.2.0.exe',out.name]
prior=checks.read_text().splitlines() if checks.exists() else []
lines=[hashlib.sha256((dist/n).read_bytes()).hexdigest()+'  '+n for n in names]
checks.write_text(''.join(row+'\n' for row in lines+[r for r in prior if r.split('  ',1)[-1] not in names]))
print(out,out.stat().st_size,sha)
