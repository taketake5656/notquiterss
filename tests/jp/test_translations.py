#!/usr/bin/env python3
"""日本語訳の自動確認。未翻訳、置換記号、アクセスキー、改行、表記を調べる。"""
import re
import sys
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

CATALOG = Path(__file__).resolve().parents[2] / 'resources/external/translations/NotQuiteRSS_ja.ts'
TOKENS = re.compile(r'%(?:L?\d+|n)|<[^>]+>')
MNEMONIC = re.compile(r'&(?=\w)')
# CLAUDE.md の表記表で使わないことにした語。
FORBIDDEN = re.compile(r'(?:ブラウザ|フォルダ|フィルタ|サーバ|ユーザ|ヘッダ|パラメータ|リーダ|メモリ|ディレクトリ)ー'
                       r'|チャンネル|記事群|読了')


def messages():
    for context in ET.parse(CATALOG).getroot().iter('context'):
        for message in context.iter('message'):
            translation = message.find('translation')
            text = (translation.findtext('numerusform') if message.get('numerus') == 'yes'
                    else translation.text) or ''
            yield (context.findtext('name'), message.findtext('source'), text,
                   translation.get('type'))


class JapaneseCatalog(unittest.TestCase):
    def check(self, problem):
        found = [(context, source, text) for context, source, text, state in messages()
                 if problem(source, text, state)]
        self.assertEqual(found, [])

    def test_finished(self):
        self.check(lambda source, text, state: state is not None or not text)

    def test_tokens(self):
        self.check(lambda source, text, state: set(TOKENS.findall(source)) != set(TOKENS.findall(text)))

    def test_mnemonics(self):
        self.check(lambda source, text, state: len(MNEMONIC.findall(source)) != len(MNEMONIC.findall(text)))

    def test_line_breaks_and_outer_spaces(self):
        self.check(lambda source, text, state: ('\n' in source) != ('\n' in text)
                   or source.startswith(' ') != text.startswith(' ')
                   or source.endswith(' ') != text.endswith(' '))

    def test_terms(self):
        self.check(lambda source, text, state: FORBIDDEN.search(text))


if __name__ == '__main__':
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8')
        sys.stderr.reconfigure(encoding='utf-8')
    unittest.main()
