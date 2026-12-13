package com.toniaudio.djaaay

import android.app.ActivityManager
import android.app.ApplicationExitInfo
import android.content.Context
import android.os.Build
import androidx.annotation.RequiresApi
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * Se l'app si chiude per un errore, il motivo resta: errori Kotlin scritti su file dal gestore di Java,
 * crash del motore (C++) e blocchi (ANR) letti alla riapertura da Android (ApplicationExitInfo, Android 11+).
 * Si vede in Opzioni › Audio › Diagnostica (COPIA) per incollarlo in chat.
 */
object Arresti {
    private const val FILE = "ultimo_arresto.txt"
    private fun ora(ms: Long) = SimpleDateFormat("dd/MM HH:mm:ss", Locale.ITALY).format(Date(ms))

    /** Da chiamare all'avvio: gli errori Kotlin non gestiti finiscono nel file, poi Android chiude l'app come sempre. */
    fun installa(context: Context) {
        val file = File(context.filesDir, FILE)
        val prima = Thread.getDefaultUncaughtExceptionHandler()
        Thread.setDefaultUncaughtExceptionHandler { t, e ->
            runCatching {
                file.writeText("${ora(System.currentTimeMillis())} · errore nel thread \"${t.name}\"\n${e.stackTraceToString().take(12_000)}")
            }
            prima?.uncaughtException(t, e)
        }
    }

    /** L'ultimo arresto per errore ("" = nessuno) e quando è successo (ms). */
    fun ultimo(context: Context): Pair<String, Long> {
        val file = File(context.filesDir, FILE)
        val daFile = if (file.exists()) runCatching { file.readText() to file.lastModified() }.getOrNull() else null
        val daAndroid = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) runCatching { daAndroid(context) }.getOrNull() else null
        // vince il più recente; un errore Kotlin compare in tutti e due (a pochi secondi): il file ha la traccia completa
        return when {
            daFile != null && (daAndroid == null || daFile.second >= daAndroid.second - 10_000) -> daFile
            daAndroid != null -> daAndroid
            else -> "" to 0L
        }
    }

    @RequiresApi(Build.VERSION_CODES.R)
    private fun daAndroid(context: Context): Pair<String, Long>? {
        val am = context.getSystemService(ActivityManager::class.java) ?: return null
        // l'ultimo arresto per errore tra le ultime chiusure (quelle normali, dall'utente o per memoria, non contano)
        val errori = mapOf(
            ApplicationExitInfo.REASON_CRASH_NATIVE to "crash del motore audio (C++)",
            ApplicationExitInfo.REASON_ANR to "app bloccata (non rispondeva)",
            ApplicationExitInfo.REASON_CRASH to "errore Kotlin",
        )
        val e = am.getHistoricalProcessExitReasons(context.packageName, 0, 8).firstOrNull { it.reason in errori } ?: return null
        val tipo = errori.getValue(e.reason)
        val traccia = runCatching { e.traceInputStream?.use { it.readBytes() } }.getOrNull()
        val dettagli = when {
            traccia == null -> ""
            e.reason == ApplicationExitInfo.REASON_CRASH_NATIVE -> righeTombstone(traccia)
            else -> String(traccia).take(8_000)  // ANR: testo
        }
        return "${ora(e.timestamp)} · $tipo" + (e.description?.let { "\n$it" } ?: "") + (if (dettagli.isNotEmpty()) "\n$dettagli" else "") to e.timestamp
    }
}

/**
 * Il resoconto di un crash nativo (tombstone) arriva in formato binario: se ne tengono le scritte che servono
 * (segnale, messaggio d'errore, funzioni del nostro motore).
 */
fun righeTombstone(dati: ByteArray): String {
    val righe = mutableListOf<String>()
    val sb = StringBuilder()
    var dopoSegnale = false  // la scritta dopo il segnale è il motivo (messaggio d'errore)
    fun chiudi() {
        var s = sb.toString()
        sb.setLength(0)
        if (s.length < 4) return
        // davanti al nome della funzione possono esserci 1-2 byte del formato che sembrano lettere
        s.indexOf("_Z").takeIf { it in 1..2 }?.let { s = s.substring(it) }
        val tieni = s.startsWith("SIG") || dopoSegnale || s.contains("abort", true) || (s.contains("djaaay") && !s.endsWith(".so"))
        dopoSegnale = s.startsWith("SIG")
        if (tieni && s !in righe) righe += s
    }
    for (b in dati) {
        val c = b.toInt() and 0xFF
        if (c in 0x20..0x7E) sb.append(c.toChar()) else chiudi()
    }
    chiudi()
    return righe.take(60).joinToString("\n")
}
