"""Diagnostic launch boundaries; these tests never open a game process."""
import contextlib
import io
import subprocess
import sys
import unittest
from unittest.mock import patch

import run_network_test


class PresentationRunnerTests(unittest.TestCase):
    def test_native_audio_refuses_incompatible_modes_before_any_tools(self):
        cases=[[],['--application-route','--car-id','342'],
               ['--follow-player','--car-id','342'],['--rejoin','--car-id','342'],
               ['--customization','--car-id','342']]
        for options in cases:
            with self.subTest(options=options), patch.object(sys,'argv',['trial','--native-audio',*options]), \
                    patch.object(run_network_test.subprocess,'run') as run, \
                    contextlib.redirect_stderr(io.StringIO()) as error_text, self.assertRaises(SystemExit) as error:
                run_network_test.main()
            self.assertEqual(error.exception.code,2)
            self.assertIn('dedicated module-route test',error_text.getvalue())
            run.assert_not_called()

    def test_background_presentation_sweep_is_paused_before_any_tools(self):
        arguments=['trial','--background','--follow-player','--car-id','342',
                   '--presentation-sweep','--seconds','30']
        with patch.object(sys,'argv',arguments), patch.object(run_network_test.subprocess,'run') as run, \
                contextlib.redirect_stderr(io.StringIO()) as error_text, self.assertRaises(SystemExit) as error:
            run_network_test.main()
        self.assertEqual(error.exception.code,2)
        self.assertIn('presentation trials are paused',error_text.getvalue())
        run.assert_not_called()

    def test_reference_requires_explicit_follow_mode_before_starting_tools(self):
        with patch.object(sys,'argv',['trial','--presentation-reference']), \
                patch.object(run_network_test.subprocess,'run') as run, \
                contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
            run_network_test.main()
        self.assertEqual(error.exception.code,2)
        run.assert_not_called()

    def test_engine_diagnostic_refuses_legacy_hook_before_starting_tools(self):
        arguments=['trial','--presentation-engine-on','--follow-player','--application-route']
        with patch.object(sys,'argv',arguments), patch.object(run_network_test.subprocess,'run') as run, \
                contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
            run_network_test.main()
        self.assertEqual(error.exception.code,2)
        run.assert_not_called()

    def test_quarantined_engine_mode_never_starts_any_tools(self):
        arguments=['trial','--presentation-engine-on','--follow-player','--background']
        with patch.object(sys,'argv',arguments), patch.object(run_network_test.subprocess,'run') as run, \
                contextlib.redirect_stderr(io.StringIO()) as error_text, self.assertRaises(SystemExit) as error:
            run_network_test.main()
        self.assertEqual(error.exception.code,2)
        self.assertIn('disabled after a game crash',error_text.getvalue())
        run.assert_not_called()


if __name__=='__main__':
    unittest.main()
