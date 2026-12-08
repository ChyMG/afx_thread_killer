package org.afx.kernelkiller.data

data class ModuleConfig(
    val zygoteKills: String = "",
    val nativeKills: String = "",
    val enforcing: Boolean = true,
    val signal: Int = -9,
    val lowMemMode: Boolean = true,
    val customMode: Boolean = false,
    val customIntervalMs: Int = 500,
    val threads: Int = 2,
) {
    companion object {
        data class KillSignal(val value: Int, val label: String)

        val SignalOptions = listOf(
            KillSignal(-9, "SIGKILL (9)"),
            KillSignal(-15, "SIGTERM (15)"),
            KillSignal(11, "SIGSEGV (139)"),
            KillSignal(7, "SIGBUS (135)"),
            KillSignal(29, "SIGIO (157)"),
            KillSignal(6, "SIGABRT (134)"),
            KillSignal(4, "SIGILL (132)"),
            KillSignal(8, "SIGFPE (136)"),
            KillSignal(5, "SIGTRAP (133)"),
            KillSignal(31, "SIGSYS (159)"),
        )

        fun parse(text: String): ModuleConfig {
            val values = text.lineSequence()
                .mapNotNull { line ->
                    val index = line.indexOf('=')
                    if (index <= 0) null else line.substring(0, index).trim() to
                        line.substring(index + 1).trim().removeSurrounding("\"")
                }
                .toMap()
            return ModuleConfig(
                zygoteKills = values["ZyPKills"].orEmpty(),
                nativeKills = values["NativeKills"].orEmpty(),
                enforcing = values["Mode"]?.equals("Permissive", ignoreCase = true) != true,
                signal = values["Signal"]?.toIntOrNull() ?: -9,
                lowMemMode = values["LowMemMode"]?.equals("true", ignoreCase = true) != false,
                customMode = values["CustomMode"]?.equals("true", ignoreCase = true) == true,
                customIntervalMs = values["CustomIntervalMs"]?.toIntOrNull() ?: 500,
                threads = values["Threads"]?.toIntOrNull()?.coerceIn(1, 64) ?: 2,
            )
        }

        fun updateConfigText(original: String, config: ModuleConfig): String {
            val values = linkedMapOf(
                "ZyPKills" to "\"${config.zygoteKills}\"",
                "NativeKills" to "\"${config.nativeKills}\"",
                "Mode" to "\"${if (config.enforcing) "Enforcing" else "Permissive"}\"",
                "Signal" to "\"${config.signal}\"",
                "LowMemMode" to "\"${config.lowMemMode}\"",
                "CustomMode" to "\"${config.customMode}\"",
                "CustomIntervalMs" to "\"${config.customIntervalMs}\"",
                "Threads" to "\"${config.threads}\"",
            )
            val seen = mutableSetOf<String>()
            val lines = original.lineSequence().mapNotNull { line ->
                val key = line.substringBefore('=', "").trim()
                if (key in values) {
                    seen += key
                    "$key=${values.getValue(key)}"
                } else {
                    line.ifBlank { null }
                }
            }.toMutableList()
            values.forEach { (key, value) ->
                if (key !in seen) lines += "$key=$value"
            }
            return lines.joinToString("\n") + "\n"
        }
    }
}
