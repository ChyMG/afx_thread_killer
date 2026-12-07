#!/system/bin/sh

detect_root_manager() {
    if [ -x /data/adb/ksud ] || [ -d /data/adb/ksu ]; then
        echo kernelsu
        return 0
    fi
    if [ -e /data/adb/apd ] || [ -e /data/adb/ap/bin/apd ] || [ -x /data/adb/kpatch ]; then
        echo apatch
        return 0
    fi
    if [ -d /data/adb/magisk ]; then
        echo magisk
        return 0
    fi
    echo unknown
}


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


ROOT_MANAGER=$(detect_root_manager)
case "$ROOT_MANAGER" in
    kernelsu)
        if [ -d /data/adb/ksu/bin ] && [ -x "$MODDIR/atkctl" ]; then
            cp -f "$MODDIR/atkctl" /data/adb/ksu/bin/atkctl
            chmod 0755 /data/adb/ksu/bin/atkctl
        fi
        ;;
    apatch)
        if [ -d /data/adb/ap ]; then
            mkdir -p /data/adb/ap/kpm/afx_killer
            cp -f "$MODDIR/kpm/afx_killer.kpm" /data/adb/ap/kpm/afx_killer/afx_killer.kpm
            chmod 0644 /data/adb/ap/kpm/afx_killer/afx_killer.kpm
            mkdir -p /data/adb/ap/bin
            cp -f "$MODDIR/atkctl" /data/adb/ap/bin/atkctl
            chmod 0755 /data/adb/ap/bin/atkctl
        fi
        ;;
esac

if command -v setsid >/dev/null 2>&1; then
    setsid sh "$MODDIR/watchdog.sh" >/dev/null 2>&1 &
else
    sh "$MODDIR/watchdog.sh" >/dev/null 2>&1 &
fi
