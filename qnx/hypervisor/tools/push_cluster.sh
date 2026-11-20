#!/bin/bash
# Put a newly built cluster_app on the Pi and restart the cluster, without rebuilding the image or rebooting (docs/studies/S08).
# Usage: tools/push_cluster.sh <pi_address> <path to the cluster_app built for QNX (host/build_host.sh)>
# The supervisor (host/demo.sh) runs programs found in /tmp/dev before the ones in the image, and starts the cluster again when it
# exits, so the new file is used at once. The file is in RAM: after a reboot the image's own cluster_app runs again.
# Asks for the Pi's login password (user qnxuser) and then the root password for `su` (needed to stop the running cluster).
set -euo pipefail
PI=${1:?Pi address}; BIN=${2:?cluster_app file}
[ -f "$BIN" ] || { echo "$BIN not found"; exit 1; }
SSHOPT="-o UserKnownHostsFile=/dev/null -o StrictHostKeyChecking=no -o LogLevel=ERROR"
ssh $SSHOPT qnxuser@"$PI" "mkdir -p /tmp/dev && cat > /tmp/dev/cluster_app.new && chmod +x /tmp/dev/cluster_app.new && mv /tmp/dev/cluster_app.new /tmp/dev/cluster_app" < "$BIN"
ssh -t $SSHOPT qnxuser@"$PI" "su root -c 'slay -f cluster_app'" > /dev/null || true
echo "pushed $(basename "$BIN") ($(wc -c < "$BIN") bytes); the supervisor starts it within a second"
