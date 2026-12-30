#!/bin/bash
# Double-click to build Wren x FM-1's install page and show it in Finder.
# It builds build/page/Wren × FM-1.html from page/ (see page/build.py) around the laptop's firmware
# page, FM1-Official-Open-Source.html, copied to firmware/ in the repo. Without it nothing is built, and
# the window says what to get.
here="$(cd "$(dirname "$0")" && pwd)"
if [ ! -f "$here/build.py" ] || [ ! -f "$here/../sdk/manifest.json" ]; then
  echo "This script has to stay in the page folder of the Wren × FM-1 repo. Nothing was built."
  read -n 1 -s -r -p "Press any key to close."
  exit 1
fi
if python3 -I "$here/build.py"; then
  open -R "$here/../build/page/Wren × FM-1.html"
else
  echo
  read -n 1 -s -r -p "The build stopped (see above). Press any key to close."
  exit 1
fi
