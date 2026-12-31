"""Offline tests for the fixed Ubuntu operation. No Docker or SSH access."""
import hashlib
import io
import json
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import deploy

SHA = "a" * 40
TAG = f"nexdock/build:{SHA}-42-1"


def sample(tag=TAG, *, volumes=None):
    config = json.dumps({"architecture": "amd64", "os": "linux",
                         "config": {"Cmd": ["example"], "Volumes": volumes}}).encode()
    manifest = json.dumps([{"Config": "config", "RepoTags": [tag]}]).encode()
    data = io.BytesIO()
    with tarfile.open(mode="w", fileobj=data) as tar:
        for name, content in (("config", config), ("manifest.json", manifest)):
            member = tarfile.TarInfo(name)
            member.size = len(content)
            tar.addfile(member, io.BytesIO(content))
    return data.getvalue(), "sha256:" + hashlib.sha256(config).hexdigest()


class Deployment(unittest.TestCase):
    def test_reject_before_docker(self):
        with patch.object(deploy, "docker") as docker:
            for line in ["CHECK1 ../foo", "RUN1 owner/app", "DEPLOY1 owner/app",
                         "CHECK1 user/app.git", "CHECK1 user/app;id"]:
                packet = f"{line} {SHA} 42\n".encode()
                with self.assertRaises(deploy.Failure):
                    deploy.request(io.BytesIO(packet))
            docker.assert_not_called()

    def test_variables(self):
        literal = b"APP_A=a ; b = $HOME 'c' & *  \nAPP_B=2\n"
        self.assertEqual(deploy.variables(io.BytesIO(literal), 2), literal + b"END\n")
        for data in (b"APP_A=x\nAPP_A=y\n", b"PATH=x\n", b"APP_A=\n", b"APP_A=x\r\n",
                     b"APP_A=x", b"APP_a=x\n", b"APP_A=" + b"x" * 257 + b"\n"):
            with self.assertRaises(deploy.Failure):
                deploy.variables(io.BytesIO(data), max(1, data.count(b"\n")))

    def test_archive(self):
        def receive(content, *, extra=b"", name="image.tar", algorithm=zipfile.ZIP_STORED):
            data = io.BytesIO()
            with zipfile.ZipFile(data, "w", algorithm) as archive:
                archive.writestr(name, content)
            digest = hashlib.sha256(data.getvalue()).hexdigest()
            # Reopen the archive like Docker on Linux. Windows otherwise locks
            # a NamedTemporaryFile for deletion until its original handle closes.
            with tempfile.TemporaryDirectory() as directory:
                def temporary_image():
                    return (Path(directory) / "image.tar").open("w+b")
                with patch.object(deploy.tempfile, "NamedTemporaryFile", temporary_image):
                    with deploy.receive(io.BytesIO(data.getvalue() + extra), data.tell(), digest) as path:
                        return deploy.image_id(path, TAG)

        content, identity = sample()
        self.assertEqual(receive(content), (identity, ["example"]))
        for bad in (sample("other:latest")[0], sample(volumes={"/data": {}})[0]):
            with self.assertRaises(deploy.Failure):
                receive(bad)
        for options in (dict(name="../image.tar"), dict(extra=b"!"), dict(algorithm=zipfile.ZIP_DEFLATED)):
            with self.assertRaises(deploy.Failure):
                receive(content, **options)

    def test_cleanup_only_new_candidate(self):
        cid, network = "c" * 64, "d" * 64
        values = b"APP_TEST=synthetic-marker\nEND\n"
        with patch.object(deploy, "docker", side_effect=["", network, cid, "", cid, "", ""]) as docker, \
                patch.object(deploy, "probe", side_effect=deploy.Failure("HTTP")):
            with self.assertRaisesRegex(deploy.Failure, "HTTP"):
                deploy.start("app", "release", "sha256:" + "e" * 64, ["example"], values)
            calls = docker.call_args_list
            self.assertEqual(calls[-2].args, ("rm", "-f", cid))
            self.assertEqual(calls[-1].args, ("network", "rm", network))
            self.assertEqual(calls[3].kwargs["data"], values)
            self.assertTrue(all("synthetic-marker" not in repr(c.args) for c in calls))
            self.assertIn("--log-driver=none", calls[2].args)

    def test_foreign_network(self):
        with patch.object(deploy, "docker", side_effect=["a" * 64, '[{"Internal":false}]']) as docker:
            with self.assertRaisesRegex(deploy.Failure, "NETWORK"):
                deploy.start("app", "release", "image", ["example"], b"END\n")
            self.assertEqual(docker.call_count, 2)


if __name__ == "__main__":
    unittest.main()
