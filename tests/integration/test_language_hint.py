# SPDX-FileCopyrightText: 2026 Destin Moss <https://youcoded.ai>
#
# SPDX-License-Identifier: MIT

"""The language advice in `check` and `enable` (issue #27), using throwaway HOME/XDG folders only."""
import contextlib
import io
import tempfile
import unittest
from pathlib import Path
from unittest import mock
from test_layout import load_module

setup = load_module('setup')
GLOBE = '\U0001F310'


class LanguageAdviceTests(unittest.TestCase):
    def env(self, rc=None, **extra):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        home = Path(temp.name)
        (home / 'config').mkdir()
        if rc is not None:
            (home / 'config/plasmakeyboardrc').write_bytes(rc if isinstance(rc, bytes) else rc.encode())
        return {'HOME': str(home), 'XDG_CONFIG_HOME': str(home / 'config'), **extra}

    def test_unsupported_system_language_with_no_config_says_swipe_is_unavailable(self):
        summary, advice = setup.language_advice(self.env(LANG='it_IT.UTF-8'))
        self.assertEqual(summary, 'Keyboard languages: it_IT (swipe not available).')
        self.assertIn('English, Spanish, French and German', advice)
        self.assertIn(GLOBE, advice)

    def test_first_language_unsupported_but_a_later_one_works_says_to_switch(self):
        env = self.env('[General]\nenabledLocales=it_IT,en_US\n', LANG='en_US.UTF-8')
        summary, advice = setup.language_advice(env)
        self.assertIn('it_IT (swipe not available), en_US (swipe works)', summary)
        self.assertIn('Switch', advice)
        self.assertIn(GLOBE, advice)

    def test_supported_languages_need_no_advice_in_any_spelling(self):
        for rc, lang in (('[General]\nenabledLocales[$e]=fr_CA, de_AT\n', 'it_IT'), (None, 'en_US.UTF-8'),
                         (None, 'C'), (None, 'POSIX'), (None, ''), (None, 'es_AR@euro'), (None, 'de-DE')):
            with self.subTest(rc=rc, lang=lang):
                self.assertIsNone(setup.language_advice(self.env(rc, LANG=lang))[1])

    def test_system_locale_follows_qt_order_and_language_variable(self):
        name = setup.system_locale_name
        self.assertEqual(name({'LC_ALL': 'pl_PL.UTF-8', 'LC_MESSAGES': 'de_DE', 'LANG': 'en_US'}), 'pl_PL')
        self.assertEqual(name({'LC_MESSAGES': 'de_DE', 'LANG': 'en_US', 'LC_NUMERIC': 'it_IT'}), 'de_DE')
        self.assertEqual(name({'LC_NUMERIC': 'it_IT'}), 'en_US')
        self.assertEqual(name({}), 'en_US')
        self.assertEqual(name({'LANG': 'en_US.UTF-8', 'LANGUAGE': 'it'}), 'it')
        self.assertEqual(name({'LANG': 'C', 'LANGUAGE': 'it'}), 'en_US')
        self.assertEqual(name({'LANG': 'en_US', 'LANGUAGE': 'pl:en'}), 'pl')
        self.assertEqual(name({'LANG': 'en_US', 'LANGUAGE': 'en_GB'}), 'en_GB')
        self.assertEqual(name({'LANG': 'en_US', 'LANGUAGE': 'en'}), 'en_US')

    def test_display_language_italian_with_us_region_cannot_swipe(self):
        summary, advice = setup.language_advice(self.env(LANG='en_US.UTF-8', LANGUAGE='it'))
        self.assertIn('it (swipe not available)', summary)
        self.assertIsNotNone(advice)

    def test_other_groups_and_empty_lists_are_ignored(self):
        env = self.env('[Other]\nenabledLocales=it_IT\n[General]\nenabledLocales=\n', LANG='fr_FR.UTF-8')
        self.assertEqual(setup.keyboard_locales(env), ['fr_FR'])

    def test_malformed_or_binary_file_never_crashes(self):
        for rc in ('garbage\n[[[\n=\nenabledLocales', b'\xff\xfe\x00[General]\nenabledLocales=\xff', ''):
            with self.subTest(rc=rc):
                self.assertTrue(setup.language_advice(self.env(rc, LANG='it_IT'))[0].startswith('Keyboard languages:'))

    def run_main(self, action, env):
        controller = mock.Mock(env=env)
        controller.check.return_value = {}
        out = io.StringIO()
        with mock.patch.object(setup.os, 'geteuid', return_value=1000), \
             mock.patch.object(setup.sys, 'argv', ['swipe-keyboard', action, '--yes']), \
             mock.patch.object(setup, 'Controller', return_value=controller), \
             mock.patch.object(setup, 'confirm_activation', return_value=True), \
             contextlib.redirect_stdout(out):
            code = setup.main()
        return code, out.getvalue()

    def test_check_prints_advice_and_still_passes(self):
        code, text = self.run_main('check', self.env(LANG='it_IT.UTF-8'))
        self.assertEqual(code, 0)
        self.assertIn('swipe not available', text)
        self.assertIn('Compatibility checks passed', text)

    def test_check_with_a_supported_language_is_one_short_line(self):
        code, text = self.run_main('check', self.env(LANG='en_US.UTF-8'))
        self.assertEqual(code, 0)
        self.assertIn('Keyboard languages: en_US (swipe works).', text)
        self.assertNotIn(GLOBE, text)

    def test_enable_message_is_language_aware_and_generic_when_fine(self):
        _, text = self.run_main('enable', self.env(LANG='it_IT.UTF-8'))
        self.assertIn('OpenSwipe enabled. Keyboard languages: it_IT (swipe not available).', text)
        _, text = self.run_main('enable', self.env(LANG='en_US.UTF-8'))
        self.assertIn('OpenSwipe enabled. Swipe works in English, Spanish, French and German', text)


if __name__ == '__main__':
    unittest.main()
