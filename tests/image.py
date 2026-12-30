"""Exercise input policy only. Do not fetch source, execute recipes or start Docker."""
import io
import os
from contextlib import redirect_stdout
import sys
import tarfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from build_image import BuildError, check_archive, check_recipe, context_file, report_progress, source_spec


def archive(name="Dockerfile", kind=tarfile.REGTYPE):
    stream = io.BytesIO()
    with tarfile.open(fileobj=stream, mode="w") as output:
        info = tarfile.TarInfo(name)
        info.type = kind
        data = b"FROM scratch\nCOPY index.html /"
        info.size = len(data)
        output.addfile(info, io.BytesIO(data))
    stream.seek(0)
    return stream


class Policy(unittest.TestCase):
    def test_child_reads_archive_start(self):
        with context_file() as stream:
            stream.write(archive().getvalue())
            stream.seek(0)
            check_archive(stream)
            stream.seek(0)
            self.assertEqual(os.read(stream.fileno(), 10), b"Dockerfile")

    def test_logs(self):
        output = io.StringIO()
        with redirect_stdout(output):
            report_progress(b"#1 DONE 0.1s\n::warning::sensitive\nerror 429 sensitive\n")
        self.assertEqual(output.getvalue(), "#1 DONE 0.1s\nRegistry rate limit reached\n")

    def test_source(self):
        sha = "a" * 40
        self.assertEqual(source_spec("a/b/demo/hello", sha), ("https://github.com/a/b.git", "demo/hello"))
        for bad in ("a", "-a/b", "a/b.git", "https://localhost/x", "a/b/..", "a/b#c", "a/b\n",
                    "a/b//c", "a/b/../docker", "a/b:latest", "a/b;echo", "a/b/" + "x" * 160):
            self.assertRaises(BuildError, source_spec, bad, sha)
        for bad in ("HEAD", sha + "x", sha[:-1], "g" * 40):
            self.assertRaises(BuildError, source_spec, "a/b", bad)

    def test_context(self):
        self.assertEqual(check_archive(archive()), ["FROM", "COPY"])
        for path in ("../Dockerfile", "/Dockerfile", ".git/config", "missing"):
            self.assertRaises(BuildError, check_archive, archive(path))
        for kind in (tarfile.SYMTYPE, tarfile.LNKTYPE, tarfile.CHRTYPE):
            self.assertRaises(BuildError, check_archive, archive(kind=kind))

    def test_recipe(self):
        self.assertEqual(check_recipe(b"FROM alpine:3.21\nRUN true"), ["FROM", "RUN"])
        for instruction in ("ADD file /", "COPY --from=other / /", "RUN --network=host true",
                            "RUN --mount=type=secret echo", "FROM other", "RUN echo \\",
                            "RUN <<EOF", "# syntax=external", "RUN true\x00"):
            self.assertRaises(BuildError, check_recipe, ("FROM scratch\n" + instruction).encode())
        self.assertRaises(BuildError, check_recipe, b"FROM registry.invalid/a\nRUN true")


if __name__ == "__main__":
    unittest.main()
