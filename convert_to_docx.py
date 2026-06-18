#!/usr/bin/env python3
"""Convert MiniSQL experiment report from Markdown to a well-formatted Word document."""

import re
import os
from docx import Document
from docx.shared import Pt, Inches, Cm, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH, WD_LINE_SPACING
from docx.enum.style import WD_STYLE_TYPE
from docx.oxml.ns import qn
from docx.oxml import OxmlElement

MD_FILE = r"c:\Users\Administrator\Desktop\minisql\MiniSQL实验报告.md"
OUTPUT_FILE = r"c:\Users\Administrator\Desktop\minisql\MiniSQL实验报告.docx"

# ── helpers ──────────────────────────────────────────────────────────

def set_cell_shading(cell, color):
    shading = OxmlElement('w:shd')
    shading.set(qn('w:fill'), color)
    shading.set(qn('w:val'), 'clear')
    cell._tc.get_or_add_tcPr().append(shading)

def make_body_run(p, text, bold=False, code_font=False):
    """Add a run to paragraph with proper Chinese font."""
    run = p.add_run(text)
    if code_font:
        run.font.name = 'Consolas'
        run.font.size = Pt(9)
        run.font.color.rgb = RGBColor(0xC7, 0x25, 0x4E)
    else:
        run.font.name = '宋体'
        run.font.size = Pt(10.5)
        rPr = run._element.get_or_add_rPr()
        rFonts = OxmlElement('w:rFonts')
        rFonts.set(qn('w:eastAsia'), text_type(text))
        rPr.insert(0, rFonts)
    if bold:
        run.bold = True
    return run

def text_type(s):
    """Guess font family: Chinese (宋体) vs Latin."""
    # If string contains any CJK char, use 宋体 for eastAsia
    if re.search(r'[一-鿿　-〿＀-￯]', s):
        return '宋体'
    return '宋体'  # default for Chinese documents

def add_formatted_paragraph(doc, text, style_name='Normal'):
    """Add a paragraph with inline **bold** and `code` formatting processed."""
    if not text:
        return doc.add_paragraph(style=style_name)
    p = doc.add_paragraph(style=style_name)
    _append_formatted_runs(p, text)
    return p

def _append_formatted_runs(p, text):
    """Append runs to an existing paragraph, handling **bold** and `code`."""
    remaining = text
    while remaining:
        # Try to match **bold** first
        bm = re.match(r'^(.*?)\*\*(.+?)\*\*(.*)', remaining, re.DOTALL)
        if bm:
            if bm.group(1):
                make_body_run(p, bm.group(1), bold=False)
            make_body_run(p, bm.group(2), bold=True)
            remaining = bm.group(3)
            continue

        # Try to match `code`
        cm = re.match(r'^(.*?)`([^`]+)`(.*)', remaining, re.DOTALL)
        if cm:
            if cm.group(1):
                make_body_run(p, cm.group(1), bold=False)
            make_body_run(p, cm.group(2), bold=False, code_font=True)
            remaining = cm.group(3)
            continue

        # Plain remainder
        make_body_run(p, remaining, bold=False)
        remaining = ''

def add_code_block(doc, code_text):
    """Add a code block with Consolas font."""
    for line in code_text.strip().split('\n'):
        p = doc.add_paragraph()
        p.style = doc.styles['Code']
        run = p.add_run(line)
        run.font.name = 'Consolas'
        run.font.size = Pt(8.5)
        run.font.color.rgb = RGBColor(0x1A, 0x1A, 0x1A)
        p.paragraph_format.space_before = Pt(0)
        p.paragraph_format.space_after = Pt(0)
        p.paragraph_format.line_spacing = Pt(13)

def parse_heading(line):
    """Return (level, text) if line is a markdown heading, else (None, None)."""
    stripped = line.strip()
    if stripped.startswith('####'):
        return None, None  # H4+ not used as major headings
    if stripped.startswith('###'):
        return 3, stripped[3:].lstrip()
    if stripped.startswith('##'):
        return 2, stripped[2:].lstrip()
    if stripped.startswith('#'):
        return 1, stripped[1:].lstrip()
    return None, None

def add_styled_text(doc, text, style_name, font_name='黑体'):
    """Add a heading paragraph with explicit bold."""
    p = doc.add_paragraph(style=style_name)
    run = p.add_run(text)
    run.bold = True
    run.font.name = font_name
    rPr = run._element.get_or_add_rPr()
    rFonts = OxmlElement('w:rFonts')
    rFonts.set(qn('w:eastAsia'), font_name)
    rPr.insert(0, rFonts)
    return p

def add_table_from_md(doc, header_row, data_rows):
    """Add a formatted table with inline formatting support."""
    if not header_row:
        return
    table = doc.add_table(rows=1 + len(data_rows), cols=len(header_row))
    table.style = 'Light Grid Accent 1'
    # Header row
    for j, h in enumerate(header_row):
        cell = table.rows[0].cells[j]
        cell.text = ''
        p = cell.paragraphs[0]
        _append_formatted_runs(p, h)
        # Make header bold
        for run in p.runs:
            run.bold = True
            run.font.size = Pt(9)
            run.font.color.rgb = RGBColor(0xFF, 0xFF, 0xFF)
        p.alignment = WD_ALIGN_PARAGRAPH.CENTER
        set_cell_shading(cell, '2F5496')
    # Data rows
    for i, row in enumerate(data_rows):
        for j, val in enumerate(row):
            cell = table.rows[i + 1].cells[j]
            cell.text = ''
            p = cell.paragraphs[0]
            _append_formatted_runs(p, str(val))
            for run in p.runs:
                run.font.size = Pt(9)
            if i % 2 == 1:
                set_cell_shading(cell, 'D6E4F0')
    doc.add_paragraph()  # spacer

def add_blockquote(doc, text):
    """Add a styled blockquote."""
    p = doc.add_paragraph()
    p.paragraph_format.left_indent = Cm(1.5)
    p.paragraph_format.space_before = Pt(4)
    p.paragraph_format.space_after = Pt(4)
    run = p.add_run(text)
    run.font.name = '楷体'
    run.font.size = Pt(10)
    run.font.color.rgb = RGBColor(0x55, 0x55, 0x55)
    run.italic = True
    rPr = run._element.get_or_add_rPr()
    rFonts = OxmlElement('w:rFonts')
    rFonts.set(qn('w:eastAsia'), '楷体')
    rPr.insert(0, rFonts)

# ── document setup ────────────────────────────────────────────────────

doc = Document()

for section in doc.sections:
    section.top_margin = Cm(2.54)
    section.bottom_margin = Cm(2.54)
    section.left_margin = Cm(3.18)
    section.right_margin = Cm(3.18)

style = doc.styles['Normal']
style.font.name = '宋体'
style.font.size = Pt(10.5)
style.element.rPr.rFonts.set(qn('w:eastAsia'), '宋体')
style.paragraph_format.line_spacing = Pt(20)

for level in range(1, 4):
    style_name = f'Heading {level}'
    if style_name not in [s.name for s in doc.styles]:
        doc.styles.add_style(style_name, WD_STYLE_TYPE.PARAGRAPH)
    s = doc.styles[style_name]
    s.font.name = '黑体'
    s.font.bold = True
    s.element.rPr.rFonts.set(qn('w:eastAsia'), '黑体')
    s.font.color.rgb = RGBColor(0x1A, 0x1A, 0x1A)
    sizes = {1: 18, 2: 15, 3: 12}
    sb = {1: 24, 2: 18, 3: 12}
    sa = {1: 12, 2: 8, 3: 6}
    s.font.size = Pt(sizes[level])
    s.paragraph_format.space_before = Pt(sb[level])
    s.paragraph_format.space_after = Pt(sa[level])

code_style = doc.styles.add_style('Code', WD_STYLE_TYPE.PARAGRAPH)
code_style.font.name = 'Consolas'
code_style.font.size = Pt(8.5)
code_style.paragraph_format.space_before = Pt(0)
code_style.paragraph_format.space_after = Pt(0)
code_style.paragraph_format.line_spacing = Pt(13)

# ── parse markdown ────────────────────────────────────────────────────

with open(MD_FILE, 'r', encoding='utf-8') as f:
    content = f.read()

lines = content.split('\n')

i = 0
in_code_block = False
code_buffer = []
table_rows = []
table_header = []
ascii_buffer = []

while i < len(lines):
    line = lines[i]

    # ── ASCII art blocks ──
    if re.match(r'^[│┌├└┬┴┼─⇄←↑↓→\s]+$', line) and len(line.strip()) > 0 and not in_code_block:
        ascii_buffer.append(line.replace(' ', ' '))
        i += 1
        continue
    elif ascii_buffer and not re.match(r'^[│┌├└┬┴┼─⇄←↑↓→\s]+$', line):
        add_code_block(doc, '\n'.join(ascii_buffer))
        ascii_buffer = []

    # ── code blocks ──
    if line.strip().startswith('```'):
        if in_code_block:
            add_code_block(doc, '\n'.join(code_buffer))
            code_buffer = []
            in_code_block = False
        else:
            in_code_block = True
        i += 1
        continue

    if in_code_block:
        code_buffer.append(line)
        i += 1
        continue

    # ── images ──
    img_match = re.match(r'!\[.*\]\((.+)\)', line.strip())
    if img_match:
        img_path = img_match.group(1)
        full_path = os.path.normpath(os.path.join(os.path.dirname(MD_FILE), img_path))
        if os.path.exists(full_path):
            try:
                # Image paragraph — must override Normal style's Pt(20) line_spacing
                # which otherwise constrains the paragraph to 20pt, covering the image
                p = doc.add_paragraph()
                p.alignment = WD_ALIGN_PARAGRAPH.CENTER
                p.paragraph_format.space_before = Pt(6)
                p.paragraph_format.space_after = Pt(6)
                p.paragraph_format.line_spacing_rule = WD_LINE_SPACING.AT_LEAST
                p.paragraph_format.line_spacing = Pt(12)
                run = p.add_run()
                run.add_picture(full_path, width=Inches(5.5))

                # Caption below image
                caption_map = {
                    'task1_test_result.png': '图 2-1  实验一（磁盘与缓冲池管理）测试运行结果',
                    'task2_test_result.png': '图 3-1  实验二（记录管理）测试运行结果',
                    'task3_test_result.png': '图 4-1  实验三（B+树索引）测试运行结果',
                    'task4_test_result.png': '图 5-1  实验四（目录管理）测试运行结果',
                }
                caption_text = caption_map.get(os.path.basename(img_path), os.path.basename(img_path))
                cap = doc.add_paragraph()
                cap.alignment = WD_ALIGN_PARAGRAPH.CENTER
                cap.paragraph_format.space_before = Pt(2)
                cap.paragraph_format.space_after = Pt(14)
                cap_run = cap.add_run(caption_text)
                cap_run.font.size = Pt(9)
                cap_run.font.name = '宋体'
                cap_run.font.color.rgb = RGBColor(0x66, 0x66, 0x66)
                rPr = cap_run._element.get_or_add_rPr()
                rFonts = OxmlElement('w:rFonts')
                rFonts.set(qn('w:eastAsia'), '宋体')
                rPr.insert(0, rFonts)
            except Exception as e:
                add_formatted_paragraph(doc, f'[图片未找到: {img_path}]')
                print(f"  WARNING: Failed to insert image {full_path}: {e}")
        else:
            add_formatted_paragraph(doc, f'[图片占位: {img_path}]')
            print(f"  WARNING: Image not found: {full_path}")
        i += 1
        continue

    # ── headings ──
    level, heading_text = parse_heading(line)
    if level is not None and heading_text:
        style_map = {1: 'Heading 1', 2: 'Heading 2', 3: 'Heading 3'}
        add_styled_text(doc, heading_text, style_map[level])
        i += 1
        continue

    # ── tables ──
    if '|' in line and line.strip().startswith('|'):
        if re.match(r'^\|[\s\-:|]+\|$', line.strip()):
            table_header = table_rows[0] if table_rows else []
            table_rows = []
            i += 1
            continue
        cells = [c.strip() for c in line.strip().split('|')]
        if cells and cells[0] == '':
            cells = cells[1:]
        if cells and cells[-1] == '':
            cells = cells[:-1]
        if cells:
            table_rows.append(cells)
        i += 1
        continue
    else:
        if table_header and table_rows:
            add_table_from_md(doc, table_header, table_rows)
        table_header = []
        table_rows = []

    # ── blockquotes ──
    if line.strip().startswith('> '):
        add_blockquote(doc, line.strip()[2:])
        i += 1
        continue

    # ── horizontal rules ──
    if line.strip() == '---':
        p = doc.add_paragraph()
        p.paragraph_format.space_before = Pt(6)
        p.paragraph_format.space_after = Pt(6)
        p.alignment = WD_ALIGN_PARAGRAPH.CENTER
        run = p.add_run('─' * 60)
        run.font.size = Pt(6)
        run.font.color.rgb = RGBColor(0xCC, 0xCC, 0xCC)
        i += 1
        continue

    # ── regular paragraph ──
    stripped = line.strip()
    if stripped:
        add_formatted_paragraph(doc, stripped)
    else:
        # Keep empty lines as small spacers
        pass

    i += 1

# Flush remaining buffers
if ascii_buffer:
    add_code_block(doc, '\n'.join(ascii_buffer))
if table_header and table_rows:
    add_table_from_md(doc, table_header, table_rows)

# ── save ─────────────────────────────────────────────────────────────

doc.save(OUTPUT_FILE)
print(f"Word document saved to: {OUTPUT_FILE}")
