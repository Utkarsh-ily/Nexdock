"""Trusted coordinator for a single disposable Linux runner. Never run source on the client."""
import os
import re
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

MIB = 1024 * 1024
MAX_CONTEXT = 64 * MIB
MAX_IMAGE = 512 * MIB


class BuildError(ValueError):
    pass


def source_spec(source, revision):
    parts = source.split("/")
    if not (2 <= len(parts) <= 8 and len(source) <= 160 and
            re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9-]{0,38}", parts[0]) and
            all(re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_.-]{0,99}", p) for p in parts[1:]) and
            not parts[1].lower().endswith(".git") and re.fullmatch(r"[0-9a-f]{40}", revision)):
        raise BuildError("SOURCE_INVALID: use owner/repo[/folder] and a full lowercase commit SHA")
    return f"https://github.com/{parts[0]}/{parts[1]}.git", "/".join(parts[2:])


def check_recipe(data):
    # One stage, no external frontends, remote ADD, mount flags, or syntax overrides.
    if not data.isascii() or re.search(rb"[^\t\n\r -~]|\r(?!\n)", data):
        raise BuildError("RECIPE_ENCODING: use an ASCII Dockerfile")
    commands = []
    for i, raw in enumerate(data.decode("ascii").splitlines(), 1):
        line = raw.strip()
        if not line or (line.startswith("#") and "=" not in line):
            continue
        fields = line.split(None, 1)
        op = fields[0].upper()
        if not commands:
            valid = re.fullmatch(r"FROM\s+(scratch|(?:alpine|busybox):[0-9]+(?:\.[0-9]+){1,2})", line)
        else:
            valid = op in {"COPY", "WORKDIR", "RUN", "CMD", "ENTRYPOINT", "EXPOSE", "USER", "ENV", "LABEL"}
        if (not valid or len(fields) != 2 or fields[1].startswith("--") or
                line.endswith("\\") or "<<" in line or len(commands) >= 64):
            raise BuildError(f"RECIPE_UNSUPPORTED: check instruction on line {i}")
        commands.append(op)
    if len(commands) < 2:
        raise BuildError("RECIPE_EMPTY: provide a base and at least one instruction")
    return commands


def check_archive(stream):
    recipe = None
    total = 0
    with tarfile.open(fileobj=stream, mode="r:") as archive:
        for index, member in enumerate(archive):
            parts = member.name.split("/")
            if (index >= 4096 or not (member.isfile() or member.isdir()) or
                    any(p in ("", ".", "..", ".git") for p in parts) or "\\" in member.name):
                raise BuildError("CONTEXT_INVALID: use regular files and directories only (up to 4096)")
            total += member.size
            if member.size < 0 or total > MAX_CONTEXT:
                raise BuildError("CONTEXT_LARGE: reduce context below 64 MiB")
            if member.name == "Dockerfile":
                if recipe is not None or not member.isfile() or member.size > 32768:
                    raise BuildError("RECIPE_INVALID: use one regular Dockerfile up to 32 KiB")
                recipe = archive.extractfile(member).read()
    if recipe is None:
        raise BuildError("RECIPE_MISSING: check the selected folder for a Dockerfile")
    return check_recipe(recipe)


def context_file():
    # The Docker child reads the OS handle. A buffered seek can leave its offset inside the tar.
    return tempfile.TemporaryFile(buffering=0)


def report_progress(log):
    # Renderer receives fixed records only, never Dockerfile text or command output.
    for line in log.splitlines()[:512]:
        if re.fullmatch(rb"#[0-9]{1,4} (DONE [0-9.]{1,12}s|CACHED)", line):
            print(line.decode("ascii"))
        elif b"load metadata for" in line:
            print("Resolving base image")
        elif b"load build context" in line:
            print("Transferring build context")
        elif b"exporting to image" in line:
            print("Exporting image")
    for pattern, message in (
        (b"429|toomanyrequests|rate limit", "Registry rate limit reached"),
        (b"failed to resolve source metadata|failed to fetch anonymous token", "Base image lookup failed"),
        (b"failed to compute cache key", "Check COPY paths and .dockerignore"),
        (b"failed to read dockerfile", "Dockerfile unavailable to BuildKit"),
        (b"did not complete successfully", "An offline build command failed"),
        (b"permission denied", "Operation denied by runner"),
        (b"no space left", "Runner storage exhausted"),
    ):
        if re.search(pattern, log, re.I):
            print(message)


def build():
    import resource  # Linux only.
    source, revision = os.environ["SOURCE"], os.environ["REVISION"]
    url, folder = source_spec(source, revision)
    run, attempt = os.environ["GITHUB_RUN_ID"], os.environ["GITHUB_RUN_ATTEMPT"]
    if not run.isdecimal() or not attempt.isdecimal():
        raise BuildError("REQUEST_INVALID: missing Actions run identifier")
    tag = f"nexdock/build:{revision}-{run}-{attempt}"
    output = Path("image.tar").resolve()
    with tempfile.TemporaryDirectory() as work:
        # No inherited tokens, credential helpers, SSH agent, Docker config or source checkout.
        env = {"PATH": "/usr/bin:/bin:/usr/local/bin", "HOME": work, "GIT_CONFIG_NOSYSTEM": "1",
               "GIT_TERMINAL_PROMPT": "0", "BUILDX_GIT_INFO": "false"}
        resource.setrlimit(resource.RLIMIT_FSIZE, (MAX_IMAGE, MAX_IMAGE))

        def run_tool(args, *, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, timeout=60):
            return subprocess.run(args, cwd=work, env=env, stdin=stdin, stdout=stdout,
                                  stderr=subprocess.DEVNULL, timeout=timeout, check=True).stdout

        print(f"Fetching public revision {revision} for run {run}, attempt {attempt}", flush=True)
        run_tool(["git", "init", "--bare", "."])
        run_tool(["git", "-c", "http.followRedirects=false", "fetch", "--no-tags", "--depth=1",
                  url, revision])
        head = run_tool(["git", "rev-parse", "--verify", "FETCH_HEAD^{commit}"], stdout=subprocess.PIPE)
        if head.strip() != revision.encode():
            raise BuildError("REVISION_MISMATCH: fetched commit did not match")
        with context_file() as context:
            tree = f"{revision}:{folder}" if folder else revision
            run_tool(["git", "archive", "--format=tar", tree], stdout=context)
            size = context.tell()
            if size > MAX_CONTEXT:
                raise BuildError("CONTEXT_LARGE: reduce the context below 64 MiB")
            context.seek(0)
            steps = check_archive(context)
            print(f"Validated {size} context bytes", flush=True)
            for i, op in enumerate(steps, 1):
                print(f"Plan {i}/{len(steps)}  {op}")
            context.seek(0)
            print("Building with the runner's default BuildKit builder. RUN networking disabled.", flush=True)
            with tempfile.TemporaryFile() as log:
                try:
                    subprocess.run(["docker", "buildx", "build", "--builder", "default", "--network=none",
                                    "--progress=plain", "--load", "--tag", tag, "-"],
                                   cwd=work, env=env, stdin=context, stdout=log, stderr=log,
                                   check=True, timeout=300)
                finally:
                    log.seek(0)
                    report_progress(log.read(256 * 1024))
        result = run_tool(["docker", "image", "inspect", "--format", "{{.Id}} {{.Size}}", tag],
                          stdout=subprocess.PIPE)
        match = re.fullmatch(rb"(sha256:[0-9a-f]{64}) ([0-9]+)\s*", result)
        if not match or not 0 < int(match[2]) <= MAX_IMAGE:
            raise BuildError("IMAGE_INVALID: expected a nonempty image under 512 MiB")
        run_tool(["docker", "image", "save", "--output", str(output), tag])
        if not 0 < output.stat().st_size <= MAX_IMAGE:
            raise BuildError("EXPORT_INVALID: check archive size")
        print(f"Saved {tag}  {match[1].decode()}  {output.stat().st_size} bytes")


if __name__ == "__main__":
    try:
        build()
    except BuildError as error:
        print(str(error), file=sys.stderr)
        sys.exit(1)
    except subprocess.TimeoutExpired:
        sys.exit("BUILD_TIMEOUT: reduce source size or build duration")
    except subprocess.CalledProcessError as error:
        stage = error.cmd[0]
        sys.exit("GIT_FAILED: check public access, commit and folder" if stage == "git" else
                 "DOCKER_FAILED: check base image, offline build commands and export limits")
    except (ValueError, OSError, tarfile.TarError):
        sys.exit("BUILD_IO: check source format, runner tools and size limits")
