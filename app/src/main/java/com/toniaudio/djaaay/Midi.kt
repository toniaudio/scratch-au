package com.toniaudio.djaaay

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue

/** Tutti i comandi assegnabili a un controllo MIDI. `continuo` = manopola/fader (valore 0…127), altrimenti tasto. */
enum class AzioneMidi(val nome: String, val perDeck: Boolean, val continuo: Boolean) {
    CROSSFADER("Crossfader", false, true),
    SHIFT("Shift (seconda funzione dei comandi)", false, false),
    CURVA("Curva crossfader", false, false),
    MASTER("Master", false, true),
    VOLUME("Volume", true, true),
    GAIN("Gain", true, true),
    ALTI("EQ HI", true, true),
    MEDI("EQ MID", true, true),
    BASSI("EQ LOW", true, true),
    FILTRO("Filtro", true, true),
    PLAY("Play", true, false),
    CUE("Cue", true, false),
    SYNC("Sync", true, false),
    KEY("Key", true, false),
    DVS("DVS", true, false),
    SLIP("Slip", true, false),
    QUANTIZE("Quantize", true, false),
    PITCH("Pitch", true, true),
    PITCH_MENO("Pitch bend −", true, false),
    PITCH_PIU("Pitch bend +", true, false),
    PITCH_GIU("Pitch −0,1%", true, false),
    PITCH_SU("Pitch +0,1%", true, false),
    JOG("Jog (gira)", true, true),
    JOG_TOCCO("Jog (tocco sopra = scratch)", true, false),
    HOT_CUE_1("Hot cue 1", true, false),
    HOT_CUE_2("Hot cue 2", true, false),
    HOT_CUE_3("Hot cue 3", true, false),
    CANCELLA_CUE_1("Cancella hot cue 1", true, false),
    CANCELLA_CUE_2("Cancella hot cue 2", true, false),
    CANCELLA_CUE_3("Cancella hot cue 3", true, false),
    LOOP("Loop on/off", true, false),
    LOOP_MEZZO("Loop ◀ (dimezza)", true, false),
    LOOP_DOPPIO("Loop ▶ (raddoppia)", true, false),
    LOOP_MANOPOLA("Loop lunghezza", true, true),
    FX_ON("FX scelto (tocco = acceso/spento, tenuto = finché premuto)", true, false),
    FX_HOLD("FX hold", true, false),
    FX_SCELTA("FX: scegli effetto", true, true),
    // tasti degli effetti: tocco = acceso/spento (con la coda), tenuto = suona finché premuto.
    // I nomi delle voci restano (FX_DUB = TAPE): le assegnazioni salvate usano il nome.
    FX_ECHO("Beat Echo (tocco = acceso/spento, tenuto = finché premuto)", true, false),
    FX_DUB("Tape Echo (tocco = acceso/spento, tenuto = finché premuto)", true, false),
    FX_REVERB("Reverb (tocco = acceso/spento, tenuto = finché premuto)", true, false),
    FX_ROLL("Slip Roll (tocco = acceso/spento, tenuto = finché premuto)", true, false),
    FX_ECHO_1("Beat Echo · knob 1 (dry/wet)", false, true),
    FX_ECHO_2("Beat Echo · knob 2 (tempo 1/8…1/1)", false, true),
    FX_TAPE_1("Tape Echo · knob 1 (quantità: livello + feedback)", false, true),
    FX_TAPE_2("Tape Echo · knob 2 (tempo 10…1000 ms)", false, true),
    FX_REVERB_1("Reverb · knob 1 (dry/wet)", false, true),
    FX_REVERB_2("Reverb · knob 2 (da stanza ad ampia)", false, true),
    FX_ROLL_1("Slip Roll · knob 1 (dry/wet)", false, true),
    FX_ROLL_2("Slip Roll · knob 2 (tono ±12 st, centro = normale)", false, true),
    FX_DRY_WET("FX scelto · knob 1", true, true),
    FX_PARAM1("FX scelto · knob 2", true, true),
    FX_PARAM2("FX scelto · damp (reverb) / al contrario (roll)", true, true),
    FX_TEMPO("Slip Roll · lunghezza (1/32…1/1)", false, true),
    FX_FILTRO("FX · filtro (sotto / spento / sopra)", false, true),
    LIB_APRI("Libreria apri/chiudi", false, false),
    LIB_SU("Libreria su", false, false),
    LIB_GIU("Libreria giù", false, false),
    LIB_SCORRI("Libreria scorri", false, true),
    LIB_CARICA("Libreria carica nel deck", true, false),
    CUFFIA("Cuffia (pre-ascolto)", true, false),
    MIX_CUFFIE("Cuffie CUE/MASTER", false, true),
    VOLUME_CUFFIE("Volume cuffie", false, true),
    CAMPIONE_1("Campionatore pad 1", false, false),
    CAMPIONE_2("Campionatore pad 2", false, false),
    CAMPIONE_3("Campionatore pad 3", false, false),
    CAMPIONE_4("Campionatore pad 4", false, false),
    CAMPIONE_5("Campionatore pad 5", false, false),
    CAMPIONE_6("Campionatore pad 6", false, false),
    CAMPIONE_7("Campionatore pad 7", false, false),
    CAMPIONE_8("Campionatore pad 8", false, false),
}

val AZIONI_CAMPIONE = listOf(
    AzioneMidi.CAMPIONE_1, AzioneMidi.CAMPIONE_2, AzioneMidi.CAMPIONE_3, AzioneMidi.CAMPIONE_4,
    AzioneMidi.CAMPIONE_5, AzioneMidi.CAMPIONE_6, AzioneMidi.CAMPIONE_7, AzioneMidi.CAMPIONE_8,
)

val AZIONI_HOT_CUE = listOf(AzioneMidi.HOT_CUE_1, AzioneMidi.HOT_CUE_2, AzioneMidi.HOT_CUE_3)  // 3 hot cue (15/12)
val AZIONI_CANCELLA_CUE = listOf(AzioneMidi.CANCELLA_CUE_1, AzioneMidi.CANCELLA_CUE_2, AzioneMidi.CANCELLA_CUE_3)
val AZIONI_PAD_FX = listOf(AzioneMidi.FX_ECHO, AzioneMidi.FX_DUB, AzioneMidi.FX_REVERB, AzioneMidi.FX_ROLL)

/** I due knob di ogni effetto: indice = effetto × 2 + knob. */
val AZIONI_KNOB_FX = listOf(
    AzioneMidi.FX_ECHO_1, AzioneMidi.FX_ECHO_2, AzioneMidi.FX_TAPE_1, AzioneMidi.FX_TAPE_2,
    AzioneMidi.FX_REVERB_1, AzioneMidi.FX_REVERB_2, AzioneMidi.FX_ROLL_1, AzioneMidi.FX_ROLL_2,
)

/**
 * Un controllo del controller: CC o nota, su un canale (0…15), di un controller (nome; "" = qualsiasi, le
 * assegnazioni fatte prima che si potessero usare più controller insieme).
 */
data class SorgenteMidi(val nota: Boolean, val canale: Int, val numero: Int, val controller: String = "") {
    val testo: String get() = "${if (nota) "Nota" else "CC"} $numero · ch ${canale + 1}"
    fun codice() = "${if (nota) 'N' else 'C'}$canale.$numero" + if (controller.isEmpty()) "" else "@$controller"

    /** Il messaggio `m` arriva da questo controllo (una sorgente senza controller vale per tutti). */
    fun corrisponde(m: SorgenteMidi) = this == m || (controller.isEmpty() && this == m.copy(controller = ""))

    companion object {
        fun daCodice(codice: String): SorgenteMidi? {
            val s = codice.substringBefore('@')
            val controller = codice.substringAfter('@', "")
            return base(s)?.copy(controller = controller)
        }

        private fun base(s: String): SorgenteMidi? {
            if (s.length < 4) return null
            val parti = s.substring(1).split('.')
            val canale = parti.getOrNull(0)?.toIntOrNull() ?: return null
            val numero = parti.getOrNull(1)?.toIntOrNull() ?: return null
            if (canale !in 0..15 || numero !in 0..127) return null
            return when (s[0]) {
                'N' -> SorgenteMidi(true, canale, numero)
                'C' -> SorgenteMidi(false, canale, numero)
                else -> null
            }
        }
    }
}

/** Che controllo è, capito dal segnale che manda (si vede tra parentesi nell'elenco delle assegnazioni). */
enum class TipoControllo(val nome: String) { TASTO("tasto"), MANOPOLA("manopola / fader"), ENCODER("encoder") }

/** Voci delle versioni di prima diventate una sola (il tipo di controllo decide come si comporta). */
val AZIONI_VECCHIE = mapOf(
    "CROSSFADER_MANOPOLA" to (AzioneMidi.CROSSFADER to TipoControllo.ENCODER),
    "FX_SUCCESSIVO" to (AzioneMidi.FX_SCELTA to TipoControllo.TASTO),
    // libreria unica (13/12): "scorri la libreria aperta" = scorri, "carica nella libreria aperta" = carica nel deck A
    "LIB_NAVIGA" to (AzioneMidi.LIB_SCORRI to TipoControllo.ENCODER),
    "LIB_CARICA_APERTA" to (AzioneMidi.LIB_CARICA to TipoControllo.TASTO),
)

/**
 * Tipo di controllo dopo un messaggio (`prima` = valore precedente, `attuale` = tipo già capito).
 * Nota = tasto. CC: lo stesso valore ripetuto = encoder (manda sempre "un passo avanti/indietro"; resta encoder);
 * solo 0 e 127 alternati = tasto; altri valori che cambiano = manopola o fader. Un primo valore solo 0/127 non basta.
 */
fun tipoDaSegnale(nota: Boolean, valore: Int, prima: Int?, attuale: TipoControllo?): TipoControllo? = when {
    nota -> TipoControllo.TASTO
    attuale == TipoControllo.ENCODER -> attuale
    prima == null -> if (valore in 1..126) attuale ?: TipoControllo.MANOPOLA else attuale
    // un tasto che manda solo 127 a ogni pressione resta tasto
    valore == prima -> if (valore == 0 || (valore == 127 && attuale == TipoControllo.TASTO)) attuale else TipoControllo.ENCODER
    // solo 0 e 127: tasto (una manopola già vista resta manopola anche se va da un capo all'altro)
    (valore == 0 || valore == 127) && (prima == 0 || prima == 127) -> if (attuale == TipoControllo.MANOPOLA) attuale else TipoControllo.TASTO
    else -> TipoControllo.MANOPOLA
}

/** `shift` = vale solo con il tasto SHIFT del controller tenuto premuto. */
data class Assegnazione(val sorgente: SorgenteMidi, val azione: AzioneMidi, val deck: Int, val shift: Boolean = false) {
    val nomeComando: String
        get() = (if (shift) "SHIFT + " else "") +
            if (azione.perDeck) "${azione.nome} ${if (deck == 0) "A" else "B"}" else azione.nome
}

/** Un messaggio ricevuto: per una nota `valore` è la velocity (note off = 0). */
data class MessaggioMidi(val sorgente: SorgenteMidi, val valore: Int)

/**
 * Legge i byte MIDI che arrivano dal controller (anche a pezzi, con "running status") e restituisce
 * solo note e CC; il resto (clock, sysex, pitch bend…) viene saltato.
 */
class LettoreMidi(private val controller: String = "") {
    private var stato = 0
    private val dati = IntArray(2)
    private var quanti = 0
    private var sysex = false

    fun leggi(byte: ByteArray, inizio: Int, conta: Int, esito: (MessaggioMidi) -> Unit) {
        for (i in inizio until inizio + conta) {
            val b = byte[i].toInt() and 0xFF
            when {
                b >= 0xF8 -> Unit  // tempo reale (clock…): può arrivare in mezzo a un messaggio
                b == 0xF0 -> { sysex = true; stato = 0 }
                b == 0xF7 -> sysex = false
                b >= 0xF0 -> { stato = 0; sysex = false }  // messaggi di sistema: interrompono il running status
                b >= 0x80 -> { sysex = false; stato = b; quanti = 0 }
                sysex || stato == 0 -> Unit
                else -> {
                    dati[quanti++] = b
                    val servono = if ((stato and 0xF0) == 0xC0 || (stato and 0xF0) == 0xD0) 1 else 2
                    if (quanti == servono) {
                        quanti = 0
                        val canale = stato and 0x0F
                        when (stato and 0xF0) {
                            0x90 -> esito(MessaggioMidi(SorgenteMidi(true, canale, dati[0], controller), dati[1]))
                            0x80 -> esito(MessaggioMidi(SorgenteMidi(true, canale, dati[0], controller), 0))
                            0xB0 -> esito(MessaggioMidi(SorgenteMidi(false, canale, dati[0], controller), dati[1]))
                        }
                    }
                }
            }
        }
    }
}

/**
 * Configurazione guidata completa (es. Zomo MC-1000): tutti i comandi dei due deck e del mixer, uno alla volta.
 * Quello che il controller non ha si salta. I LED dei tasti si accendono mandando al controller lo stesso
 * messaggio del tasto (127 acceso, 0 spento), come fa la maggior parte dei controller DJ.
 */
val PROCEDURA_COMPLETA: List<Pair<AzioneMidi, Int>> = buildList {
    for (d in 0..1) {
        for (a in listOf(
            AzioneMidi.PLAY, AzioneMidi.CUE, AzioneMidi.SYNC, AzioneMidi.KEY,
            AzioneMidi.JOG, AzioneMidi.JOG_TOCCO, AzioneMidi.PITCH, AzioneMidi.PITCH_MENO, AzioneMidi.PITCH_PIU,
            AzioneMidi.HOT_CUE_1, AzioneMidi.HOT_CUE_2, AzioneMidi.HOT_CUE_3,
            AzioneMidi.LOOP, AzioneMidi.LOOP_MEZZO, AzioneMidi.LOOP_DOPPIO,
            // ogni effetto: tasto, knob 1, knob 2
            AzioneMidi.FX_ECHO, AzioneMidi.FX_ECHO_1, AzioneMidi.FX_ECHO_2,
            AzioneMidi.FX_DUB, AzioneMidi.FX_TAPE_1, AzioneMidi.FX_TAPE_2,
            AzioneMidi.FX_REVERB, AzioneMidi.FX_REVERB_1, AzioneMidi.FX_REVERB_2,
            AzioneMidi.FX_ROLL, AzioneMidi.FX_ROLL_1, AzioneMidi.FX_ROLL_2,
            AzioneMidi.FX_FILTRO, AzioneMidi.FX_HOLD,
            AzioneMidi.VOLUME, AzioneMidi.GAIN, AzioneMidi.ALTI, AzioneMidi.MEDI, AzioneMidi.BASSI,
            AzioneMidi.FILTRO, AzioneMidi.CUFFIA, AzioneMidi.LIB_CARICA,
        )) if (a.perDeck || d == 0) add(a to (if (a.perDeck) d else 0))  // i knob FX sono comuni: una volta sola
    }
    for (a in listOf(
        AzioneMidi.CROSSFADER, AzioneMidi.CURVA, AzioneMidi.MASTER, AzioneMidi.MIX_CUFFIE, AzioneMidi.VOLUME_CUFFIE,
        AzioneMidi.LIB_APRI, AzioneMidi.LIB_SCORRI, AzioneMidi.LIB_SU, AzioneMidi.LIB_GIU,
    ))
        add(a to 0)
}

/** Messaggio per accendere (127) o spegnere (0) il LED di un tasto: lo stesso messaggio che il tasto manda. */
fun messaggioLed(s: SorgenteMidi, acceso: Boolean): ByteArray =
    byteArrayOf(((if (s.nota) 0x90 else 0xB0) or s.canale).toByte(), s.numero.toByte(), (if (acceso) 127 else 0).toByte())

/**
 * Passi di un jog (o encoder) che manda valori relativi. Due codifiche diffuse: 1…63 avanti / 127…65 indietro,
 * oppure 65… avanti / 63… indietro (centro 64). `centrato` si decide dal primo valore ricevuto.
 */
fun passiJog(valore: Int, centrato: Boolean): Int =
    if (centrato) valore - 64 else if (valore < 64) valore else valore - 128

class StatoMidi {
    var dispositivo by mutableStateOf<String?>(null)  // nome del controller collegato
    val assegnazioni = mutableStateListOf<Assegnazione>()
    var learn by mutableStateOf(false)                // LEARN sulla schermata principale
    var bersaglio by mutableStateOf<Pair<AzioneMidi, Int>?>(null)  // comando che aspetta un controllo
    var procedura by mutableStateOf<List<Pair<AzioneMidi, Int>>?>(null)
    var passo by mutableIntStateOf(0)
    var ultimo by mutableStateOf("")                  // ultimo messaggio ricevuto (per vedere che arriva)
    val mappature = mutableStateListOf<Pair<String, String>>()  // mappature salvate: nome → assegnazioni
    val collegati = mutableStateListOf<String>()      // controller collegati adesso
    var scelto by mutableStateOf<String?>(null)       // controller mostrato nelle opzioni (la sua scheda)
    var toccato by mutableStateOf<SorgenteMidi?>(null)  // ultimo controllo mosso: si evidenzia nell'elenco
    var tocchi by mutableIntStateOf(0)                // cambia a ogni messaggio (per l'evidenziazione)
    val tipi = mutableStateMapOf<SorgenteMidi, TipoControllo>()  // tipo dei controlli assegnati, dal segnale

    /** Controller da mostrare: i collegati e quelli che hanno assegnazioni (anche se ora staccati). */
    val controller: List<String>
        get() = (collegati + assegnazioni.map { it.sorgente.controller }.filter { it.isNotEmpty() }).distinct()
}

/** Gruppi dell'elenco delle assegnazioni, nell'ordine in cui si vedono. */
val GRUPPI_DECK = listOf("TRASPORTO", "PITCH E JOG", "HOT CUE", "LOOP", "EFFETTI")
val GRUPPI_COMUNI = listOf("CONTROLLER", "MIXER", "CUFFIE", "LIBRERIA", "CAMPIONATORE", "TRASPORTO", "PITCH E JOG", "HOT CUE", "LOOP", "EFFETTI")

fun gruppoMidi(a: AzioneMidi): String = when {
    a == AzioneMidi.SHIFT -> "CONTROLLER"
    a.name.startsWith("CAMPIONE") -> "CAMPIONATORE"
    a.name.startsWith("LIB_") -> "LIBRERIA"
    a.name.startsWith("FX_") -> "EFFETTI"
    a.name.startsWith("LOOP") -> "LOOP"
    a.name.startsWith("HOT_CUE") || a.name.startsWith("CANCELLA_CUE") -> "HOT CUE"
    a.name.startsWith("PITCH") || a.name.startsWith("JOG") -> "PITCH E JOG"
    a == AzioneMidi.CUFFIA || a == AzioneMidi.MIX_CUFFIE || a == AzioneMidi.VOLUME_CUFFIE -> "CUFFIE"
    a in setOf(AzioneMidi.PLAY, AzioneMidi.CUE, AzioneMidi.SYNC, AzioneMidi.KEY, AzioneMidi.DVS, AzioneMidi.SLIP,
        AzioneMidi.QUANTIZE) -> "TRASPORTO"
    else -> "MIXER"
}

/** Scheda dell'elenco: 0 = deck A, 1 = deck B, 2 = comandi comuni (mixer, cuffie, libreria, campionatore…). */
fun schedaMidi(a: AzioneMidi, deck: Int) = if (a.perDeck && gruppoMidi(a) in GRUPPI_DECK) deck else 2

/** Righe di una scheda dell'elenco: titolo del gruppo (comando null) o comando con il suo deck. */
fun righeMidi(scheda: Int): List<Pair<String, Pair<AzioneMidi, Int>?>> = buildList {
    for (g in if (scheda < 2) GRUPPI_DECK else GRUPPI_COMUNI) {
        val righe = AzioneMidi.entries.filter { gruppoMidi(it) == g }
            .flatMap { a -> if (a.perDeck) listOf(a to 0, a to 1) else listOf(a to 0) }
            .filter { (a, d) -> schedaMidi(a, d) == scheda }
        if (righe.isNotEmpty()) {
            add(g to null)
            for (r in righe) add(g to r)
        }
    }
}

/** Nome corto del comando, per l'elenco (la spiegazione sta in `descrizioneMidi`). */
fun nomeBreve(a: AzioneMidi): String = when (a) {
    AzioneMidi.SHIFT -> "Shift"
    AzioneMidi.JOG -> "Jog · giro"
    AzioneMidi.JOG_TOCCO -> "Jog · tocco"
    AzioneMidi.FX_ON -> "FX scelto · tasto"
    AzioneMidi.FX_SCELTA -> "FX scelta"
    AzioneMidi.FX_ECHO -> "Beat Echo · tasto"
    AzioneMidi.FX_DUB -> "Tape Echo · tasto"
    AzioneMidi.FX_REVERB -> "Reverb · tasto"
    AzioneMidi.FX_ROLL -> "Slip Roll · tasto"
    AzioneMidi.FX_PARAM2 -> "FX scelto · damp / al contrario"
    AzioneMidi.FX_TEMPO -> "Slip Roll · lunghezza"
    else -> a.nome.substringBefore(" (")
}

/** Cosa fa il comando (riquadro sopra l'elenco). */
fun descrizioneMidi(a: AzioneMidi): String = when (a) {
    AzioneMidi.CROSSFADER -> "Sposta il crossfader tra A e B. Fader o manopola: dove la metti; encoder: un passo a scatto."
    AzioneMidi.SHIFT -> "Tasto tenuto: gli altri controlli di questo controller fanno la loro seconda funzione (quelle con SHIFT +)."
    AzioneMidi.CURVA -> "Tasto: cambia la curva del crossfader (taglio, lineare, morbida)."
    AzioneMidi.MASTER -> "Volume generale dell'uscita."
    AzioneMidi.VOLUME -> "Fader del volume del canale."
    AzioneMidi.GAIN -> "Guadagno del canale, prima dell'EQ."
    AzioneMidi.ALTI -> "EQ: frequenze alte del canale (tutto a sinistra = spente)."
    AzioneMidi.MEDI -> "EQ: frequenze medie del canale."
    AzioneMidi.BASSI -> "EQ: frequenze basse del canale."
    AzioneMidi.FILTRO -> "Filtro del canale: a sinistra passa-basso, a destra passa-alto, al centro spento."
    AzioneMidi.PLAY -> "Tasto: avvia o ferma il brano."
    AzioneMidi.CUE -> "Tasto: a brano fermo mette il punto CUE; tenuto suona da lì, lasciato torna al CUE."
    AzioneMidi.SYNC -> "Tasto: il deck va al tempo dell'altro e allinea le battute; acceso, un tocco le riallinea, tenuto lo spegne."
    AzioneMidi.KEY -> "Tasto: keylock, il tono resta uguale quando cambi il pitch."
    AzioneMidi.DVS -> "Tasto: il deck segue il disco timecode."
    AzioneMidi.SLIP -> "Tasto: durante lo scratch il brano continua sotto; lasciato il disco, riparte da dove sarebbe."
    AzioneMidi.QUANTIZE -> "Tasto: CUE e hot cue cadono sul mezzo colpo più vicino; i salti restano a tempo."
    AzioneMidi.PITCH -> "Fader del pitch (velocità del brano), dentro l'escursione scelta nelle opzioni."
    AzioneMidi.PITCH_MENO -> "Tasto tenuto: rallenta il brano del 4% finché lo tieni (per rimetterlo a tempo), anche col SYNC."
    AzioneMidi.PITCH_PIU -> "Tasto tenuto: accelera il brano del 4% finché lo tieni, anche col SYNC."
    AzioneMidi.PITCH_GIU -> "Tasto: abbassa il pitch dello 0,1%."
    AzioneMidi.PITCH_SU -> "Tasto: alza il pitch dello 0,1%."
    AzioneMidi.JOG -> "Il giro del jog: a disco toccato fa scratch, in play spinge avanti o indietro (anche col SYNC)."
    AzioneMidi.JOG_TOCCO -> "Il sensore di tocco sopra il jog: toccato = scratch."
    AzioneMidi.HOT_CUE_1, AzioneMidi.HOT_CUE_2, AzioneMidi.HOT_CUE_3 ->
        "Tasto: la prima volta mette l'hot cue, poi salta lì."
    AzioneMidi.CANCELLA_CUE_1, AzioneMidi.CANCELLA_CUE_2, AzioneMidi.CANCELLA_CUE_3 -> "Tasto: cancella l'hot cue."
    AzioneMidi.LOOP -> "Tasto: accende o spegne il loop dalla battuta più vicina."
    AzioneMidi.LOOP_MEZZO -> "Tasto: dimezza la lunghezza del loop."
    AzioneMidi.LOOP_DOPPIO -> "Tasto: raddoppia la lunghezza del loop."
    AzioneMidi.LOOP_MANOPOLA -> "Lunghezza del loop (1/32…32). Encoder: ogni scatto dimezza o raddoppia; manopola: dove la metti."
    AzioneMidi.FX_ON -> "Tasto dell'effetto scelto: tocco = acceso/spento, tenuto = suona finché lo tieni."
    AzioneMidi.FX_HOLD -> "Tasto: l'effetto resta acceso anche quando lasci il suo tasto A/B o il tasto MIDI."
    AzioneMidi.FX_SCELTA -> "Sceglie l'effetto. Tasto: il successivo; encoder: uno a scatto; manopola: dove la metti."
    AzioneMidi.FX_ECHO -> "Tasto del Beat Echo su questo deck: tocco = acceso/spento (con la coda), tenuto = suona finché lo tieni."
    AzioneMidi.FX_DUB -> "Tasto del Tape Echo su questo deck: tocco = acceso/spento (con la coda), tenuto = suona finché lo tieni."
    AzioneMidi.FX_REVERB -> "Tasto del Reverb su questo deck: tocco = acceso/spento (con la coda), tenuto = suona finché lo tieni."
    AzioneMidi.FX_ROLL -> "Tasto dello Slip Roll su questo deck: tocco = acceso/spento, tenuto = ripete finché lo tieni."
    AzioneMidi.FX_ECHO_1 -> "Manopola: dry/wet del Beat Echo (quanto si sente l'eco)."
    AzioneMidi.FX_ECHO_2 -> "Manopola: tempo del Beat Echo, a scatti da 1/8 a 1/1 di battito."
    AzioneMidi.FX_TAPE_1 -> "Manopola: quantità del Tape Echo (livello e ripetizioni insieme)."
    AzioneMidi.FX_TAPE_2 -> "Manopola: tempo del Tape Echo da 10 a 1000 ms (girandola mentre suona fa il glissato)."
    AzioneMidi.FX_REVERB_1 -> "Manopola: dry/wet del Reverb."
    AzioneMidi.FX_REVERB_2 -> "Manopola: Reverb da stanza piccola e corta (sinistra) ad ampia, senza bassi e più lunga (destra)."
    AzioneMidi.FX_ROLL_1 -> "Manopola: dry/wet dello Slip Roll."
    AzioneMidi.FX_ROLL_2 -> "Manopola: tono dello Slip Roll, ±12 semitoni (al centro normale)."
    AzioneMidi.FX_DRY_WET -> "Manopola: knob 1 dell'effetto scelto (comando di prima, vale ancora)."
    AzioneMidi.FX_PARAM1 -> "Manopola: knob 2 dell'effetto scelto (comando di prima, vale ancora)."
    AzioneMidi.FX_PARAM2 -> "Manopola: damp del Reverb, o roll al contrario."
    AzioneMidi.FX_FILTRO -> "Filtro di tutti gli effetti. Al centro spento; a destra l'effetto prende solo le frequenze alte, a sinistra solo le basse."
    AzioneMidi.FX_TEMPO -> "Manopola: lunghezza della ripetizione dello Slip Roll (1/32…1/1 battito, a scatti)."
    AzioneMidi.LIB_APRI -> "Tasto: apre o chiude la libreria (una sola per i due deck)."
    AzioneMidi.LIB_SU -> "Tasto: brano sopra nella libreria."
    AzioneMidi.LIB_GIU -> "Tasto: brano sotto nella libreria."
    AzioneMidi.LIB_SCORRI -> "Scorre i brani della libreria (manopola, encoder o tasto = avanti)."
    AzioneMidi.LIB_CARICA -> "Tasto: carica il brano scelto in questo deck (o nel pad che aspetta un suono); a libreria chiusa la apre."
    AzioneMidi.CUFFIA -> "Tasto: ascolti il canale in cuffia (pre-ascolto, serve una scheda a 4 uscite)."
    AzioneMidi.MIX_CUFFIE -> "Manopola: in cuffia più canali in pre-ascolto (sinistra) o più master (destra)."
    AzioneMidi.VOLUME_CUFFIE -> "Volume delle cuffie."
    else -> if (a.name.startsWith("CAMPIONE")) "Tasto: suona il pad del campionatore (come lo tocchi sullo schermo)." else a.nome
}

/** Il nome di una mappatura usabile come nome di file (niente / \\ : * ? " < > |). */
fun nomeFileSicuro(nome: String) = nome.replace(Regex("[\\\\/:*?\"<>|]"), "_")

/** Prima riga dei file di mappatura esportati. */
const val INTESTAZIONE_MAPPATURA = "# DVS mappatura MIDI"

fun nomeComando(azione: AzioneMidi, deck: Int) = Assegnazione(SorgenteMidi(false, 0, 0), azione, deck).nomeComando
