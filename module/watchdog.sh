#!/system/bin/sh

MODDIR=${0%/*}
BIN="$MODDIR/bin/afx_thread_killer"
CONFIG="$MODDIR/config/config"
STOP_FILE="$MODDIR/.webui-stopped"

echo -1000 > /proc/$$/oom_score_adj 2>/dev/null

[ -x "$BIN" ] || exit 0

read_config_value() {
    key=$1
    fallback=$2
    value=$(sed -n "s/^[[:space:]]*$key[[:space:]]*=[[:space:]]*\"\{0,1\}\([^\"#]*\)\"\{0,1\}.*$/\1/p" "$CONFIG" 2>/dev/null | tail -n 1)
    value=$(printf '%s' "$value" | sed 's/[[:space:]]*$//')
    [ -n "$value" ] || value=$fallback
    printf '%s' "$value"
}

read_pid_file() {
    read_config_value PidFile /sdcard/AFX/AFXThreadKiller.pid
}

is_chinese_locale() {
    case "$(getprop persist.sys.locale 2>/dev/null):$(getprop ro.product.locale 2>/dev/null)" in
        *zh-CN*|*zh_CN*) return 0 ;;
    esac
    return 1
}

log_watchdog() {
    logfile=$(read_config_value LogFile /sdcard/AFX/AFXThreadKiller.log)
    if is_chinese_locale; then
        message="守护进程不存在，正在重启"
    else
        message="daemon missing, restarting"
    fi
    printf '%s [W] watchdog: %s\n' "$(date '+%Y-%m-%d %H:%M:%S')" "$message" >> "$logfile" 2>/dev/null
}

is_running() {
    pidfile=$(read_pid_file)
    pid=$(cat "$pidfile" 2>/dev/null | head -n 1 | tr -cd '0-9')
    [ -n "$pid" ] || return 1
    kill -0 "$pid" 2>/dev/null || return 1
    [ -r "/proc/$pid/cmdline" ] || return 1
    tr '\0' ' ' < "/proc/$pid/cmdline" 2>/dev/null | grep -q 'afx_thread_killer' || return 1
    return 0
}

while true; do
    if [ ! -f "$STOP_FILE" ] && ! is_running; then
        log_watchdog
        "$BIN" --daemon --config "$CONFIG"
    fi
    sleep 5
done
