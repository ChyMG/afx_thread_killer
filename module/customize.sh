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
