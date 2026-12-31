"""Fixed SSH operation for Ubuntu. Only machine-readable results cross stdout."""
from contextlib import contextmanager
import hashlib
import http.client
import ipaddress
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tarfile
import tempfile
import time
import zipfile

MIB = 1024 * 1024
MAX_ZIP = 513 * MIB
ID = r"[1-9][0-9]{0,19}"
HEX = r"[0-9a-f]{64}"


class Failure(Exception):
    pass


def require(ok, reason="INVALID"):
    if not ok:
        raise Failure(reason)


def line(stream, limit):
    data = stream.readline(limit + 1)
    require(len(data) <= limit and data.endswith(b"\n"))
    return data[:-1].decode("ascii")


def variables(stream, count):
    seen = set()
    values = bytearray()
    for _ in range(count):
        item = line(stream, 321)
        key = item.partition("=")[0]
        require(re.fullmatch(r"APP_[A-Z0-9_]{1,59}=[ -~]{1,256}", item) and key not in seen)
        seen.add(key)
        values.extend(item.encode() + b"\n")
    return bytes(values) + b"END\n"


def docker(*args, data=None, timeout=8, quiet=False):
    result = subprocess.run(
        ["/usr/bin/docker", "--host=unix:///var/run/docker.sock", *args],
        env={"PATH": "/usr/bin:/bin", "HOME": "/nonexistent"}, cwd="/",
        stdin=subprocess.DEVNULL if data is None else None, input=data,
        stdout=subprocess.DEVNULL if quiet else subprocess.PIPE,
        stderr=subprocess.DEVNULL, timeout=timeout)
    require(not result.returncode, {"run": "START", "image": "LOAD", "network": "NETWORK",
                                    "exec": "INJECT", "inspect": "INSPECT"}.get(args[0], "DOCKER"))
    return "" if quiet else result.stdout.decode("ascii").strip()


def image_id(path, tag):
    with tarfile.open(path, "r:") as archive:
        def read(name):
            member = archive.getmember(name)
            require(member.isfile() and 0 < member.size <= MIB, "IMAGE")
            return archive.extractfile(member).read()

        manifest, = json.loads(read("manifest.json"))
        require(manifest["RepoTags"] in ([tag], ["docker.io/" + tag]), "IMAGE")
        raw = read(manifest["Config"])
        spec = json.loads(raw)
        config = spec["config"]
        require(spec["os"] == "linux" and spec["architecture"] == "amd64" and
                not config.get("Volumes"), "IMAGE")
        command = (config.get("Entrypoint") or []) + (config.get("Cmd") or [])
        require(isinstance(command, list) and command and len(command) <= 128 and
                all(isinstance(x, str) and len(x) <= 4096 and "\0" not in x for x in command), "IMAGE")
        return "sha256:" + hashlib.sha256(raw).hexdigest(), command


@contextmanager
def receive(stream, length, digest):
    result = hashlib.sha256()
    with tempfile.TemporaryFile() as data:
        while length:
            block = stream.read(min(length, MIB))
            require(block, "TRANSFER")
            result.update(block)
            data.write(block)
            length -= len(block)
        require(not stream.read(1) and result.hexdigest() == digest, "TRANSFER")
        data.seek(0)
        with zipfile.ZipFile(data) as bundle, tempfile.NamedTemporaryFile() as image:
            item, = bundle.infolist()
            require(item.filename == "image.tar" and item.compress_type == zipfile.ZIP_STORED
                    and 0 < item.file_size <= 512 * MIB, "IMAGE")
            with bundle.open(item) as src:
                shutil.copyfileobj(src, image, MIB)
            image.flush()
            yield image.name


# No environment values in argv, Docker configuration, files or output. The
# reader cannot start the application on a truncated or disconnected write.
BOOT = """set -eu
umask 077
mkfifo /tmp/nd
exec 3<>/tmp/nd
while IFS= read -r -t 20 pair <&3; do
    if [ "$pair" = END ]; then
        exec 3>&-
        exec "$@"
    fi
    export "$pair"
done
exit 1"""
FEED = 'while [ ! -p /tmp/nd ]; do sleep 0.1; done; cat >/tmp/nd'


def probe(cid, network, tries):
    networks = json.loads(docker("inspect", "--format", "{{json .NetworkSettings.Networks}}", cid))
    require(list(networks) == [network], "NETWORK")
    address = ipaddress.IPv4Address(networks[network]["IPAddress"])
    require(any(address in ipaddress.ip_network(prefix)
                for prefix in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")), "NETWORK")
    for _ in range(tries):
        try:
            client = http.client.HTTPConnection(str(address), 8080, timeout=1)
            try:
                client.request("GET", "/")
                if 200 <= client.getresponse().status < 300:
                    return f"LIVE {address}"
            finally:
                client.close()
        except (OSError, http.client.HTTPException):
            pass
        time.sleep(0.25)
    raise Failure("HTTP")


def start(name, release, image, command, values):
    network = name + "-private"
    # A stopped --rm container leaves its bridge behind. Only reuse an empty,
    # internal bridge created for this exact source. Concurrent starts fail closed.
    net = docker("network", "ls", "-q", "--no-trunc", "--filter", "name=^" + network + "$")
    created_network = not net
    if created_network:
        net = docker("network", "create", "--internal", "--label", "nexdock.app=" + name, network)
    require(re.fullmatch(HEX, net), "NETWORK")
    if not created_network:
        info = json.loads(docker("network", "inspect", net))[0]
        require(info["Internal"] and info["Driver"] == "bridge" and not info["Containers"]
                and (info["Labels"] or {}).get("nexdock.app") == name, "NETWORK")
    cid = None
    try:
        created = docker(
            "run", "--detach", "--rm", "--pull=never", "--name", name,
            "--label", "nexdock.release=" + release, "--network", net,
            "--log-driver=none", "--no-healthcheck", "--read-only", "--cap-drop=ALL",
            "--security-opt=no-new-privileges", "--user=65534:65534", "--ulimit", "core=0",
            "--tmpfs=/tmp:rw,noexec,nosuid,nodev,size=1m,mode=1777", "--pids-limit=64",
            "--memory=128m", "--memory-swap=128m", "--cpus=0.5",
            "--entrypoint", "/bin/sh", image, "-c", BOOT, "nd", *command, timeout=15)
        require(re.fullmatch(HEX, created), "DOCKER")
        cid = created
        docker("exec", "-i", cid, "/bin/sh", "-c", FEED, data=values, quiet=True)
        return probe(cid, network, 16)
    except BaseException:
        if cid and docker("ps", "-aq", "--no-trunc", "--filter", "id=" + cid) == cid:
            docker("rm", "-f", cid, quiet=True)
        if created_network:
            docker("network", "rm", net, quiet=True)
        raise


def request(stream):
    fields = line(stream, 384).split(" ")
    require(len(fields) in (4, 8))
    op, source, revision, run = fields[:4]
    require(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9-]{0,38}(/[A-Za-z0-9_][A-Za-z0-9_.-]{0,99}){1,7}", source)
            and len(source) <= 160 and not source.split("/")[1].lower().endswith(".git")
            and re.fullmatch(r"[0-9a-f]{40}", revision) and re.fullmatch(ID, run))
    check = op == "CHECK1"
    require((check and len(fields) == 4) or (op == "DEPLOY1" and len(fields) == 8))
    name = "nexdock-" + hashlib.sha256(source.encode()).hexdigest()[:24]
    release = revision + "-" + run
    if not check:
        attempt, size, digest, count = fields[4:]
        require(re.fullmatch(ID, attempt) and re.fullmatch(ID, size) and int(size) <= MAX_ZIP and
                re.fullmatch(HEX, digest) and count in ("0", "1", "2"))
        values = variables(stream, int(count))
    version = docker("version", "--format", "{{.Server.Version}}")
    require(int(version.split(".")[0]) >= 28, "DOCKER")
    cid = docker("ps", "-aq", "--no-trunc", "--filter", "name=^/" + name + "$")
    if cid:
        require(re.fullmatch(HEX, cid), "CONFLICT")
        active = docker("inspect", "--format", '{{index .Config.Labels "nexdock.release"}}', cid)
        require(active == release, "CONFLICT")
        require(check, "EXISTS")
        return probe(cid, name + "-private", 2)
    require(not check, "ABSENT")
    tag = f"nexdock/build:{release}-{attempt}"
    with receive(stream, int(size), digest) as path:
        identity, command = image_id(path, tag)
        docker("image", "load", "--input", path, quiet=True, timeout=60)
    return start(name, release, identity, command, values)


def main():
    signal.alarm(210)
    try:
        return request(sys.stdin.buffer)
    except Failure as error:
        return str(error)
    except (OSError, subprocess.SubprocessError):
        return "DOCKER"
    except Exception:
        return "IMAGE"


if __name__ == "__main__":
    print(main())
