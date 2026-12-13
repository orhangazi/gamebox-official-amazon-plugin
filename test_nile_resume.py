"""Run using the built Nile source tree on PYTHONPATH."""
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest import TestCase, main
from unittest.mock import MagicMock
from nile.downloading.worker import DownloadWorker
from nile.downloading.progress import ProgressBar


class AmazonResume(TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name) / "game"
        self.part = self.path.with_suffix(".patch")
        self.part.write_bytes(b"abc")
        self.session = MagicMock()
        self.progress = ProgressBar(6, "6 B")
        file = SimpleNamespace(path="game", size=6, hash=SimpleNamespace(
            algorithm="sha256", value=sha256(b"abcdef").hexdigest()))
        self.worker = DownloadWorker("fixture", file, directory.name,
                                     SimpleNamespace(session=self.session), self.progress)

    def reply(self, code, data):
        response = MagicMock()
        response.__enter__.return_value = response
        response.status_code = code
        response.headers = {"Content-Range": "bytes 3-5/6"}
        response.iter_content.return_value = [data]
        return response

    def test_range(self):
        self.session.get.return_value = self.reply(206, b"def")
        self.worker.execute()
        self.assertEqual(self.session.get.call_args.kwargs["headers"]["Range"], "bytes=3-")
        self.assertEqual(self.progress.downloaded_since_last_update, 3)
        self.assertEqual(self.path.read_bytes(), b"abcdef")

    def test_server_ignores_range(self):
        self.session.get.return_value = self.reply(200, b"abcdef")
        self.worker.execute()
        self.assertEqual(self.path.read_bytes(), b"abcdef")

    def test_corrupt_prefix(self):
        self.part.write_bytes(b"xxx")
        self.session.get.side_effect = [self.reply(206, b"def"), self.reply(200, b"abcdef")]
        self.worker.execute()
        self.assertEqual(self.path.read_bytes(), b"abcdef")

    def test_complete(self):
        self.path.write_bytes(b"abcdef")
        self.worker.execute()
        self.session.get.assert_not_called()
        self.assertEqual(self.progress.downloaded, 6)

    def test_interruption(self):
        self.session.get.return_value = self.reply(206, b"d")
        with self.assertRaises(IOError):
            self.worker.execute()
        self.assertEqual(self.part.read_bytes(), b"abcd")
        self.assertFalse(self.path.exists())


if __name__ == "__main__":
    main()
