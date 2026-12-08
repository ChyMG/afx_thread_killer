package org.afx.kernelkiller.data

import android.os.Build
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

object Kmi {
    fun detect(): String? {
        val release = System.getProperty("os.version").orEmpty()
        val match = Regex("(\\d+)\\.(\\d+)").find(release) ?: return null
        val major = match.groupValues[1].toIntOrNull() ?: return null
        val minor = match.groupValues[2].toIntOrNull() ?: return null
        val androidFromRelease = Regex("android(\\d+)")
            .find(release)
            ?.groupValues
            ?.getOrNull(1)
            ?.toIntOrNull()
        val android = androidFromRelease ?: when {
            Build.VERSION.SDK_INT >= 37 -> 17
            Build.VERSION.SDK_INT == 36 -> 16
            Build.VERSION.SDK_INT == 35 -> 15
            Build.VERSION.SDK_INT == 34 -> 14
            Build.VERSION.SDK_INT == 33 -> 13
            else -> 12
        }
        return when {
            major == 5 && minor == 10 -> if (android >= 13) "5.10-android13" else "5.10-android12"
            major == 5 && minor == 15 -> if (android >= 14) "5.15-android14" else "5.15-android13"
            major == 6 && minor == 1 -> "6.1-android14"
            major == 6 && minor == 6 -> "6.6-android15"
            major == 6 && minor == 12 -> "6.12-android16"
            major == 6 && minor >= 18 -> "6.18-android17"
            else -> null
        }
    }
}

object AfxRepository {
    private const val MODULE_ID = "afx_thread_killer"
    private const val KPM_MODULE = "afx_killer"

    private fun deviceModel(): String =
        listOf(Build.MANUFACTURER, Build.MODEL)
            .filter { it.isNotBlank() }
            .joinToString(" ")
            .replaceFirstChar { it.titlecase() }

    private fun kernelRelease(): String =
        System.getProperty("os.version").orEmpty().ifBlank { "—" }

    private fun shellQuote(value: String): String = "'" + value.replace("'", "'\\''") + "'"

    suspend fun requestRoot(): Boolean {
        val result = RootShell.run("id -u", timeoutSeconds = 60)
        return result.success && result.stdout.trim() == "0"
    }

    private const val FIND_MODULE = """
MOD=""
for d in /data/adb/modules/$MODULE_ID /data/adb/module/$MODULE_ID /data/adb/modules_update/$MODULE_ID; do
  if [ -d "${'$'}d" ]; then MOD="${'$'}d"; break; fi
done
"""

    suspend fun snapshot(): ModuleSnapshot = withContext(Dispatchers.IO) {
        val script = FIND_MODULE + """
if [ -z "${'$'}MOD" ] || [ ! -f "${'$'}MOD/module.prop" ]; then
  echo "INSTALLED=0"
  echo "STATUS=NOT_INSTALLED"
  echo "KERNEL=${'$'}(uname -r)"
  exit 0
fi
echo "INSTALLED=1"
echo "MODDIR=${'$'}MOD"
if [ -x "${'$'}MOD/bin/afx_thread_killer" ]; then
  CLIENT_OUT=${'$'}("${'$'}MOD/bin/afx_thread_killer" --client status 2>/dev/null)
  if [ -n "${'$'}CLIENT_OUT" ]; then
    printf '%s\n' "${'$'}CLIENT_OUT"
    exit 0
  fi
fi
if [ -f "${'$'}MOD/status" ]; then
  cat "${'$'}MOD/status"
  PID=${'$'}(sed -n 's/^PID=//p' "${'$'}MOD/status" 2>/dev/null | head -n1)
  if [ -n "${'$'}PID" ] && kill -0 "${'$'}PID" 2>/dev/null; then
    echo "DAEMON=1"
    echo "STATUS=RUNNING"
  else
    echo "DAEMON=0"
    echo "STATUS=FAILED"
    KO=0
    [ -d /sys/module/afx_killer ] && KO=1
    echo "KO_LOADED=${'$'}KO"
    KS=""
    if [ -x /data/adb/ksud ]; then KS=/data/adb/ksud
    elif command -v ksud >/dev/null 2>&1; then KS=${'$'}(command -v ksud); fi
    KPM=0
    if [ -n "${'$'}KS" ] && "${'$'}KS" kpm info $KPM_MODULE >/dev/null 2>&1; then KPM=1; fi
    echo "KPM_LOADED=${'$'}KPM"
    echo "USER_THREADS=0"
    KTHREAD=0
    for c in /proc/[0-9]*/task/[0-9]*/comm; do
      if [ -r "${'$'}c" ]; then
        case "${'$'}(cat "${'$'}c" 2>/dev/null)" in
          kworker/AFX_Kil*) KTHREAD=1; break;;
        esac
      fi
    done
    echo "KTHREAD=${'$'}KTHREAD"
  fi
  exit 0
fi
echo "STATUS=FAILED"
echo "DAEMON=0"
echo "KTHREAD=0"
echo "MODVERSION=${'$'}(sed -n 's/^version=//p' "${'$'}MOD/module.prop" 2>/dev/null | head -n1)"
echo "KPM_VERSION=${'$'}(cat "${'$'}MOD/kpm/version" 2>/dev/null)"
echo "KERNEL=${'$'}(uname -r)"
MODE=${'$'}(sed -n 's/^Mode="\([^"]*\)".*/\1/p' "${'$'}MOD/config/config" 2>/dev/null | tail -n1)
echo "MODE=${'$'}MODE"
THREADS=${'$'}(sed -n 's/^Threads="\([0-9]*\)".*/\1/p' "${'$'}MOD/config/config" 2>/dev/null | tail -n1)
echo "THREADS=${'$'}THREADS"
"""
        val result = RootShell.run(script, timeoutSeconds = 20)
        val values = result.stdout.lineSequence()
            .mapNotNull { line ->
                val index = line.indexOf('=')
                if (index <= 0) null else line.substring(0, index) to line.substring(index + 1).trim()
            }
            .toMap()
        if (!result.success && values["INSTALLED"] == null) {
            return@withContext ModuleSnapshot(
                status = ModuleStatus.NO_ROOT,
                kernelVersion = kernelRelease(),
                deviceModel = deviceModel(),
                kmi = Kmi.detect().orEmpty(),
                error = result.stderr.takeIf { it.isNotBlank() } ?: "Root 权限未授予",
            )
        }
        val installed = values["INSTALLED"] == "1"
        val status = when {
            !installed -> ModuleStatus.NOT_INSTALLED
            values["STATUS"] == "RUNNING" -> ModuleStatus.RUNNING
            values["STATUS"] == "NOT_INSTALLED" -> ModuleStatus.NOT_INSTALLED
            else -> ModuleStatus.FAILED
        }
        ModuleSnapshot(
            status = status,
            kpmVersion = values["KPM_VERSION"].orEmpty().ifBlank { "—" },
            koVersion = values["MODVERSION"].orEmpty().ifBlank { "—" },
            kernelVersion = values["KERNEL"].orEmpty().ifBlank { kernelRelease() },
            deviceModel = deviceModel(),
            moduleDir = values["MODDIR"].orEmpty(),
            kmi = Kmi.detect().orEmpty(),
            koLoaded = values["KO_LOADED"] == "1",
            kpmLoaded = values["KPM_LOADED"] == "1",
            daemonRunning = values["DAEMON"] == "1",
            kernelThreadRunning = values["KTHREAD"] == "1",
            userThreadsRunning = values["USER_THREADS"] == "1",
            enforcing = when {
                values["MODE"].equals("Enforcing", ignoreCase = true) -> true
                values["MODE"].equals("Permissive", ignoreCase = true) -> false
                else -> null
            },
            kernelThreadCount = values["KTHREADS"]?.toIntOrNull() ?: if (values["KTHREAD"] == "1") 1 else 0,
            userThreadCount = values["UTHREADS"]?.toIntOrNull() ?: if (values["USER_THREADS"] == "1") 1 else 0,
            error = result.stderr.takeIf { it.isNotBlank() },
        )
    }

    suspend fun loadKo(): LoadResult = withContext(Dispatchers.IO) {
        val kmi = Kmi.detect()
        if (kmi == null) {
            return@withContext LoadResult(false, "当前内核没有匹配的 KMI")
        }
        val script = FIND_MODULE + """
if [ -z "${'$'}MOD" ]; then echo "NO_MODULE"; exit 2; fi
KO="${'$'}MOD/lib/modules/afx_killer_$kmi.ko"
if [ ! -f "${'$'}KO" ]; then echo "NO_KO"; exit 2; fi
if [ -d /sys/module/afx_killer ]; then echo "ALREADY_LOADED"; exit 0; fi
INSMOD="${'$'}MOD/sbin/insmod"
if [ -x "${'$'}INSMOD" ]; then
  "${'$'}INSMOD" "${'$'}KO" 2>&1
else
  insmod "${'$'}KO" 2>&1
fi
RC=${'$'}?
if [ "${'$'}RC" = "0" ]; then
  i=0
  while [ "${'$'}i" -lt 20 ]; do
    [ -d /sys/module/afx_killer ] && echo "LOADED" && exit 0
    i=${'$'}((i + 1))
    sleep 0.1
  done
fi
exit "${'$'}RC"
"""
        val result = RootShell.run(script, timeoutSeconds = 30)
        LoadResult(
            success = result.success,
            message = if (result.success) "KO 加载成功" else "KO 加载失败",
            output = result.output,
        )
    }

    suspend fun loadKpm(): LoadResult = withContext(Dispatchers.IO) {
        val script = FIND_MODULE + """
if [ -z "${'$'}MOD" ]; then echo "NO_MODULE"; exit 2; fi
KPM="${'$'}MOD/kpm/afx_killer.kpm"
if [ ! -f "${'$'}KPM" ]; then echo "NO_KPM"; exit 2; fi
KS=""
if [ -x /data/adb/ksud ]; then KS=/data/adb/ksud
elif command -v ksud >/dev/null 2>&1; then KS=${'$'}(command -v ksud); fi
if [ -z "${'$'}KS" ]; then echo "NO_KSUD"; exit 2; fi
if "${'$'}KS" kpm info $KPM_MODULE >/dev/null 2>&1; then echo "ALREADY_LOADED"; exit 0; fi
"${'$'}KS" kpm load "${'$'}KPM" 2>&1
RC=${'$'}?
if [ "${'$'}RC" = "0" ]; then echo "LOADED"; exit 0; fi
if "${'$'}KS" kpm info $KPM_MODULE >/dev/null 2>&1; then echo "LOADED"; exit 0; fi
exit "${'$'}RC"
"""
        val result = RootShell.run(script, timeoutSeconds = 30)
        LoadResult(
            success = result.success,
            message = if (result.success) "KPM 加载成功" else "KPM 加载失败",
            output = result.output,
        )
    }

    suspend fun readConfig(): String = withContext(Dispatchers.IO) {
        val script = FIND_MODULE + """
if [ -z "${'$'}MOD" ]; then exit 2; fi
cat "${'$'}MOD/config/config" 2>/dev/null
"""
        RootShell.run(script, timeoutSeconds = 20).stdout
    }

    suspend fun saveConfig(content: String, restart: Boolean): LoadResult = withContext(Dispatchers.IO) {
        val quoted = shellQuote(content)
        val restartFlag = if (restart) "true" else "false"
        val script = FIND_MODULE + """
if [ -z "${'$'}MOD" ]; then echo "NO_MODULE"; exit 2; fi
printf '%s' $quoted > "${'$'}MOD/config/config"
RC=${'$'}?
if [ "${'$'}RC" != "0" ]; then echo "SAVE_FAILED"; exit "${'$'}RC"; fi
chmod 0644 "${'$'}MOD/config/config" 2>/dev/null
if [ "$restartFlag" = "true" ] && [ -x "${'$'}MOD/bin/atkctl" ]; then
  "${'$'}MOD/bin/atkctl" 重启 2>&1
fi
"""
        val result = RootShell.run(script, timeoutSeconds = 45)
        val saveFailed = result.output.contains("NO_MODULE") || result.output.contains("SAVE_FAILED")
        LoadResult(
            success = !saveFailed,
            message = if (!saveFailed) "配置已保存" else "配置保存失败",
            output = result.output,
        )
    }

    suspend fun unloadKo(): LoadResult = withContext(Dispatchers.IO) {
        val script = FIND_MODULE + """
if [ -z "${'$'}MOD" ]; then echo "NO_MODULE"; exit 2; fi
if [ ! -d /sys/module/afx_killer ]; then echo "NOT_LOADED"; exit 0; fi
RMMOD="${'$'}MOD/sbin/rmmod"
if [ -x "${'$'}RMMOD" ]; then
  "${'$'}RMMOD" afx_killer 2>&1
else
  rmmod afx_killer 2>&1
fi
RC=${'$'}?
if [ ! -d /sys/module/afx_killer ]; then echo "UNLOADED"; exit 0; fi
exit "${'$'}RC"
"""
        val result = RootShell.run(script, timeoutSeconds = 30)
        LoadResult(
            success = result.success,
            message = if (result.success) "KO 卸载成功" else "KO 卸载失败",
            output = result.output,
        )
    }

    suspend fun unloadKpm(): LoadResult = withContext(Dispatchers.IO) {
        val script = FIND_MODULE + """
if [ -z "${'$'}MOD" ]; then echo "NO_MODULE"; exit 2; fi
KS=""
if [ -x /data/adb/ksud ]; then KS=/data/adb/ksud
elif command -v ksud >/dev/null 2>&1; then KS=${'$'}(command -v ksud); fi
if [ -z "${'$'}KS" ]; then echo "NO_KSUD"; exit 2; fi
if ! "${'$'}KS" kpm info $KPM_MODULE >/dev/null 2>&1; then echo "NOT_LOADED"; exit 0; fi
"${'$'}KS" kpm unload $KPM_MODULE 2>&1
RC=${'$'}?
if ! "${'$'}KS" kpm info $KPM_MODULE >/dev/null 2>&1; then echo "UNLOADED"; exit 0; fi
exit "${'$'}RC"
"""
        val result = RootShell.run(script, timeoutSeconds = 30)
        LoadResult(
            success = result.success,
            message = if (result.success) "KPM 卸载成功" else "KPM 卸载失败",
            output = result.output,
        )
    }
}
