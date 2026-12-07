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


set_perm "$MODPATH/afx_thread_killer" 0 0 0755
set_perm "$MODPATH/service.sh" 0 0 0755
set_perm "$MODPATH/watchdog.sh" 0 0 0755
set_perm "$MODPATH/config" 0 0 0644
set_perm "$MODPATH/atkctl" 0 0 0755

ROOT_MANAGER=$(detect_root_manager)
case "$ROOT_MANAGER" in
    kernelsu)
        if [ -d /data/adb/ksu/bin ]; then
            cp -f "$MODPATH/atkctl" /data/adb/ksu/bin/atkctl
            chmod 0755 /data/adb/ksu/bin/atkctl
        fi
        ;;
    apatch)
        if [ -d /data/adb/ap ]; then
            mkdir -p /data/adb/ap/kpm/afx_killer
            cp -f "$MODPATH/kpm/afx_killer.kpm" /data/adb/ap/kpm/afx_killer/afx_killer.kpm
            chmod 0644 /data/adb/ap/kpm/afx_killer/afx_killer.kpm
            mkdir -p /data/adb/ap/bin
            cp -f "$MODPATH/atkctl" /data/adb/ap/bin/atkctl
            chmod 0755 /data/adb/ap/bin/atkctl
        fi
        ;;
esac
