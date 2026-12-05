#!/system/bin/sh

MODDIR=${0%/*}
BIN="$MODDIR/afx_thread_killer"
CONFIG="$MODDIR/config"

[ -x "$BIN" ] || exit 0

i=0
while [ "$i" -lt 120 ]; do
    if [ "$(getprop sys.boot_completed)" = "1" ] && [ -d /sdcard ]; then
        break
    fi
    i=$((i + 1))
    sleep 2
done

rm -f "$MODDIR/.webui-stopped"

if [ -d /data/adb/ksu/bin ] && [ -x "$MODDIR/atkctl" ]; then
    cp -f "$MODDIR/atkctl" /data/adb/ksu/bin/atkctl
    chmod 0755 /data/adb/ksu/bin/atkctl
fi

if command -v setsid >/dev/null 2>&1; then
    setsid sh "$MODDIR/watchdog.sh" >/dev/null 2>&1 &
else
    sh "$MODDIR/watchdog.sh" >/dev/null 2>&1 &
fi
