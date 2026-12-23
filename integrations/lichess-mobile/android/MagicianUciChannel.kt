package org.lichess.mobile.magician

import android.content.Context
import android.os.Handler
import android.os.Looper
import io.flutter.plugin.common.BinaryMessenger
import io.flutter.plugin.common.EventChannel
import io.flutter.plugin.common.MethodCall
import io.flutter.plugin.common.MethodChannel
import java.io.BufferedReader
import java.io.BufferedWriter
import java.io.File
import java.io.InputStreamReader
import java.io.OutputStreamWriter
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Native Android MethodChannel/EventChannel bridge spawning the unmodified
 * MIT-licensed The Magician v1.5.0 engine (libmagician.so) over stdin/stdout UCI.
 *
 * Strictly enforces offline execution, Hash clamping [1, 32] MB (default 16),
 * strict handshake (uci -> uciok -> setoption -> isready -> readyok),
 * and safe subprocess cleanup.
 */
class MagicianUciChannel(
    private val context: Context,
    messenger: BinaryMessenger,
) : MethodChannel.MethodCallHandler, EventChannel.StreamHandler {

    private val methodChannel = MethodChannel(messenger, METHOD_CHANNEL)
    private val eventChannel = EventChannel(messenger, EVENT_CHANNEL)
    private val mainHandler = Handler(Looper.getMainLooper())
    private val executor = Executors.newSingleThreadExecutor()

    @Volatile private var eventSink: EventChannel.EventSink? = null
    @Volatile private var process: Process? = null
    @Volatile private var stdin: BufferedWriter? = null
    private val intentionalStop = AtomicBoolean(false)

    init {
        methodChannel.setMethodCallHandler(this)
        eventChannel.setStreamHandler(this)
    }

    override fun onListen(arguments: Any?, events: EventChannel.EventSink?) {
        eventSink = events
    }

    override fun onCancel(arguments: Any?) {
        eventSink = null
    }

    override fun onMethodCall(call: MethodCall, result: MethodChannel.Result) {
        when (call.method) {
            "start" -> {
                val hashMb = (call.argument<Int>("hashMb") ?: DEFAULT_HASH_MB)
                    .coerceIn(MIN_HASH_MB, MAX_HASH_MB)
                val multiPv = (call.argument<Int>("multiPv") ?: DEFAULT_MULTI_PV)
                    .coerceIn(MIN_MULTI_PV, MAX_MULTI_PV)
                val chaos = (call.argument<Int>("chaos") ?: DEFAULT_CHAOS)
                    .coerceIn(MIN_CHAOS, MAX_CHAOS)
                val customPath = call.argument<String>("binaryPath")
                executor.execute { handleStart(customPath, hashMb, multiPv, chaos, result) }
            }
            "send" -> {
                val cmd = call.argument<String>("command")
                if (cmd.isNullOrBlank() || cmd.contains('\n') || cmd.contains('\r')) {
                    result.error("BAD_COMMAND", "Command must be a non-empty single line", null)
                    return
                }
                executor.execute { handleSend(cmd, result) }
            }
            "stop" -> executor.execute {
                handleSend("stop", result)
            }
            "dispose" -> executor.execute {
                terminateProcess()
                mainHandler.post { result.success(null) }
            }
            else -> result.notImplemented()
        }
    }

    private fun handleStart(customPath: String?, hashMb: Int, multiPv: Int, chaos: Int, result: MethodChannel.Result) {
        terminateProcess()

        val binary = if (!customPath.isNullOrBlank()) {
            File(customPath)
        } else {
            File(context.applicationInfo.nativeLibraryDir, "libmagician.so")
        }

        if (!binary.exists() || !binary.canExecute()) {
            mainHandler.post {
                result.error("BINARY_MISSING", "Engine binary not executable: ${binary.absolutePath}", null)
            }
            return
        }

        intentionalStop.set(false)
        try {
            val proc = ProcessBuilder(binary.absolutePath)
                .redirectError(ProcessBuilder.Redirect.to(File("/dev/null")))
                .start()
            val writer = BufferedWriter(OutputStreamWriter(proc.outputStream))
            val reader = BufferedReader(InputStreamReader(proc.inputStream))

            process = proc
            stdin = writer

            // Strict UCI handshake: uci -> uciok -> setoption -> isready -> readyok.
            writer.write("uci\n")
            writer.flush()
            val idName = waitForToken(proc, reader, "uciok", HANDSHAKE_TIMEOUT_MS)
                ?: throw IllegalStateException("Engine exited or timed out before uciok")

            writer.write("setoption name Hash value $hashMb\n")
            writer.write("setoption name MultiPV value $multiPv\n")
            writer.write("setoption name Chaos value $chaos\n")
            writer.write("isready\n")
            writer.flush()
            waitForToken(proc, reader, "readyok", HANDSHAKE_TIMEOUT_MS)
                ?: throw IllegalStateException("Engine exited or timed out before readyok")

            startReaderLoop(proc, reader)
            mainHandler.post { result.success(idName) }
        } catch (e: Exception) {
            terminateProcess()
            mainHandler.post {
                result.error("START_FAILED", e.message ?: "Failed to start UCI engine", null)
            }
        }
    }

    private fun waitForToken(
        proc: Process,
        reader: BufferedReader,
        expected: String,
        timeoutMs: Long,
    ): String? {
        val deadline = System.currentTimeMillis() + timeoutMs
        var idName = "The Magician 1.6.1"
        while (System.currentTimeMillis() < deadline) {
            if (!reader.ready()) {
                if (!proc.isAlive) {
                    return null
                }
                Thread.sleep(10)
                continue
            }
            val line = reader.readLine() ?: return null
            val trimmed = line.trim()
            if (trimmed.isNotEmpty()) {
                emitLine(trimmed)
                if (trimmed.startsWith("id name ")) {
                    idName = trimmed.removePrefix("id name ").trim()
                }
                if (trimmed == expected) {
                    return idName
                }
            }
        }
        return null
    }

    private fun startReaderLoop(proc: Process, reader: BufferedReader) {
        Thread {
            try {
                while (true) {
                    val line = reader.readLine() ?: break
                    val trimmed = line.trim()
                    if (trimmed.isNotEmpty()) {
                        emitLine(trimmed)
                    }
                }
            } finally {
                if (process === proc && !intentionalStop.get()) {
                    mainHandler.post { eventSink?.success("__ENGINE_EXIT__") }
                }
                if (process === proc) {
                    process = null
                    stdin = null
                }
            }
        }.apply {
            name = "MagicianUciReader"
            isDaemon = true
            start()
        }
    }

    private fun handleSend(cmd: String, result: MethodChannel.Result) {
        val writer = stdin
        if (writer == null) {
            mainHandler.post { result.error("NOT_RUNNING", "Engine is not running", null) }
            return
        }
        try {
            writer.write(cmd)
            writer.newLine()
            writer.flush()
            mainHandler.post { result.success(null) }
        } catch (e: Exception) {
            terminateProcess()
            mainHandler.post { result.error("WRITE_FAILED", e.message, null) }
        }
    }

    private fun terminateProcess() {
        intentionalStop.set(true)
        val writer = stdin
        stdin = null
        try {
            writer?.write("quit\n")
            writer?.flush()
            writer?.close()
        } catch (_: Exception) {
        }

        val proc = process
        process = null
        if (proc != null) {
            try {
                if (!proc.waitFor(1500, TimeUnit.MILLISECONDS)) {
                    proc.destroyForcibly()
                    proc.waitFor(500, TimeUnit.MILLISECONDS)
                }
            } catch (_: Exception) {
                proc.destroyForcibly()
            }
        }
    }

    fun shutdown() {
        terminateProcess()
        executor.shutdown()
    }

    private fun emitLine(line: String) {
        mainHandler.post { eventSink?.success(line) }
    }

    companion object {
        const val METHOD_CHANNEL = "org.lichess.mobile/magician_uci"
        const val EVENT_CHANNEL = "org.lichess.mobile/magician_uci_events"
        const val MIN_HASH_MB = 1
        const val MAX_HASH_MB = 32
        const val DEFAULT_HASH_MB = 16
        const val MIN_MULTI_PV = 1
        const val MAX_MULTI_PV = 5
        const val DEFAULT_MULTI_PV = 1
        const val MIN_CHAOS = 0
        const val MAX_CHAOS = 100
        const val DEFAULT_CHAOS = 25
        const val HANDSHAKE_TIMEOUT_MS = 5000L
    }
}
