"""Run the desktop check against a disposable loopback SSH server."""
import asyncio
import base64
import subprocess
import tempfile
from pathlib import Path

import asyncssh

METRICS = (
    "export LC_ALL=C && head -n1 /proc/stat && sleep 1 && head -n1 /proc/stat && "
    "grep -E '^(MemTotal|MemAvailable):' /proc/meminfo && df -k --output=size,used /"
)
SAMPLE = (
    "cpu  10 0 10 100 0 0 0 0 0 0\ncpu  30 0 15 170 5 0 0 0 20 0\n"
    "MemTotal: 8000 kB\nMemAvailable: 2000 kB\n 1K-blocks Used\n10000 4000\n"
)


async def exercise(folder):
    encoded = base64.b64encode((Path(__file__).parents[1] / "tools/deploy.py").read_bytes()).decode()
    deploy = f"""/usr/bin/python3 -I -B -c 'import base64;exec(base64.b64decode("{encoded}"))'"""
    target = "example/repo " + "a" * 40 + " 42"
    payload = "\0" * 8000 + "\n" + "\0" * 8383
    packets = iter([f"DEPLOY1 {target} 1 16384 " + "c" * 64 +
                    " 1\nAPP_TEST=synthetic-marker $x ; & =\n" + payload, f"CHECK1 {target}\n"])
    host = asyncssh.generate_private_key("ssh-ed25519")
    other = asyncssh.generate_private_key("ssh-ed25519")
    client = asyncssh.generate_private_key("ssh-ed25519")
    # Restrict only this disposable file before writing the temporary identity.
    identity = folder / "client"
    identity.touch(exist_ok=False)
    subprocess.run(["powershell.exe", "-NoProfile", "-Command", """
        $ErrorActionPreference = 'Stop'
        $acl = [Security.AccessControl.FileSecurity]::new()
        $acl.SetAccessRuleProtection($true, $false)
        $owner = [Security.Principal.WindowsIdentity]::GetCurrent().User
        $acl.AddAccessRule([Security.AccessControl.FileSystemAccessRule]::new($owner,'FullControl','Allow'))
        Set-Acl -LiteralPath client -AclObject $acl
    """], cwd=folder, check=True)
    identity.write_bytes(client.export_private_key("openssh"))
    hosts = folder / "known_hosts"
    events = []

    class Server(asyncssh.SSHServer):
        def connection_made(self, conn):
            events.append("connected")

        def begin_auth(self, username):
            events.append("auth")
            return True

        def public_key_auth_supported(self):
            return True

        def validate_public_key(self, username, key):
            if username != "tester" or key != client.convert_to_public():
                return False
            events.append("key")
            return allowed

    async def handle(process):
        events.append("deployment" if process.command == deploy else
                      process.command if process.command in ("true", METRICS) else "unexpected")
        if process.command == deploy:
            packet = await process.stdin.read()
            if packet != next(packets):
                events.append("incorrect packet")
                process.exit(1)
                return
            await asyncio.sleep(0.5)
            process.stdout.write("LIVE 172.18.0.2\n")
            process.exit(0)
        elif process.command == METRICS:
            if events.count(METRICS) == 1:
                await asyncio.sleep(1)
            process.stdout.write(next(replies))
            process.exit(0)
        else:
            process.exit(0 if process.command == "true" else 1)

    async with await asyncssh.create_server(
        Server, "127.0.0.1", 0, server_host_keys=[host], process_factory=handle
    ) as listener:
        port = listener.get_port()
        for case, trusted, allowed in [
            ("unknown host", None, True),
            ("changed host key", other, True),
            ("access denied", host, False),
            ("access verified", host, True),
        ]:
            events.clear()
            record = b""
            if trusted:
                record = f"[127.0.0.1]:{port} ".encode() + trusted.export_public_key()
            hosts.write_bytes(record)
            expected = ["connected"]
            if trusted is host:
                expected += ["auth", "key"]
            success = trusted is host and allowed
            if success:
                app = await asyncio.create_subprocess_exec(
                    "powershell.exe", "-NoProfile", "-File", str(Path(__file__).with_name("desktop.ps1")),
                    "-Fixture", str(folder), "-Port", str(port), "-ExpectAccess", "-DeploymentFixture",
                    "-Screenshot")
                result = await app.wait()
                stages = [e for i, e in enumerate(events) if e != "key" or events[i-1] != "key"]
                if result or stages != (expected + ["deployment"]) * 2:
                    raise RuntimeError(f"Deployment fixture failed, desktop exit {result}, stages {stages}")
                print("Passed: SSH delivery, close during transfer, reopen and explicit status", flush=True)
                events.clear()
            replies = iter([SAMPLE, SAMPLE, "cpu 0\n", SAMPLE + " " * 513,
                            SAMPLE.replace("4000", "6000"), SAMPLE])
            if success:
                expected = expected + ["true"] + (expected + [METRICS]) * 6
            else:
                expected *= 2
            app = await asyncio.create_subprocess_exec(
                "powershell.exe", "-NoProfile", "-File", str(Path(__file__).with_name("desktop.ps1")),
                "-Fixture", str(folder), "-Port", str(port), *(["-ExpectAccess", "-Screenshot"] if success else [])
            )
            result = await app.wait()
            # OpenSSH can offer a key before sending a signed request.
            stages = [e for i, e in enumerate(events) if e != "key" or events[i-1] != "key"]
            if result or stages != expected or hosts.read_bytes() != record:
                summary = ["metrics" if event == METRICS else event for event in stages]
                raise RuntimeError(f"{case} failed, desktop exit {result}, stages {summary}")
            print(f"Passed: {case}", flush=True)
            if success:
                print("Passed: manual metrics, stale readings, invalid replies, recovery and switching", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="nexdock-ssh-") as directory:
        asyncio.run(exercise(Path(directory)))
