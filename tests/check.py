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
        self.assertIsNone(node(sect,'w:docGrid'))
        self.assertEqual(get(node(self.body[0],'w:r/w:rPr/w:sz'),'val'),'44')
        self.assertEqual(get(node(self.body[2],'w:pPr/w:spacing'),'before'),'0')
        self.assertEqual(get(node(self.body[2],'w:pPr/w:spacing'),'line'),'600')
        self.assertEqual(get(node(self.body[2],'w:pPr/w:ind'),'firstLineChars'),'200')
        self.assertEqual(get(node(self.body[1],'w:pPr/w:ind'),'firstLineChars'),'0')
        refs={n.get('Id'):n.get('Target') for n in xml(self.parts['word/_rels/document.xml.rels'])}
        self.assertEqual(len(sect.findall('w:footerReference',ns)),1)
        for r in sect.findall('w:footerReference',ns):
            part='word/'+refs[r.get('{'+R+'}id')]
            f=xml(self.parts[part])
            self.assertEqual(get(node(f,'w:p/w:pPr/w:jc'),'val'),'center')
            self.assertIn('PAGE',node(f,'.//w:instrText').text)
            runs=f.findall('w:p/w:r',ns)
            self.assertEqual([get(node(r,'w:rPr/w:sz'),'val') for r in runs],['28','21','21','21','21','21','28'])
            self.assertEqual(get(node(runs[4],'w:rPr/w:rFonts'),'ascii'),'宋体')
        self.assertIsNone(node(xml(self.parts['word/settings.xml']),'w:evenAndOddHeaders'))
    def test_line_spacing_override(self):
        self.fixture()
        for options, expected in [({}, '600'), ({'template':{'body':{'line_spacing':28}}}, '560')]:
            self.dst=self.src.with_name(expected+'.docx')
            self.call(options)
            for i, spacing in [(0,'700'), (2,expected)]:
                prop=node(self.body[i],'w:pPr/w:spacing')
                self.assertEqual(get(prop,'lineRule'),'exact')
                self.assertEqual(get(prop,'line'),spacing)

    def test_structure(self):
        a=['000123','秘密★5年','加急','示例机关文件','示发〔2026〕5号','关于报送年度总结的通知','各单位：',
           '一、说明','（二）安排','1.内容','（1）要求','2.53 万人参加。','附件：目录','示例机关','2026年12月14日']
        self.fixture(''.join(map(para,a)))
        roles=[l['role'] for l in self.call({'inspect':True})['lines']]
        self.assertEqual(roles,'mark mark mark issuer number title recipient heading1 heading2 heading3 heading4 body attachment signature date'.split())
        self.call()
        self.assertEqual(text(self.body),''.join(a))
        self.assertEqual(get(node(self.body[12],'w:pPr/w:spacing'),'before'),'600')
        self.assertEqual(get(node(self.body[13],'w:pPr/w:spacing'),'before'),'1800')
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
        self.assertEqual(len(self.body.findall('.//w:footerReference',ns)),1)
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
        self.assertEqual(len(self.body.findall('.//w:footerReference',ns)),3)
        self.assertEqual(get(node(self.body,'.//w:pgSz'),'w'),'16838')
    def test_grid_uses_body_pitch(self):
        styles=f'<w:styles xmlns:w="{W}"><w:style w:default="1" w:type="paragraph" w:styleId="a"><w:rPr><w:sz w:val="21"/></w:rPr></w:style></w:styles>'
        self.fixture(parts={'word/styles.xml':styles})
        self.call({'grid':True})
        grid=node(self.body,'w:sectPr/w:docGrid')
        self.assertEqual(get(grid,'linePitch'),'634')
        self.assertEqual(int(get(grid,'charSpace')),round(((11906-2880)/20/28-16)*4096))
        self.assertEqual([get(node(p,'w:r/w:rPr/w:snapToGrid'),'val') for p in self.body[:3]],['0','0','1'])
        self.assertEqual(self.parts['word/styles.xml'],styles.encode())
    def test_web_spacing_and_old_grid(self):
        styles=f'<w:styles xmlns:w="{W}"><w:style w:type="paragraph" w:styleId="2"><w:name w:val="Normal (Web)"/></w:style></w:styles>'
        p=('<w:p><w:pPr><w:pStyle w:val="2"/><w:shd w:val="clear" w:fill="FFFFFF"/>'
           '<w:rPr><w:spacing w:val="8"/></w:rPr></w:pPr><w:r><w:rPr><w:b/>'
           '<w:snapToGrid/><w:spacing w:val="7"/><w:w w:val="140"/><w:fitText w:val="500"/>'
           '<w:shd w:val="clear" w:fill="FFDD00"/></w:rPr><w:t>\u2003</w:t></w:r>'
           '<w:r><w:t>\u2003保留  内容。</w:t></w:r></w:p>')
        self.fixture(para('报告')+p+p, '<w:docGrid w:type="linesAndChars" w:charSpace="23011"/>',
                     {'word/styles.xml':styles})
        self.call({'roles':{'2':'keep'}})
        p=self.body[1]
        self.assertEqual(text(p),'保留  内容。')
        self.assertIsNone(node(p,'w:pPr/w:pStyle'))
        self.assertIsNone(node(p,'w:pPr/w:shd'))
        self.assertEqual(get(node(p,'w:r/w:rPr/w:b'),'val'),'0')
        self.assertEqual(get(node(p,'w:r/w:rPr/w:shd'),'fill'),'FFDD00')
        self.assertEqual(get(node(p,'w:pPr/w:ind'),'firstLineChars'),'200')
        for r in p.findall('.//w:rPr',ns):
            self.assertEqual([get(node(r,'w:'+k),'val') for k in ('spacing','w','snapToGrid')],['0','100','0'])
            self.assertIsNone(node(r,'w:fitText'))
        self.assertEqual(get(node(self.body[2],'w:r/w:rPr/w:spacing'),'val'),'7')
    def test_indentation_and_chapters(self):
        def center(s):return para(s).replace('<w:p>','<w:p><w:pPr><w:jc w:val="center"/></w:pPr>')
        lines=['标题','——副标题','（一）','独立章节','——“引言”']
        rest=['\u2003正文。','　　示例。','    文本。','（一）普通标题','（二）','\u2003\u2003']
        self.fixture(''.join(map(center,lines))+''.join(map(para,rest)))
        self.assertEqual([x['role'] for x in self.call({'inspect':True})['lines']],
            'title subtitle chapterNumber chapter subtitle body body body heading2 heading2'.split())
        self.call()
        self.assertEqual(text(self.body),''.join(lines+['正文。','示例。','文本。']+rest[3:]))
        for p in self.body[:5]:
            self.assertEqual(get(node(p,'w:pPr/w:jc'),'val'),'center')
            self.assertEqual(get(node(p,'w:pPr/w:ind'),'firstLineChars'),'0')
        self.assertEqual([get(node(p,'w:pPr/w:ind'),'firstLineChars') for p in self.body[5:9]],['200']*4)
        self.assertEqual(get(node(self.body[3],'w:r/w:rPr/w:rFonts'),'eastAsia'),'黑体')
        self.assertIsNone(node(self.body[10],'w:pPr'))
    def test_switch_old_footer(self):
        self.fixture()
        self.call({'template':{'page_number':{'odd':'right','even':'left'}}})
        self.assertIsNotNone(node(xml(self.parts['word/settings.xml']),'w:evenAndOddHeaders'))
        for path,align in [('default','right'),('even','left')]:
            self.assertEqual(get(node(xml(self.parts['word/gw-'+path+'.xml']),'w:p/w:pPr/w:jc'),'val'),align)
        self.src,self.dst=self.dst,self.dst.with_name('new.docx')
        self.call()
        self.assertIsNone(node(xml(self.parts['word/settings.xml']),'w:evenAndOddHeaders'))
        for path in ['default','even']:
            f=xml(self.parts['word/gw-'+path+'.xml'])
            self.assertEqual(get(node(f,'w:p/w:pPr/w:jc'),'val'),'center')
            self.assertEqual(len(f.findall('.//w:instrText',ns)),1)
    def test_center_with_distinct_headers(self):
        self.fixture(sect='<w:headerReference w:type="default" r:id="aa"/><w:headerReference w:type="even" r:id="bb"/>',
            parts={'word/settings.xml':f'<w:settings xmlns:w="{W}"><w:evenAndOddHeaders/></w:settings>'})
        self.call()
        self.assertIsNotNone(node(xml(self.parts['word/settings.xml']),'w:evenAndOddHeaders'))
        self.assertEqual([n.get('{'+R+'}id') for n in self.body.findall('.//w:headerReference',ns)],['aa','bb'])
        for path in ['default','even']:
            f=xml(self.parts['word/gw-'+path+'.xml'])
            self.assertEqual(get(node(f,'w:p/w:pPr/w:jc'),'val'),'center')
    def test_real_indent_and_exceptions(self):
        numbered='<w:p><w:pPr><w:numPr/><w:ind w:hanging="340"/></w:pPr><w:r><w:t>  列表。</w:t></w:r></w:p>'
        p=('<w:p><w:pPr><w:ind w:firstLineChars="400" w:hanging="480"/></w:pPr>'
           '<w:r><w:t> 　</w:t><w:t>  第一  行。</w:t><w:br/><w:t>  第二行。</w:t></w:r></w:p>')
        self.fixture(para('标题')+p+numbered+para('    保留。'))
        self.call({'roles':{'3':'keep'}})
        self.assertEqual(text(self.body[1]),'第一  行。  第二行。')
        ind=node(self.body[1],'w:pPr/w:ind')
        self.assertEqual([get(ind,k) for k in ('firstLineChars','firstLine','hanging')],['200','640',None])
        self.assertEqual(text(self.body[2]),'  列表。')
        self.assertEqual(get(node(self.body[2],'w:pPr/w:ind'),'hanging'),'340')
        self.assertEqual(text(self.body[3]),'    保留。')
    def test_mixed_faces(self):
        s='“三星级800元,二星级700元。”WPS：1,200.50元（+36.8%），甲:乙。'
        self.fixture(para('标题')+para(s).replace('<w:r>','<w:r><w:rPr><w:b/><w:color w:val="AA1122"/></w:rPr>')+para('一、项目2:说明'))
        self.call()
        p=self.body[1]
        self.assertEqual(text(p),s)
        for p,face in [(p,'仿宋_GB2312'),(self.body[2],'黑体')]:
            for r in p.findall('w:r',ns):
                fonts=node(r,'w:rPr/w:rFonts')
                expected='Times New Roman' if text(r) in ['800','700','WPS','1,200.50','+36.8%','2'] else face
                self.assertEqual(get(fonts,'ascii'),expected)
                self.assertEqual(get(fonts,'eastAsia'),face)
                if p is self.body[1]:
                    self.assertEqual(get(node(r,'w:rPr/w:b'),'val'),'0')
                    self.assertEqual(get(node(r,'w:rPr/w:color'),'val'),'AA1122')
        self.assertEqual([text(r) for r in self.body[1].findall('w:r',ns) if get(node(r,'w:rPr/w:rFonts'),'ascii')=='Times New Roman'],
                         ['800','700','WPS','1,200.50','+36.8%'])
    def test_split_decimal_and_objects(self):
        p=('<w:p><w:r><w:t>比例36</w:t></w:r><w:r><w:t>.</w:t></w:r>'
           '<w:r><w:t>8</w:t><w:t>%</w:t><w:tab/><w:t>中9</w:t><w:br/><w:t>，结束。</w:t></w:r></w:p>')
        self.fixture(para('标题')+p)
        self.call()
        self.assertEqual(text(self.body[1]),'比例36.8%中9，结束。')
        self.assertEqual([x.tag for x in self.body[1].iter() if x.tag in [w+'br',w+'tab']],[w+'tab',w+'br'])
        for r in self.body[1].findall('w:r',ns):
            face='Times New Roman' if text(r) in ['36','.','8%','9'] else '仿宋_GB2312'
            self.assertEqual(get(node(r,'w:rPr/w:rFonts'),'ascii'),face)
        before=self.parts
        self.src,self.dst=self.dst,self.dst.with_name('second.docx')
        self.call()
        self.assertEqual(self.parts,before)
    def test_disable_page(self):
        self.fixture(sect='<w:pgMar w:top="990"/>')
        self.call({'page':False,'grid':False,'footer':False})
        self.assertEqual(get(node(self.body,'w:sectPr/w:pgMar'),'top'),'990')
        self.assertIsNone(node(self.body,'w:sectPr/w:docGrid'))
    def test_soft_break_headings(self):
        p=('<w:p><w:pPr><w:pageBreakBefore/><w:sectPr/></w:pPr><w:r><w:rPr><w:b/></w:rPr>'
           '<w:t>引言。</w:t><w:br/><w:t>普通换行。</w:t><w:br w:type="textWrapping"/>'
           '<w:t>    一</w:t></w:r><w:r><w:t>、重点任务</w:t><w:cr/><w:t>后续正文。</w:t></w:r></w:p>')
        self.fixture(para('通知')+p+para('二、第二部分'))
        roles=[x['role'] for x in self.call({'inspect':True})['lines']]
        self.assertEqual(roles,['title','body','heading1','body','heading1'])
        self.call({'roles':{'4':'body'}})
        self.assertEqual([text(p) for p in self.body[:5]],['通知','引言。普通换行。','一、重点任务','后续正文。','二、第二部分'])
        self.assertEqual(len(self.body.findall('.//w:br',ns)),1)
        self.assertIsNotNone(node(self.body[1],'w:pPr/w:pageBreakBefore'))
        self.assertIsNotNone(node(self.body[3],'w:pPr/w:sectPr'))
        self.assertEqual(len(self.body.findall('.//w:sectPr',ns)),2)
        self.assertEqual(len(self.body.findall('.//w:pageBreakBefore',ns)),1)
        self.assertEqual(get(node(self.body[2],'w:r/w:rPr/w:rFonts'),'eastAsia'),'黑体')
        self.assertEqual(get(node(self.body[4],'w:r/w:rPr/w:rFonts'),'eastAsia'),'仿宋_GB2312')
    def test_break_exceptions(self):
        def sample(tag,extra=''):
            return '<w:p>'+extra+'<w:r><w:t>内容。</w:t>'+tag+'<w:t>一、内容</w:t></w:r></w:p>'
        self.fixture(sample('<w:br w:type="page"/>')+sample('<w:br w:type="column"/>')+
                     sample('<w:br/>','<w:pPr><w:numPr/></w:pPr>')+sample('<w:br/>','<w:r><w:drawing/></w:r>')+
                     sample('<w:br/>').replace('一、内容','1.25元'))
        self.call()
        self.assertEqual(len(self.body.findall('w:p',ns)),5)
        self.assertEqual(len(self.body.findall('.//w:br',ns)),5)
    def test_no_paragraph_processing(self):
        p='<w:p><w:r><w:rPr><w:b/></w:rPr><w:t>说明。</w:t><w:br/><w:t>一、原则</w:t></w:r></w:p>'
        self.fixture(p)
        self.call({'paragraphs':False})
        self.assertIn(p.encode(),self.parts['word/document.xml'])
    def test_mixed_heading(self):
        title='（一）核查“真的完成了吗？”与3.5%的数据。'
        body='后续内容，2026年。'
        self.fixture(para('文件标题')+para('　　'+title+body)+para('（二）独立标题。'))
        self.assertEqual([x['role'] for x in self.call({'inspect':True})['lines']][1:],['inline2','heading2'])
        self.call({'template':{'heading2':{'size':18}}})
        p=self.body[1]
        self.assertEqual(text(p),title+body)
        groups={}
        for r in p.findall('w:r',ns):
            face=get(node(r,'w:rPr/w:rFonts'),'eastAsia')
            groups[face]=groups.get(face,'')+text(r)
            self.assertEqual(get(node(r,'w:rPr/w:sz'),'val'),'36' if face=='楷体_GB2312' else '32')
        self.assertEqual(groups,{'楷体_GB2312':title,'仿宋_GB2312':body})
        self.assertEqual(get(node(p,'w:pPr/w:jc'),'val'),'both')
        self.assertEqual(get(node(p,'w:pPr/w:outlineLvl'),'val'),'9')
        self.assertEqual(get(node(p,'w:pPr/w:keepNext'),'val'),'0')
        self.assertEqual(get(node(self.body[2],'w:pPr/w:outlineLvl'),'val'),'1')
    def test_original_bold_and_repeat(self):
        p=('<w:p><w:r><w:rPr><w:b/></w:rPr><w:t>（一）</w:t></w:r>'
           '<w:r><w:rPr><w:b/><w:bCs/></w:rPr><w:t>分段标题。</w:t></w:r>'
           '<w:r><w:t>正文1。</w:t></w:r></w:p>')
        self.fixture(para('标题')+p+para('一、说明')+p)
        self.call({'roles':{'3':'keep'}})
        for n in self.body[:3]+[xml(self.parts['word/gw-default.xml'])]:
            for pr in n.findall('.//w:rPr',ns):
                for key in ('b','bCs'):self.assertEqual(get(node(pr,'w:'+key),'val'),'0')
        self.assertIn(p.encode(),self.parts['word/document.xml'])
        before=self.parts
        self.src,self.dst=self.dst,self.dst.with_name('again.docx')
        self.call({'roles':{'3':'keep'}})
        self.assertEqual(self.parts,before)
    def test_inline_override(self):
        self.fixture(para('标题')+para('（一）前句。后句。')+para('前句。后句。'))
        self.call({'roles':{'1':'heading2','2':'inline2'}})
        self.assertEqual(get(node(self.body[1][-1],'w:rPr/w:rFonts'),'eastAsia'),'楷体_GB2312')
        self.assertEqual(get(node(self.body[2][1],'w:rPr/w:rFonts'),'eastAsia'),'楷体_GB2312')
        self.assertEqual(get(node(self.body[2][-1],'w:rPr/w:rFonts'),'eastAsia'),'仿宋_GB2312')
    def test_prefix_without_period(self):
        self.fixture(para('标题')+'<w:p><w:r><w:rPr><w:b/></w:rPr><w:t>（一）工作重点</w:t></w:r>'
                     '<w:r><w:t> 这是正文。</w:t></w:r></w:p>')
        self.call()
        self.assertEqual(get(node(self.body[1][-1],'w:rPr/w:rFonts'),'eastAsia'),'仿宋_GB2312')
    def test_layout_custom(self):
        self.fixture(''.join(map(para,['通知','一、安排','（一）活动。分组1。','参加活动。','二、要求'])))
        tpl={'body':{'alignment':'left','line_spacing':32,'space_before':1.5,'space_after':3,
                     'char_spacing':-0.5,'first_line_indent_chars':1.5,'size':15.5},
             'title':{'line_spacing':39,'space_before':4,'space_after':5,'char_spacing':1},
             'heading1':{'line_spacing':34,'follow_body':False,'alignment':'center','space_after':6},
             'heading2':{'char_spacing':1.5,'line_spacing':42,'follow_body':False},
             'page':{'left_cm':3,'bottom_cm':2},'options':{'footer':False}}
        report=self.call({'template':tpl})
        self.assertFalse(report['footer'])
        for i,sp in enumerate([(780,80,100),(680,0,120),(640,30,60),(640,30,60),(680,0,120)]):
            prop=node(self.body[i],'w:pPr/w:spacing')
            self.assertEqual(tuple(int(get(prop,k)) for k in ['line','before','after']),sp)
        self.assertEqual(get(node(self.body[0],'w:r/w:rPr/w:spacing'),'val'),'20')
        self.assertEqual(get(node(self.body[1],'w:pPr/w:jc'),'val'),'center')
        self.assertEqual(get(node(self.body[2],'w:pPr/w:jc'),'val'),'left')
        self.assertEqual([get(node(r,'w:rPr/w:spacing'),'val') for r in self.body[2].findall('w:r',ns)],['30','-10','-10','-10'])
        self.assertEqual(get(node(self.body[3],'w:pPr/w:ind'),'firstLineChars'),'150')
        self.assertEqual(get(node(self.body[3],'w:pPr/w:ind'),'firstLine'),'465')
        m=node(self.body,'w:sectPr/w:pgMar')
        self.assertEqual([get(m,k) for k in ['left','bottom']],['1701','1134'])
    def test_tracking_and_grid(self):
        self.fixture(para('标题')+para('一、标题')+para('正文 ABC 2026。'))
        template={'options':{'grid':True,'footer':False},'body':{'line_spacing':31,'char_spacing':1.25}}
        for grid,expected in [(True,'0'),(False,'25')]:
            self.dst=self.src.with_name(expected+'.docx')
            self.call({'template':template,**({} if grid else {'grid':False})})
            self.assertEqual(get(node(self.body[1],'w:pPr/w:spacing'),'line'),'620')
            self.assertEqual(node(self.body,'w:sectPr/w:docGrid') is not None,grid)
            for pr in self.body[2].findall('.//w:rPr',ns):
                self.assertEqual(get(node(pr,'w:spacing'),'val'),expected)
                self.assertEqual(get(node(pr,'w:snapToGrid'),'val'),str(int(grid)))
    def test_closing_and_number(self):
        roles=['title','recipient','body','attachment','signature','date','signer']
        self.fixture(''.join(map(para,['标题','各单位：','正文','附件：说明','单位','2026年12月1日','签发人：张三'])))
        self.call({'roles':dict(enumerate(roles)), 'template':{
            'closing':{'recipient_lines':0,'signature_lines':1.5,'attachment_lines':2,'date_inset_chars':3,'signer_inset_chars':2},
            'page_number':{'font':'楷体','odd':'left','even':'right','size':12,'dash_size':10.5,'inset_chars':2}}})
        for i,v in [(1,0),(3,1200),(4,900)]:
            self.assertEqual(get(node(self.body[i],'w:pPr/w:spacing'),'before'),str(v))
        for i,v in [(5,'300'),(6,'200')]:
            self.assertEqual(get(node(self.body[i],'w:pPr/w:ind'),'rightChars'),v)
        for part,key in [('default','left'),('even','right')]:
            p=xml(self.parts['word/gw-'+part+'.xml'])[0]
            self.assertEqual(get(node(p,'w:pPr/w:jc'),'val'),key)
            self.assertEqual(get(node(p,'w:pPr/w:ind'),key),'420')
            self.assertEqual(get(node(p,'w:r/w:rPr/w:sz'),'val'),'21')
    def test_invalid_layout(self):
        self.fixture()
        for template in [{'body':{'char_spacing':-2.5}}, {'title':{'space_before':-1}},
                {'page':{'left_cm':9,'right_cm':10}}, {'page':{'characters':1.2}},
                {'heading1':{'follow_body':'yes'}},{'options':{'grid':1}}, {'closing':{'signature_lines':99}},
                {'heading3':{'line_spacing':0}}, {'body':{'alignment':'spread'}}, {'body':{'font':' '}}]:
            with self.subTest(template=template):
                self.assertIn('error',self.call({'template':template},True))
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
