#!/bin/bash
# links.sh: holds Ctrl over paths in the terminal and clicks them. Takes a
# screenshot of each image preview and prints the file that each click opens.
directory=$(dirname "$0")
# shellcheck source=qt/dev/sessions/session.sh
source "$directory/session.sh"

# The applications for images, text and folders write their arguments to a file.
# shellcheck disable=SC2016
session_start links 1 'mkdir -p "$XDG_DATA_HOME/applications"
echo "[Default Applications]" > "$XDG_CONFIG_HOME/mimeapps.list"
for type in image/png text/plain inode/directory; do
  name=open-${type#*/}
  printf "#!/bin/sh\necho \"%s: \$*\" >> \"%s\"\n" "$type" "$HOME/opened" \
    > "$HOME/$name"
  chmod +x "$HOME/$name"
  printf "[Desktop Entry]\nType=Application\nName=%s\nExec=%s %%u\nMimeType=%s;\n" \
    "$name" "$HOME/$name" "$type" > "$XDG_DATA_HOME/applications/$name.desktop"
  echo "$type=$name.desktop" >> "$XDG_CONFIG_HOME/mimeapps.list"
done
mkdir -p "$XDG_CONFIG_HOME/menus"
echo "<Menu><Name>Applications</Name><DefaultAppDirs/><Include><All/></Include></Menu>" \
  > "$XDG_CONFIG_HOME/menus/applications.menu"
mkdir -p "$HOME/Pictures/Screenshots"
cd "$HOME"
magick -size 400x300 gradient:red-blue Pictures/Screenshots/one.png \
  || convert -size 400x300 gradient:red-blue Pictures/Screenshots/one.png
for name in "Screenshot 2026-12-24 at 10.00.png" "photo (1).png" "a#b.png" \
  "Grün.png" "my picture.png"; do
  cp Pictures/Screenshots/one.png "Pictures/Screenshots/$name"
done
echo text > notes.txt
kbuildsycoca6 > /dev/null 2>&1'
session_command "cd; python3 $directory/links.py $out/rows"
# The height of the title bar.
top=28
while IFS=$'\t' read -r row column text; do
  y=$((top + row))
  : > "$HOME/opened"
  xdotool mousemove 1100 20
  xdotool keydown ctrl
  xdotool mousemove "$column" "$y" mousemove_relative 1 1
  sleep 1.2
  session_screenshot "hover-$row"
  xdotool click 1
  xdotool keyup ctrl
  sleep 1.3
  printf '%s\n    %s\n' "$text" "$(tr '\n' '|' < "$HOME/opened")"
done < "$out/rows"
session_stop
