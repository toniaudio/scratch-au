package com.toniaudio.djaaay

import android.net.Uri
import kotlin.math.exp
import kotlin.math.sin

/** Ponte finto: ricorda i comandi e restituisce uno stato fisso. */
class PonteFinto : Ponte {
    data class Comando(val deck: Int, val tipo: Int, val a: Double, val b: Double)

    val comandi = mutableListOf<Comando>()
    val deck = mutableMapOf<Pair<Int, Int>, Float>()
    val mixer = mutableMapOf<Pair<Int, Int>, Float>()
    val fx = mutableMapOf<Triple<Int, Int, Int>, Float>()  // (deck, parametro, tipo) → valore
    val istantanea = DoubleArray(42).also { it[36] = 2.0; it[37] = -1.0; it[38] = -1.0; it[41] = 1.0 }
    val campioni = mutableListOf<Triple<Int, Int, Int>>()  // (tipo, pad, valore)

    override fun comando(deck: Int, tipo: Int, a: Double, b: Double) {
        comandi += Comando(deck, tipo, a, b)
    }

    override fun impostaDeck(deck: Int, parametro: Int, valore: Float) {
        this.deck[deck to parametro] = valore
    }

    val griglie = mutableMapOf<Int, Triple<Double, Double, DoubleArray?>>()  // deck → (periodo, primo, battiti)
    override fun griglia(deck: Int, periodo: Double, primo: Double, battiti: DoubleArray?) {
        griglie[deck] = Triple(periodo, primo, battiti)
    }

    override fun impostaMixer(parametro: Int, canale: Int, valore: Float) {
        mixer[parametro to canale] = valore
    }

    override fun impostaFx(deck: Int, parametro: Int, tipo: Int, valore: Float) {
        fx[Triple(deck, parametro, tipo)] = valore
    }

    val dvs = mutableMapOf<Int, Float>()
    val istantaneaDvs = FloatArray(8 + 2 * StatoDvs.PUNTI_SCOPE)

    override fun campionatore(tipo: Int, pad: Int, valore: Int) {
        campioni += Triple(tipo, pad, valore)
    }

    val tagli = mutableMapOf<Int, Pair<Float, Float>>()
    override fun taglioCampione(pad: Int, inizio: Float, fine: Float) {
        tagli[pad] = inizio to fine
    }

    val tempi = mutableMapOf<Int, Pair<Boolean, Float>>()
    override fun tempoCampione(pad: Int, aTempo: Boolean, bpm: Float) {
        tempi[pad] = aTempo to bpm
    }

    override fun impostaDvs(parametro: Int, valore: Float) {
        dvs[parametro] = valore
    }

    var giradischiLetto = -1
    override fun statoDvs(dest: FloatArray, giradischi: Int) {
        giradischiLetto = giradischi
        istantaneaDvs.copyInto(dest)
    }

    override fun stato(dest: DoubleArray) { istantanea.copyInto(dest) }
}

class PiattaformaFinta(var brani: List<Brano> = emptyList()) : Piattaforma {
    val preferenze = mutableMapOf<String, String>()
    val mappature = linkedMapOf<String, String>()  // la cartella delle mappature
    override fun leggiMappature() = mappature.toList()
    override fun scriviMappatura(nome: String, testo: String?): Boolean {
        if (testo == null) mappature.remove(nome) else mappature[nome] = testo
        return true
    }
    var caricati = mutableListOf<Pair<Long, Int>>()
    var rec = false

    override fun haPermessoLibreria() = true
    override fun chiediPermessoLibreria() {}
    override suspend fun leggiLibreria() = brani
    var pausaInizio: kotlinx.coroutines.CompletableDeferred<Unit>? = null  // ferma il caricamento prima del primo pezzo
    var pausa: kotlinx.coroutines.CompletableDeferred<Unit>? = null  // ferma il caricamento dopo l'inizio
    /** Come quella vera: prima l'inizio (senza BPM), poi a metà, poi la fine. */
    override suspend fun carica(brano: Brano, aggiorna: (BranoCaricato) -> Unit) {
        val durata = brano.durataMs / 1000.0
        val wf = waveformFinta(durata, 98.0, 0.37, 0)
        pausaInizio?.await()
        aggiorna(BranoCaricato(brano.id, 0.0, 0.0, durata, wf, 0.1f, false))
        pausa?.await()
        aggiorna(BranoCaricato(brano.id, 0.0, 0.0, durata, wf, 0.5f, false))
        aggiorna(BranoCaricato(brano.id, 98.0, 0.37, durata, wf, 1f, true))
    }
    override fun mettiNelDeck(caricato: BranoCaricato, deck: Int) {
        caricati += caricato.handle to deck
    }
    var permessoIngresso = true
    var schede = listOf(SchedaAudio(7, "Behringer UMC404HD", 4, true))
    var ingressoAperto: Pair<Int, Int>? = null  // scheda e coppia del giradischi 1
    var coppiaB = -1                             // coppia del giradischi 2 aperta
    var erroreIngresso = ""
    override fun haPermessoIngresso() = permessoIngresso
    override fun chiediPermessoIngresso() {}
    override fun schedeIngresso() = schede
    var motivoChiusura = ""
    override fun erroreIngresso() = motivoChiusura
    var aperture = 0  // quante volte si è aperto l'ingresso
    var erroreDue = ""  // errore solo aprendo anche il giradischi 2 (la scheda non apre quegli ingressi)
    override fun apriIngresso(id: Int, canali: Int, a: Int, b: Int): String {
        val e = if (b >= 0 && erroreDue.isNotEmpty()) erroreDue else erroreIngresso
        if (e.isEmpty()) {
            aperture++
            ingressoAperto = id to a
            coppiaB = b
        }
        return e
    }
    override fun chiudiIngresso() {
        ingressoAperto = null
    }
    var schedeUscita = listOf(SchedaAudio(9, "Behringer UMC404HD", 4, true))
    var cuffie: Pair<Boolean, Int>? = null
    val nelCampionatore = mutableListOf<Pair<Long, Int>>()
    override fun schedeUscita() = schedeUscita
    override fun apriCuffie(attiva: Boolean, id: Int): String {
        cuffie = attiva to id
        return ""
    }
    override fun mettiNelCampionatore(caricato: BranoCaricato, pad: Int) {
        nelCampionatore += caricato.handle to pad
    }
    var esportato: Pair<String, String>? = null
    var sceltaFile = false
    override fun esportaFile(nomeFile: String, testo: String) {
        esportato = nomeFile to testo
    }
    override fun scegliFile() {
        sceltaFile = true
    }
    override fun avviaRec(): String? = "WAXO-prova.wav".also { rec = true }
    override fun fermaRec() {
        rec = false
    }
    var usbDiretto = 0
    var erroreUsb = ""
    override fun apriUsbDiretto(nome: String, esito: (String) -> Unit) {
        if (erroreUsb.isEmpty()) usbDiretto = 1
        esito(erroreUsb)
    }
    override fun chiudiUsbDiretto() {
        usbDiretto = 0
    }
    override fun statoUsbDiretto() = usbDiretto
    override fun diagnostica() = "Frequenza: 48000 Hz\nBuffer: 192 frame (2 × 96) = 4,0 ms\nRitardo totale stimato: 21 ms\n" +
        "Interruzioni del suono: 0\nCarico audio: 6% (picco 11%)\nModo: AAudio, esclusivo\nKeylock deck A: spento\nREC: spenta"
    override fun leggiPreferenza(chiave: String) = preferenze[chiave]
    override fun salvaPreferenza(chiave: String, valore: String) {
        preferenze[chiave] = valore
    }
}

fun branoFinto(id: Long, titolo: String, artista: String, secondi: Int, cartella: String = "Music") = Brano(
    id, Uri.parse("content://media/external/audio/media/$id"), titolo, artista, secondi * 1000L, cartella, 1_000_000L + id, 1_700_000_000L,
)

/** Waveform finta con cassa, rullante e charleston a tempo, simile a quella vera (stessi livelli di zoom). */
fun waveformFinta(secondi: Double, bpm: Double, primo: Double, seme: Int, frequenza: Int = 44100): Waveform {
    val colonne = (secondi * frequenza / 64).toInt()
    val base = ByteArray(colonne * 3)
    val battito = 60.0 / bpm
    var caso = 12345 + seme * 777
    fun rnd(): Double {
        caso = caso * 1103515245 + 12345
        return ((caso ushr 8) and 0xFFFF) / 65535.0
    }
    for (c in 0 until colonne) {
        val t = c * 64.0 / frequenza
        val fase = ((t - primo) % battito + battito) % battito
        val mezzo = ((t - primo) % (battito / 2) + battito / 2) % (battito / 2)
        val cassa = exp(-fase * 18)
        val charleston = exp(-mezzo * 40) * 0.5
        val sezione = 0.75 + 0.25 * sin(t / 7.0)
        val b = (0.25 + 0.75 * cassa) * (0.8 + 0.2 * rnd()) * sezione
        val m = (0.3 + 0.35 * rnd()) * (0.7 + 0.3 * sin(t * 1.3)) * sezione
        val a = (0.15 + charleston) * (0.6 + 0.4 * rnd()) * sezione
        base[c] = (kotlin.math.sqrt(b.coerceIn(0.0, 1.0)) * 255).toInt().toByte()
        base[colonne + c] = (kotlin.math.sqrt(m.coerceIn(0.0, 1.0)) * 255).toInt().toByte()
        base[2 * colonne + c] = (kotlin.math.sqrt(a.coerceIn(0.0, 1.0)) * 255).toInt().toByte()
    }
    val livelli = mutableListOf(base)
    while (livelli.last().size / 3 > 256) {
        val prima = livelli.last()
        val n = prima.size / 3
        val m = (n + 1) / 2
        val l = ByteArray(m * 3)
        for (banda in 0 until 3) for (i in 0 until m) {
            val x = prima[banda * n + 2 * i].toInt() and 0xFF
            val y = prima[banda * n + minOf(2 * i + 1, n - 1)].toInt() and 0xFF
            l[banda * m + i] = maxOf(x, y).toByte()
        }
        livelli += l
    }
    return Waveform(livelli, frequenza)
}
