"""Run the desktop check against a disposable loopback SSH server."""
import asyncio
import subprocess
import tempfile
from pathlib import Path

import asyncssh


async def exercise(folder):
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

    def handle(process):
        events.append(process.command)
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
                expected.append("true")
            app = await asyncio.create_subprocess_exec(
                "powershell.exe", "-NoProfile", "-File", str(Path(__file__).with_name("desktop.ps1")),
                "-Fixture", str(folder), "-Port", str(port), *(["-ExpectAccess"] if success else [])
            )
            result = await app.wait()
            # OpenSSH can offer a key before sending a signed request.
            stages = [e for i, e in enumerate(events) if e != "key" or events[i-1] != "key"]
            if result or stages != expected or hosts.read_bytes() != record:
                raise RuntimeError(f"{case} failed, desktop exit {result}, stages {stages}")
            print(f"Passed: {case}", flush=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="nexdock-ssh-") as directory:
        asyncio.run(exercise(Path(directory)))
