#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TARGET_DIR="/opt/myspire/server"
SERVICE_NAME="spire-server"
SERVICE_FILE="/etc/systemd/system/${SERVICE_NAME}.service"

echo "[deploy] Installing MySpire Cloud Server into ${TARGET_DIR} ..."
mkdir -p "${TARGET_DIR}"

if [[ "${SCRIPT_DIR}" != "${TARGET_DIR}" ]]; then
    install -m 0755 "${SCRIPT_DIR}/spire_cloud_server.py" "${TARGET_DIR}/spire_cloud_server.py"
    install -m 0644 "${SCRIPT_DIR}/spire-server.service" "${TARGET_DIR}/spire-server.service"
else
    chmod 0755 "${TARGET_DIR}/spire_cloud_server.py"
fi

install -m 0644 "${TARGET_DIR}/spire-server.service" "${SERVICE_FILE}"

echo "[deploy] Reloading and starting systemd unit ${SERVICE_NAME} ..."
systemctl daemon-reload
systemctl enable "${SERVICE_NAME}"
systemctl restart "${SERVICE_NAME}"

if command -v ufw >/dev/null 2>&1; then
    if ufw status | grep -qi "Status: active"; then
        echo "[deploy] Opening UFW ports 27555/tcp and 27557/tcp ..."
        ufw allow 27555/tcp >/dev/null
        ufw allow 27557/tcp >/dev/null
    fi
fi

sleep 1
echo "[deploy] Service status:"
systemctl is-active "${SERVICE_NAME}"

echo "[deploy] Listening sockets:"
ss -tlnp | grep -E "27555|27557" || true

echo "[deploy] Local health check:"
curl -fsS http://127.0.0.1:27557/health
echo ""
echo "[deploy] Done!"
