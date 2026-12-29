package com.toniaudio.djaaay

import android.net.Uri
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableDoubleStateOf
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import java.util.Locale
import kotlin.math.abs
import kotlin.math.roundToInt

/** Un brano della libreria del telefono. */
data class Brano(
    val id: Long,
    val uri: Uri,
    val titolo: String,
    val artista: String,
    val durataMs: Long,
    val cartella: String,
    val dimensione: Long,
    val modificato: Long,
    val archivio: String = "",  // volume esterno (chiavetta USB, scheda SD) dove sta il file, nome di MediaStore; "" = telefono
    val nomeArchivio: String = "",  // come lo chiama Android per l'utente ("SanDisk USB drive")
) {
    /** Identifica il file così com'è: se viene modificato l'analisi si rifà. */
    val chiave: String get() = "$id-$dimensione-$modificato"
}

/**
 * Un brano dentro una playlist. Android può ridare un altro id allo stesso file (chiavetta USB tolta a lungo, libreria
 * rifatta): allora lo si ritrova da misura, durata e titolo.
 */
data class VocePlaylist(val id: Long, val dimensione: Long, val durataMs: Long, val titolo: String) {
    constructor(b: Brano) : this(b.id, b.dimensione, b.durataMs, b.titolo)
}

data class Playlist(val nome: String, val voci: List<VocePlaylist> = emptyList()) {
    /** Ogni voce col suo brano (null = adesso non c'è: file cancellato o chiavetta staccata). */
    fun brani(libreria: List<Brano>): List<Pair<VocePlaylist, Brano?>> {
        val perId = libreria.associateBy { it.id }
        return voci.map { v ->
            v to (perId[v.id]?.takeIf { it.dimensione == v.dimensione || it.titolo == v.titolo }
                ?: libreria.firstOrNull { it.dimensione == v.dimensione && it.durataMs == v.durataMs && it.titolo == v.titolo })
        }
    }
}

/** Quante fasce ha la waveform, dai bassi agli alti (cassa, basso, voce, attacchi, piatti), come in engine/Analisi.h. */
const val FASCE_ONDA = 5

/** Waveform di un brano: per livello di zoom le fasce una dopo l'altra (0…255), colonne di 64·2^livello frame. */
class Waveform(val livelli: List<ByteArray>, val frequenza: Int) {
    fun colonne(livello: Int) = livelli[livello].size / FASCE_ONDA
    /** La fascia più forte in quella colonna, 0…1. */
    fun picco(livello: Int, colonna: Int): Float {
        val n = colonne(livello)
        return (0 until FASCE_ONDA).maxOf { livelli[livello][it * n + colonna].toInt() and 0xFF } / 255f
    }
    fun framePerColonna(livello: Int) = 64 shl livello
}

/** Lunghezze del loop in battute, scelte con le frecce. */
val LUNGHEZZE_LOOP = doubleArrayOf(0.03125, 0.0625, 0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0)

fun etichettaLoop(battute: Double): String = when (battute) {
    0.03125 -> "1/32"
    0.0625 -> "1/16"
    0.125 -> "1/8"
    0.25 -> "1/4"
    0.5 -> "1/2"
    else -> battute.toInt().toString()
}

/**
 * Come si presenta un effetto: nome, nome dei due knob (sul trackpad X = knob 1, Y = knob 2) e, solo per il reverb,
 * la barra in basso (voci e indice nel motore).
 */
class DescrizioneFx(
    val nome: String,
    val corto: String,
    val knob: List<String>,
    val titoloRiga: String = "",
    val voci: List<String> = emptyList(),
    val indici: List<Int> = emptyList(),
)

/** Tempi del BEAT ECHO in battiti (knob 2, dal più corto), come kBattute in engine/Effetti.h. */
val BATTUTE_ECHO = listOf("1/8", "3/16", "1/4", "1/2", "1/1")


/** I quattro effetti, nello stesso ordine di TipoEffetto in engine/Effetti.h. */
val EFFETTI = listOf(
    DescrizioneFx("BEAT ECHO", "BEAT", listOf("DRY/WET", "TEMPO")),
    DescrizioneFx("TAPE ECHO", "TAPE", listOf("DRY/WET", "TEMPO")),
    DescrizioneFx("REVERB", "VERB", listOf("DRY/WET", "STANZA")),  // la coda segue la stanza
    DescrizioneFx("SLIP ROLL", "ROLL", listOf("DRY/WET", "TONO"), "LUNGHEZZA",
        listOf("1/32", "1/16", "1/8", "1/4", "1/2", "1/1"), listOf(0, 1, 2, 3, 4, 5)),  // come kBattitiRoll
)

/** Un knob "a scatti": la corsa divisa in `n` parti uguali. */
fun scatto(v: Float, n: Int): Int = (v * n).toInt().coerceIn(0, n - 1)

/** Il knob che si trova al centro dello scatto `k` (per mettere il trackpad sul valore giusto). */
fun centroScatto(k: Int, n: Int): Float = (k + 0.5f) / n

/** Tono del ROLL in semitoni dal knob 2 (come semitoniRoll in engine/Effetti.cpp: zona morta al centro). */
fun semitoniRoll(v: Float): Float {
    val d = v.coerceIn(0f, 1f) - 0.5f
    return if (kotlin.math.abs(d) <= 0.04f) 0f else kotlin.math.sign(d) * (kotlin.math.abs(d) - 0.04f) / 0.46f * 12f
}

/** Filtro unico degli FX: barra −1…+1 → +Hz (effetti solo da lì in su), −Hz (solo da lì in giù), 0 = spento (centro). */
fun hzFiltroFx(v: Float): Float {
    val q = (abs(v).coerceAtMost(1f) - 0.04f) / 0.96f  // zona morta al centro
    return if (q <= 0f) 0f else if (v > 0f) 120f * Math.pow(50.0, q.toDouble()).toFloat()  // 120 Hz…6 kHz (più giù ritarderebbe la cassa sotto lo SLIP ROLL)
    else -10000f * Math.pow(0.012, q.toDouble()).toFloat()  // 10 kHz…120 Hz
}

fun testoFiltroFx(v: Float): String {
    val hz = hzFiltroFx(v)
    val f = abs(hz)
    val numero = if (f >= 1000f) "%.1f kHz".format(Locale.ITALY, f / 1000f) else "${(f / 10).roundToInt() * 10} Hz"
    return if (hz == 0f) "spento" else (if (hz > 0f) "sopra " else "sotto ") + numero
}

/** Testo del knob `k` (0 o 1) dell'effetto `tipo` con valore `v` (0…1). */
fun testoFx(tipo: Int, k: Int, v: Float): String {
    val percento = "${(v * 100).roundToInt()}%"
    return when (tipo to k) {
        0 to 1 -> BATTUTE_ECHO[scatto(v, BATTUTE_ECHO.size)]
        1 to 1 -> "${(0.010 * Math.pow(100.0, v.coerceIn(0f, 1f).toDouble()) * 1000).roundToInt()} ms"  // come secondiTape
        2 to 1 -> if (v < 0.35f) "piccola" else if (v > 0.65f) "grande" else "media"
        3 to 1 -> semitoniRoll(v).roundToInt().let { st -> if (st == 0) "normale" else if (st > 0) "+$st st" else "$st st" }
        else -> percento
    }
}

/**
 * Effetti di un deck (indice 0 beat echo, 1 tape, 2 reverb, 3 roll). Ognuno è indipendente: si accende, si blocca (HOLD)
 * e ricorda le sue regolazioni per conto suo, e possono suonare insieme (un trackpad per effetto). `tipo` è l'ultimo
 * toccato: la riga in basso mostra le sue regolazioni e i comandi MIDI "FX" e "FX parametro" vanno a lui.
 */
class StatoFx {
    var tipo by mutableIntStateOf(0)
    val accesi = mutableStateListOf(false, false, false, false)
    val tenuti = mutableStateListOf(false, false, false, false)  // HOLD: resta acceso finché non si ritocca
    // i due knob di ogni effetto (dove sta il punto sul trackpad): tutti a ore 12; ECHO 1/4, TAPE 100 ms,
    // REVERB stanza 0,7, SLIP ROLL tono normale
    val knob1 = mutableStateListOf(0.5f, 0.5f, 0.5f, 0.5f)
    val knob2 = mutableStateListOf(centroScatto(2, BATTUTE_ECHO.size), 0.5f, 0.7f, 0.5f)
    // quello che arriva al motore (Controllore.fxKnob lo ricava dai knob)
    val dryWet = mutableStateListOf(0.5f, 0.5f, 0.5f, 0.5f)
    val param1 = mutableStateListOf(0f, 0.5f, 0.7f, 0.5f)
    val param2 = mutableStateListOf(0f, 0.5f, 0.5f, 0f)  // TAPE: feedback (= quantità) · REVERB: damp · ROLL: al contrario
    val scelta = mutableStateListOf(2, 0, 0, 4)  // ECHO tempo · – · – · SLIP ROLL lunghezza (1/2)
    val toccati = mutableStateListOf(false, false, false, false)  // un dito sul trackpad dell'effetto
    var tipoMidi = 0                        // effetto acceso dal tasto MIDI "FX"

    /** L'effetto scelto suona / è bloccato. */
    val acceso: Boolean get() = accesi[tipo]
    val hold: Boolean get() = tenuti[tipo]
}

class StatoDeck(val indice: Int) {
    val lettera: String get() = if (indice == 0) "A" else "B"

    // brano
    var brano by mutableStateOf<Brano?>(null)
    var waveform by mutableStateOf<Waveform?>(null)
    var bpm by mutableDoubleStateOf(0.0)
    var primoBattito by mutableDoubleStateOf(0.0)
    /** Griglia variabile: l'istante di ogni battuta (brani col tempo che cambia); null = griglia fissa da bpm. */
    var battiti by mutableStateOf<DoubleArray?>(null)
    var caricamento by mutableStateOf<Float?>(null)  // 0…1 mentre carica, null altrimenti

    // dal motore, a ogni fotogramma
    var posizione by mutableDoubleStateOf(0.0)
    var durata by mutableDoubleStateOf(0.0)
    var velocita by mutableDoubleStateOf(0.0)
    var inPlay by mutableStateOf(false)
    var cue by mutableDoubleStateOf(0.0)
    var anteprima by mutableStateOf(false)  // suona solo finché si tiene CUE / un hot cue (dal motore)
    var ombra by mutableStateOf<Double?>(null)  // SLIP in corso: dove sarebbe il brano (linea verde), null = niente
    var keylockInUso by mutableStateOf(false)
    var livello by mutableFloatStateOf(0f)

    // comandi
    var pitch by mutableFloatStateOf(0f)  // −0,5…+0,5
    var keylock by mutableStateOf(false)
    var sincro by mutableStateOf(false)  // SYNC acceso: segue tempo e battute dell'altro deck
    var slip by mutableStateOf(false)    // lo scratch non sposta il brano (anche nel loop: si riparte da dove sarebbe arrivato)
    var quantize by mutableStateOf(false)  // hot cue sulle battute
    val hotCue = mutableStateListOf<Double?>(null, null, null)  // 3 hot cue (richiesta dell'utente 15/12)
    var loopAttivo by mutableStateOf(false)
    var loopInizio by mutableDoubleStateOf(0.0)
    var loopBattuta by mutableDoubleStateOf(0.0)  // battuta (della griglia) dove parte il loop
    var loopIndice by mutableIntStateOf(7)  // 4 battute
    var tabPad by mutableIntStateOf(0)  // 0 hot cue, 1 loop (la griglia sta nel pannello del tocco lungo sul BPM)
    val fx = StatoFx()  // accensione per deck; i knob sono uguali sui due deck (Controllore.fxKnob li copia)
    var dvs by mutableStateOf(false)  // il deck segue il vinile timecode

    // ------------------------------------------------------------------ griglia delle battute
    // Battuta "frazionaria": 0 = prima battuta, 1 = la seconda, 1,5 = a metà tra seconda e terza. Con la griglia
    // fissa è lineare nel tempo; con quella variabile segue le battute vere (tra due battute in proporzione).

    private val periodoFisso: Double get() = 60.0 / (if (bpm > 0) bpm else 120.0)

    /** In che battuta (frazionaria) cade il tempo `t` del brano (secondi). */
    fun battutaA(t: Double): Double {
        val b = battiti ?: return (t - primoBattito) / periodoFisso
        val n = b.size
        if (t < b[0]) return (t - b[0]) / (b[1] - b[0])
        if (t >= b[n - 1]) return (n - 1) + (t - b[n - 1]) / (b[n - 1] - b[n - 2])
        var i = java.util.Arrays.binarySearch(b, t)
        if (i < 0) i = -i - 2  // la battuta prima di t
        return i + (t - b[i]) / (b[i + 1] - b[i])
    }

    /** Istante (secondi del brano) della battuta frazionaria `x`. */
    fun tempoDellaBattuta(x: Double): Double {
        val b = battiti ?: return primoBattito + x * periodoFisso
        val n = b.size
        if (x <= 0.0) return b[0] + x * (b[1] - b[0])
        if (x >= n - 1) return b[n - 1] + (x - (n - 1)) * (b[n - 1] - b[n - 2])
        val i = x.toInt()
        return b[i] + (x - i) * (b[i + 1] - b[i])
    }

    /**
     * Durata di una battuta dove si trova la puntina (secondi del brano), in media su 16 battute come nel motore:
     * il BPM mostrato e il tempo degli effetti non ballano con le piccole imprecisioni delle singole battute.
     */
    val battitoSecondi: Double get() {
        val b = battiti ?: return periodoFisso
        val ultima = (b.size - 1).toDouble()
        val ampiezza = minOf(16.0, ultima)
        val da = (battutaA(posizione) - ampiezza / 2).coerceIn(0.0, ultima - ampiezza)
        return (tempoDellaBattuta(da + ampiezza) - tempoDellaBattuta(da)) / ampiezza
    }

    /** BPM del brano dove si trova la puntina (cambia lungo i brani col tempo variabile). */
    val bpmQui: Double get() = if (bpm > 0) 60.0 / battitoSecondi else 0.0

    /** BPM che si sentono davvero dove si trova la puntina (con il pitch): per i calcoli, cambia lungo i brani variabili. */
    val bpmEffettivi: Double get() = bpmQui * (1.0 + pitch)

    /** BPM da mostrare, come nei programmi da DJ: il BPM del brano (uno solo) per il pitch. Fermo finché non si
     *  tocca il pitch, anche sui brani a tempo variabile. */
    val bpmMostrati: Double get() = bpm * (1.0 + pitch)
}

/** I brani che la libreria mostra adesso (scheda, cartella e ricerca); vuota per l'elenco delle cartelle. */
fun braniVisibili(app: StatoApp): List<Brano> {
    val filtro = app.libCerca.trim()
    fun corrisponde(b: Brano) = filtro.isEmpty() || b.titolo.contains(filtro, true) || b.artista.contains(filtro, true) ||
        (app.bpmNoti[b.chiave]?.let { "%.0f".format(it).startsWith(filtro) } ?: false)
    return when (app.libScheda) {
        0 -> app.libreria
        1 -> {
            val c = app.libCartella
            val arch = app.libArchivio
            when {
                c == null -> emptyList()
                arch == null -> app.libreria.filter { it.archivio.isEmpty() && it.cartella == c }
                // nella chiavetta la ricerca guarda anche dentro le sottocartelle
                filtro.isNotEmpty() -> app.libreria.filter { it.archivio == arch && (c.isEmpty() || it.cartella == c || it.cartella.startsWith("$c/")) }
                else -> app.libreria.filter { it.archivio == arch && it.cartella == c }
            }
        }
        2 -> app.playlist.firstOrNull { it.nome == app.libPlaylist }?.brani(app.libreria)?.mapNotNull { it.second }?.distinct() ?: emptyList()
        else -> app.recenti.mapNotNull { id -> app.libreria.firstOrNull { it.id == id } }
    }.filter(::corrisponde).let { ordinati(it, app.libOrdine[app.libScheda], app.bpmNoti) }
}

/** `ordine`: 0 = com'è, ±1 titolo, ±2 artista, ±3 BPM (− = al contrario). Chi non ha artista o BPM va sempre in fondo. */
fun ordinati(brani: List<Brano>, ordine: Int, bpm: Map<String, Double>): List<Brano> {
    fun <T : Comparable<T>> per(valore: (Brano) -> T?): List<Brano> {
        val (con, senza) = brani.partition { valore(it) != null }
        return (if (ordine > 0) con.sortedBy { valore(it)!! } else con.sortedByDescending { valore(it)!! }) + senza
    }
    return when (abs(ordine)) {
        1 -> per { it.titolo.lowercase() }
        2 -> per { b -> b.artista.lowercase().ifEmpty { null } }
        3 -> per { bpm[it.chiave] }
        else -> brani
    }
}

/** Scheda Cartelle: gli archivi esterni (chiavette USB) presenti, ognuno una voce sola. */
fun archivi(libreria: List<Brano>): List<String> =
    libreria.map { it.archivio }.filter { it.isNotEmpty() }.distinct().sortedWith(String.CASE_INSENSITIVE_ORDER)

fun nomeArchivio(libreria: List<Brano>, archivio: String): String =
    libreria.firstOrNull { it.archivio == archivio }?.nomeArchivio?.ifEmpty { null } ?: "Archivio esterno"

/** Dentro un archivio: le sottocartelle dirette di `percorso` ("" = la radice). */
fun sottocartelle(libreria: List<Brano>, archivio: String, percorso: String): List<String> =
    libreria.asSequence().filter { it.archivio == archivio }.mapNotNull { b ->
        val resto = if (percorso.isEmpty()) b.cartella else b.cartella.takeIf { it.startsWith("$percorso/") }?.substring(percorso.length + 1)
        resto?.takeIf { it.isNotEmpty() }?.substringBefore('/')
    }.distinct().sortedWith(String.CASE_INSENSITIVE_ORDER).toList()

class StatoCanale {
    var gain by mutableFloatStateOf(0.5f)
    var alti by mutableFloatStateOf(0.5f)
    var medi by mutableFloatStateOf(0.5f)
    var bassi by mutableFloatStateOf(0.5f)
    var filtro by mutableFloatStateOf(0f)  // −1 passa-basso … +1 passa-alto
    var volume by mutableFloatStateOf(0.8f)
    var cuffia by mutableStateOf(false)  // pre-ascolto
}

class StatoMixer {
    val canale = listOf(StatoCanale(), StatoCanale())
    var crossfader by mutableFloatStateOf(0.5f)
    var curva by mutableIntStateOf(0)  // 0 taglio, 1 lineare, 2 morbida
    var inverti by mutableStateOf(false)
    var master by mutableFloatStateOf(0.8f)
    var livelloL by mutableFloatStateOf(0f)
    var livelloR by mutableFloatStateOf(0f)
    var limita by mutableStateOf(false)  // spia LIM: il limitatore del master sta abbassando
    var rec by mutableStateOf(false)
    var recSecondi by mutableDoubleStateOf(0.0)
    var tab by mutableIntStateOf(0)  // 0 mixer, 1 fx, 2 sampler (non in One Deck)
    var mixCuffie by mutableFloatStateOf(0f)  // 0 solo pre-ascolto … 1 solo master
    var volumeCuffie by mutableFloatStateOf(0.8f)
}

class Opzioni {
    var frizione by mutableFloatStateOf(0.35f)
    var avvio by mutableFloatStateOf(0.15f)
    var frenata by mutableFloatStateOf(0.40f)
    var sensibilita by mutableFloatStateOf(1.0f)  // 1 = un giro di dito = un giro di vinile a 33⅓
    var escursione by mutableIntStateOf(8)  // pitch ±8, ±16, ±50 %
    var autogain by mutableStateOf(false)  // tutti i brani allo stesso volume
    var usbDiretto by mutableStateOf(false)  // collegamento USB diretto (la scheda senza Android)
    var unDeck by mutableStateOf(false)   // One Deck: deck A + campionatore al posto del deck B
    var cuffie by mutableStateOf(false)   // scheda a 4 uscite in uso (scelta salvata): pre-ascolto o mixer esterno
    var mixerEsterno by mutableStateOf(false)  // uscite 3-4: deck B (mixer esterno) invece delle cuffie
    var schedaUscita by mutableStateOf<String?>(null)  // nome della scheda a 4 uscite scelta (null = la prima)
    var schedeUscita by mutableStateOf<List<SchedaAudio>>(emptyList())  // quelle collegate (non salvate)
}

/** Modi dei pad del campionatore (stesso ordine di ModoPad in engine/Campionatore.h). */
val MODI_PAD = listOf("UNA VOLTA", "LOOP", "TIENI")
val SIMBOLI_MODO = listOf("1×", "∞", "TIENI")

class StatoPad {
    var brano by mutableStateOf<Brano?>(null)
    var bpm by mutableDoubleStateOf(0.0)
    var modo by mutableIntStateOf(0)
    var suona by mutableStateOf(false)
    var avanzamento by mutableFloatStateOf(0f)
    var caricamento by mutableStateOf<Float?>(null)
    // EDIT: il pad suona da `inizio` a `fine` secondi (fine 0 = fino alla fine del suono)
    var inizio by mutableFloatStateOf(0f)
    var fine by mutableFloatStateOf(0f)
    var durata by mutableDoubleStateOf(0.0)
    var waveform by mutableStateOf<Waveform?>(null)
    var primo by mutableDoubleStateOf(0.0)       // primo battito del suono (secondi): la griglia dell'EDIT
    var aTempo by mutableStateOf(false)          // parte sulla battuta del deck e va ai suoi BPM
}

/** EDIT: passo della griglia (secondi) con righe distanti almeno `minimo` secondi: 1/4, 1/2, 1, 4, 16, 64 battiti. */
fun passoGriglia(bpm: Double, minimo: Double): Double {
    val battito = 60.0 / bpm
    return doubleArrayOf(0.25, 0.5, 1.0, 4.0, 16.0, 64.0).map { it * battito }.firstOrNull { it >= minimo } ?: (64.0 * battito)
}

/** EDIT: la riga della griglia più vicina a `t` se è entro `soglia` (aggancio magnetico), altrimenti `t`. */
fun agganciaGriglia(t: Double, primo: Double, passo: Double, soglia: Double): Double {
    val riga = primo + kotlin.math.round((t - primo) / passo) * passo
    return if (riga >= 0.0 && kotlin.math.abs(riga - t) <= soglia) riga else t
}

/** EDIT: la riga dopo (`verso` 1) o prima (−1) di `t`. */
fun rigaAccanto(t: Double, primo: Double, passo: Double, verso: Int): Double {
    val k = (t - primo) / passo
    val n = if (verso > 0) kotlin.math.floor(k + 1e-6) + 1 else kotlin.math.ceil(k - 1e-6) - 1
    return maxOf(0.0, primo + n * passo)
}

class StatoCampionatore {
    val pad = List(8) { StatoPad() }
    var modifica by mutableStateOf(false)    // tocco su un pad = menu (cambia suono, modo, togli) invece di suonare
    var scegliPer by mutableStateOf<Int?>(null)  // pad per cui è aperta la libreria
    var menu by mutableStateOf<Int?>(null)       // pad di cui è aperto il menu
    var edit by mutableStateOf<Int?>(null)       // pad di cui è aperto EDIT (taglio di inizio e fine)
    var griglia by mutableStateOf(true)          // EDIT: le maniglie si agganciano alla griglia (spento = libero)
    var volume by mutableFloatStateOf(1f)        // fuori da One Deck (in One Deck c'è il fader del canale B)
}

/** Una scheda audio con ingressi (per il DVS). */
/** `canali`: quanti ne dichiara Android (0 = non dichiarati). */
data class SchedaAudio(val id: Int, val nome: String, val canali: Int, val usb: Boolean)

fun coppieDi(canali: Int) = if (canali <= 0) 4 else maxOf(1, canali / 2)

/** "1-2", "3-4", … per la coppia di canali `i`. */
fun testoCoppia(i: Int) = "${2 * i + 1}-${2 * i + 2}"

// Serato = tipo 0 del motore (il lato B lo riconosce da solo), Traktor = tipo 3 (MK2; l'MK1 non si usa).
val TIPI_TIMECODE = listOf("Serato", "Traktor")
val TIPO_MOTORE_TIMECODE = intArrayOf(0, 3)

/** Tipo salvato prima (motore: 0 Serato A, 1 MK1, 2 MixVibes, 3 MK2, 4 Serato B) → Serato o Traktor. */
fun famigliaTimecode(salvato: Int): Int = if (salvato == 1 || salvato == 3) 1 else 0

class StatoDvs {
    var schede by mutableStateOf<List<SchedaAudio>>(emptyList())
    var scheda by mutableStateOf<SchedaAudio?>(null)  // quella aperta (o da aprire)
    var aperto by mutableStateOf(false)
    var coppia by mutableIntStateOf(0)    // giradischi 1 (deck A, o tutti i deck con un giradischi): 0 = ingressi 1-2, 1 = 3-4, …
    var coppiaB by mutableIntStateOf(-1)  // giradischi 2 (deck B): coppia di ingressi, -1 = nessuno
    var dueInUso by mutableStateOf(false)  // giradischi 2 scelto e la scheda l'ha davvero aperto
    var inUso by mutableIntStateOf(0)      // coppie aperte davvero (la scheda può averne meno di quelle scelte)
    var inUsoB by mutableIntStateOf(-1)
    var giradischi by mutableIntStateOf(0)  // con due giradischi: quello mostrato nella taratura (e che si calibra)
    var guadagnoDb by mutableFloatStateOf(0f)
    var tipo by mutableIntStateOf(0)
    var giri45 by mutableStateOf(false)
    var tipoB by mutableIntStateOf(0)  // giradischi 2: può avere un disco di un altro tipo
    var giri45B by mutableStateOf(false)
    var inizio by mutableDoubleStateOf(0.0)   // punto 0: secondi del disco dove comincia il brano (giradischi 1)
    var inizioB by mutableDoubleStateOf(0.0)
    var assoluta by mutableStateOf(false)
    var sensibilita by mutableFloatStateOf(0.45f)
    var protezione by mutableStateOf(true)
    var tempoVinile by mutableStateOf(false)  // false = il tempo lo dà l'app (pitch / SYNC), true = il vinile
    // letture dal motore
    var qualita by mutableFloatStateOf(0f)
    var velocita by mutableFloatStateOf(0f)
    var posizione by mutableDoubleStateOf(-1e9)  // < -1e8 = non letta (col Punto 0 può essere negativa)
    var livello by mutableFloatStateOf(0f)
    var calibrato by mutableStateOf(false)
    var invertiti by mutableStateOf(false)
    val scope = FloatArray(2 * PUNTI_SCOPE)

    /** Ingressi della scheda scelta (o della prima USB), come li dichiara Android: 0 = non dichiarati. */
    val ingressiScheda: Int
        get() = (schede.firstOrNull { s -> scheda?.let { it.id == s.id || it.nome == s.nome } == true } ?: schede.firstOrNull { it.usb })?.canali ?: 0

    /** Coppie stereo di ingressi tra cui scegliere (scheda che non li dichiara: se ne propongono 4). */
    val coppie: Int get() = coppieDi(ingressiScheda)
    var versioneScope by mutableIntStateOf(0)  // cambia a ogni lettura: lo scope si ridisegna

    companion object {
        const val PUNTI_SCOPE = 256
    }
}

class StatoApp {
    // libreria unica per i due deck (una finestra; il brano va nel deck col tasto A / B)
    var grigliaDeck by mutableIntStateOf(-1)  // pannello della griglia aperto per questo deck (tocco lungo sul BPM), -1 = chiuso
    var libreriaAperta by mutableStateOf(false)
    var libCerca by mutableStateOf("")
    var libScheda by mutableIntStateOf(0)  // 0 tutti, 1 cartelle, 2 playlist, 3 recenti
    var libCartella by mutableStateOf<String?>(null)
    var libPlaylist by mutableStateOf<String?>(null)  // playlist aperta (null = l'elenco delle playlist)
    val libOrdine = mutableStateListOf(0, 0, 0, 0)  // ordine di ogni scheda, vedi ordinati()
    var playlist by mutableStateOf<List<Playlist>>(emptyList())
    var libArchivio by mutableStateOf<String?>(null)  // dentro una chiavetta USB (libCartella = percorso, "" = radice)
    var libSelezione by mutableIntStateOf(0)  // riga scelta col controller MIDI
    var libSeguita = 0  // ultima riga scelta a cui l'elenco si è spostato
    val libListe = HashMap<String, LazyListState>()  // posizione di scorrimento di ogni elenco
    var usati by mutableStateOf<Set<Long>>(emptySet())  // id dei brani suonati in questa sessione
    var menuDvs by mutableStateOf(false)  // telefono: finestrella REC · OPZIONI sotto il tasto DVS
    val campionatore = StatoCampionatore()
    var cuffieAttive by mutableStateOf(false)  // uscita aperta a 4 canali sulla scheda
    val mixerEsternoAttivo get() = opzioni.mixerEsterno && cuffieAttive
    val midi = StatoMidi()
    val dvs = StatoDvs()
    val deck = listOf(StatoDeck(0), StatoDeck(1))
    val mixer = StatoMixer()
    var filtroFx by mutableFloatStateOf(0f)  // filtro unico di tutti gli effetti, −1…+1 (hzFiltroFx)
    val opzioni = Opzioni()
    var opzioniAperte by mutableStateOf(false)
    var schedaOpzioni by mutableIntStateOf(0)  // 0 generale, 1 audio, 2 midi, 3 dvs
    var zoomSecondi by mutableFloatStateOf(6f)  // secondi visibili nelle waveform (telefono: un terzo, vedi Onde); 1,5…60
    var zoomDeck by mutableIntStateOf(-1)  // telefono: finestra dello zoom aperta accanto all'onda di questo deck, -1 = chiusa
    var messaggio by mutableStateOf<String?>(null)
    var diagnostica by mutableStateOf("")

    var libreria by mutableStateOf<List<Brano>>(emptyList())
    var permessoLibreria by mutableStateOf(false)
    var bpmNoti by mutableStateOf<Map<String, Double>>(emptyMap())  // chiave del brano → BPM già analizzati
    var recenti by mutableStateOf<List<Long>>(emptyList())  // id dei brani caricati, il più recente prima
}
