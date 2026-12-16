"""Package a verified Windows binary with a generated sample and its expected output."""
from pathlib import Path
import subprocess,hashlib,zipfile,sys,tempfile
root=Path(__file__).resolve().parents[1]
dist=root/'dist'
exe=dist/'GongWen.exe'
sample=Path(sys.argv[1])
subprocess.run([sys.executable,root/'tests/pe.py',exe],check=True)
manual=(root/'README.md').read_text(encoding='utf8').split('## 代码与构建')[0].replace('dist/GongWen.exe','GongWen.exe')
font_help=manual.split('## 离线字体管理')[1].split('## 默认模板')[0].strip()
font_help=('请将已授权的字体文件放在本目录。\n\n'+font_help+'\n').replace('\n','\r\n').encode('utf-8-sig')
(dist/'fonts').mkdir(exist_ok=True)
(dist/'fonts'/'README.txt').write_bytes(font_help)
manual+='\n## 随包样稿\n\n用 sample.docx 试排，打开生成的副本，与 expected.docx 比较。示例使用虚构内容，包含四级标题、附件、署名、日期和第二页的表格。\n'
manual=manual.replace(chr(96),'').replace('## ','').replace('# ','').replace('\n','\r\n')
out=dist/'GongWen-1.2.0-win32.zip'
with tempfile.TemporaryDirectory() as d:
    formatted=Path(d)/'expected.docx'
    subprocess.run([root/'.build/native/gw',sample,formatted],check=True)
    with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as z:
        z.write(exe,exe.name)
        z.writestr('README.txt',manual.encode('utf-8-sig'))
        z.writestr('fonts/README.txt',font_help)
        z.write(sample,'sample.docx')
        z.write(formatted,'expected.docx')
        z.write(root/'templates/standard.json','standard.json')
        z.write(root/'apps/windows/licenses.txt','licenses.txt')
with zipfile.ZipFile(out) as z:
    assert z.testzip() is None and z.read(exe.name)==exe.read_bytes()
    assert [n for n in z.namelist() if n.startswith('fonts/')]==['fonts/README.txt']
(dist/'SHA256.txt').write_text(''.join(hashlib.sha256(f.read_bytes()).hexdigest()+'  '+f.name+'\n' for f in (exe,out)))
