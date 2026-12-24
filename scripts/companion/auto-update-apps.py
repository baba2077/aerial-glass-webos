#!/usr/bin/python3
"""
Hands-free auto-updater for sideloaded webOS apps (currently Stremio Origin).
Uses only Apple-signed /usr/bin tools (curl, nc, ssh) so it runs reliably
under macOS launchd without Local Network privacy blocks.
"""
import argparse
import fcntl
import hashlib
import json
import os
import re
import subprocess
import sys
import time

TV_IP = os.environ.get("TV_IP", "").strip()
TV_PORT = int(os.environ.get("TV_PORT", "9922"))

CONF_DIR = os.path.expanduser("~/.config/lg-aerial-glass")
AUTO_KEY = os.path.join(CONF_DIR, "lgtv_auto_key")
LOG_FILE = os.path.join(CONF_DIR, "autoupdate.log")
STATE_FILE = os.path.join(CONF_DIR, "autoupdate_state.json")
LOCK_FILE = os.path.join(CONF_DIR, "autoupdate.lock")
TMP_DIR = os.path.join(CONF_DIR, "tmp")
PENDING_DIR = os.path.join(CONF_DIR, "pending_ipks")

CHECK_COOLDOWN_SEC = 6 * 3600

APPS = [
    {
        "id": "tv.stremioorigin.app",
        "name": "Stremio Origin",
        "manifest_url": os.environ.get("STREMIO_MANIFEST_URL") or None,
        "github_latest_url": os.environ.get("STREMIO_GITHUB_LATEST_URL", "https://api.github.com/repos/stremio-origin/webos/releases/latest"),
    },
    {
        "id": "youtube.leanback.v4",
        "name": "YouTube AdFree",
        "manifest_url": None,
        "github_latest_url": "https://api.github.com/repos/webosbrew/youtube-webos/releases/latest",
    },
]


def log_msg(msg):
    """Append timestamped entry to autoupdate.log, keeping file bounded."""
    os.makedirs(CONF_DIR, mode=0o700, exist_ok=True)
    ts = time.strftime("%Y-%m-%d %H:%M:%S")
    line = f"[{ts}] {msg}\n"
    try:
        with open(LOG_FILE, "a", encoding="utf-8") as f:
            f.write(line)
        with open(LOG_FILE, "r", encoding="utf-8") as f:
            lines = f.readlines()
        if len(lines) > 400:
            with open(LOG_FILE, "w", encoding="utf-8") as f:
                f.writelines(lines[-200:])
    except Exception:
        pass


def parse_ver(v):
    """Parse version string like 'v1.2.1' into a comparable integer tuple."""
    if not v:
        return (0,)
    nums = re.findall(r"\d+", str(v))
    return tuple(int(n) for n in nums) if nums else (0,)


def sha256_file(path):
    """Compute lowercase hex SHA-256 digest of a file."""
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest().lower()


def load_state():
    try:
        with open(STATE_FILE, "r", encoding="utf-8") as f:
            return json.load(f)
    except Exception:
        return {}


def save_state(state):
    os.makedirs(CONF_DIR, mode=0o700, exist_ok=True)
    tmp_path = STATE_FILE + ".tmp"
    with open(tmp_path, "w", encoding="utf-8") as f:
        json.dump(state, f, indent=2)
        f.write("\n")
    os.replace(tmp_path, STATE_FILE)


def mac_wifi_ready():
    try:
        out = subprocess.check_output(
            ["/sbin/ifconfig", "en0"], stderr=subprocess.DEVNULL
        ).decode("utf-8", "ignore")
        return "inet " in out
    except Exception:
        return False


def tv_reachable(timeout=2):
    res = subprocess.run(
        ["/usr/bin/nc", "-z", "-G", str(timeout), TV_IP, str(TV_PORT)],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    return res.returncode == 0


def base_ssh_cmd():
    return [
        "/usr/bin/ssh",
        "-i", AUTO_KEY,
        "-p", str(TV_PORT),
        "-o", "BatchMode=yes",
        "-o", "StrictHostKeyChecking=no",
        "-o", "UserKnownHostsFile=/dev/null",
        "-o", "LogLevel=ERROR",
        "-o", "ConnectTimeout=5",
        "-o", "PubkeyAcceptedAlgorithms=+ssh-rsa",
        "-o", "HostKeyAlgorithms=+ssh-rsa",
        f"prisoner@{TV_IP}",
    ]


def ssh_run(remote_cmd, timeout=15):
    cmd = [base_ssh_cmd()[0], "-n"] + base_ssh_cmd()[1:] + [remote_cmd]
    res = subprocess.run(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=timeout,
    )
    out = res.stdout.decode("utf-8", "replace")
    err = res.stderr.decode("utf-8", "replace")
    if res.returncode != 0:
        raise RuntimeError(f"ssh exit {res.returncode}: {(err or out).strip()[:200]}")
    return out


def extract_json_objects(text):
    """Extract JSON objects printed line-by-line or back-to-back by luna-send-pub."""
    objs = []
    for line in text.splitlines():
        s = line.strip()
        if not s.startswith("{"):
            continue
        try:
            objs.append(json.loads(s))
        except Exception:
            pass
    return objs


def get_installed_apps():
    out = ssh_run(
        "sleep 1 | /usr/bin/luna-send-pub -n 1 luna://com.webos.applicationManager/dev/listApps '{}'"
    )
    apps = {}
    for obj in extract_json_objects(out):
        for app in obj.get("apps", []):
            aid = app.get("id")
            if aid:
                apps[aid] = app
    return apps


def get_running_app_ids():
    out = ssh_run(
        "sleep 1 | /usr/bin/luna-send-pub -n 1 luna://com.webos.applicationManager/dev/running '{}'"
    )
    running = set()
    for obj in extract_json_objects(out):
        for app in obj.get("running", []):
            aid = app.get("id")
            if aid:
                running.add(aid)
    return running


def curl_json(url, timeout=15):
    res = subprocess.run(
        ["/usr/bin/curl", "-fsSL", "--max-time", str(timeout), url],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=timeout + 5,
    )
    if res.returncode != 0:
        raise RuntimeError(res.stderr.decode("utf-8", "replace").strip()[:200])
    return json.loads(res.stdout.decode("utf-8", "replace"))


def curl_text(url, timeout=15):
    res = subprocess.run(
        ["/usr/bin/curl", "-fsSL", "--max-time", str(timeout), url],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=timeout + 5,
    )
    if res.returncode != 0:
        raise RuntimeError(res.stderr.decode("utf-8", "replace").strip()[:200])
    return res.stdout.decode("utf-8", "replace")


def fetch_latest_release(app_cfg):
    """Fetch (version, ipk_url, expected_sha256) from manifest with GitHub fallback."""
    if app_cfg.get("manifest_url"):
        try:
            manifest = curl_json(app_cfg["manifest_url"])
            version = str(manifest.get("version", "")).lstrip("v")
            ipk_url = manifest.get("ipkUrl")
            sha256 = (manifest.get("ipkHash") or {}).get("sha256")
            if sha256:
                sha256 = str(sha256).strip().lower()
            if version and ipk_url:
                return version, ipk_url, sha256
        except Exception as manifest_err:
            log_msg(f"Manifest fetch failed for {app_cfg['name']} ({manifest_err}); trying GitHub API")

    try:
        rel = curl_json(app_cfg["github_latest_url"])
    except Exception as latest_err:
        if app_cfg["github_latest_url"].endswith("/releases/latest"):
            fallback_url = app_cfg["github_latest_url"].replace("/releases/latest", "/releases?per_page=1")
            rels = curl_json(fallback_url)
            if not rels:
                return None, None, None
            rel = rels[0]
        else:
            raise latest_err
    version = str(rel.get("tag_name", "")).lstrip("v")
    ipk_url = None
    sha_url = None
    for asset in rel.get("assets", []):
        name = asset.get("name", "")
        if name.endswith(".ipk") and ("_arm.ipk" in name or "_all.ipk" in name):
            ipk_url = asset.get("browser_download_url")
        elif name.endswith(".ipk") and not ipk_url:
            ipk_url = asset.get("browser_download_url")
        elif name.endswith(".sha256"):
            sha_url = asset.get("browser_download_url")
    sha256 = None
    if sha_url:
        try:
            txt = curl_text(sha_url)
            m = re.search(r"\b([a-fA-F0-9]{64})\b", txt)
            if m:
                sha256 = m.group(1).lower()
        except Exception:
            pass
    if not version or not ipk_url:
        raise RuntimeError("Could not determine latest version or .ipk URL")
    return version, ipk_url, sha256


def install_ipk_on_tv(local_ipk_path, remote_name="stremioorigin_update.ipk"):
    """Stream .ipk to TV over SSH stdin and trigger dev/install via luna-send-pub."""
    remote_path = f"/media/developer/temp/{remote_name}"
    try:
        with open(local_ipk_path, "rb") as f:
            upload_cmd = base_ssh_cmd() + [f"mkdir -p /media/developer/temp && cat > {remote_path}"]
            up = subprocess.run(
                upload_cmd,
                stdin=f,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                timeout=120,
            )
        if up.returncode != 0:
            raise RuntimeError(f"Upload failed: {up.stderr.decode('utf-8', 'replace').strip()[:200]}")

        payload = json.dumps(
            {
                "id": "com.ares.defaultName",
                "ipkUrl": remote_path,
                "subscribe": True,
            },
            separators=(",", ":"),
        )
        remote_install = (
            f"sleep 45 | /usr/bin/luna-send-pub -i luna://com.webos.appInstallService/dev/install '{payload}'"
        )
        install_cmd = [base_ssh_cmd()[0], "-n"] + base_ssh_cmd()[1:] + [remote_install]
        proc = subprocess.Popen(
            install_cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        deadline = time.monotonic() + 50.0
        installed_ok = False
        failure_reason = None
        try:
            while time.monotonic() < deadline:
                if proc.poll() is not None:
                    break
                line = proc.stdout.readline()
                if not line:
                    time.sleep(0.1)
                    continue
                state_val = ""
                try:
                    obj = json.loads(line)
                    state_val = str((obj.get("details") or {}).get("state") or obj.get("state") or "")
                except Exception:
                    state_val = line
                if re.search(r"FAILED", state_val, re.I):
                    failure_reason = line.strip()[:250]
                    break
                if re.search(r"installed|^SUCCESS", state_val, re.I):
                    installed_ok = True
                    break
        finally:
            try:
                proc.terminate()
                proc.wait(timeout=2)
            except Exception:
                try:
                    proc.kill()
                except Exception:
                    pass

        if failure_reason:
            raise RuntimeError(f"TV install failed: {failure_reason}")
        if not installed_ok:
            # Caller will also verify via dev/listApps
            log_msg("Install stream ended before explicit 'installed' status; verifying via listApps")
    finally:
        try:
            ssh_run(f"rm -f {remote_path}", timeout=10)
        except Exception:
            pass


def check_and_update_app(app_cfg, dry_run=False):
    app_id = app_cfg["id"]
    name = app_cfg["name"]

    installed_apps = get_installed_apps()
    if app_id not in installed_apps:
        log_msg(f"{name} ({app_id}) is not installed on TV; skipping")
        return {"pending_update": False, "installed_version": None, "latest_version": None}

    installed_ver = str(installed_apps[app_id].get("version", "0.0.0")).lstrip("v")
    latest_ver, ipk_url, expected_sha = fetch_latest_release(app_cfg)

    if latest_ver is None:
        log_msg(f"No releases published yet for {name} (installed v{installed_ver})")
        return {
            "pending_update": False,
            "installed_version": installed_ver,
            "latest_version": None,
        }

    if parse_ver(latest_ver) <= parse_ver(installed_ver):
        log_msg(f"{name} is up to date (v{installed_ver})")
        return {
            "pending_update": False,
            "installed_version": installed_ver,
            "latest_version": latest_ver,
        }

    running_ids = get_running_app_ids()
    if app_id in running_ids:
        log_msg(
            f"Update v{latest_ver} available for {name} (current v{installed_ver}); "
            "deferred because app is currently running"
        )
        return {
            "pending_update": True,
            "installed_version": installed_ver,
            "latest_version": latest_ver,
        }

    if dry_run:
        log_msg(f"[dry-run] Would update {name}: v{installed_ver} -> v{latest_ver} ({ipk_url})")
        return {
            "pending_update": True,
            "installed_version": installed_ver,
            "latest_version": latest_ver,
        }

    os.makedirs(TMP_DIR, mode=0o700, exist_ok=True)
    tmp_ipk = os.path.join(TMP_DIR, f"{app_id}_{latest_ver}.ipk")
    try:
        log_msg(f"Downloading {name} v{latest_ver} (installed v{installed_ver})...")
        dl = subprocess.run(
            ["/usr/bin/curl", "-fsSL", "--max-time", "120", "-o", tmp_ipk, ipk_url],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=130,
        )
        if dl.returncode != 0:
            raise RuntimeError(f"Download failed: {dl.stderr.decode('utf-8', 'replace').strip()[:200]}")

        if expected_sha:
            actual_sha = sha256_file(tmp_ipk)
            if actual_sha != expected_sha:
                raise RuntimeError(
                    f"SHA-256 mismatch for {name} v{latest_ver}: expected {expected_sha}, got {actual_sha}"
                )

        install_ipk_on_tv(tmp_ipk)
        refreshed = get_installed_apps()
        new_ver = str((refreshed.get(app_id) or {}).get("version", "")).lstrip("v")
        if parse_ver(new_ver) >= parse_ver(latest_ver):
            log_msg(f"Updated {name}: v{installed_ver} -> v{new_ver}")
            return {
                "pending_update": False,
                "installed_version": new_ver,
                "latest_version": latest_ver,
            }
        raise RuntimeError(f"Post-install version check mismatch: expected v{latest_ver}, found v{new_ver}")
    finally:
        try:
            if os.path.exists(tmp_ipk):
                os.remove(tmp_ipk)
        except Exception:
            pass


def list_pending_ipk_files():
    if not os.path.isdir(PENDING_DIR):
        return []
    return sorted(
        os.path.join(PENDING_DIR, fn)
        for fn in os.listdir(PENDING_DIR)
        if fn.endswith(".ipk") and os.path.isfile(os.path.join(PENDING_DIR, fn))
    )


def process_pending_ipks(dry_run=False):
    """Install any staged local .ipk updates (filename stem = app_id)."""
    pending_files = list_pending_ipk_files()
    if not pending_files:
        return False

    any_left = False
    running_ids = get_running_app_ids()
    for ipk_path in pending_files:
        app_id = os.path.splitext(os.path.basename(ipk_path))[0]
        if app_id in running_ids:
            log_msg(f"Pending update for {app_id} deferred because app is currently running")
            any_left = True
            continue
        if dry_run:
            log_msg(f"[dry-run] Would install pending IPK for {app_id}: {ipk_path}")
            any_left = True
            continue
        try:
            install_ipk_on_tv(ipk_path, remote_name=f"{app_id}_pending.ipk")
            installed = get_installed_apps()
            if app_id in installed:
                ver = str(installed[app_id].get("version", "")).lstrip("v")
                log_msg(f"Installed pending update for {app_id} (v{ver})")
                os.remove(ipk_path)
            else:
                log_msg(f"ERROR: Pending IPK install finished but {app_id} not found in listApps")
                any_left = True
        except Exception as e:
            log_msg(f"ERROR installing pending IPK for {app_id}: {e}")
            any_left = True
    return any_left


def main():
    parser = argparse.ArgumentParser(description="Auto-update sideloaded webOS TV apps.")
    parser.add_argument("--force", action="store_true", help="Ignore cooldown timer")
    parser.add_argument("--dry-run", action="store_true", help="Check only; do not install")
    args = parser.parse_args()

    os.makedirs(CONF_DIR, mode=0o700, exist_ok=True)
    lock_fd = open(LOCK_FILE, "w", encoding="utf-8")
    try:
        fcntl.flock(lock_fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        return 0

    if not TV_IP:
        sys.stderr.write("ERROR: TV_IP environment variable is required (e.g. TV_IP=192.168.1.50)\n")
        return 1

    try:
        if not mac_wifi_ready() or not tv_reachable(2):
            return 0
        if not os.access(AUTO_KEY, os.R_OK):
            log_msg(f"ERROR: Missing readable SSH key at {AUTO_KEY}")
            return 1

        state = load_state()
        last_checked = float(state.get("last_checked_at") or 0)
        pending = bool(state.get("pending_update"))
        has_pending_ipks = bool(list_pending_ipk_files())
        now = time.time()

        if not args.force and not pending and not has_pending_ipks and (now - last_checked) < CHECK_COOLDOWN_SEC:
            return 0

        pending_ipks_left = False
        if has_pending_ipks:
            pending_ipks_left = process_pending_ipks(dry_run=args.dry_run)

        if not args.force and not pending and (now - last_checked) < CHECK_COOLDOWN_SEC:
            if pending_ipks_left != pending:
                state["pending_update"] = pending_ipks_left
                save_state(state)
            return 0

        any_pending = pending_ipks_left
        app_states = state.get("apps") if isinstance(state.get("apps"), dict) else {}

        for app_cfg in APPS:
            try:
                res = check_and_update_app(app_cfg, dry_run=args.dry_run)
                app_states[app_cfg["id"]] = res
                if res.get("pending_update"):
                    any_pending = True
            except Exception as e:
                any_pending = True
                log_msg(f"ERROR checking/updating {app_cfg['name']}: {e}")

        state["last_checked_at"] = now
        state["pending_update"] = any_pending
        state["apps"] = app_states
        save_state(state)
        return 0
    finally:
        try:
            fcntl.flock(lock_fd, fcntl.LOCK_UN)
        except Exception:
            pass
        lock_fd.close()


if __name__ == "__main__":
    sys.exit(main())
