#!/system/bin/sh

set_perm "$MODPATH/afx_thread_killer" 0 0 0755
set_perm "$MODPATH/service.sh" 0 0 0755
set_perm "$MODPATH/watchdog.sh" 0 0 0755
set_perm "$MODPATH/config" 0 0 0644
set_perm "$MODPATH/atkctl" 0 0 0755

if [ -d /data/adb/ksu/bin ]; then
    cp -f "$MODPATH/atkctl" /data/adb/ksu/bin/atkctl
    chmod 0755 /data/adb/ksu/bin/atkctl
fi

if [ -d /data/adb/ap ]; then
    mkdir -p /data/adb/ap/kpm/afx_killer
    cp -f "$MODPATH/kpm/afx_killer.kpm" /data/adb/ap/kpm/afx_killer/afx_killer.kpm
    chmod 0644 /data/adb/ap/kpm/afx_killer/afx_killer.kpm
    mkdir -p /data/adb/ap/bin
    cp -f "$MODPATH/atkctl" /data/adb/ap/bin/atkctl
    chmod 0755 /data/adb/ap/bin/atkctl
fi
