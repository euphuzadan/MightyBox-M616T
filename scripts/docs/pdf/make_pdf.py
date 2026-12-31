"""Makes the printable guide from the built docs site. Use: make_pdf.py <dist-folder> <output.pdf>"""
import re
import sys
from datetime import date
from html import escape
from pathlib import Path
from xml.etree import ElementTree

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
BASE = '/MightyBox/'
LEFT_OUT = {'For developers'}
DROPPED_CLASSES = {'dark', 'narrow', 'header-anchor', 'copy', 'lang', 'source-card__choice',
                   'source-card__copy', 'source-card__status', 'visually-hidden',
                   'screen-only', 'browser-print'}
DROPPED_TAGS = {'button', 'script', 'style', 'select', 'label', 'wbr'}


def main():
    from weasyprint import HTML

    dist, output = Path(sys.argv[1]).resolve(), Path(sys.argv[2])
    groups = read_groups()
    chapters = {link: read_chapter(dist, link) for _, items in groups for _, link in items}
    for link, body in chapters.items():
        prepare(body, link, chapters, dist)
    document = page_of(groups, chapters)
    HTML(string=document, base_url=dist.as_uri() + '/').write_pdf(
        output, stylesheets=[HERE / 'print.css'], optimize_images=True, jpeg_quality=82, dpi=170,
        pdf_tags=True)
    print(f'{output}: {len(chapters)} chapters, {output.stat().st_size / 1e6:.1f} MB')


def read_groups():
    config = (REPO / 'docs/.vitepress/config.mjs').read_text(encoding='utf-8')
    sidebar = re.search(r'const sidebar = \[\n(.*?)\n\]\n', config, re.S)[1]
    groups = []
    for block in re.split(r'\n  \},?\n?', sidebar):
        items = re.findall(r"text: '([^']+)', link: '/([^']+)'", block)
        title = re.search(r"^ {4}text: '([^']+)'", block, re.M)
        if items and title and title[1] not in LEFT_OUT:
            groups.append((title[1], items))
    return groups


def read_chapter(dist, link):
    import tinyhtml5

    html = (dist / f'{link}.html').read_text(encoding='utf-8')
    page = tinyhtml5.parse(html, namespace_html_elements=False)
    return next(node for node in page.iter('div') if 'vp-doc' in classes(node))


def prepare(body, link, chapters, dist):
    drop_screen_parts(body)
    refuse_live_drawings(body, link)
    keep_lead_ins_with_next(body)
    for node in list(body.iter()):
        if not isinstance(node.tag, str):
            continue
        if node.get('id'):
            node.set('id', anchor(link, node.get('id')))
        if node.tag == 'details':
            node.tag = 'div'
        if node.tag == 'summary':
            node.tag = 'p'
            node.set('class', 'details-title')
        if node.tag == 'video':
            show_film(node, dist)
        if node.tag == 'img':
            show_picture(node, dist)
        if node.tag == 'a':
            point_link(node, link, chapters)


def refuse_live_drawings(body, link):
    for drawing in (node for node in body.iter() if local_name(node) == 'svg'):
        labels = ''.join(drawing.itertext()).strip()
        if labels:
            raise SystemExit(f'A drawing on /{link} would print as the text "{labels[:60]}". '
                             'Give it the class screen-only, and add a print-only picture')


def local_name(node):
    return node.tag.rpartition('}')[2] if isinstance(node.tag, str) else ''


def keep_lead_ins_with_next(body):
    for parent in body.iter():
        for node, following in zip(parent, list(parent)[1:]):
            if node.tag == 'p' and leads_into(node, following):
                node.set('class', f'{node.get("class", "")} lead-in'.strip())


def leads_into(node, following):
    has_picture = any(next(following.iter(tag), None) is not None for tag in ('img', 'video'))
    is_code = any(name.startswith('language-') for name in classes(following))
    ends_with_colon = ''.join(node.itertext()).rstrip().endswith(':')
    return ends_with_colon and (has_picture or is_code or following.tag in {'ul', 'ol'})


def drop_screen_parts(parent):
    previous = None
    for child in list(parent):
        if is_dropped(child):
            keep_text_after(parent, previous, child.tail)
            parent.remove(child)
            continue
        drop_screen_parts(child)
        previous = child


def is_dropped(node):
    return (not isinstance(node.tag, str) or node.tag in DROPPED_TAGS
            or bool(DROPPED_CLASSES & classes(node)))


def keep_text_after(parent, previous, text):
    if not text:
        return
    if previous is None:
        parent.text = (parent.text or '') + text
    else:
        previous.tail = (previous.tail or '') + text


def show_film(video, dist):
    poster, label, tail = video.get('poster'), video.get('aria-label'), video.tail
    video.clear()
    video.tail = tail
    video.tag = 'figure'
    video.set('class', 'film')
    ElementTree.SubElement(video, 'img', src=file_of(poster, dist), alt=label)
    ElementTree.SubElement(video, 'figcaption').text = label


def show_picture(image, dist):
    source = image.get('src', '')
    if source.startswith(BASE):
        image.set('src', file_of(source, dist))
    for side in ('width', 'height', 'style', 'loading'):
        image.attrib.pop(side, None)


def file_of(address, dist):
    path = dist / address.removeprefix(BASE)
    if not path.is_file():
        raise SystemExit(f'The guide needs {path}, and it is not there')
    return path.as_uri()


def point_link(node, link, chapters):
    href = node.get('href', '')
    for name in ('target', 'rel'):
        node.attrib.pop(name, None)
    if href.startswith('#'):
        node.set('href', f'#{anchor(link, href[1:])}')
        node.set('class', 'inside')
        return
    # VitePress emits both site paths and relative links from Markdown.
    if href.startswith((BASE, './')):
        page, _, part = href.removeprefix(BASE).removeprefix('./').partition('#')
        if page in chapters:
            node.set('href', f'#{anchor(page, part) if part else chapter_id(page)}')
            node.set('class', 'inside')
        else:
            # Developer chapters are available in the checkout, outside this PDF.
            node.tag = 'span'
            node.attrib.pop('href')
            if (REPO / 'docs' / f'{page}.md').is_file():
                ElementTree.SubElement(node, 'span').text = f' (docs/{page}.md)'
        return
    add_footnote(node)


def add_footnote(node):
    href = node.get('href', '')
    shown = ''.join(node.itertext()).strip().rstrip('/')
    if not href.startswith('http') or shown and href.rstrip('/').endswith(shown) and '/' in shown:
        return
    ElementTree.SubElement(node, 'span', {'class': 'footnote'}).text = \
        re.sub(r'^https?://(www\.)?', '', href).rstrip('/')


def page_of(groups, chapters):
    version = re.search(r'#define FREETVBOXD_VERSION "([^"]+)"',
                        (REPO / 'freetvboxd/freetvboxd.c').read_text(encoding='utf-8'))[1]
    today = date.today()
    made = f'{today.day} {today:%B %Y}'
    contents = ''.join(contents_of(title, items, chapters) for title, items in groups)
    body = ''.join(
        f'<section class="chapter" id="{chapter_id(link)}">'
        f'<p class="part">{escape(title)}</p>{as_html(chapters[link])}</section>'
        for title, items in groups for _, link in items)
    # WeasyPrint drops the gradient on the M in the SVG favicon.
    cover = (HERE / 'cover.html').read_text(encoding='utf-8').format(
        version=version, date=made, preview=(REPO / 'docs/preview').as_uri(),
        mark=(REPO / 'web-app/web/icon-512.png').as_uri())
    return (f'<!doctype html><html lang="en-AU"><head><meta charset="utf-8">'
            f'<title>MightyBox RC3 source preview</title>'
            f'<meta name="author" content="@euphuzadan (MightyBox), James Furey (Freetvbox)">'
            f'<meta name="description" content="Source review for the Fetch Mighty M616T, '
            f'device version {version}, generated on {made}"></head><body>{cover}'
            f'<nav class="contents"><h1>Contents</h1>{contents}</nav>{body}</body></html>')


def contents_of(title, items, chapters):
    rows = ''.join(
        f'<li><a href="#{chapter_id(link)}">{escape(name)}</a><ul>{sections_of(chapters[link])}</ul></li>'
        for name, link in items)
    return f'<h2>{escape(title)}</h2><ul class="chapters">{rows}</ul>'


def sections_of(chapter):
    return ''.join(f'<li><a href="#{heading.get("id")}">{escape("".join(heading.itertext()).strip())}</a></li>'
                   for heading in chapter.iter('h2'))


def as_html(node):
    return ElementTree.tostring(node, encoding='unicode', method='html')


def classes(node):
    return set((node.get('class') or '').split())


def chapter_id(link):
    return f'chapter-{link}'


def anchor(link, name):
    return f'{link}--{name}'


if __name__ == '__main__':
    main()
