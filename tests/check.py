"""Portable black-box tests. Uses no installed office suite or Python packages."""
import sys, json, subprocess, tempfile, unittest, zipfile
from pathlib import Path
from xml.etree import ElementTree as ET

cli=Path(sys.argv.pop(1)).resolve()
W='http://schemas.openxmlformats.org/wordprocessingml/2006/main'
R='http://schemas.openxmlformats.org/officeDocument/2006/relationships'
rel='http://schemas.openxmlformats.org/package/2006/relationships'
ct='http://schemas.openxmlformats.org/package/2006/content-types'
w='{'+W+'}'
ns={'w':W,'r':R}
def get(x,key):return x.get(w+key)
def node(x,s):return x.find(s,ns)
def text(x):return ''.join(t.text or '' for t in x.iter(w+'t'))
def para(s):return f'<w:p><w:r><w:t>{s}</w:t></w:r></w:p>'
def xml(s):return ET.fromstring(s)

class Format(unittest.TestCase):
    def setUp(self):
        self.d=tempfile.TemporaryDirectory()
        self.addCleanup(self.d.cleanup)
        self.src=Path(self.d.name)/'源 文件.docx'
        self.dst=self.src.with_name('输出.docx')
    def fixture(self,body=None,sect='',parts=None):
        if body is None:body=para("关于开展考核的通知")+para("各中心：")+para("请做好准备。")
        files={'word/document.xml':f'<w:document xmlns:w="{W}" xmlns:r="{R}"><w:body>{body}<w:sectPr>{sect}</w:sectPr></w:body></w:document>',
               '[Content_Types].xml':f'<Types xmlns="{ct}"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/></Types>',
               '_rels/.rels':f'<Relationships xmlns="{rel}"><Relationship Id="rId1" Type="{R}/officeDocument" Target="word/document.xml"/></Relationships>'}
        files.update(parts or {})
        with zipfile.ZipFile(self.src,'w',zipfile.ZIP_DEFLATED) as z:
            for k,v in files.items():z.writestr(k,v)
    def call(self,opts=None,error=False):
        original=self.src.read_bytes()
        r=subprocess.run([cli,self.src,self.dst,json.dumps(opts or {},ensure_ascii=False)],capture_output=True)
        self.assertEqual(original,self.src.read_bytes())
        self.assertEqual(r.returncode,1 if error else 0,r.stdout+r.stderr)
        report=json.loads(r.stdout)
        if error or (opts and opts.get('inspect')):
            self.assertFalse(self.dst.exists())
            return report
        with zipfile.ZipFile(self.dst) as z:
            self.assertIsNone(z.testzip())
            self.assertEqual(len(z.namelist()),len(set(z.namelist())))
            self.parts={k:z.read(k) for k in z.namelist()}
            for k,v in self.parts.items():
                if k.endswith(('.xml','.rels')):xml(v)
        self.body=node(xml(self.parts['word/document.xml']),'w:body')
        return report
    def test_template_and_footer(self):
        self.fixture()
        self.call()
        sect=node(self.body,'w:sectPr')
        m=node(sect,'w:pgMar')
        self.assertEqual([get(m,k) for k in ('left','right','top','bottom')],['1440']*4)
        self.assertEqual(get(node(sect,'w:docGrid'),'linePitch'),'634')
        self.assertEqual(get(node(self.body[0],'w:r/w:rPr/w:sz'),'val'),'44')
        self.assertEqual(get(node(self.body[2],'w:pPr/w:spacing'),'before'),'0')
        self.assertEqual(get(node(self.body[2],'w:pPr/w:spacing'),'line'),'560')
        self.assertEqual(get(node(self.body[2],'w:pPr/w:ind'),'firstLineChars'),'200')
        self.assertEqual(get(node(self.body[1],'w:pPr/w:ind'),'firstLineChars'),'0')
        refs={n.get('Id'):n.get('Target') for n in xml(self.parts['word/_rels/document.xml.rels'])}
        self.assertEqual(len(sect.findall('w:footerReference',ns)),2)
        for r in sect.findall('w:footerReference',ns):
            part='word/'+refs[r.get('{'+R+'}id')]
            f=xml(self.parts[part])
            self.assertEqual(get(node(f,'w:p/w:pPr/w:jc'),'val'),'left' if get(r,'type')=='even' else 'right')
            self.assertIn('PAGE',node(f,'.//w:instrText').text)
            runs=f.findall('w:p/w:r',ns)
            self.assertEqual([get(node(r,'w:rPr/w:sz'),'val') for r in runs],['28','21','21','21','21','21','28'])
            self.assertEqual(get(node(runs[4],'w:rPr/w:rFonts'),'ascii'),'宋体')
        self.assertIsNotNone(node(xml(self.parts['word/settings.xml']),'w:evenAndOddHeaders'))
    def test_structure(self):
        a=['000123','秘密★5年','加急','示例机关文件','示发〔2026〕5号','关于报送年度总结的通知','各单位：',
           '一、说明','（二）安排','1.内容','（1）要求','2.53 万人参加。','附件：目录','示例机关','2026年12月14日']
        self.fixture(''.join(map(para,a)))
        roles=[l['role'] for l in self.call({'inspect':True})['lines']]
        self.assertEqual(roles,'mark mark mark issuer number title recipient heading1 heading2 heading3 heading4 body attachment signature date'.split())
        self.call()
        self.assertEqual(text(self.body),''.join(a))
        self.assertEqual(get(node(self.body[12],'w:pPr/w:spacing'),'before'),'560')
        self.assertEqual(get(node(self.body[13],'w:pPr/w:spacing'),'before'),'1680')
        self.assertEqual(get(node(self.body[14],'w:pPr/w:ind'),'rightChars'),'400')
    def test_preserve_media(self):
        table='<w:tbl><w:tr><w:tc>'+para('保持原样')+'</w:tc></w:tr></w:tbl>'
        picture='<w:p><w:r><w:drawing/><w:t>图注</w:t></w:r></w:p>'
        deleted='<w:p><w:del><w:r><w:delText>保留修订</w:delText></w:r></w:del></w:p>'
        self.fixture(para('题目')+table+picture+deleted,parts={'word/media/a.png':bytes(range(256))})
        self.assertTrue(self.call()['warnings'])
        self.assertEqual(self.parts['word/media/a.png'],bytes(range(256)))
        self.assertIn((table+picture+deleted).encode(),self.parts['word/document.xml'])
    def test_preview_override_and_template(self):
        self.fixture(para('一、内容')+para('保留此段')+para('正文。'))
        self.call({'roles':{'0':'title','1':'keep'},'template':{'title':{'size':20}},'footer':False})
        self.assertEqual(get(node(self.body[0],'w:r/w:rPr/w:sz'),'val'),'40')
        self.assertIsNone(node(self.body[1],'w:pPr'))
        self.assertNotIn('word/gw-default.xml',self.parts)
    def test_existing_footer(self):
        self.fixture(sect='<w:footerReference w:type="default" r:id="abc"/>',
         parts={'word/footer1.xml':f'<w:ftr xmlns:w="{W}">'+para("已有页脚")+'</w:ftr>',
                'word/_rels/document.xml.rels':f'<Relationships xmlns="{rel}"><Relationship Id="abc" Type="{R}/footer" Target="footer1.xml"/></Relationships>'})
        self.assertFalse(self.call()['footer'])
        self.assertEqual(text(xml(self.parts['word/footer1.xml'])),'已有页脚')
        self.assertNotIn('word/gw-default.xml',self.parts)
    def test_empty_footer(self):
        self.fixture(sect='<w:footerReference w:type="default" r:id="abc"/>',
         parts={'word/footer1.xml':f'<w:ftr xmlns:w="{W}"><w:p><w:pPr><w:pStyle w:val="footer"/></w:pPr></w:p></w:ftr>',
                'word/_rels/document.xml.rels':f'<Relationships xmlns="{rel}"><Relationship Id="abc" Type="{R}/footer" Target="footer1.xml"/></Relationships>'})
        self.assertTrue(self.call()['footer'])
        self.assertEqual(len(self.body.findall('.//w:footerReference',ns)),2)
        self.assertIn('word/gw-default.xml',self.parts)
    def test_repeat(self):
        self.fixture(body=para("签发人：张某")+para("某某通知")+para("一、主要内容")+para('会议于 10:00 开始。'))
        self.call()
        self.assertEqual(text(self.body[0]),"签发人：张某")
        self.assertEqual(get(node(self.body[0][-1],'w:rPr/w:rFonts'),'eastAsia'),'楷体_GB2312')
        before=self.parts
        self.src,self.dst=self.dst,self.dst.with_name('second.docx')
        self.call()
        self.assertEqual(self.parts,before)
    def test_substitute_fonts(self):
        self.fixture(''.join(map(para,['000123','签发人：张某','测试通知','（一）范围','具体内容。'])))
        template={k:{'font':v} for k,v in [('title','宋体'),('body','仿宋'),('mark','黑体'),
                  ('heading2','楷体'),('signer_name','楷体')]}
        self.call({'template':template,'roles':dict(enumerate(['mark','signer','title','heading2','body']))})
        for i,face in enumerate(['黑体','楷体','宋体','楷体','仿宋']):
            self.assertEqual(get(node(self.body[i][-1],'w:rPr/w:rFonts'),'eastAsia'),face)
        self.assertEqual(get(node(self.body[1][1],'w:rPr/w:rFonts'),'eastAsia'),'仿宋')
        self.assertEqual(get(node(self.body[3][-1],'w:rPr/w:sz'),'val'),'32')
    def test_invalid_signer_font(self):
        self.fixture()
        self.call({'template':{'signer_name':{'font':'\0'}}},error=True)
    def test_sections(self):
        self.fixture('<w:p><w:pPr><w:sectPr><w:pgSz w:orient="landscape"/></w:sectPr></w:pPr></w:p>'+para("标题"),'<w:titlePg/>')
        self.call()
        self.assertEqual(len(self.body.findall('.//w:footerReference',ns)),5)
        self.assertEqual(get(node(self.body,'.//w:pgSz'),'w'),'16838')
    def test_grid_uses_normal_size(self):
        styles=f'<w:styles xmlns:w="{W}"><w:style w:default="1" w:type="paragraph" w:styleId="a"><w:rPr><w:sz w:val="21"/></w:rPr></w:style></w:styles>'
        self.fixture(parts={'word/styles.xml':styles})
        self.call()
        grid=node(self.body,'w:sectPr/w:docGrid')
        self.assertEqual(int(get(grid,'charSpace')),round(((11906-2880)/20/28-10.5)*4096))
        self.assertEqual(self.parts['word/styles.xml'],styles.encode())
    def test_disable_page(self):
        self.fixture(sect='<w:pgMar w:top="990"/>')
        self.call({'page':False,'grid':False,'footer':False})
        self.assertEqual(get(node(self.body,'w:sectPr/w:pgMar'),'top'),'990')
        self.assertIsNone(node(self.body,'w:sectPr/w:docGrid'))
    def test_damaged(self):
        self.src.write_bytes(b'bad')
        self.assertIn('error',self.call(error=True))
    def test_protected(self):
        self.fixture(parts={'word/settings.xml':f'<w:settings xmlns:w="{W}"><w:documentProtection w:enforcement="1"/></w:settings>'})
        self.assertIn('error',self.call(error=True))
    def test_bad_template(self):
        self.fixture()
        self.assertIn('error',self.call({'template':{'page':{'lines':0}}},True))
    def test_no_overwrite(self):
        self.fixture();self.dst.write_bytes(b'reserved')
        self.assertEqual(subprocess.run([cli,self.src,self.dst],capture_output=True).returncode,3)
        self.assertEqual(self.dst.read_bytes(),b'reserved')
    def test_preview_truncate(self):
        self.fixture(para('a'+'字'*256))
        p=self.call({'inspect':True})['lines'][0]
        self.assertNotIn('�',p['text'])
if __name__=='__main__':unittest.main()
