"""Local ARM Codex app-server smoke test. Never read the operator's home."""
import json, os, subprocess, sys, tempfile, signal
from pathlib import Path
signal.alarm(100)
with tempfile.TemporaryDirectory() as d:
    exe = Path(sys.argv[1]).resolve()
    home = Path(d)
    (home / ".codex").mkdir()
    (home / "tmp").mkdir()
    env = dict(HOME=d, CODEX_HOME=str(home / ".codex"), TMPDIR=str(home / "tmp"), PATH="/bin:/usr/bin",
               LANG="C.UTF-8", TOKIO_WORKER_THREADS="2")
    skills = Path(__file__).resolve().parents[6] / "skills"
    # Codex walks canonical admin paths. qemu -L only rewrites some syscalls.
    cmd = ["bwrap", "--ro-bind", "/", "/", "--dev", "/dev", "--proc", "/proc",
           "--unshare-net", "--tmpfs", "/etc", "--ro-bind", "/etc/passwd", "/etc/passwd",
           "--ro-bind", "/etc/group", "/etc/group", "--ro-bind", str(skills), "/etc/codex/skills",
           "--bind", d, d, "--", "qemu-arm-static", "-cpu", "cortex-a9", str(exe), "app-server"]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, cwd=d, env=env, text=True)
    def ask(method, params, n=None):
        req = dict(method=method, params=params)
        if n is not None:
            req["id"] = n
        print(json.dumps(req), file=p.stdin, flush=True)
        if n is None:
            return
        for line in p.stdout:
            msg = json.loads(line)
            if msg.get("id") == n:
                assert "error" not in msg, msg.get("error")
                return msg["result"]
        raise RuntimeError("app-server closed early")
    try:
        info = ask("initialize",dict(clientInfo=dict(name="cascadia", title="Cascadia", version="1.0")),1)
        print("Server",info["userAgent"])
        ask("initialized",{})
        account = ask("account/read",dict(refreshToken=False),2)
        assert account["account"] is None
        print("PASS signed-out state")
        threads = ask("thread/list",{"limit":5},3)
        assert threads["data"] == []
        print("PASS empty session list")
        listing = ask("skills/list",dict(forceReload=True),4)
        found = sorted(s["name"] for row in listing["data"] for s in row["skills"]
                       if s["name"].startswith("vela-") and s["enabled"] and s["scope"]=="admin")
        print("Vela skills", found)
        assert found == sorted(p.name for p in skills.glob("vela-*")) and len(found) == 4
    finally:
        p.terminate()
        p.wait(timeout=5)
