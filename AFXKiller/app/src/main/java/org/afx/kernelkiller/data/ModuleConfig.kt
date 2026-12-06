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
        val SignalOptions = listOf(-9, -15)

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
