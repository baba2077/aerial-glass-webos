#!/bin/bash
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

TV_DEVICE="${TV_DEVICE:-lgtv}"
CONF_DIR="${HOME}/.config/lg-aerial-glass"
TOKEN_FILE="${CONF_DIR}/devmode_token"
LOG_FILE="${CONF_DIR}/renew.log"

mkdir -p "${CONF_DIR}"
chmod 700 "${CONF_DIR}"

# Refresh token silently from TV if it happens to be awake (non-fatal if TV is off)
if command -v ares-novacom >/dev/null 2>&1; then
  FRESH_TOKEN="$(perl -e 'alarm 5; exec @ARGV' ares-novacom -d "${TV_DEVICE}" -r "cat /var/luna/preferences/devmode_enabled" 2>/dev/null | grep -v '^\[Info\]' | tr -d '\r\n ' || true)"
  if [ -n "${FRESH_TOKEN}" ] && [ "${#FRESH_TOKEN}" -ge 32 ] && [[ "${FRESH_TOKEN}" != *"ERR!"* ]]; then
    printf '%s' "${FRESH_TOKEN}" > "${TOKEN_FILE}"
    chmod 600 "${TOKEN_FILE}"
  fi
fi

if [ ! -s "${TOKEN_FILE}" ]; then
  printf '[%s] ERROR: missing devmode token file\n' "$(date '+%Y-%m-%d %H:%M:%S')" >> "${LOG_FILE}"
  exit 1
fi

TOKEN="$(tr -d '\r\n' < "${TOKEN_FILE}")"
RESP="$(curl -sS --max-time 15 "https://developer.lge.com/secure/ResetDevModeSession.dev?sessionToken=${TOKEN}" 2>&1 || true)"

# Never log the token; log only timestamp + sanitized server response
SAFE_RESP="$(printf '%s' "${RESP}" | tr '\r\n' ' ' | head -c 300)"
printf '[%s] %s\n' "$(date '+%Y-%m-%d %H:%M:%S')" "${SAFE_RESP}" >> "${LOG_FILE}"
