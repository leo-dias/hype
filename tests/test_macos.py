import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class MacBundle(unittest.TestCase):
    def test_finder_vim(self):
        app = Path(os.environ.get('HYPE_TEST_APP', Path(__file__).resolve().parents[1] /
                                  'build/Hype.app/Contents/MacOS/Hype'))
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            config = root / '.config/hype'
            (config / 'nvim').mkdir(parents=True)
            marker = root / 'startup'
            (config / 'nvim/init.lua').write_text(
                "vim.fn.writefile({'started'}, vim.env.HOME .. '/startup', 'a')\n")
            env = dict(os.environ, HOME=tmp, PATH='/usr/bin:/bin', XDG_CONFIG_HOME=str(root / '.config'),
                       XDG_STATE_HOME=str(root / 'state'), QT_QPA_PLATFORM='offscreen', QT_QUICK_BACKEND='software')
            for enabled in (False, True):
                (config / 'hype.ini').write_text(f'[editor]\nuseVim={str(enabled).lower()}\n')
                subprocess.run([app, '--screenshot', root / 'editor.png'], env=env, timeout=15, check=True)
                self.assertEqual(marker.exists(), enabled)
            self.assertEqual(marker.read_text(), 'started\n')

    def test_editor_and_exports(self):
        app = Path(__file__).resolve().parents[1] / 'build/Hype.app/Contents/MacOS/Hype'
        self.assertTrue(app.is_file(), 'Missing Hype.app executable')
        with tempfile.TemporaryDirectory() as tmp:
            env = dict(os.environ, HOME=tmp, QT_QPA_PLATFORM='offscreen', QT_QUICK_BACKEND='software')
            deck = Path(tmp) / 'My slides.md'
            deck.write_text('# One\n\n---\n\n# Two\n')
            for flag, signature in [('screenshot', b'\x89PNG'), ('pdf', b'%PDF'), ('pptx', b'PK')]:
                dest = deck.with_suffix('.png' if flag == 'screenshot' else '.' + flag)
                subprocess.run([app, deck, '--' + flag, dest], env=env, check=True, timeout=30)
                self.assertTrue(dest.read_bytes().startswith(signature))
