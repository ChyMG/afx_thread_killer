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


if [ -d /data/adb/ksu/bin ] && [ -x "$MODDIR/atkctl" ]; then
    cp -f "$MODDIR/atkctl" /data/adb/ksu/bin/atkctl
    chmod 0755 /data/adb/ksu/bin/atkctl
fi


if [ -d /data/adb/ap ]; then
    mkdir -p /data/adb/ap/kpm/afx_killer
    cp -f "$MODDIR/kpm/afx_killer.kpm" /data/adb/ap/kpm/afx_killer/afx_killer.kpm
    chmod 0644 /data/adb/ap/kpm/afx_killer/afx_killer.kpm
    mkdir -p /data/adb/ap/bin
    cp -f "$MODDIR/atkctl" /data/adb/ap/bin/atkctl
    chmod 0755 /data/adb/ap/bin/atkctl
fi

if command -v setsid >/dev/null 2>&1; then
    setsid sh "$MODDIR/watchdog.sh" >/dev/null 2>&1 &
else
    sh "$MODDIR/watchdog.sh" >/dev/null 2>&1 &
fi
