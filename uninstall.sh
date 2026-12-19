#!/bin/sh
# Remove the bizhub GDI printer and driver files.
#
#   ./uninstall.sh [printer-name]
set -e
cd "$(dirname "$0")"
NAME="${1:-Konica_bizhub_GDI}"

lpadmin -x "$NAME" 2>/dev/null && echo "Removed printer \"$NAME\"" || echo "No printer named \"$NAME\""
osascript -e "do shell script \"make -C '$PWD' uninstall\" with administrator privileges"
echo "Removed driver files from /Library/Printers"
