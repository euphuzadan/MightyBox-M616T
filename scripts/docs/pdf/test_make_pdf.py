"""Run with python3 -B -m unittest discover -s scripts/docs/pdf."""
import unittest
from xml.etree import ElementTree

import make_pdf as pdf


class PreviewGuideTest(unittest.TestCase):
    def test_cover_uses_tracked_screens_and_identifies_both_projects(self):
        groups = pdf.read_groups()
        chapters = {link: ElementTree.Element('div') for _, items in groups for _, link in items}
        document = pdf.page_of(groups, chapters)
        self.assertIn('<title>MightyBox RC5 source preview</title>', document)
        self.assertIn('@euphuzadan (MightyBox)', document)
        self.assertIn('James Furey (Freetvbox)', document)
        self.assertIn('Do not install this preview', document)
        mark = pdf.REPO / 'web-app/web/icon-512.png'
        self.assertTrue(mark.is_file())
        self.assertIn(f'class="mark" src="{mark.as_uri()}"', document)
        self.assertIn('id="chapter-preview"', document)
        self.assertNotIn('https://', document)
        for name in ('games.png', 'remote.png', 'guide.png'):
            image = pdf.REPO / 'docs/preview' / name
            self.assertTrue(image.is_file())
            self.assertIn(image.as_uri(), document)

    def test_links_stay_inside_the_guide_or_name_a_local_source(self):
        for href, target in (('/MightyBox/controllers', '#chapter-controllers'),
                             ('./controllers#verification', '#controllers--verification'),
                             ('#review', '#preview--review')):
            node = ElementTree.Element('a', href=href)
            pdf.point_link(node, 'preview', {'preview', 'controllers'})
            self.assertEqual(node.get('href'), target)
        omitted = ElementTree.Element('a', href='/MightyBox/building#test')
        pdf.point_link(omitted, 'preview', {'preview'})
        self.assertIsNone(omitted.get('href'))
        self.assertIn('docs/building.md', ''.join(omitted.itertext()))

    def test_film_uses_a_local_poster_without_a_public_watch_link(self):
        video = ElementTree.fromstring(
            '<video poster="/MightyBox/preview/guide.png" aria-label="TV guide"/>')
        pdf.show_film(video, pdf.REPO / 'docs')
        self.assertEqual(video.find('img').get('src'), (pdf.REPO / 'docs/preview/guide.png').as_uri())
        self.assertEqual(video.findtext('figcaption'), 'TV guide')
        self.assertIsNone(video.find('.//a'))
