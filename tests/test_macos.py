import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class MacBundle(unittest.TestCase):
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
