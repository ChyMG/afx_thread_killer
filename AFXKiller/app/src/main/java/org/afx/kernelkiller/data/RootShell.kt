package org.afx.kernelkiller.data

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread

data class ShellResult(
    val code: Int,
    val stdout: String,
    val stderr: String,
) {
    val output: String
        get() = listOf(stdout.trim(), stderr.trim()).filter { it.isNotEmpty() }.joinToString("\n")
    val success: Boolean
        get() = code == 0
}

object RootShell {
    suspend fun run(script: String, timeoutSeconds: Long = 30L): ShellResult =
        withContext(Dispatchers.IO) {
            val process = try {
                ProcessBuilder("su", "-c", script).start()
            } catch (t: Throwable) {
                return@withContext ShellResult(-1, "", t.message ?: "无法启动 su")
            }

            val stdout = StringBuilder()
            val stderr = StringBuilder()
            val outThread = thread(name = "afx-su-out", isDaemon = true) {
                runCatching {
                    process.inputStream.bufferedReader().useLines { lines ->
                        lines.forEach { stdout.appendLine(it) }
                    }
                }
            }
            val errThread = thread(name = "afx-su-err", isDaemon = true) {
                runCatching {
                    process.errorStream.bufferedReader().useLines { lines ->
                        lines.forEach { stderr.appendLine(it) }
                    }
                }
            }

            val finished = runCatching {
                process.waitFor(timeoutSeconds, TimeUnit.SECONDS)
            }.getOrDefault(false)
            if (!finished) {
                process.destroyForcibly()
                runCatching { process.waitFor(2, TimeUnit.SECONDS) }
            }
            outThread.join(2_000)
            errThread.join(2_000)
            val code = runCatching { process.exitValue() }.getOrDefault(-1)
            ShellResult(
                code = if (finished) code else -1,
                stdout = stdout.toString(),
                stderr = stderr.toString().ifBlank {
                    if (!finished) "su 命令超时" else ""
                },
            )
        }
}
