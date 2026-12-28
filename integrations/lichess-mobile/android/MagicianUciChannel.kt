package org.lichess.mobile.magician

import android.content.Context
import android.os.Handler
import android.os.Looper
import android.util.Log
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
import java.util.concurrent.ScheduledExecutorService
import java.util.concurrent.ScheduledFuture
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicLong

/**
 * Native Android MethodChannel/EventChannel bridge spawning the unmodified
 * MIT-licensed The Magician v2.0.0 engine (libmagician.so) over stdin/stdout UCI.
 *
 * Strictly enforces:
 * - Offline execution & Hash clamping [1, 32] MB (default 16)
 * - Strict handshake (uci -> uciok -> setoption -> isready -> readyok)
 * - Single-flight engine teardown, generation-guarded clean respawn, exit-code logging
 * - Watchdog recovery on stalled mid-game stops
 * - Off-UI-thread throttling of UCI info/PV updates to prevent gaming-phone lag spikes
 */
class MagicianUciChannel(
    private val context: Context,
    messenger: BinaryMessenger,
) : MethodChannel.MethodCallHandler, EventChannel.StreamHandler {

    private val methodChannel = MethodChannel(messenger, METHOD_CHANNEL)
    private val eventChannel = EventChannel(messenger, EVENT_CHANNEL)
    private val mainHandler = Handler(Looper.getMainLooper())
    private val executor = Executors.newSingleThreadExecutor()
    private val watchdogExecutor: ScheduledExecutorService =
        Executors.newSingleThreadScheduledExecutor()

    private val processLock = Any()
    private val generation = AtomicLong(0L)
    private val intentionalStop = AtomicBoolean(false)
    private val teardownInFlight = AtomicBoolean(false)
    private val stopWatchdogTask = java.util.concurrent.atomic.AtomicReference<ScheduledFuture<*>?>(null)

    @Volatile private var eventSink: EventChannel.EventSink? = null
    @Volatile private var process: Process? = null
    @Volatile private var stdin: BufferedWriter? = null
    @Volatile private var searching = false

    // Off-UI-thread trailing throttle keyed by `multipv <k>` so MultiPV 1..10 lines
    // never overwrite each other within the throttle window.
    private val infoLock = Any()
    private var lastInfoEmitMs = 0L
    private val pendingInfoByPv = LinkedHashMap<Int, String>()
    private var pendingInfoFlush: ScheduledFuture<*>? = null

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
                val threads = (call.argument<Int>("threads") ?: DEFAULT_THREADS)
                    .coerceIn(MIN_THREADS, MAX_THREADS)
                val multiPv = (call.argument<Int>("multiPv") ?: DEFAULT_MULTI_PV)
                    .coerceIn(MIN_MULTI_PV, MAX_MULTI_PV)
                val chaos = (call.argument<Int>("chaos") ?: DEFAULT_CHAOS)
                    .coerceIn(MIN_CHAOS, MAX_CHAOS)
                val customPath = call.argument<String>("binaryPath")
                val binaryName = call.argument<String>("binaryName")
                val preferStockfish = call.argument<Boolean>("preferStockfish") ?: true
                executor.execute {
                    handleStart(customPath, binaryName, preferStockfish, threads, hashMb, multiPv, chaos, result)
                }
            }
            "send" -> {
                val cmd = call.argument<String>("command")
                if (cmd.isNullOrBlank() || cmd.contains('\n') || cmd.contains('\r')) {
                    result.error("BAD_COMMAND", "Command must be a non-empty single line", null)
                    return
                }
                executor.execute { handleSend(cmd.trim(), result) }
            }
            "stop" -> executor.execute {
                handleSend("stop", result)
            }
            "dispose" -> executor.execute {
                terminateProcessSingleFlight("dispose")
                mainHandler.post { result.success(null) }
            }
            else -> result.notImplemented()
        }
    }

    private fun resolveBinary(
        customPath: String?,
        binaryName: String?,
        preferStockfish: Boolean,
    ): File? {
        if (!customPath.isNullOrBlank()) {
            val candidate = File(customPath).canonicalFile
            val dataRoot = context.filesDir.parentFile?.canonicalFile ?: context.filesDir.canonicalFile
            val allowedRoot = File(dataRoot, "app_flutter/magician_engines").canonicalFile
            val filesEngines = File(context.filesDir, "magician_engines").canonicalFile
            val inAllowed = candidate.path.startsWith(allowedRoot.path + File.separator) ||
                candidate.path.startsWith(filesEngines.path + File.separator) ||
                candidate.path.startsWith(context.filesDir.canonicalPath + File.separator)
            if (!inAllowed) {
                Log.w(TAG, "Blocked custom engine path outside app private storage: ${candidate.path}")
                return null
            }
            return candidate
        }
        val libDir = File(context.applicationInfo.nativeLibraryDir)
        if (!binaryName.isNullOrBlank() &&
            !binaryName.contains('/') &&
            !binaryName.contains('\\') &&
            !binaryName.contains("..")
        ) {
            return File(libDir, binaryName)
        }
        val sf19 = File(libDir, "libstockfish19.so")
        val magician = File(libDir, "libmagician.so")
        return if (preferStockfish && sf19.exists()) sf19 else magician
    }

    private fun handleStart(
        customPath: String?,
        binaryName: String?,
        preferStockfish: Boolean,
        threads: Int,
        hashMb: Int,
        multiPv: Int,
        chaos: Int,
        result: MethodChannel.Result,
    ) {
        terminateProcessSingleFlight("respawn")

        val binary = resolveBinary(customPath, binaryName, preferStockfish)
        if (binary == null) {
            mainHandler.post {
                result.error("BAD_BINARY_PATH", "Custom engine path is outside app private storage", null)
            }
            return
        }

        if (!binary.exists() || !binary.canExecute()) {
            mainHandler.post {
                result.error("BINARY_MISSING", "Engine binary not executable: ${binary.absolutePath}", null)
            }
            return
        }

        val myGen = generation.incrementAndGet()
        intentionalStop.set(false)
        searching = false
        clearPendingInfo()

        try {
            val proc = ProcessBuilder(binary.absolutePath)
                .redirectError(ProcessBuilder.Redirect.to(File("/dev/null")))
                .start()
            val writer = BufferedWriter(OutputStreamWriter(proc.outputStream))
            val reader = BufferedReader(InputStreamReader(proc.inputStream))

            synchronized(processLock) {
                process = proc
                stdin = writer
            }

            // Strict UCI handshake: uci -> uciok -> setoption -> isready -> readyok.
            writer.write("uci\n")
            writer.flush()
            val idName = waitForToken(proc, reader, "uciok", HANDSHAKE_TIMEOUT_MS)
                ?: throw IllegalStateException("Engine exited or timed out before uciok")

            writer.write("setoption name Threads value $threads\n")
            writer.write("setoption name Hash value $hashMb\n")
            writer.write("setoption name MultiPV value $multiPv\n")
            if (idName.startsWith("The Magician")) {
                writer.write("setoption name Chaos value $chaos\n")
            }
            writer.write("isready\n")
            writer.flush()
            waitForToken(proc, reader, "readyok", HANDSHAKE_TIMEOUT_MS)
                ?: throw IllegalStateException("Engine exited or timed out before readyok")

            startReaderLoop(proc, reader, myGen)
            Log.i(TAG, "Started UCI engine gen=$myGen id='$idName' threads=$threads hash=${hashMb}MB multiPv=$multiPv chaos=$chaos")
            mainHandler.post { result.success(idName) }
        } catch (e: Exception) {
            Log.e(TAG, "Failed to start UCI engine gen=$myGen: ${e.message}", e)
            terminateProcessSingleFlight("start-failed")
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
        var idName = "Stockfish 19"
        while (System.currentTimeMillis() < deadline) {
            if (!reader.ready()) {
                if (!proc.isAlive) {
                    val code = safeExitCode(proc)
                    Log.w(TAG, "Engine exited during handshake with code=$code before '$expected'")
                    return null
                }
                Thread.sleep(10)
                continue
            }
            val line = reader.readLine() ?: return null
            val trimmed = line.trim()
            if (trimmed.isNotEmpty()) {
                emitLineImmediate(trimmed)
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

    private fun startReaderLoop(proc: Process, reader: BufferedReader, myGen: Long) {
        Thread {
            try {
                while (true) {
                    val line = reader.readLine() ?: break
                    val trimmed = line.trim()
                    if (trimmed.isEmpty()) continue

                    if (trimmed.startsWith("bestmove")) {
                        searching = false
                        cancelStopWatchdog()
                        flushPendingInfoImmediate()
                        emitLineImmediate(trimmed)
                    } else if (trimmed.startsWith("info ")) {
                        emitInfoThrottled(trimmed)
                    } else {
                        emitLineImmediate(trimmed)
                    }
                }
            } finally {
                cancelStopWatchdog()
                flushPendingInfoImmediate()
                val exitCode = waitForExitCode(proc)
                val isCurrent = (generation.get() == myGen)
                if (isCurrent) {
                    synchronized(processLock) {
                        if (process === proc) {
                            process = null
                            stdin = null
                        }
                    }
                    searching = false
                    if (!intentionalStop.get()) {
                        Log.w(TAG, "Engine gen=$myGen exited unexpectedly with code=$exitCode")
                        emitLineImmediate("__ENGINE_EXIT__:$exitCode")
                    } else {
                        Log.i(TAG, "Engine gen=$myGen exited cleanly with code=$exitCode")
                    }
                } else {
                    Log.i(TAG, "Stale engine gen=$myGen exited with code=$exitCode")
                }
            }
        }.apply {
            name = "MagicianUciReader-$myGen"
            isDaemon = true
            start()
        }
    }

    private fun handleSend(cmd: String, result: MethodChannel.Result) {
        val writer: BufferedWriter?
        synchronized(processLock) {
            writer = stdin
        }
        if (writer == null) {
            mainHandler.post { result.error("NOT_RUNNING", "Engine is not running", null) }
            return
        }
        try {
            if (cmd.startsWith("go ")) {
                searching = true
                cancelStopWatchdog()
            } else if (cmd == "stop" && searching) {
                armStopWatchdog(generation.get())
            }
            writer.write(cmd)
            writer.newLine()
            writer.flush()
            mainHandler.post { result.success(null) }
        } catch (e: Exception) {
            Log.e(TAG, "Failed writing command '$cmd': ${e.message}", e)
            terminateProcessSingleFlight("write-failed")
            mainHandler.post { result.error("WRITE_FAILED", e.message, null) }
        }
    }

    private fun armStopWatchdog(activeGen: Long) {
        cancelStopWatchdog()
        val task = watchdogExecutor.schedule({
            if (generation.get() == activeGen && searching && !intentionalStop.get()) {
                Log.w(TAG, "Stop watchdog expired for gen=$activeGen after ${STOP_WATCHDOG_MS}ms; forcing teardown")
                terminateProcessSingleFlight("watchdog")
                emitLineImmediate("__ENGINE_EXIT__:watchdog")
            }
        }, STOP_WATCHDOG_MS, TimeUnit.MILLISECONDS)
        stopWatchdogTask.set(task)
    }

    private fun cancelStopWatchdog() {
        stopWatchdogTask.getAndSet(null)?.cancel(false)
    }

    private fun terminateProcessSingleFlight(reason: String) {
        if (!teardownInFlight.compareAndSet(false, true)) {
            Log.d(TAG, "Teardown already in flight; skipping duplicate request ($reason)")
            return
        }
        try {
            cancelStopWatchdog()
            clearPendingInfo()
            intentionalStop.set(true)
            searching = false

            val writer: BufferedWriter?
            val proc: Process?
            synchronized(processLock) {
                writer = stdin
                proc = process
                stdin = null
                process = null
            }

            if (writer != null) {
                try {
                    writer.write("quit\n")
                    writer.flush()
                    writer.close()
                } catch (_: Exception) {
                }
            }

            if (proc != null) {
                try {
                    if (!proc.waitFor(1200, TimeUnit.MILLISECONDS)) {
                        proc.destroyForcibly()
                        proc.waitFor(500, TimeUnit.MILLISECONDS)
                    }
                    Log.i(TAG, "Terminated engine ($reason) exitCode=${safeExitCode(proc)}")
                } catch (_: Exception) {
                    proc.destroyForcibly()
                }
            }
        } finally {
            teardownInFlight.set(false)
        }
    }

    private fun safeExitCode(proc: Process): Int? =
        try {
            if (proc.isAlive) null else proc.exitValue()
        } catch (_: Exception) {
            null
        }

    private fun waitForExitCode(proc: Process): Int =
        try {
            if (!proc.isAlive) proc.exitValue()
            else if (proc.waitFor(500, TimeUnit.MILLISECONDS)) proc.exitValue()
            else -1
        } catch (_: Exception) {
            -1
        }

    private fun parseMultiPvKey(line: String): Int {
        val match = MULTI_PV_REGEX.find(line) ?: return 1
        return match.groupValues[1].toIntOrNull()?.coerceIn(MIN_MULTI_PV, MAX_MULTI_PV) ?: 1
    }

    private fun emitInfoThrottled(line: String) {
        val pvKey = parseMultiPvKey(line)
        val now = System.currentTimeMillis()
        var toEmitNow: List<String>? = null
        synchronized(infoLock) {
            pendingInfoByPv[pvKey] = line
            if (now - lastInfoEmitMs >= INFO_THROTTLE_MS) {
                lastInfoEmitMs = now
                pendingInfoFlush?.cancel(false)
                pendingInfoFlush = null
                toEmitNow = ArrayList(pendingInfoByPv.values)
                pendingInfoByPv.clear()
            } else if (pendingInfoFlush == null && !watchdogExecutor.isShutdown) {
                val delay = (INFO_THROTTLE_MS - (now - lastInfoEmitMs)).coerceAtLeast(10L)
                try {
                    pendingInfoFlush = watchdogExecutor.schedule({
                        flushPendingInfoImmediate()
                    }, delay, TimeUnit.MILLISECONDS)
                } catch (_: java.util.concurrent.RejectedExecutionException) {
                    // Executor shutting down; drop trailing flush safely.
                }
            }
        }
        toEmitNow?.forEach { emitLineImmediate(it) }
    }

    private fun flushPendingInfoImmediate() {
        val toEmit: List<String>
        synchronized(infoLock) {
            pendingInfoFlush?.cancel(false)
            pendingInfoFlush = null
            if (pendingInfoByPv.isEmpty()) {
                return
            }
            toEmit = ArrayList(pendingInfoByPv.values)
            pendingInfoByPv.clear()
            lastInfoEmitMs = System.currentTimeMillis()
        }
        toEmit.forEach { emitLineImmediate(it) }
    }

    private fun clearPendingInfo() {
        synchronized(infoLock) {
            pendingInfoFlush?.cancel(false)
            pendingInfoFlush = null
            pendingInfoByPv.clear()
        }
    }

    fun shutdown() {
        terminateProcessSingleFlight("shutdown")
        executor.shutdown()
        watchdogExecutor.shutdownNow()
    }

    private fun emitLineImmediate(line: String) {
        mainHandler.post { eventSink?.success(line) }
    }

    companion object {
        private const val TAG = "MagicianUciChannel"
        const val METHOD_CHANNEL = "org.lichess.mobile/magician_uci"
        const val EVENT_CHANNEL = "org.lichess.mobile/magician_uci_events"
        const val MIN_HASH_MB = 1
        const val MAX_HASH_MB = 64
        const val DEFAULT_HASH_MB = 16
        const val MIN_THREADS = 1
        const val MAX_THREADS = 2
        const val DEFAULT_THREADS = 1
        const val MIN_MULTI_PV = 1
        const val MAX_MULTI_PV = 10
        const val DEFAULT_MULTI_PV = 5
        const val MIN_CHAOS = 0
        const val MAX_CHAOS = 100
        const val DEFAULT_CHAOS = 25
        const val HANDSHAKE_TIMEOUT_MS = 5000L
        const val STOP_WATCHDOG_MS = 1200L
        const val INFO_THROTTLE_MS = 80L
        private val MULTI_PV_REGEX = Regex("\\bmultipv\\s+(\\d+)\\b")
    }
}
