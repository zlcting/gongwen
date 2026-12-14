"""Make a local, fictional test fixture, including a table and a forced page break."""
from docx import Document
from docx.shared import Pt
from pathlib import Path
import sys
d=Document()
d.add_paragraph("关于开展社区阅读活动的通知")
d.add_paragraph("各社区服务中心：")
d.add_paragraph("为方便居民借阅图书，现将社区阅读活动安排通知如下。")
for text in ["一、活动安排","（一）开放时间","1. 周末阅读","（1）亲子共读","各社区每周六上午开放活动室。请提前检查图书和桌椅，并在入口处公布当日的活动时间。","二、报名方式","居民可在服务台登记，也可以通过社区服务平台报名。每场活动限 30 人，额满后可登记候补。"]:
    d.add_paragraph(text)
d.add_paragraph("附件：活动场次安排表")
d.add_paragraph("示例社区服务中心")
d.add_paragraph("2026年12月14日")
d.add_page_break()
d.add_paragraph("一、活动场次安排表")
table=d.add_table(rows=3,cols=2)
table.style="Table Grid"
for row,arr in zip(table.rows,[["时间","主题"],["周六 09:00","亲子共读"],["周六 10:30","图书分享"]]):
    for c,v in zip(row.cells,arr): c.text=v
d.add_paragraph("各场次安排以社区服务中心当日公布的信息为准。")
d.save(sys.argv[1])
