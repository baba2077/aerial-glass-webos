#!/bin/bash
set -euo pipefail

# Generic deployment script for LG webOS TVs in Developer Mode.
# Usage:
#   TV_IP=192.168.1.50 TV_KEY=~/.ssh/webos_dev_key ./scripts/deploy.sh [--launch]

TV_IP="${TV_IP:-}"
TV_PORT="${TV_PORT:-9922}"
TV_USER="${TV_USER:-prisoner}"
TV_KEY="${TV_KEY:-${HOME}/.ssh/webos_dev_key}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
IPK_PATH="${IPK_PATH:-$(ls -t "${PROJECT_DIR}"/build/out/com.aerialglass.home_*_arm.ipk 2>/dev/null | head -1 || true)}"
REMOTE_IPK="/media/developer/temp/aerialglass_update.ipk"
DO_LAUNCH=0

for arg in "$@"; do
  if [ "$arg" = "--launch" ]; then DO_LAUNCH=1; fi
done

if [ -z "${TV_IP}" ]; then
  echo "ERROR: TV_IP is required. Example: TV_IP=192.168.1.50 ./scripts/deploy.sh --launch" >&2
  exit 1
fi

if [ ! -f "${TV_KEY}" ]; then
  echo "ERROR: SSH key not found at ${TV_KEY}. Set TV_KEY=/path/to/your_key." >&2
  exit 1
fi

if [ ! -f "${IPK_PATH}" ]; then
  echo "ERROR: IPK not found (${IPK_PATH}). Run 'make ipk' first or set IPK_PATH." >&2
  exit 1
fi

TARGET_VER="$(basename "${IPK_PATH}" | sed -E 's/^com\.aerialglass\.home_([^_]+)_arm\.ipk$/\1/')"

if ! nc -z -G 2 "${TV_IP}" "${TV_PORT}" >/dev/null 2>&1; then
  echo "ERROR: TV is unreachable at ${TV_IP}:${TV_PORT}." >&2
  exit 2
fi

SSH_OPTS=(
  -i "${TV_KEY}"
  -p "${TV_PORT}"
  -o BatchMode=yes
  -o StrictHostKeyChecking=no
  -o UserKnownHostsFile=/dev/null
  -o LogLevel=ERROR
  -o ConnectTimeout=5
  -o PubkeyAcceptedAlgorithms=+ssh-rsa
  -o HostKeyAlgorithms=+ssh-rsa
)

if [ "${DO_LAUNCH}" -eq 1 ]; then
  /usr/bin/ssh -n "${SSH_OPTS[@]}" "${TV_USER}@${TV_IP}" \
    'sleep 1 | /usr/bin/luna-send-pub -n 1 luna://com.webos.applicationManager/closeByAppId '\''{"id":"com.aerialglass.home"}'\''' >/dev/null 2>&1 || true
fi

echo "Uploading Aerial Glass v${TARGET_VER}..."
/usr/bin/ssh "${SSH_OPTS[@]}" "${TV_USER}@${TV_IP}" "mkdir -p /media/developer/temp && cat > ${REMOTE_IPK}" < "${IPK_PATH}"

install_ipk() {
  /usr/bin/ssh -n "${SSH_OPTS[@]}" "${TV_USER}@${TV_IP}" \
    "sleep 40 | /usr/bin/luna-send-pub -n 16 luna://com.webos.appInstallService/dev/install '{\"id\":\"com.ares.defaultName\",\"ipkUrl\":\"${REMOTE_IPK}\",\"subscribe\":true}'" 2>&1 || true
}

echo "Installing Aerial Glass v${TARGET_VER}..."
OUT="$(install_ipk)"

VERIFY="$(/usr/bin/ssh -n "${SSH_OPTS[@]}" "${TV_USER}@${TV_IP}" \
  'sleep 1 | /usr/bin/luna-send-pub -n 1 luna://com.webos.applicationManager/dev/listApps "{}"' 2>/dev/null || true)"

if ! printf '%s' "${VERIFY}" | grep -q "\"version\":\"${TARGET_VER}\""; then
  echo "In-place upgrade failed; removing old package first and retrying..."
  /usr/bin/ssh -n "${SSH_OPTS[@]}" "${TV_USER}@${TV_IP}" \
    'sleep 8 | /usr/bin/luna-send-pub -n 3 luna://com.webos.appInstallService/dev/remove '\''{"id":"com.aerialglass.home","subscribe":true}'\''' >/dev/null 2>&1 || true
  sleep 2
  OUT="$(install_ipk)"
  VERIFY="$(/usr/bin/ssh -n "${SSH_OPTS[@]}" "${TV_USER}@${TV_IP}" \
    'sleep 1 | /usr/bin/luna-send-pub -n 1 luna://com.webos.applicationManager/dev/listApps "{}"' 2>/dev/null || true)"
fi

/usr/bin/ssh -n "${SSH_OPTS[@]}" "${TV_USER}@${TV_IP}" "rm -f ${REMOTE_IPK}" >/dev/null 2>&1 || true

if printf '%s' "${VERIFY}" | grep -q "\"version\":\"${TARGET_VER}\""; then
  echo "DEPLOY_OK: com.aerialglass.home v${TARGET_VER} installed!"
else
  echo "DEPLOY_FAILED: Could not confirm v${TARGET_VER}. Last output:" >&2
  printf '%s\n' "${OUT}" | tail -n 12 >&2
  exit 1
fi

if [ "${DO_LAUNCH}" -eq 1 ]; then
  /usr/bin/ssh -n "${SSH_OPTS[@]}" "${TV_USER}@${TV_IP}" \
    'sleep 1 | /usr/bin/luna-send-pub -n 1 luna://com.webos.applicationManager/launch '\''{"id":"com.aerialglass.home","subscribe":false,"params":{}}'\''' >/dev/null 2>&1 || true
  echo "Launched Aerial Glass v${TARGET_VER}!"
fi
