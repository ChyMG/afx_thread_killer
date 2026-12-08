#!/system/bin/sh



set_perm "$MODPATH/bin/afx_thread_killer" 0 0 0755
set_perm "$MODPATH/bin/atkctl" 0 0 0755
set_perm "$MODPATH/bin/kmod" 0 0 0755
set_perm "$MODPATH/lib/libkmod.so" 0 0 0755
set_perm "$MODPATH/service.sh" 0 0 0755
set_perm "$MODPATH/watchdog.sh" 0 0 0755
set_perm "$MODPATH/config/config" 0 0 0644

if [ -d /data/adb/ksu/bin ]; then
    ln -sf "$MODPATH/bin/atkctl" /data/adb/ksu/bin/atkctl
fi
