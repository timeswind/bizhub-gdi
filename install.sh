#!/bin/sh
# Build and install the bizhub GDI driver, then add the copier as a Mac printer.
#
#   ./install.sh <copier-ip-address> [printer-name]
#
# Asks for an administrator password to copy files into /Library/Printers.
set -e
cd "$(dirname "$0")"

if [ -z "$1" ]; then
  echo "Usage: ./install.sh <copier-ip-address> [printer-name]" >&2
  echo "Example: ./install.sh 192.168.1.50" >&2
  exit 1
fi
IP="$1"
NAME="${2:-Konica_bizhub_GDI}"

if ! xcode-select -p >/dev/null 2>&1; then
  echo "The Xcode Command Line Tools are needed to build the driver." >&2
  echo "Run: xcode-select --install   then run this script again." >&2
  exit 1
fi

if ! nc -z -G 3 "$IP" 9100 >/dev/null 2>&1; then
  echo "Warning: nothing answered on $IP port 9100. Check the address, and that" >&2
  echo "a VPN or proxy (Surge, Clash, ...) is not capturing local network traffic." >&2
fi

make
osascript -e "do shell script \"make -C '$PWD' install\" with administrator privileges"

lpadmin -x "$NAME" 2>/dev/null || true
lpadmin -p "$NAME" -D "Konica Minolta bizhub (GDI)" -L "$IP" \
  -v "socket://$IP:9100" -P /Library/Printers/PPDs/Contents/Resources/bizhub206-gdi.ppd \
  -o PageSize=A4 -E 2>&1 | grep -v "deprecated" || true

echo "Installed printer \"$NAME\" for socket://$IP:9100"
echo "Choose \"Konica Minolta bizhub (GDI)\" in any print dialog, or run: lp -d $NAME file.pdf"
