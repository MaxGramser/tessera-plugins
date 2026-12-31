#!/usr/bin/env python3
"""python3 tools/test_build_likes.py: what the website answers becomes the three files, and a bad answer changes none."""
import json
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import build_likes

ONE = {'likes': 3, 'rating': 4.5, 'ratings': 4, 'homes': 2}


class Copied(unittest.TestCase):
    def run_with(self, answers):
        with mock.patch.multiple(build_likes, ROOT=self.root, LIKES=self.root / 'likes.json', STATS=self.root / 'stats.json',
                                 BOARD_STATS=self.root / 'board-stats.json', fetch=lambda path, name: answers.get(path)):
            build_likes.main()
        return [json.loads((self.root / name).read_text()) for name in ('likes.json', 'stats.json', 'board-stats.json')]

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        (self.root / 'index.json').write_text('{"plugins": [{"id": "clock"}]}')
        (self.root / 'community-boards.json').write_text('{"boards": [{"id": "desk-seven"}]}')

    def test_each_file_holds_what_its_own_list_has(self):
        likes, stats, boards = self.run_with({'plugins/likes': {'clock': 3, 'gone': 1}, 'plugins/stats': {'clock': ONE},
                                              'community-boards/stats': {'desk-seven': ONE, 'clock': ONE}})
        self.assertEqual({'format': 1, 'likes': {'clock': 3}}, likes)
        self.assertEqual({'format': 1, 'plugins': {'clock': ONE}}, stats)
        self.assertEqual({'format': 1, 'boards': {'desk-seven': ONE}}, boards)

    def test_a_website_without_an_answer_or_with_a_bad_one_changes_nothing(self):
        self.run_with({'community-boards/stats': {'desk-seven': ONE}})
        for answer in (None, [], {'desk-seven': {**ONE, 'rating': 9}}, {'desk-seven': {'likes': 1}}):
            boards = self.run_with({'community-boards/stats': answer})[2]
            self.assertEqual({'desk-seven': ONE}, boards['boards'])

    def test_no_list_of_boards_yet_is_an_empty_file(self):
        (self.root / 'community-boards.json').unlink()
        self.assertEqual({}, self.run_with({'community-boards/stats': {'desk-seven': ONE}})[2]['boards'])


if __name__ == '__main__':
    unittest.main()
