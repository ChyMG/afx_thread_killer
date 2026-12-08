#!/system/bin/sh



MODDIR=${0%/*}
BIN="$MODDIR/bin/afx_thread_killer"
CONFIG="$MODDIR/config/config"

[ -x "$BIN" ] || exit 0

i=0
while [ "$i" -lt 120 ]; do
    if [ "$(getprop sys.boot_completed)" = "1" ] && [ -d /sdcard ]; then
        break
    fi
    i=$((i + 1))
    sleep 2
done


if [ -d /data/adb/ksu/bin ] && [ -x "$MODDIR/bin/atkctl" ]; then
    ln -sf "$MODDIR/bin/atkctl" /data/adb/ksu/bin/atkctl
fi

if command -v setsid >/dev/null 2>&1; then
    setsid sh "$MODDIR/watchdog.sh" >/dev/null 2>&1 &
else
    sh "$MODDIR/watchdog.sh" >/dev/null 2>&1 &
fi
