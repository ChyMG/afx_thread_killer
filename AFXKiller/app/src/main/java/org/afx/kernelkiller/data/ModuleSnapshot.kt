package org.afx.kernelkiller.data

enum class ModuleStatus {
    RUNNING,
    NO_ROOT,
    NOT_INSTALLED,
    FAILED,
    UNKNOWN,
}

data class ModuleSnapshot(
    val status: ModuleStatus = ModuleStatus.UNKNOWN,
    val kpmVersion: String = "—",
    val koVersion: String = "—",
    val kernelVersion: String = "—",
    val deviceModel: String = "—",
    val moduleDir: String = "",
    val kmi: String = "",
    val koLoaded: Boolean = false,
    val kpmLoaded: Boolean = false,
    val daemonRunning: Boolean = false,
    val kernelThreadRunning: Boolean = false,
    val userThreadsRunning: Boolean = false,
    val enforcing: Boolean? = null,
    val kernelThreadCount: Int = 0,
    val userThreadCount: Int = 0,
    val scanThreads: Int = 0,
    val error: String? = null,
) {
    val activeBackend: String?
        get() = when {
            koLoaded && !kpmLoaded -> "KO"
            kpmLoaded && !koLoaded -> "KPM"
            koLoaded -> "KO"
            kpmLoaded -> "KPM"
            else -> null
        }

    val activeVersion: String?
        get() = when (activeBackend) {
            "KO" -> koVersion
            "KPM" -> kpmVersion
            else -> null
        }

    val statusDetail: String
        get() = when (status) {
            ModuleStatus.FAILED -> "所有内核模块均加载失败"
            ModuleStatus.NO_ROOT -> "点击卡片授予 Root 权限"
            ModuleStatus.NOT_INSTALLED -> "未检测到 AFX Thread Killer 模块"
            ModuleStatus.RUNNING -> "点击进入手动加载"
            ModuleStatus.UNKNOWN -> "正在读取模块状态"
        }
}

data class LoadResult(
    val success: Boolean,
    val message: String,
    val output: String = "",
)
