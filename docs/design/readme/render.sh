#!/bin/sh
# Renders docs/design/readme/features.html to features.png (1760 px wide, shown at 880 in the README).
# Needs Google Chrome or Chromium. Usage: sh docs/design/readme/render.sh
set -e
DIR=$(cd "$(dirname "$0")" && pwd)
CHROME=${CHROME:-"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"}
[ -x "$CHROME" ] || CHROME=$(command -v chromium || command -v google-chrome)
# height of the card, measured by the page itself once the font is loaded
H=$("$CHROME" --headless --disable-gpu --allow-file-access-from-files --window-size=880,2000 \
  --virtual-time-budget=3000 --dump-dom "file://$DIR/features.html" 2>/dev/null | sed -n 's/.*data-h="\([0-9]*\)".*/\1/p')
[ -n "$H" ] || { echo "could not measure the card" >&2; exit 1; }
"$CHROME" --headless --disable-gpu --hide-scrollbars --force-device-scale-factor=2 \
  --default-background-color=00000000 --allow-file-access-from-files \
  --window-size=880,"$H" --screenshot="$DIR/features.png" "file://$DIR/features.html" 2>/dev/null
echo "wrote $DIR/features.png"
