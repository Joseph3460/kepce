#!/bin/sh
# Komutu, kullanıcının masaüstünden yalıtılmış görünmez bir KWin oturumunda çalıştırır.
XDG_RUNTIME_DIR=$(mktemp -d); export XDG_RUNTIME_DIR
unset DISPLAY WAYLAND_DISPLAY
result=$XDG_RUNTIME_DIR/sonuc
CMD="$*" RESULT="$result" dbus-run-session -- kwin_wayland --virtual --width 1400 --height 900 --no-lockscreen \
  --exit-with-session "sh -c 'QT_QPA_PLATFORM=wayland; export QT_QPA_PLATFORM; eval \"\$CMD\"; echo \$? > \$RESULT'"
exit "$(cat "$result" 2>/dev/null || echo 99)"
