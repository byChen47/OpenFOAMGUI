#!/bin/bash
# Build OpenFOAM GUI .deb package inside WSL Ubuntu
# Usage: wsl bash build-deb.sh
set -e

echo "=== Installing Qt6 build dependencies ==="
sudo apt update
sudo apt install -y qt6-base-dev qt6-svg-dev libqt6svgwidgets6 \
    build-essential debhelper devscripts

echo "=== Building OpenFOAM GUI ==="
qmake6 OpenFOAMGUI.pro
make -f Makefile.Release -j$(nproc)

echo "=== Building .deb package ==="
dpkg-buildpackage -us -uc -b

echo "=== Done ==="
    echo "Package: ../openfoamgui_3.0-1_amd64.deb"
ls -la ../openfoamgui_*.deb
