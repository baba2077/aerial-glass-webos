#!/usr/bin/python3
"""
Aerial Glass SSAP Watcher for LG webOS TV.
Uses Apple-signed /usr/bin/openssl s_client as TLS transport so it works
reliably under macOS launchd without Local Network privacy blocks.
"""
import base64
import json
import os
import select
import signal
import struct
import subprocess
import sys
import time

TV_IP = os.environ.get("TV_IP", "").strip()
if not TV_IP:
    sys.stderr.write("ERROR: TV_IP environment variable is required (e.g. TV_IP=192.168.1.50)\n")
    sys.exit(1)
TV_SSAP_PORT = 3001
APP_ID = "com.aerialglass.home"
UPDATER_SCRIPT = os.environ.get("UPDATER_SCRIPT", os.path.join(os.path.dirname(os.path.abspath(__file__)), "auto-update-apps.py"))

CONF_DIR = os.path.expanduser("~/.config/lg-aerial-glass")
KEY_FILE = os.path.join(CONF_DIR, "ssap_client_key")
LOG_FILE = os.path.join(CONF_DIR, "autolaunch.log")

# Boot / No-Signal / Home apps that webOS may show during power-on
# (HDMI inputs are intentionally excluded so CEC wakes like PS5 keep focus)
BOOT_SCREENS = {
    "com.webos.app.home",
    "com.webos.app.livetv",
    "com.webos.app.screensaver",
    "",
}

REGISTER_PAYLOAD = {
    "forcePairing": False,
    "pairingType": "PROMPT",
    "manifest": {
        "manifestVersion": 1,
        "appVersion": "1.1",
        "signed": {
            "created": "20140509",
            "appId": "com.lge.test",
            "vendorId": "com.lge",
            "localizedAppNames": {"": "Aerial Glass Watcher"},
            "localizedVendorNames": {"": "Aerial Glass"},
            "permissions": [
                "TEST_SECURE",
                "CONTROL_INPUT_TEXT",
                "CONTROL_MOUSE_AND_KEYBOARD",
                "READ_INSTALLED_APPS",
                "READ_LGE_SDX",
                "READ_NOTIFICATIONS",
                "SEARCH",
                "WRITE_SETTINGS",
                "WRITE_NOTIFICATION_ALERT",
                "CONTROL_POWER",
                "READ_CURRENT_CHANNEL",
                "READ_RUNNING_APPS",
                "READ_UPDATE_INFO",
                "UPDATE_FROM_REMOTE_APP",
                "READ_LGE_TV_INPUT_EVENTS",
                "READ_TV_CURRENT_TIME",
            ],
            "serial": "2f930e2d2cfe083771f68e4fe7bb07",
        },
        "permissions": [
            "LAUNCH",
            "LAUNCH_WEBAPP",
            "APP_TO_APP",
            "CLOSE",
            "TEST_OPEN",
            "TEST_PROTECTED",
            "CONTROL_AUDIO",
            "CONTROL_DISPLAY",
            "CONTROL_INPUT_JOYSTICK",
            "CONTROL_INPUT_MEDIA_RECORDING",
            "CONTROL_INPUT_MEDIA_PLAYBACK",
            "CONTROL_INPUT_TV",
            "CONTROL_POWER",
            "READ_APP_STATUS",
            "READ_CURRENT_CHANNEL",
            "READ_INPUT_DEVICE_LIST",
            "READ_NETWORK_STATE",
            "READ_RUNNING_APPS",
            "READ_TV_CHANNEL_LIST",
            "WRITE_NOTIFICATION_TOAST",
            "READ_POWER_STATE",
            "READ_COUNTRY_INFO",
            "READ_SETTINGS",
        ],
    },
}


def log_msg(msg):
    os.makedirs(CONF_DIR, mode=0o700, exist_ok=True)
    ts = time.strftime("%Y-%m-%d %H:%M:%S")
    line = f"[{ts}] {msg}\n"
    try:
        with open(LOG_FILE, "a", encoding="utf-8") as f:
            f.write(line)
        # Keep log bounded
        with open(LOG_FILE, "r", encoding="utf-8") as f:
            lines = f.readlines()
        if len(lines) > 400:
            with open(LOG_FILE, "w", encoding="utf-8") as f:
                f.writelines(lines[-200:])
    except Exception:
        pass


def load_client_key():
    try:
        with open(KEY_FILE, "r", encoding="utf-8") as f:
            k = f.read().strip()
            return k or None
    except FileNotFoundError:
        return None


def save_client_key(key):
    os.makedirs(CONF_DIR, mode=0o700, exist_ok=True)
    fd = os.open(KEY_FILE, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8") as f:
        f.write(key.strip() + "\n")


def mac_wifi_ready():
    try:
        out = subprocess.check_output(["/sbin/ifconfig", "en0"], stderr=subprocess.DEVNULL).decode("utf-8", "ignore")
        return "inet " in out
    except Exception:
        return False


def tv_port_open(timeout=1):
    res = subprocess.run(
        ["/usr/bin/nc", "-z", "-G", str(timeout), TV_IP, str(TV_SSAP_PORT)],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    return res.returncode == 0


class SSAPClient:
    def __init__(self, host=TV_IP, port=TV_SSAP_PORT):
        self.host = host
        self.port = port
        self.proc = None
        self.buf = bytearray()
        self.msg_id = 0

    def connect(self, timeout=5.0):
        self.close()
        self.buf = bytearray()
        self.proc = subprocess.Popen(
            [
                "/usr/bin/openssl",
                "s_client",
                "-connect",
                f"{self.host}:{self.port}",
                "-quiet",
                "-ign_eof",
            ],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            bufsize=0,
        )
        key = base64.b64encode(os.urandom(16)).decode("ascii")
        req = (
            f"GET / HTTP/1.1\r\n"
            f"Host: {self.host}:{self.port}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n\r\n"
        ).encode("ascii")
        self.proc.stdin.write(req)
        self.proc.stdin.flush()

        deadline = time.monotonic() + timeout
        while b"\r\n\r\n" not in self.buf:
            rem = deadline - time.monotonic()
            if rem <= 0:
                self.close()
                raise TimeoutError("WebSocket handshake timeout")
            got = self._read_more(rem)
            if got is False:
                self.close()
                raise ConnectionError("WebSocket handshake closed")
        hdr_end = self.buf.index(b"\r\n\r\n") + 4
        hdr = bytes(self.buf[:hdr_end]).decode("utf-8", "replace")
        del self.buf[:hdr_end]
        if "101" not in hdr.splitlines()[0]:
            self.close()
            raise ConnectionError(f"Bad WS status: {hdr.splitlines()[0]}")

    def close(self):
        if self.proc is not None:
            try:
                self.proc.stdin.close()
            except Exception:
                pass
            try:
                self.proc.terminate()
                self.proc.wait(timeout=0.15)
            except Exception:
                try:
                    self.proc.kill()
                    self.proc.wait(timeout=0.2)
                except Exception:
                    pass
            self.proc = None

    def _read_more(self, timeout):
        if self.proc is None or self.proc.poll() is not None:
            return False
        fd = self.proc.stdout.fileno()
        r, _, _ = select.select([fd], [], [], max(0.0, timeout))
        if not r:
            return None  # timeout, still alive
        chunk = os.read(fd, 8192)
        if not chunk:
            return False
        self.buf.extend(chunk)
        return True

    def _send_frame(self, opcode, payload_bytes):
        if self.proc is None or self.proc.poll() is not None:
            raise ConnectionError("Not connected")
        mask = os.urandom(4)
        n = len(payload_bytes)
        header = bytearray([0x80 | (opcode & 0x0F)])
        if n < 126:
            header.append(0x80 | n)
        elif n < 65536:
            header.append(0x80 | 126)
            header.extend(struct.pack("!H", n))
        else:
            header.append(0x80 | 127)
            header.extend(struct.pack("!Q", n))
        header.extend(mask)
        masked = bytes(b ^ mask[i & 3] for i, b in enumerate(payload_bytes))
        self.proc.stdin.write(bytes(header) + masked)
        self.proc.stdin.flush()

    def send_json(self, obj):
        self._send_frame(0x1, json.dumps(obj).encode("utf-8"))

    def send_ping(self):
        self._send_frame(0x9, b"ag")

    def next_id(self, prefix="req"):
        self.msg_id += 1
        return f"{prefix}_{self.msg_id}"

    def recv_json(self, timeout=1.0):
        deadline = time.monotonic() + timeout
        while True:
            frame = self._try_pop_frame()
            if frame is not None:
                opcode, payload = frame
                if opcode == 0x8:  # close
                    raise ConnectionError("Peer closed WebSocket")
                if opcode == 0x9:  # ping
                    self._send_frame(0xA, payload)
                    continue
                if opcode == 0xA:  # pong
                    continue
                if opcode in (0x1, 0x2):
                    try:
                        return json.loads(payload.decode("utf-8", "replace"))
                    except Exception:
                        continue
            rem = deadline - time.monotonic()
            if rem <= 0:
                return None
            got = self._read_more(rem)
            if got is False:
                raise ConnectionError("EOF from openssl")
            if got is None:
                return None

    def _try_pop_frame(self):
        if len(self.buf) < 2:
            return None
        b0, b1 = self.buf[0], self.buf[1]
        opcode = b0 & 0x0F
        masked = (b1 & 0x80) != 0
        length = b1 & 0x7F
        pos = 2
        if length == 126:
            if len(self.buf) < 4:
                return None
            length = struct.unpack("!H", self.buf[2:4])[0]
            pos = 4
        elif length == 127:
            if len(self.buf) < 10:
                return None
            length = struct.unpack("!Q", self.buf[2:10])[0]
            pos = 10
        if masked:
            if len(self.buf) < pos + 4:
                return None
            mask = self.buf[pos : pos + 4]
            pos += 4
        if len(self.buf) < pos + length:
            return None
        payload = bytes(self.buf[pos : pos + length])
        del self.buf[: pos + length]
        if masked:
            payload = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
        return opcode, payload

    def register(self, client_key=None, wait_prompt=False):
        payload = json.loads(json.dumps(REGISTER_PAYLOAD))
        if client_key:
            payload["client-key"] = client_key
        rid = self.next_id("reg")
        self.send_json({"type": "register", "id": rid, "payload": payload})
        timeout = 75.0 if wait_prompt else 8.0
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            msg = self.recv_json(timeout=1.0)
            if not msg:
                continue
            mtype = msg.get("type")
            if mtype == "registered":
                new_key = msg.get("payload", {}).get("client-key")
                if new_key:
                    save_client_key(new_key)
                return new_key or client_key
            if mtype == "response" and msg.get("payload", {}).get("pairingType") == "PROMPT":
                if wait_prompt:
                    print("PAIR_PROMPT_SHOWN", flush=True)
                else:
                    raise PermissionError("TV requires pairing prompt")
            if mtype == "error":
                raise PermissionError(f"Register error: {msg.get('error')}")
        raise TimeoutError("Register timed out")

    def subscribe(self, uri, payload=None):
        sid = self.next_id("sub")
        self.send_json({"type": "subscribe", "id": sid, "uri": uri, "payload": payload or {}})
        return sid

    def request(self, uri, payload=None):
        rid = self.next_id("req")
        self.send_json({"type": "request", "id": rid, "uri": uri, "payload": payload or {}})
        return rid


def do_pair():
    existing = load_client_key()
    c = SSAPClient()
    c.connect(timeout=6.0)
    try:
        key = c.register(client_key=existing, wait_prompt=True)
        print("PAIRED_OK", flush=True)
        p_id = c.request("ssap://com.webos.service.tvpower/power/getPowerState")
        f_id = c.request("ssap://com.webos.applicationManager/getForegroundAppInfo")
        got = {}
        deadline = time.monotonic() + 5.0
        while len(got) < 2 and time.monotonic() < deadline:
            m = c.recv_json(timeout=0.5)
            if m and m.get("id") in (p_id, f_id):
                got[m["id"]] = m.get("payload")
        print("POWER:", json.dumps(got.get(p_id)), flush=True)
        print("FG:", json.dumps(got.get(f_id)), flush=True)
    finally:
        c.close()


def run_daemon():
    stop = False

    def handle_sig(signum, frame):
        nonlocal stop
        stop = True

    signal.signal(signal.SIGTERM, handle_sig)
    signal.signal(signal.SIGINT, handle_sig)

    client_key = load_client_key()
    if not client_key:
        log_msg("ERROR: No SSAP client-key found; run --pair first")
        sys.exit(1)

    # Determine initial TV state so restarting watcher never hijacks an already-on TV
    tv_was_off = not (mac_wifi_ready() and tv_port_open(2))
    if tv_was_off:
        log_msg("SSAP watcher started (TV OFF/unreachable; armed for power-on)")
    else:
        log_msg("SSAP watcher started (TV already ON; standing by)")

    last_wall = time.time()

    while not stop:
        now_wall = time.time()
        if now_wall - last_wall > 20:
            # Mac woke from sleep: re-sync silently without hijacking
            tv_was_off = not (mac_wifi_ready() and tv_port_open(2))
            log_msg(f"Mac woke from sleep (TV {'OFF; armed' if tv_was_off else 'ON; standing by'})")
        last_wall = now_wall

        if not mac_wifi_ready() or not tv_port_open(1):
            if not tv_was_off:
                tv_was_off = True
                log_msg("TV powered OFF / unreachable (armed for next power-on)")
            time.sleep(0.4 if tv_was_off else 1.0)
            continue

        c = SSAPClient()
        try:
            c.connect(timeout=1.5 if tv_was_off else 3.0)
            client_key = c.register(client_key=client_key, wait_prompt=False)
            power_sub = c.subscribe("ssap://com.webos.service.tvpower/power/getPowerState")
            fg_sub = c.subscribe("ssap://com.webos.applicationManager/getForegroundAppInfo")

            boot_window_until = 0.0
            takeover_decide_at = 0.0
            takeover_reason = ""
            last_launch_ts = 0.0
            aerial_seen_at = 0.0
            last_power_state = None
            last_fg_app = None
            last_ping = time.monotonic()
            updater_proc = None
            pending_update_check_at = 0.0

            def arm_takeover(reason):
                nonlocal takeover_decide_at, takeover_reason, pending_update_check_at
                now = time.monotonic()
                takeover_decide_at = now + 1.0
                takeover_reason = reason
                pending_update_check_at = now + 20.0
                log_msg(f"Power-on detected ({reason}) -> checking foreground app before takeover")

            def execute_takeover(reason):
                nonlocal boot_window_until, takeover_decide_at, last_launch_ts, aerial_seen_at
                now = time.monotonic()
                takeover_decide_at = 0.0
                boot_window_until = now + 15.0
                aerial_seen_at = 0.0
                last_launch_ts = now
                c.request("ssap://system.launcher/launch", {"id": APP_ID})
                log_msg(f"Power-on takeover ({reason}, fg='{last_fg_app or ''}') -> launched {APP_ID}")

            if tv_was_off:
                tv_was_off = False
                arm_takeover("TV reconnected")

            while not stop:
                now_wall = time.time()
                if now_wall - last_wall > 20:
                    log_msg("Mac woke from sleep (reconnecting silently)")
                    tv_was_off = False
                    break
                last_wall = now_wall

                now = time.monotonic()
                recv_timeout = (
                    0.25
                    if (takeover_decide_at > 0.0 or (boot_window_until > now and aerial_seen_at == 0.0))
                    else 1.0
                )
                msg = c.recv_json(timeout=recv_timeout)
                now = time.monotonic()

                if updater_proc is not None and updater_proc.poll() is not None:
                    updater_proc = None

                if takeover_decide_at > 0.0 and now >= takeover_decide_at:
                    if last_fg_app is None or last_fg_app in BOOT_SCREENS:
                        execute_takeover(takeover_reason)
                    else:
                        takeover_decide_at = 0.0
                        log_msg(f"Active app/input '{last_fg_app}' -> skipping {APP_ID} takeover")

                if (
                    takeover_decide_at == 0.0
                    and boot_window_until > now
                    and aerial_seen_at == 0.0
                    and (last_fg_app is None or last_fg_app in BOOT_SCREENS)
                    and (now - last_launch_ts) >= 1.5
                ):
                    last_launch_ts = now
                    c.request("ssap://system.launcher/launch", {"id": APP_ID})
                    log_msg(f"Retrying launch of {APP_ID} (still on '{last_fg_app or ''}')")

                if pending_update_check_at > 0.0 and now >= pending_update_check_at:
                    pending_update_check_at = 0.0
                    if updater_proc is None or updater_proc.poll() is not None:
                        try:
                            updater_proc = subprocess.Popen(
                                ["/usr/bin/python3", UPDATER_SCRIPT],
                                stdin=subprocess.DEVNULL,
                                stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL,
                                start_new_session=True,
                            )
                        except Exception as up_err:
                            log_msg(f"WARN: Failed to start updater: {up_err}")

                if now - last_ping >= 15.0:
                    c.send_ping()
                    last_ping = now

                if not msg:
                    continue

                mid = msg.get("id")
                payload = msg.get("payload") or {}

                if mid == power_sub:
                    state = payload.get("state")
                    if state and state != last_power_state:
                        prev = last_power_state
                        last_power_state = state
                        log_msg(f"TV power state: {prev} -> {state}")
                        if state != "Active" and state != "Screen Saver":
                            tv_was_off = True
                            boot_window_until = 0.0
                            takeover_decide_at = 0.0
                            pending_update_check_at = 0.0
                        elif state == "Active" and (tv_was_off or (prev is not None and prev != "Active" and prev != "Screen Saver")):
                            tv_was_off = False
                            arm_takeover(f"power {prev}->{state}")

                elif mid == fg_sub:
                    app_id = payload.get("appId", "")
                    if app_id != last_fg_app:
                        last_fg_app = app_id
                        if takeover_decide_at > 0.0:
                            if app_id == APP_ID:
                                takeover_decide_at = 0.0
                                aerial_seen_at = now
                                log_msg(f"{APP_ID} already foreground")
                            elif app_id == "com.webos.app.home":
                                takeover_decide_at = min(takeover_decide_at, now + 0.25)
                            elif app_id not in BOOT_SCREENS:
                                takeover_decide_at = 0.0
                                boot_window_until = 0.0
                                log_msg(f"Active app/input '{app_id}' -> skipping {APP_ID} takeover")
                        elif boot_window_until > now:
                            if app_id == APP_ID:
                                if aerial_seen_at == 0.0:
                                    aerial_seen_at = now
                                    log_msg(f"{APP_ID} confirmed foreground")
                            elif app_id in BOOT_SCREENS:
                                # Only re-assert if Aerial Glass hasn't already settled on screen
                                if aerial_seen_at > 0.0 and (now - aerial_seen_at) > 2.5:
                                    boot_window_until = 0.0
                                elif now - last_launch_ts >= 1.0:
                                    last_launch_ts = now
                                    c.request("ssap://system.launcher/launch", {"id": APP_ID})
                                    log_msg(f"Boot screen '{app_id}' took focus -> re-asserted {APP_ID}")
                            else:
                                # User opened Stremio, YouTube, HDMI/PS5, Settings, etc. -> stop immediately
                                boot_window_until = 0.0
                                log_msg(f"User app '{app_id}' active -> ending takeover window")

        except Exception as e:
            if not tv_was_off and not tv_port_open(1):
                tv_was_off = True
                log_msg("TV powered OFF / disconnected (armed for next power-on)")
            else:
                log_msg(f"SSAP reconnecting ({type(e).__name__}: {str(e)[:100]})")
            time.sleep(0.25 if tv_was_off else 1.0)
        finally:
            c.close()


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--pair":
        do_pair()
    else:
        run_daemon()
