package com.toniaudio.djaaay

import com.toniaudio.djaaay.ui.SECONDI_PER_GIRO
import java.util.Locale
import kotlin.math.round
import kotlin.math.roundToInt
import kotlin.math.floor
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch
import kotlin.math.abs

/**
 * Un brano in caricamento (handle nativo). Si può mettere nel deck già al primo aggiornamento: la decodifica
 * continua mentre suona e la waveform cresce; con `finito` ci sono anche il BPM (se non era già noto) e la durata vera.
 */
class BranoCaricato(
    val handle: Long,
    val bpm: Double,  // 0 = non ancora noto (o brano senza ritmo)
    val primoBattito: Double,
    val durata: Double,
    val waveform: Waveform?,
    val progresso: Float = 1f,  // parte già decodificata
    val finito: Boolean = true,
    val battiti: DoubleArray? = null,  // istanti delle battute se il tempo cambia (null = griglia fissa)
    val guadagno: Float = 0f,  // AUTOGAIN: guadagno che porta il brano al volume di riferimento (0 = non ancora noto)
)

/** Le cose che dipendono da Android (in app: PiattaformaAndroid; nei test: una finta). */
interface Piattaforma {
    fun haPermessoLibreria(): Boolean
    fun chiediPermessoLibreria()
    suspend fun leggiLibreria(): List<Brano>
    /**
     * Decodifica il brano: [aggiorna] arriva sul thread dell'interfaccia appena l'inizio si può suonare, poi ogni
     * tanto, l'ultima volta con finito = true. Al ritorno l'handle non vale più (deck e pad tengono il loro brano).
     */
    suspend fun carica(brano: Brano, aggiorna: (BranoCaricato) -> Unit)
    fun mettiNelDeck(caricato: BranoCaricato, deck: Int)
    fun avviaRec(): String?
    fun fermaRec()
    /** Collegamento USB diretto con la scheda `nome` (o la prima): [esito] = "" in funzione, altrimenti il problema. */
    fun apriUsbDiretto(nome: String, esito: (String) -> Unit)
    fun chiudiUsbDiretto()
    /** 0 spento, 1 in funzione, -1 interrotto (scheda staccata) */
    fun statoUsbDiretto(): Int
    fun diagnostica(): String
    fun leggiPreferenza(chiave: String): String?
    fun salvaPreferenza(chiave: String, valore: String)

    // DVS: ingresso della scheda audio
    fun haPermessoIngresso(): Boolean
    fun chiediPermessoIngresso()
    fun schedeIngresso(): List<SchedaAudio>
    /** "" se l'ingresso è aperto, altrimenti il problema. `canali` = ingressi della scheda (0 = non dichiarati),
     *  `a` / `b` = coppie dei giradischi 1 e 2 (0 = ingressi 1-2, 1 = 3-4, …; b < 0 = nessun giradischi 2). */
    fun apriIngresso(id: Int, canali: Int, a: Int, b: Int): String
    /** Perché l'ingresso si è chiuso da solo ("" = non si è chiuso da solo). */
    fun erroreIngresso(): String
    fun chiudiIngresso()

    // Pre-ascolto: schede con almeno 4 uscite; "" = uscita aperta a 4 canali (o tornata stereo)
    fun schedeUscita(): List<SchedaAudio>
    fun apriCuffie(attiva: Boolean, id: Int): String

    // Campionatore (One Deck)
    fun mettiNelCampionatore(caricato: BranoCaricato, pad: Int)

    // Mappature MIDI su file: il sistema chiede dove salvare / quale file aprire (poi Controllore.mappaturaImporta)
    fun esportaFile(nomeFile: String, testo: String)
    /** Mappature MIDI salvate come file nella cartella interna dell'app: (nome, testo del file). */
    fun leggiMappature(): List<Pair<String, String>>
    /** Scrive (o, con testo null, cancella) il file della mappatura `nome`; false = non riuscito. */
    fun scriviMappatura(nome: String, testo: String?): Boolean
    fun scegliFile()
}

/**
 * La logica dei comandi della schermata: aggiorna lo stato e lo traduce in comandi per il motore.
 * Non tocca mai direttamente Android né il C++ (passa da [Ponte] e [Piattaforma]).
 */
class Controllore(
    val stato: StatoApp,
    private val ponte: Ponte,
    private val piattaforma: Piattaforma,
    private val scope: CoroutineScope,
) {
    private val istantanea = DoubleArray(42)
    // usati già nell'init (caricaCampionatore): vanno dichiarati prima
    private var volumiNoti = emptyMap<String, Float>()  // per brano: la seconda volta vale subito
    private var campionatoreRipristinato = false
    private val campioniSalvati = arrayOfNulls<Long>(8)
    private val aTempoSalvati = BooleanArray(8)  // A TEMPO della volta prima, finché il suono non torna
    private val tagliSalvati = arrayOfNulls<Pair<Float, Float>>(8)  // EDIT della volta prima, finché il suono non torna
    private val caricamenti = arrayOfNulls<Job>(2)
    private val caricamentiPad = arrayOfNulls<Job>(8)
    private val playInAttesa = arrayOfNulls<Boolean>(2)  // non null finché il brano nuovo non è nel deck

    init {
        caricaOpzioni()
        applicaOpzioni()
        applicaFx()
        caricaMidi()
        caricaMappature()
        caricaDvs()
        stato.midi.scelto = stato.midi.controller.firstOrNull()
        stato.opzioni.schedaUscita = piattaforma.leggiPreferenza("uscitaScheda")
        applicaDvs()
        caricaCampionatore()
        if (stato.opzioni.cuffie) attivaCuffie(true, silenzioso = true)
        stato.permessoLibreria = piattaforma.haPermessoLibreria()
        caricaPlaylist()
        piattaforma.leggiPreferenza("libOrdine")?.split(',')?.mapNotNull { it.toIntOrNull()?.takeIf { o -> o in -3..3 } }
            ?.takeIf { it.size == stato.libOrdine.size }?.forEachIndexed { i, o -> stato.libOrdine[i] = o }
        stato.recenti = piattaforma.leggiPreferenza("recenti")?.split(',')?.mapNotNull { it.toLongOrNull() } ?: emptyList()
        volumiNoti = piattaforma.leggiPreferenza("volumi9")?.split(';')?.mapNotNull { voce ->
            val i = voce.lastIndexOf('=')
            val g = voce.substring(i + 1).toFloatOrNull()
            if (i > 0 && g != null) voce.substring(0, i) to g else null
        }?.toMap() ?: emptyMap()
        stato.bpmNoti = piattaforma.leggiPreferenza("bpm")?.split(';')?.mapNotNull { voce ->
            val parti = voce.split('=')
            if (parti.size == 2) parti[1].toDoubleOrNull()?.let { parti[0] to it } else null
        }?.toMap() ?: emptyMap()
    }

    // ------------------------------------------------------------------ fotogramma
    /** A ogni fotogramma: legge posizione, velocità e livelli dal motore. */
    private val suonaDa = LongArray(2)  // da quando ogni deck suona (0 = fermo)

    fun aggiornaDaMotore() {
        ponte.stato(istantanea)
        controllaRegistraDvs()
        for (d in stato.deck) {
            val o = d.indice * 8
            d.posizione = istantanea[o]
            // col SYNC sul fader si vede il pitch "nominale", come djay: BPM della guida / BPM del brano, fermo.
            // Le piccole correzioni del motore (tempi che cambiano, fase) non si vedono.
            if (d.sincro) {
                val guida = stato.deck[1 - d.indice]
                if (guida.bpm > 0 && d.bpm > 0) d.pitch = (guida.bpmMostrati / d.bpm - 1.0).toFloat()
            } else if (d.dvs && stato.dvs.tempoVinile) {
                // in DVS (opzione Tempo = vinile) il tempo lo dà il giradischi: sul fader, nei BPM, nel SYNC di chi segue e negli FX a tempo
                val vinile = tempoDelVinile(d.indice)
                if (abs(vinile - d.pitch) > 0.001f) d.pitch = vinile
            }
            d.durata = istantanea[o + 1]
            d.velocita = istantanea[o + 2]
            d.inPlay = istantanea[o + 3] > 0.5
            if (cueMosso[d.indice] && istantanea[o + 4] != d.cue) {
                cueBrano[d.indice] = istantanea[o + 4]
                salvaCue(d.indice, 0)
            }
            d.cue = istantanea[o + 4]
            d.keylockInUso = istantanea[o + 5] > 0.5
            d.livello = istantanea[o + 6].toFloat()
            d.ombra = istantanea[37 + d.indice].takeIf { it >= 0.0 }
            d.anteprima = istantanea[39 + d.indice] > 0.5
            // suonato davvero (non solo caricato o ascoltato tenendo CUE): in libreria si scurisce
            val suonato = d.brano?.id
            // almeno 1 s di fila: lasciando CUE il motore risulta in play ancora per 8 ms (sfumata)
            if (!((d.inPlay && !d.anteprima) || (d.dvs && d.velocita > 0.5))) suonaDa[d.indice] = 0L
            else if (suonaDa[d.indice] == 0L) suonaDa[d.indice] = orologio()
            else if (suonato != null && suonato !in stato.usati && orologio() - suonaDa[d.indice] > 1_000_000_000L) {
                stato.usati = stato.usati + suonato
            }
        }
        stato.mixer.livelloL = istantanea[16].toFloat()
        stato.mixer.livelloR = istantanea[17].toFloat()
        stato.mixer.limita = istantanea[41] < 0.98
        stato.mixer.rec = istantanea[18] > 0.5
        stato.mixer.recSecondi = istantanea[19]
        for ((i, p) in stato.campionatore.pad.withIndex()) {
            p.suona = istantanea[20 + i] > 0.5
            p.avanzamento = istantanea[28 + i].toFloat()
        }
        if (stato.cuffieAttive && istantanea[36] < 3.5) {
            // l'uscita è tornata stereo da sola: scheda scollegata
            stato.cuffieAttive = false
            mostra("${nomeScheda()}: la scheda audio è stata scollegata")
        }
        aggiornaBattitoFx()
        aggiornaDvs()
        aggiornaMidi()
        schedeCambiate?.let { if (orologio() - it > 3_000_000_000L) uscitaSullaScheda() }
        if (stato.opzioni.usbDiretto && piattaforma.statoUsbDiretto() < 0) {
            piattaforma.chiudiUsbDiretto()
            stato.opzioni.usbDiretto = false
            salvaOpzioni()
            dopoCambioCollegamento()
            mostra("Collegamento diretto interrotto (scheda staccata?): ricollegala e riattivalo in Opzioni › Audio")
        }
    }

    /** Opzioni › Audio › Collegamento: DIRETTO = la scheda USB la gestisce l'app (quando Android non ne vede gli ingressi). */
    fun usbDiretto(acceso: Boolean) {
        if (!acceso) {
            val era = stato.opzioni.usbDiretto
            stato.opzioni.usbDiretto = false
            salvaOpzioni()
            if (!era) return
            piattaforma.chiudiUsbDiretto()
            dopoCambioCollegamento()
            return mostra("Collegamento diretto spento: se la scheda non suona, staccala e ricollegala")
        }
        mostra("Collegamento diretto: se Android lo chiede, consenti l'uso della scheda USB")
        piattaforma.apriUsbDiretto(stato.opzioni.schedaUscita ?: "") { errore ->
            stato.opzioni.usbDiretto = errore.isEmpty()
            salvaOpzioni()
            if (errore.isNotEmpty()) return@apriUsbDiretto mostra("Collegamento diretto: $errore")
            dopoCambioCollegamento()
            mostra("Collegamento diretto attivo: la scheda ora la usa solo DVS")
        }
    }

    /** Uscita cambiata (diretto acceso/spento): pre-ascolto, uscita stereo, elenchi e ingresso DVS si rifanno. */
    private fun dopoCambioCollegamento() {
        stato.cuffieAttive = false
        uscitaStereo = Int.MIN_VALUE  // si riapre comunque
        uscitaSullaScheda()
        if (stato.dvs.aperto || stato.deck.any { it.dvs }) {
            stato.dvs.aperto = true  // (l'ingresso vecchio non c'è più) si riapre su quello giusto
            riapriIngressoDvs()
        }
    }

    fun mostra(testo: String) {
        stato.messaggio = testo
    }

    // ------------------------------------------------------------------ trasporto
    fun playPausa(d: Int) {
        // brano nuovo in arrivo (il primo secondo non è ancora decodificato): Play parte appena è nel deck
        if (playInAttesa[d] != null) {
            playInAttesa[d] = !playInAttesa[d]!!
            return
        }
        if (stato.deck[d].brano == null) return mostra("Carica prima un brano nel deck ${stato.deck[d].lettera}")
        ponte.comando(d, Cmd.PLAY_PAUSA)
    }

    /** App chiusa: i deck si fermano (il brano resta caricato), il campionatore tace, gli effetti si spengono. */
    fun chiusura() {
        salvaOpzioni()  // lo zoom fatto con due dita non passa da nessun altro salvataggio
        stato.usati = emptySet()  // chiusa l'app, sessione nuova
        for (d in 0..1) {
            ponte.comando(d, Cmd.PLAY, 0.0)
        }
        for (d in 0..1) for (t in EFFETTI.indices) if (stato.deck[d].fx.accesi[t]) fxAcceso(d, false, t)
        fermaCampionatore()
        // il servizio che si ferma chiude l'uscita (anche a 4 canali) e l'ingresso del DVS
        stato.cuffieAttive = false
        stato.dvs.aperto = false
        if (stato.opzioni.usbDiretto) piattaforma.chiudiUsbDiretto()  // la scheda torna ad Android (scelta salvata)
    }

    /** App riaperta (col processo ancora vivo): pre-ascolto e ingresso del DVS si riaprono se erano in uso. */
    fun riapertura() {
        if (stato.opzioni.cuffie && !stato.cuffieAttive) attivaCuffie(true, silenzioso = true)
        // scheda non più disponibile: i deck escono dal DVS (altrimenti restano fermi ad aspettare il vinile)
        if (!stato.dvs.aperto && stato.deck.any { it.dvs } && !apriIngressoDvs()) chiudiIngressoDvs()
    }

    fun cueGiu(d: Int) {
        cueMosso[d] = true
        ponte.comando(d, Cmd.CUE_GIU, if (stato.deck[d].quantize) 1.0 else 0.0)  // Q: cue sulla battuta
    }
    fun cueSu(d: Int) = ponte.comando(d, Cmd.CUE_SU)

    fun toccoInizio(d: Int) = ponte.comando(d, Cmd.TOCCO_INIZIO)
    /** `secondi` = spostamento del brano dal punto in cui il dito si è appoggiato. */
    fun toccoSposta(d: Int, secondi: Double) = ponte.comando(d, Cmd.TOCCO_SPOSTA, secondi)
    fun toccoFine(d: Int) = ponte.comando(d, Cmd.TOCCO_FINE)

    fun vai(d: Int, secondi: Double) = ponte.comando(d, Cmd.VAI, secondi)

    /**
     * SYNC: interruttore. Acceso, il motore tiene questo deck allo stesso tempo dell'altro e con le battute
     * allineate, di continuo (anche se il tempo dei brani cambia lungo il brano). Uno solo dei due deck segue l'altro.
     * Spento, il deck resta al tempo a cui era (il fader del pitch lo segue).
     */
    fun sync(d: Int) {
        val questo = stato.deck[d]
        val altro = stato.deck[1 - d]
        // già acceso: un tocco rimette i kick sopra quelli della guida (la fase poi resta libera); si spegne tenendolo
        if (questo.sincro) return ponte.comando(d, Cmd.ALLINEA)
        if (questo.bpm <= 0 || altro.bpm <= 0) return mostra("SYNC: serve il BPM di entrambi i brani")
        val nuovoPitch = (altro.bpmEffettivi / questo.bpmQui - 1.0).toFloat()
        val limite = stato.opzioni.escursione / 100f
        if (abs(nuovoPitch) > limite + 1e-4f) {
            return mostra("SYNC: servirebbe un pitch del ${"%+.1f".format(nuovoPitch * 100)}%, oltre ±${stato.opzioni.escursione}% (Opzioni › Pitch)")
        }
        if (altro.sincro) sincroSpento(1 - d)  // chi era guida ora segue: l'altro diventa la guida
        questo.sincro = true
        questo.pitch = nuovoPitch  // subito, prima che il motore lo confermi
        ponte.impostaDeck(d, ParDeck.SINCRO, 1f)
    }

    /** SYNC tenuto premuto: si spegne. */
    fun syncSpento(d: Int) {
        if (stato.deck[d].sincro) sincroSpento(d)
    }

    /** SYNC spento: il deck resta al tempo che aveva (il pitch del fader diventa quello che stava suonando). */
    private fun sincroSpento(d: Int) {
        val deck = stato.deck[d]
        deck.sincro = false
        // il tempo a cui suonava davvero (lo decideva il motore): sul fader si vede quello "nominale", che con una
        // griglia variabile è un po' diverso, e passando a quello il deck comincerebbe subito a scivolare
        val vero = istantanea[d * 8 + 7].toFloat()
        if (vero.isFinite() && vero > -0.95f) deck.pitch = vero
        ponte.impostaDeck(d, ParDeck.PITCH, deck.pitch)
        ponte.impostaDeck(d, ParDeck.SINCRO, 0f)
    }

    /** Manda al motore la griglia delle battute del deck (serve al SYNC continuo). */
    private fun inviaGriglia(d: Int) {
        val deck = stato.deck[d]
        if (deck.bpm > 0) ponte.griglia(d, 60.0 / deck.bpm, deck.primoBattito, deck.battiti)
        else ponte.griglia(d, 0.0, 0.0, null)
    }

    // ------------------------------------------------------------------ pitch e keylock
    fun impostaPitch(d: Int, valore: Float) {
        // muovere il pitch a mano stacca il SYNC
        if (stato.deck[d].sincro) sincroSpento(d)
        val limite = stato.opzioni.escursione / 100f
        val v = valore.coerceIn(-limite, limite)
        stato.deck[d].pitch = v
        ponte.impostaDeck(d, ParDeck.PITCH, v)
    }

    private val syncPremutoDa = LongArray(2)
    private val syncEraAcceso = BooleanArray(2)

    private val faderPitch = mutableMapOf<SorgenteMidi, Float>()  // dove sta ogni fader del pitch (ultimo valore)

    /**
     * Fader del pitch del controller. Col SYNC acceso non conta (né il suo tremolio, che prima staccava il SYNC e
     * faceva scivolare il deck): il tempo lo decide la guida. Senza SYNC "aggancia" il pitch solo quando ci arriva
     * vicino o lo attraversa, così non salta al punto in cui è rimasto il fader fisico (come sui programmi da DJ).
     */
    private fun pitchDalController(d: Int, fader: SorgenteMidi, valore: Float) {
        val deck = stato.deck[d]
        val prima = faderPitch[fader]
        faderPitch[fader] = valore
        if (deck.sincro) return
        val passo = 1.5f * 2f * stato.opzioni.escursione / 100f / 127f
        val aggancia = abs(valore - deck.pitch) <= passo || (prima != null && (prima - deck.pitch) * (valore - deck.pitch) <= 0f)
        if (aggancia) impostaPitch(d, valore)
    }

    fun keylock(d: Int) {
        val deck = stato.deck[d]
        deck.keylock = !deck.keylock
        ponte.impostaDeck(d, ParDeck.KEYLOCK, if (deck.keylock) 1f else 0f)
    }


    // ------------------------------------------------------------------ hot cue e loop
    private val cueMosso = BooleanArray(2)           // CUE premuto su questo brano: se il cue cambia l'ha messo l'utente (non l'auto cue)
    private val cueBrano = arrayOfNulls<Double>(2)   // il CUE messo dall'utente su questo brano

    private fun chiaveCue(brano: Brano) = "cue:${brano.chiave}"

    /** CUE e hot cue restano col brano: "cue;1;2;3" (vuoto = non messo). Si riscrive solo il campo cambiato (0 = CUE, 1…3 =
     *  hot cue): con lo stesso brano sui due deck un deck non cancella i punti messi dall'altro. */
    private fun salvaCue(d: Int, campo: Int) {
        val deck = stato.deck[d]
        val brano = deck.brano ?: return
        val salvati = (piattaforma.leggiPreferenza(chiaveCue(brano)) ?: "").split(';').toMutableList()
        while (salvati.size < 1 + deck.hotCue.size) salvati += ""
        salvati[campo] = (if (campo == 0) cueBrano[d] else deck.hotCue[campo - 1])?.toString() ?: ""
        piattaforma.salvaPreferenza(chiaveCue(brano), salvati.joinToString(";"))
    }

    /** Brano appena messo nel deck: tornano i suoi hot cue e il CUE, con la puntina lì (in DVS la puntina la porta il vinile). */
    private fun ritrovaCue(d: Int, brano: Brano) {
        val deck = stato.deck[d]
        val salvati = piattaforma.leggiPreferenza(chiaveCue(brano))?.split(';')?.map { it.toDoubleOrNull() }
        for (i in deck.hotCue.indices) deck.hotCue[i] = salvati?.getOrNull(i + 1)
        cueMosso[d] = false
        val cue = salvati?.getOrNull(0)
        cueBrano[d] = cue
        if (cue != null) {
            ponte.comando(d, Cmd.IMPOSTA_CUE, cue)
            if (!deck.dvs) vai(d, cue)
        }
    }

    /** Tocco su un hot cue: vuoto → lo fissa qui; pieno → ci salta. */
    fun hotCue(d: Int, i: Int) {
        val deck = stato.deck[d]
        if (deck.brano == null) return
        val punto = deck.hotCue[i]
        val q = deck.quantize && deck.bpm > 0
        when {
            // QUANTIZE: l'hot cue nuovo va sul mezzo colpo più vicino
            punto == null -> {
                deck.hotCue[i] = if (q) deck.tempoDellaBattuta(round(2 * deck.battutaA(deck.posizione)) / 2) else deck.posizione
                salvaCue(d, i + 1)
            }
            // in play il salto tiene la fase: premendo un attimo prima o dopo la battuta si arriva un attimo prima
            // o dopo l'hot cue, e il ritmo non si sposta
            // (lo scarto lo misura il motore nel blocco del salto: la posizione qui è vecchia di un fotogramma)
            q && deck.inPlay -> ponte.comando(d, Cmd.VAI, punto, 1.0)
            else -> vai(d, punto)
        }
    }

    private val ascoltoHot = Array(2) { BooleanArray(3) }       // hot cue tenuto che sta suonando
    private val pressioneAscolto = Array(2) { BooleanArray(3) } // l'ultima pressione è stata un ascolto (non un salto)
    private val ultimoAscolto = Array(2) { LongArray(3) { Long.MIN_VALUE / 2 } }  // quando (per il doppio tocco)

    /**
     * Hot cue premuto. Pieno, a deck fermo (o mentre si tiene CUE / un altro hot cue): suona finché è tenuto, lasciato
     * torna al punto e si ferma, Play intanto = continua (come i CDJ). Altrimenti, con `salta`, come un tocco.
     */
    fun hotCueGiu(d: Int, i: Int, salta: Boolean = true) {
        val deck = stato.deck[d]
        val punto = deck.hotCue.getOrNull(i)
        val ascolto = punto != null && deck.brano != null && !deck.dvs && (!deck.inPlay || deck.anteprima)
        // schermo, a deck fermo (dove tenerlo = ascoltarlo): doppio tocco = si cancella
        if (ascolto && !salta) {
            val ora = orologio()
            val doppio = ora - ultimoAscolto[d][i] < 300_000_000L
            ultimoAscolto[d][i] = if (doppio) Long.MIN_VALUE / 2 else ora
            if (doppio) {
                pressioneAscolto[d][i] = true  // il tocco che arriva al rilascio non lo rimette
                cancellaHotCue(d, i)
                return mostra("Hot cue ${i + 1} cancellato")
            }
        }
        ascoltoHot[d][i] = ascolto
        pressioneAscolto[d][i] = ascolto
        if (ascolto) ponte.comando(d, Cmd.HOT_CUE_GIU, punto!!, i.toDouble()) else if (salta) hotCue(d, i)
    }

    fun hotCueSu(d: Int, i: Int) {
        if (!ascoltoHot[d][i]) return
        ascoltoHot[d][i] = false
        ponte.comando(d, Cmd.HOT_CUE_SU, 0.0, i.toDouble())
    }

    /** Schermo: il tocco (che arriva dopo il rilascio) salta solo se la pressione non era un ascolto. */
    fun hotCueTocco(d: Int, i: Int) { if (!pressioneAscolto[d][i]) hotCue(d, i) }

    /** Tenuto a lungo: cancella, ma non se lo si sta ascoltando. */
    fun hotCueTieni(d: Int, i: Int) { if (!ascoltoHot[d][i]) cancellaHotCue(d, i) }

    fun slip(d: Int) {
        val deck = stato.deck[d]
        deck.slip = !deck.slip
        ponte.impostaDeck(d, ParDeck.SLIP, if (deck.slip) 1f else 0f)
    }

    fun quantize(d: Int) {
        stato.deck[d].quantize = !stato.deck[d].quantize
    }

    // ------------------------------------------------------------------ griglia corretta a mano (salvata per brano)
    private class GrigliaBrano(val bpm: Double, val primo: Double, val battiti: DoubleArray?)

    private val grigliaAnalisi = arrayOfNulls<GrigliaBrano>(2)  // quella dell'analisi, per tornarci

    private fun chiaveGriglia(brano: Brano) = "griglia:${brano.chiave}"

    private fun grigliaCorretta(brano: Brano): GrigliaBrano? {
        val p = piattaforma.leggiPreferenza(chiaveGriglia(brano))?.split(';')?.takeIf { it.size == 3 } ?: return null
        val bpm = p[0].toDoubleOrNull()?.takeIf { it > 0 } ?: return null
        val primo = p[1].toDoubleOrNull() ?: return null
        val battiti = if (p[2].isEmpty()) null else p[2].split(',').map { it.toDoubleOrNull() ?: return null }.toDoubleArray()
        return if (battiti != null && battiti.size < 2) null else GrigliaBrano(bpm, primo, battiti)
    }

    private fun impostaGriglia(d: Int, bpm: Double, primo: Double, battiti: DoubleArray?, salva: Boolean = true) {
        val deck = stato.deck[d]
        val brano = deck.brano ?: return
        deck.bpm = bpm
        deck.primoBattito = primo
        deck.battiti = battiti
        // la numerazione delle battute può essere cambiata: il loop acceso resta dov'è e riprende il suo numero
        if (deck.loopAttivo) deck.loopBattuta = deck.battutaA(deck.loopInizio)
        inviaGriglia(d)
        stato.bpmNoti = stato.bpmNoti + (brano.chiave to bpm)
        piattaforma.salvaPreferenza("bpm", stato.bpmNoti.entries.joinToString(";") { "${it.key}=${it.value}" })
        piattaforma.salvaPreferenza(
            chiaveGriglia(brano),
            if (!salva) "" else "$bpm;$primo;" + (battiti?.joinToString(",") { "%.5f".format(Locale.ROOT, it) } ?: ""),
        )
    }

    /** Sposta tutta la griglia di `secondi` (le righe sulla waveform vanno sui colpi). */
    fun grigliaSposta(d: Int, secondi: Double) {
        val deck = stato.deck[d]
        if (deck.bpm <= 0) return
        impostaGriglia(d, deck.bpm, deck.primoBattito + secondi, deck.battiti?.let { b -> DoubleArray(b.size) { b[it] + secondi } })
    }

    /** La battuta più vicina alla puntina va esattamente qui e diventa la prima della misura (riga marcata). */
    fun grigliaQui(d: Int) {
        val deck = stato.deck[d]
        if (deck.bpm <= 0) return
        val k = round(deck.battutaA(deck.posizione))
        val b = deck.battiti
        if (b == null) {
            val misura = 4 * 60.0 / deck.bpm
            impostaGriglia(d, deck.bpm, deck.posizione - floor(deck.posizione / misura) * misura, null)
        } else {
            val sposta = deck.posizione - deck.tempoDellaBattuta(k)
            val togli = Math.floorMod(k.toInt(), 4)  // così la battuta k ha un numero multiplo di 4
            if (b.size - togli < 2) return
            val nuovi = DoubleArray(b.size - togli) { b[it + togli] + sposta }
            impostaGriglia(d, deck.bpm, nuovi[0], nuovi)
        }
        mostra("Griglia: la battuta 1 è qui (tieni premuto QUI per tornare a quella dell'analisi)")
    }

    /** BPM doppi (una battuta in mezzo a ognuna) o dimezzati (una sì e una no). */
    fun grigliaTempo(d: Int, doppio: Boolean) {
        val deck = stato.deck[d]
        if (deck.bpm <= 0) return
        val bpm = if (doppio) deck.bpm * 2 else deck.bpm / 2
        if (bpm < 40 || bpm > 300) return mostra("Griglia: ${"%.1f".format(bpm)} BPM è fuori misura")
        val nuovi = deck.battiti?.let { b ->
            if (doppio) DoubleArray(2 * b.size - 1) { if (it % 2 == 0) b[it / 2] else (b[it / 2] + b[it / 2 + 1]) / 2 }
            else DoubleArray((b.size + 1) / 2) { b[2 * it] }
        }
        if (nuovi != null && nuovi.size < 2) return
        impostaGriglia(d, bpm, deck.primoBattito, nuovi)
    }

    /** Torna alla griglia dell'analisi (e dimentica la correzione salvata). */
    fun grigliaRipristina(d: Int) {
        val g = grigliaAnalisi[d] ?: return
        if (g.bpm <= 0) return  // analisi non ancora finita: niente da ripristinare (e la correzione salvata resta)
        impostaGriglia(d, g.bpm, g.primo, g.battiti, salva = false)
        mostra("Griglia: torna quella dell'analisi")
    }

    fun cancellaHotCue(d: Int, i: Int) {
        stato.deck[d].hotCue[i] = null
        salvaCue(d, i + 1)
    }

    fun loopTocco(d: Int) {
        val deck = stato.deck[d]
        if (deck.brano == null) return
        if (deck.loopAttivo) {
            deck.loopAttivo = false
            ponte.comando(d, Cmd.LOOP, 0.0, 0.0)
            return
        }
        // Il loop parte dalla battuta più vicina (premendo un attimo prima o un attimo dopo si prende quella giusta);
        // i loop più corti di una battuta si agganciano alla loro suddivisione (1/2, 1/4, 1/8). La fine si conta
        // sulla griglia: con i brani a tempo variabile dura davvero N battute di quel punto del brano.
        val lunghezza = LUNGHEZZE_LOOP[deck.loopIndice]
        if (deck.bpm > 0) {
            val passo = minOf(1.0, lunghezza)
            deck.loopBattuta = Math.round(deck.battutaA(deck.posizione) / passo) * passo
            deck.loopInizio = deck.tempoDellaBattuta(deck.loopBattuta)
        } else {
            deck.loopBattuta = 0.0
            deck.loopInizio = deck.posizione
        }
        deck.loopAttivo = true
        ponte.comando(d, Cmd.LOOP, deck.loopInizio, fineLoop(deck))
    }

    /** Fine del loop: N battute dopo l'inizio, contate sulla griglia (120 BPM se il tempo non è noto). */
    private fun fineLoop(deck: StatoDeck): Double {
        val lunghezza = LUNGHEZZE_LOOP[deck.loopIndice]
        return if (deck.bpm > 0) deck.tempoDellaBattuta(deck.loopBattuta + lunghezza)
        else deck.loopInizio + lunghezza * 0.5
    }

    /** Frecce del loop: −1 dimezza, +1 raddoppia (con il loop acceso cambia subito). */
    fun loopLunghezza(d: Int, verso: Int) {
        val deck = stato.deck[d]
        deck.loopIndice = (deck.loopIndice + verso).coerceIn(0, LUNGHEZZE_LOOP.size - 1)
        if (deck.loopAttivo) ponte.comando(d, Cmd.LOOP, deck.loopInizio, fineLoop(deck))
    }

    // ------------------------------------------------------------------ effetti
    // Ogni effetto si accende per canale (tasti A e B, anche tutti e due) e ha 2 knob soli, uguali per A e B:
    // i knob si scrivono nello StatoFx di tutti e due i deck e nelle due unità del motore.
    private val battitoInviato = doubleArrayOf(-1.0, -1.0)

    /** Regolazioni: uguali nei due deck (stato e motore). */
    private fun fxTutti(parametro: Int, t: Int, v: Float, imposta: (StatoFx) -> Unit) {
        for (d in 0..1) {
            imposta(stato.deck[d].fx)
            ponte.impostaFx(d, parametro, t, v)
        }
    }

    /** Accende o spegne un effetto (`t`, se non si dice: quello scelto) sul canale `d`; gli altri non cambiano. */
    fun fxAcceso(d: Int, acceso: Boolean, t: Int = stato.deck[d].fx.tipo) {
        val fx = stato.deck[d].fx
        fx.accesi[t] = acceso
        if (!acceso) fx.tenuti[t] = false
        ponte.impostaFx(d, ParFx.ACCESO, t, if (acceso) 1f else 0f)
    }

    /** Effetto scelto (riga in basso, tasto MIDI "FX"): uno solo per i due canali, come i knob. */
    fun fxTipo(@Suppress("UNUSED_PARAMETER") d: Int, tipo: Int) {
        val t = tipo.coerceIn(0, EFFETTI.size - 1)
        fxTutti(ParFx.TIPO, t, t.toFloat()) { it.tipo = t }
    }

    /**
     * Knob `k` (0 = knob 1, 1 = knob 2) dell'effetto `t` (trackpad: X = knob 1, Y = knob 2; MIDI). Cosa comanda:
     * BEAT ECHO dry/wet · tempo a scatti, TAPE ECHO quantità (livello + feedback insieme) · tempo 10…1000 ms,
     * REVERB dry/wet · stanza, SLIP ROLL dry/wet · tono ±12 st (centro = normale). Vale per A e B.
     */
    fun fxKnob(@Suppress("UNUSED_PARAMETER") d: Int, t: Int, k: Int, valore: Float) {
        val v = valore.coerceIn(0f, 1f)
        for (dd in stato.deck) if (k == 0) dd.fx.knob1[t] = v else dd.fx.knob2[t] = v
        fun dw(x: Float) = fxTutti(ParFx.DRY_WET, t, x) { it.dryWet[t] = x }
        when (t * 2 + k) {
            0, 4, 6 -> dw(v)
            1 -> sceltaFx(t, scatto(v, BATTUTE_ECHO.size))
            2 -> { dw(v); fxTutti(ParFx.PARAM2, t, v) { it.param2[t] = v } }
            else -> fxTutti(ParFx.PARAM1, t, v) { it.param1[t] = v }  // TAPE tempo, REVERB stanza, SLIP ROLL tono
        }
    }

    /** Manopole MIDI dell'effetto scelto: `quale` 0 = knob 1, 1 = knob 2, 2 = damp del reverb / roll al contrario. */
    fun fxManopola(d: Int, quale: Int, valore: Float, t: Int = stato.deck[d].fx.tipo) {
        if (quale < 2) return fxKnob(d, t, quale, valore)
        if (t < 2) return
        val v = valore.coerceIn(0f, 1f)
        fxTutti(ParFx.PARAM2, t, v) { it.param2[t] = v }
    }

    private fun sceltaFx(t: Int, indice: Int) {
        if (stato.deck[0].fx.scelta[t] == indice) return
        fxTutti(ParFx.SCELTA, t, indice.toFloat()) { it.scelta[t] = indice }
    }

    /** Barra in basso (solo lo SLIP ROLL: lunghezza): `voce` = posizione nella barra. */
    fun fxScelta(d: Int, voce: Int) {
        val t = stato.deck[d].fx.tipo
        val indici = EFFETTI[t].indici
        if (indici.isEmpty()) return
        sceltaFx(t, indici[voce.coerceIn(0, indici.size - 1)])
    }

    /** Filtro unico di tutti gli effetti (A e B): −1 solo in basso … 0 spento … +1 solo in alto. */
    fun filtroFx(valore: Float) {
        stato.filtroFx = valore.coerceIn(-1f, 1f)
        for (d in 0..1) ponte.impostaFx(d, ParFx.FILTRO, 0, hzFiltroFx(stato.filtroFx))
    }

    /** Orologio dei tasti FX (si cambia nei test). */
    var orologio: () -> Long = System::nanoTime
    private val fxPremutoDa = Array(2) { LongArray(EFFETTI.size) }
    private val fxDalTasto = Array(2) { BooleanArray(EFFETTI.size) }  // acceso da questa pressione del tasto

    /**
     * Tasto A / B di un effetto (schermo o MIDI del deck): tocco breve = acceso/spento su quel canale (resta acceso,
     * punto HOLD; spento svanisce con la coda), tenuto più di 0,4 s = suona solo finché è premuto.
     */
    fun fxTasto(d: Int, t: Int, giu: Boolean) {
        val fx = stato.deck[d].fx
        if (giu) {
            fxTipo(d, t)
            if (fx.accesi[t]) {
                fxAcceso(d, false, t)
                fxDalTasto[d][t] = false
            } else {
                fxAcceso(d, true, t)
                fxDalTasto[d][t] = true
                fxPremutoDa[d][t] = orologio()
            }
        } else if (fxDalTasto[d][t]) {
            fxDalTasto[d][t] = false
            if (!fx.accesi[t]) return  // spento intanto (HOLD)
            // bloccato col tasto HOLD mentre era premuto: resta acceso
            if (!fx.tenuti[t] && orologio() - fxPremutoDa[d][t] >= 400_000_000L) fxAcceso(d, false, t) else fx.tenuti[t] = true
        }
    }

    /** Tasto MIDI "FX hold": blocca l'effetto scelto che sta suonando su questo canale, o lo spegne se è bloccato. */
    fun fxHoldMidi(d: Int) {
        val fx = stato.deck[d].fx
        if (fx.hold) fxAcceso(d, false) else if (fx.acceso) fx.tenuti[fx.tipo] = true
    }

    /** Trackpad dell'effetto `t`: regola soltanto i suoi 2 knob (X = knob 1, Y = knob 2); si accende coi tasti A / B. */
    fun fxTrackpadGiu(t: Int, x: Float, y: Float) {
        for (dd in stato.deck) dd.fx.toccati[t] = true
        fxTipo(0, t)
        fxTrackpadSposta(t, x, y)
    }

    fun fxTrackpadSposta(t: Int, x: Float, y: Float) {
        fxKnob(0, t, 0, x)
        fxKnob(0, t, 1, y)
    }

    fun fxTrackpadSu(t: Int) {
        for (dd in stato.deck) dd.fx.toccati[t] = false
    }

    /** Manda al motore tutte le regolazioni degli effetti (all'avvio). */
    private fun applicaFx() {
        filtroFx(stato.filtroFx)
        for (d in 0..1) {
            val fx = stato.deck[d].fx
            for (t in EFFETTI.indices) {
                ponte.impostaFx(d, ParFx.DRY_WET, t, fx.dryWet[t])
                ponte.impostaFx(d, ParFx.PARAM1, t, fx.param1[t])
                ponte.impostaFx(d, ParFx.PARAM2, t, fx.param2[t])
                ponte.impostaFx(d, ParFx.SCELTA, t, fx.scelta[t].toFloat())
            }
            for (t in EFFETTI.indices) ponte.impostaFx(d, ParFx.ACCESO, t, if (fx.accesi[t]) 1f else 0f)
        }
    }

    /** Gli echi vanno a tempo: durata di un battito come si sente (BPM del brano e pitch). */
    private fun aggiornaBattitoFx() {
        for (unita in stato.deck) {
            // One Deck: gli FX sul campionatore (canale B) vanno a tempo col deck A
            val d = if (stato.opzioni.unDeck) stato.deck[0] else unita
            val secondi = d.battitoSecondi / (1.0 + d.pitch)
            if (abs(secondi - battitoInviato[unita.indice]) > 1e-5) {
                battitoInviato[unita.indice] = secondi
                ponte.impostaFx(unita.indice, ParFx.BATTITO, 0, secondi.toFloat())
            }
        }
    }

    // ------------------------------------------------------------------ mixer
    fun mixer(parametro: Int, canale: Int, valore: Float) {
        val c = stato.mixer.canale[canale]
        when (parametro) {
            ParMixer.GAIN -> c.gain = valore
            ParMixer.ALTI -> c.alti = valore
            ParMixer.MEDI -> c.medi = valore
            ParMixer.BASSI -> c.bassi = valore
            ParMixer.FILTRO -> c.filtro = valore
            ParMixer.VOLUME -> c.volume = valore
        }
        ponte.impostaMixer(parametro, canale, valore)
    }

    fun crossfader(valore: Float) {
        stato.mixer.crossfader = valore.coerceIn(0f, 1f)
        ponte.impostaMixer(ParMixer.CROSSFADER, 0, stato.mixer.crossfader)
    }

    fun curva(valore: Int) {
        stato.mixer.curva = valore.mod(3)
        ponte.impostaMixer(ParMixer.CURVA, 0, stato.mixer.curva.toFloat())
        salvaOpzioni()
    }

    fun curvaSuccessiva() = curva(stato.mixer.curva + 1)

    fun inverti(acceso: Boolean) {
        stato.mixer.inverti = acceso
        ponte.impostaMixer(ParMixer.INVERTI, 0, if (acceso) 1f else 0f)
        salvaOpzioni()
    }

    fun master(valore: Float) {
        stato.mixer.master = valore.coerceIn(0f, 1f)
        ponte.impostaMixer(ParMixer.MASTER, 0, stato.mixer.master)
    }

    fun rec() {
        if (registraDvsFino != 0L) {
            fineRegistraDvs()  // sta registrando il segnale DVS: il tasto chiude quella
        } else if (stato.mixer.rec) {
            piattaforma.fermaRec()
            stato.mixer.rec = false
            mostra("Registrazione salvata in Musica/DVS")
        } else if (stato.mixerEsternoAttivo) {
            mostra("REC: col mixer esterno il mix lo fa il mixer, registra da lì")
        } else {
            val nome = piattaforma.avviaRec()
            if (nome == null) mostra("REC: non riesco a creare il file") else {
                stato.mixer.rec = true
                mostra("REC: registro in Musica/DVS/$nome")
            }
        }
    }

    // ------------------------------------------------------------------ libreria
    /** Apre o chiude la libreria (una sola per i due deck; aperta dalla barra o dal MIDI è per i deck, non per un pad). */
    fun apriLibreria() {
        // aperta per un pad: il tasto la passa ai deck (resta aperta)
        val perPad = stato.campionatore.scegliPer != null
        stato.campionatore.scegliPer = null
        stato.libreriaAperta = perPad || !stato.libreriaAperta
        if (stato.libreriaAperta) {
            if (!piattaforma.haPermessoLibreria()) piattaforma.chiediPermessoLibreria() else aggiornaLibreria()
        }
    }

    fun chiediPermessoLibreria() = piattaforma.chiediPermessoLibreria()

    fun chiudiLibreria() {
        stato.libreriaAperta = false
        stato.campionatore.scegliPer = null
    }

    /** Dopo il permesso, o a ogni apertura: rilegge i brani del telefono. */
    fun aggiornaLibreria() {
        stato.permessoLibreria = piattaforma.haPermessoLibreria()
        if (!stato.permessoLibreria) return
        scope.launch {
            stato.libreria = piattaforma.leggiLibreria()
            ripristinaCampionatore()
        }
    }

    fun caricaBrano(d: Int, brano: Brano) {
        val deck = stato.deck[d]
        if (deck.inPlay) return mostra("Il deck ${deck.lettera} sta suonando: fermalo prima di caricare un altro brano")
        caricamenti[d]?.cancel()
        playInAttesa[d] = false
        stato.libreriaAperta = false
        deck.caricamento = 0f
        caricamenti[d] = scope.launch {
            var nelDeck = false
            var grigliaMandata = false
            var primoGiro = false
            try {
                piattaforma.carica(brano) { c ->
                    if (!nelDeck) {
                        // l'inizio è pronto: il brano va subito nel deck, il resto arriva mentre suona
                        nelDeck = true
                        piattaforma.mettiNelDeck(c, d)
                        primoGiro = true
                        deck.brano = brano
                        deck.posizione = 0.0
                        ritrovaCue(d, brano)
                        deck.loopAttivo = false
                        guadagni[d] = volumiNoti[brano.chiave] ?: 1f
                        inviaAutogain(d)
                    }
                    if (c.guadagno > 0f) {
                        guadagni[d] = c.guadagno
                        inviaAutogain(d)
                        ricordaVolume(brano, c.guadagno)
                    }
                    deck.waveform = c.waveform
                    // la griglia corretta a mano (se c'è) prende il posto di quella dell'analisi
                    grigliaAnalisi[d] = GrigliaBrano(c.bpm, c.primoBattito, c.battiti)
                    val g = (if (c.bpm > 0) grigliaCorretta(brano) else null) ?: grigliaAnalisi[d]!!
                    val grigliaNuova = deck.bpm != g.bpm || deck.primoBattito != g.primo || !deck.battiti.contentEquals(g.battiti)
                    deck.bpm = g.bpm
                    deck.primoBattito = g.primo
                    deck.battiti = g.battiti
                    // al caricamento il motore azzera la griglia: va rimandata anche se è uguale (stesso brano ricaricato)
                    if ((grigliaNuova || !grigliaMandata) && g.bpm > 0) {
                        inviaGriglia(d)
                        grigliaMandata = true
                    }
                    // (CUE salvato più avanti: si aspetta che quel punto sia decodificato, altrimenti partirebbe muto)
                    if (primoGiro && (c.finito || c.progresso * c.durata > (cueBrano[d] ?: -1.0) + 1.0)) {
                        // Play dopo la griglia: così l'auto cue (prima battuta) vale anche premendo Play subito
                        primoGiro = false
                        if (playInAttesa[d] == true) ponte.comando(d, Cmd.PLAY, 1.0)
                        playInAttesa[d] = null
                    }
                    deck.durata = c.durata
                    deck.caricamento = if (c.finito) null else c.progresso
                    if (c.finito) ricordaBrano(brano, g.bpm)
                }
            } catch (e: kotlinx.coroutines.CancellationException) {
                throw e
            } catch (e: Exception) {
                deck.caricamento = null
                playInAttesa[d] = null
                mostra("Non riesco a leggere \"${brano.titolo}\" (${e.message ?: "formato non supportato"})")
            }
        }
    }

    // ------------------------------------------------------------------ autogain
    private val guadagni = floatArrayOf(1f, 1f)  // del brano in ogni deck (anche ad autogain spento)

    private fun inviaAutogain(d: Int) = ponte.impostaDeck(d, ParDeck.AUTOGAIN, if (stato.opzioni.autogain) guadagni[d] else 1f)

    fun autogain(acceso: Boolean) {
        stato.opzioni.autogain = acceso
        for (d in 0..1) inviaAutogain(d)
        salvaOpzioni()
    }

    private fun ricordaVolume(brano: Brano, g: Float) {
        volumiNoti = volumiNoti + (brano.chiave to g)
        piattaforma.salvaPreferenza("volumi9", volumiNoti.entries.joinToString(";") { "${it.key}=${it.value}" })
    }

    private fun ricordaBrano(brano: Brano, bpm: Double) {
        stato.recenti = (listOf(brano.id) + stato.recenti.filter { it != brano.id }).take(50)
        piattaforma.salvaPreferenza("recenti", stato.recenti.joinToString(","))
        if (bpm > 0) {
            stato.bpmNoti = stato.bpmNoti + (brano.chiave to bpm)
            piattaforma.salvaPreferenza("bpm", stato.bpmNoti.entries.joinToString(";") { "${it.key}=${it.value}" })
        }
    }

    /** Titolo · Artista · BPM (1, 2, 3): un tocco ordina, il secondo al contrario, il terzo torna com'era. Ogni scheda ha il suo. */
    fun libreriaOrdina(per: Int) {
        val prima = stato.libOrdine[stato.libScheda]
        stato.libOrdine[stato.libScheda] = when (prima) { per -> -per; -per -> 0; else -> per }
        stato.libSelezione = 0
        piattaforma.salvaPreferenza("libOrdine", stato.libOrdine.joinToString(","))
    }

    // ------------------------------------------------------------------ playlist
    // una riga per playlist: nome, poi le voci "id-dimensione-durata-titolo", separate da tab
    private fun caricaPlaylist() {
        stato.playlist = piattaforma.leggiPreferenza("playlist")?.split('\n')?.filter { it.isNotEmpty() }?.map { riga ->
            val campi = riga.split('\t')
            Playlist(campi[0], campi.drop(1).mapNotNull { voce ->
                val v = voce.split('-', limit = 4)
                if (v.size < 4) null
                else VocePlaylist(v[0].toLongOrNull() ?: return@mapNotNull null, v[1].toLongOrNull() ?: 0L, v[2].toLongOrNull() ?: 0L, v[3])
            })
        } ?: emptyList()
    }

    private fun salvaPlaylist(nuove: List<Playlist>) {
        stato.playlist = nuove
        piattaforma.salvaPreferenza("playlist", nuove.joinToString("\n") { p ->
            (listOf(p.nome) + p.voci.map { "${it.id}-${it.dimensione}-${it.durataMs}-${it.titolo}" }).joinToString("\t")
        })
    }

    private fun unaRiga(testo: String) = testo.replace(Regex("[\\t\\r\\n]"), " ")

    /** Playlist nuova, con dentro `brano` se dato; false = nome non buono (l'avviso dice perché). */
    fun playlistNuova(nome: String, brano: Brano? = null): Boolean {
        val n = unaRiga(nome).trim()
        if (n.isEmpty()) return false.also { mostra("Scrivi un nome per la playlist") }
        if (stato.playlist.any { it.nome.equals(n, true) }) return false.also { mostra("C'è già una playlist «$n»") }
        salvaPlaylist((stato.playlist + Playlist(n)).sortedBy { it.nome.lowercase() })
        if (brano != null) playlistAggiungi(n, brano)
        return true
    }

    fun playlistAggiungi(nome: String, brano: Brano) {
        val p = stato.playlist.firstOrNull { it.nome == nome } ?: return
        if (p.brani(stato.libreria).any { it.second?.id == brano.id }) return mostra("«${brano.titolo}» è già in «$nome»")
        cambiaPlaylist(p, p.voci + VocePlaylist(brano).let { it.copy(titolo = unaRiga(it.titolo)) })
        mostra("«${brano.titolo}» aggiunto a «$nome»")
    }

    fun playlistTogli(nome: String, brano: Brano) {
        val p = stato.playlist.firstOrNull { it.nome == nome } ?: return
        cambiaPlaylist(p, p.brani(stato.libreria).filter { it.second?.id != brano.id }.map { it.first })
        mostra("«${brano.titolo}» tolto da «$nome»")
    }

    private fun cambiaPlaylist(p: Playlist, voci: List<VocePlaylist>) =
        salvaPlaylist(stato.playlist.map { if (it.nome == p.nome) it.copy(voci = voci) else it })

    fun playlistElimina(nome: String) {
        if (stato.libPlaylist == nome) stato.libPlaylist = null
        salvaPlaylist(stato.playlist.filter { it.nome != nome })
    }

    // ------------------------------------------------------------------ libreria col controller
    /** Sposta la riga scelta della libreria (la apre se è chiusa). */
    fun libreriaSposta(passi: Int) {
        if (!stato.libreriaAperta) apriLibreria()
        val n = braniVisibili(stato).size
        if (n > 0) stato.libSelezione = (stato.libSelezione + passi).coerceIn(0, n - 1)
    }

    /** Il brano scelto va nel deck `d` (o nel pad che aspetta un suono); a libreria chiusa la apre. */
    fun libreriaCarica(d: Int) {
        if (!stato.libreriaAperta) return apriLibreria()
        val brano = braniVisibili(stato).getOrNull(stato.libSelezione) ?: return
        val pad = stato.campionatore.scegliPer
        when {
            pad != null -> caricaCampione(pad, brano)
            d == 1 && stato.opzioni.unDeck -> Unit  // in One Deck il deck B non c'è
            else -> caricaBrano(d, brano)
        }
    }

    // ------------------------------------------------------------------ MIDI
    private val ultimoValore = HashMap<SorgenteMidi, Int>()
    private val assegnatiProcedura = HashSet<SorgenteMidi>()

    /** Verso il controller (LED); lo imposta l'activity che ha aperto il MIDI. */
    /** Verso i controller (LED): nome del controller ("" = a tutti) e messaggio. */
    var inviaMidi: ((String, ByteArray) -> Unit)? = null
    private val ledInviati = HashMap<SorgenteMidi, Boolean>()

    // jog: valori relativi; tocco sopra (o deck fermo senza tasto tocco) = scratch, in play = spinta (nudge)
    private val jogCentrato = HashMap<SorgenteMidi, Boolean>()
    private val jogToccato = BooleanArray(2)
    private val jogScratch = BooleanArray(2)
    private val jogSecondi = DoubleArray(2)
    private val jogUltimo = LongArray(2)
    private val spinta = FloatArray(2)  // pitch in più del jog o dei tasti pitch bend (0 = nessuna)

    private var collegati = emptyList<String>()

    /** I controller collegati adesso (si possono usare insieme). */
    fun midiCollegato(vararg nomi: String) {
        for (n in nomi) if (n !in collegati) mostra("Controller MIDI collegato: $n")
        collegati = nomi.toList()
        stato.midi.dispositivo = nomi.joinToString(" + ").ifEmpty { null }
        stato.midi.collegati.clear()
        stato.midi.collegati += nomi
        if (stato.midi.scelto?.let { it in stato.midi.controller } != true) stato.midi.scelto = stato.midi.controller.firstOrNull()
        ledInviati.clear()  // controller nuovo: i LED si rimandano tutti
        ultimoValore.clear()  // un controller che rimanda le posizioni al collegamento non sembra un encoder
    }

    private fun jog(d: Int, a: Assegnazione, valore: Int) {
        val passi = passiJog(valore, jogCentrato.getOrPut(a.sorgente) { valore in 56..72 })
        if (passi == 0) return
        jogUltimo[d] = System.nanoTime()
        val deck = stato.deck[d]
        val haTocco = stato.midi.assegnazioni.any { it.azione == AzioneMidi.JOG_TOCCO && it.deck == d }
        if (jogToccato[d] || (!haTocco && !deck.inPlay)) {
            if (!jogScratch[d]) {
                jogScratch[d] = true
                jogSecondi[d] = 0.0
                toccoInizio(d)
            }
            // shortcut: 128 passi per giro presunti (il manuale non è raggiungibile); si regola con "sensibilità piatto"
            jogSecondi[d] += passi * SECONDI_PER_GIRO * stato.opzioni.sensibilita / 128.0
            toccoSposta(d, jogSecondi[d])
        } else if (deck.inPlay) {
            spingi(d, (passi * 0.01f).coerceIn(-0.1f, 0.1f))
        }
    }

    /** Spinta temporanea del pitch (nudge), anche col SYNC acceso: `quanto` = 0 la toglie. Il fader del pitch non si muove. */
    private fun spingi(d: Int, quanto: Float) {
        spinta[d] = quanto
        ponte.impostaDeck(d, ParDeck.SPINTA, quanto)
    }

    /** A ogni fotogramma: fine dello scratch/spinta del jog quando si ferma, LED dei tasti. */
    private fun aggiornaMidi() {
        val ora = System.nanoTime()
        for (d in 0..1) {
            val fermo = ora - jogUltimo[d]
            if (jogScratch[d] && !jogToccato[d] && fermo > 150_000_000L) {
                jogScratch[d] = false
                toccoFine(d)
            }
            if (spinta[d] != 0f && fermo > 80_000_000L && !pitchBendPremuto(d)) spingi(d, 0f)
        }
        val invia = inviaMidi ?: return
        if (stato.midi.dispositivo == null) return
        // prima: controlli rimasti senza un comando con la luce (tolti, azzerati, mappatura nuova) → luce spenta;
        // lo stesso tasto con un altro nome di controller ("" = tutti) si rimanda subito sotto
        val spenti = HashSet<SorgenteMidi>()
        ledInviati.entries.removeAll { (s, acceso) ->
            val resta = stato.midi.assegnazioni.any { !it.shift && it.sorgente == s && ledAcceso(it) != null }
            if (!resta && acceso) {
                invia(s.controller, messaggioLed(s, false))
                spenti += s.copy(controller = "")
            }
            !resta
        }
        if (spenti.isNotEmpty()) ledInviati.keys.removeAll { it.copy(controller = "") in spenti }
        for (a in stato.midi.assegnazioni) {
            if (a.shift) continue
            val acceso = ledAcceso(a) ?: continue
            if (ledInviati[a.sorgente] == acceso) continue
            ledInviati[a.sorgente] = acceso
            invia(a.sorgente.controller, messaggioLed(a.sorgente, acceso))
        }
    }

    private fun pitchBendPremuto(d: Int) = stato.midi.assegnazioni.any { a ->
        a.deck == d && (a.azione == AzioneMidi.PITCH_MENO || a.azione == AzioneMidi.PITCH_PIU) &&
            ultimoValore.any { (s, v) -> v > 0 && a.sorgente.corrisponde(s) }
    }

    /** LED del tasto: acceso, spento, o null = il comando non ha una luce. */
    private fun ledAcceso(a: Assegnazione): Boolean? {
        val deck = stato.deck[a.deck]
        return when (a.azione) {
            AzioneMidi.PLAY -> lucePlay(deck, lampoCue())
            AzioneMidi.CUE -> luceCue(deck, lampoCue())
            AzioneMidi.SYNC -> deck.sincro
            AzioneMidi.KEY -> deck.keylock
            AzioneMidi.SLIP -> deck.slip
            AzioneMidi.QUANTIZE -> deck.quantize
            AzioneMidi.DVS -> deck.dvs
            AzioneMidi.HOT_CUE_1 -> deck.hotCue[0] != null
            AzioneMidi.HOT_CUE_2 -> deck.hotCue[1] != null
            AzioneMidi.HOT_CUE_3 -> deck.hotCue[2] != null
            AzioneMidi.LOOP -> deck.loopAttivo
            AzioneMidi.FX_ON -> deck.fx.acceso
            AzioneMidi.FX_HOLD -> deck.fx.hold
            in AZIONI_PAD_FX -> deck.fx.accesi[AZIONI_PAD_FX.indexOf(a.azione)]
            AzioneMidi.CUFFIA -> stato.mixer.canale[a.deck].cuffia
            AzioneMidi.LIB_APRI -> stato.libreriaAperta
            else -> null
        }
    }

    /** Un messaggio dal controller (sul thread dell'interfaccia). */
    fun midi(m: MessaggioMidi) {
        val s = m.sorgente
        val prima = ultimoValore[s]
        ultimoValore[s] = m.valore
        aggiornaTipo(s, m.valore, prima)
        val midi = stato.midi
        midi.ultimo = (if (collegati.size > 1) "${s.controller} · " else "") + "${s.testo} = ${m.valore}"
        // nelle opzioni si vede la scheda del controller mosso, con il comando evidenziato; contano il tasto premuto
        // e la manopola mossa davvero (≥ 3 passi, o una manopola infinita che ripete il valore), non il tremolio
        val mosso = if (s.nota) m.valore > 0 else prima == null || abs(m.valore - prima) >= 3 || m.valore == prima
        if (mosso) {
            midi.toccato = s
            midi.tocchi++
            if (s.controller.isNotEmpty() && midi.scelto != s.controller) midi.scelto = s.controller
        }
        val bersaglio = midi.bersaglio
        if (bersaglio != null) {
            // LEARN: il primo controllo mosso (tasto premuto o manopola girata) va al comando scelto;
            // nella procedura guidata i controlli appena assegnati non contano (la manopola sta ancora girando)
            val giaUsato = midi.procedura != null && s in assegnatiProcedura
            if (!giaUsato && !(s.nota && m.valore == 0)) {
                assegna(s, bersaglio.first, bersaglio.second)
                return
            }
        }
        val tutte = midi.assegnazioni.filter { it.sorgente.corrisponde(s) }
        // SHIFT vale solo per i comandi del controller che l'ha premuto
        if (tutte.any { it.azione == AzioneMidi.SHIFT }) {
            if (m.valore > 0) shiftPremuto += s.controller else shiftPremuto -= s.controller
        }
        // un tasto premuto con SHIFT resta nella seconda funzione fino al rilascio (anche se SHIFT si lascia prima)
        val shiftQui = s.controller in shiftPremuto
        val conShift = if (m.valore > 0) shiftQui.also { stratoPremuto[s] = it } else stratoPremuto.remove(s) ?: shiftQui
        // senza seconda funzione il controllo fa la prima anche con SHIFT
        val strato = conShift && tutte.any { it.shift }
        for (a in tutte) if (a.shift == strato && a.azione != AzioneMidi.SHIFT) esegui(a, m.valore, prima)
    }

    /** Tipo dei controlli assegnati (o di quello che si sta assegnando col LEARN), capito dal segnale. */
    private fun aggiornaTipo(s: SorgenteMidi, valore: Int, prima: Int?) {
        val tipi = stato.midi.tipi
        val chiavi = stato.midi.assegnazioni.filter { it.sorgente.corrisponde(s) }.mapTo(HashSet()) { it.sorgente }
        // LEARN: il controllo che si assegna si riconosce da capo (si può rimappare un controllo capito male)
        val nuovaAssegnazione = stato.midi.bersaglio != null && s !in assegnatiProcedura
        if (nuovaAssegnazione) {
            chiavi += s
            tipi.remove(s)
        }
        var cambiato = false
        for (k in chiavi) {
            val daCapo = nuovaAssegnazione && k == s
            val nuovo = tipoDaSegnale(s.nota, valore, if (daCapo) null else prima, tipi[k]) ?: continue
            if (tipi[k] != nuovo) {
                tipi[k] = nuovo
                cambiato = true
            }
        }
        if (cambiato && stato.midi.assegnazioni.any { it.sorgente in chiavi }) salvaMidi()
    }

    private fun tipoDi(a: Assegnazione) = stato.midi.tipi[a.sorgente] ?: if (a.sorgente.nota) TipoControllo.TASTO else null

    private val shiftPremuto = HashSet<String>()  // controller con SHIFT tenuto premuto
    private val stratoPremuto = HashMap<SorgenteMidi, Boolean>()

    /** Passi di una manopola infinita (valori relativi, la codifica si decide dal primo valore). */
    private fun passiRelativi(s: SorgenteMidi, valore: Int) = passiJog(valore, jogCentrato.getOrPut(s) { valore in 56..72 })


    private fun esegui(a: Assegnazione, valore: Int, prima: Int?) {
        val d = a.deck
        val v = valore / 127f
        fun giu(x: Int) = if (a.sorgente.nota) x > 0 else x >= 64
        val premuto = giu(valore)
        val eraPremuto = prima != null && giu(prima)
        // pressione: da su a giù (o un tasto che manda solo "premuto" ogni volta)
        val pressione = premuto && (!eraPremuto || (!a.sorgente.nota && prima == valore))
        // manopole con lo zero al centro (filtro, pitch): 63-64 = centro
        val centro = if (valore in 63..64) 0f else ((valore - 63.5f) / 63.5f).coerceIn(-1f, 1f)
        val tipo = tipoDi(a)
        // passi di un comando "scorri": encoder = i suoi passi, manopola = verso del movimento, tasto = uno avanti
        fun passi() = when (tipo) {
            TipoControllo.ENCODER -> passiRelativi(a.sorgente, valore)
            TipoControllo.TASTO -> if (pressione) 1 else 0
            else -> if (prima == null) 0 else (valore - prima).coerceIn(-1, 1)
        }
        when (a.azione) {
            AzioneMidi.CROSSFADER ->
                if (tipo == TipoControllo.ENCODER) crossfader(stato.mixer.crossfader + passiRelativi(a.sorgente, valore) * 0.02f)
                else crossfader(v)
            AzioneMidi.MASTER -> master(v)
            AzioneMidi.VOLUME -> mixer(ParMixer.VOLUME, d, v)
            AzioneMidi.GAIN -> mixer(ParMixer.GAIN, d, v)
            AzioneMidi.ALTI -> mixer(ParMixer.ALTI, d, v)
            AzioneMidi.MEDI -> mixer(ParMixer.MEDI, d, v)
            AzioneMidi.BASSI -> mixer(ParMixer.BASSI, d, v)
            AzioneMidi.FILTRO -> mixer(ParMixer.FILTRO, d, centro)
            AzioneMidi.PITCH -> pitchDalController(d, a.sorgente, centro * stato.opzioni.escursione / 100f)
            AzioneMidi.FX_DRY_WET -> fxManopola(d, 0, v)
            AzioneMidi.FX_PARAM1 -> fxManopola(d, 1, v)
            AzioneMidi.FX_PARAM2 -> fxManopola(d, 2, v)
            in AZIONI_KNOB_FX -> AZIONI_KNOB_FX.indexOf(a.azione).let { fxKnob(d, it / 2, it % 2, v) }
            // potenziometro: la corsa divisa in parti uguali, una per voce della barra (nessun effetto ora)
            AzioneMidi.FX_TEMPO -> sceltaFx(3, scatto(v, EFFETTI[3].voci.size))  // lunghezza dello SLIP ROLL
            AzioneMidi.FX_FILTRO ->
                filtroFx(if (tipo == TipoControllo.ENCODER) stato.filtroFx + passiRelativi(a.sorgente, valore) * 0.02f else centro)
            AzioneMidi.MIX_CUFFIE -> mixCuffie(v)
            AzioneMidi.VOLUME_CUFFIE -> volumeCuffie(v)
            // FX: tocco = acceso/spento, tenuto = finché premuto; i tasti degli effetti scelgono anche l'effetto
            AzioneMidi.FX_ON -> if (pressione) {
                stato.deck[d].fx.tipoMidi = stato.deck[d].fx.tipo
                fxTasto(d, stato.deck[d].fx.tipoMidi, true)
            } else if (!premuto && eraPremuto) {
                fxTasto(d, stato.deck[d].fx.tipoMidi, false)
            }
            // un tasto per effetto: si possono usare più effetti insieme
            in AZIONI_PAD_FX -> {
                val t = AZIONI_PAD_FX.indexOf(a.azione)
                if (pressione) fxTasto(d, t, true) else if (!premuto && eraPremuto) fxTasto(d, t, false)
            }
            in AZIONI_CAMPIONE -> {
                val pad = AZIONI_CAMPIONE.indexOf(a.azione)
                if (pressione) padCampione(pad) else if (!premuto && eraPremuto) padCampioneRilascia(pad)
            }
            AzioneMidi.LIB_SCORRI -> passi().let { if (it != 0) libreriaSposta(if (it > 0) 1 else -1) }
            AzioneMidi.CUE -> if (pressione) cueGiu(d) else if (!premuto && eraPremuto) cueSu(d)
            in AZIONI_HOT_CUE -> AZIONI_HOT_CUE.indexOf(a.azione).let {
                if (pressione && !a.sorgente.nota && prima == valore) {
                    hotCueSu(d, it)  // tasto che non manda il rilascio: niente ascolto tenuto, ogni pressione salta
                    hotCue(d, it)
                } else if (pressione) hotCueGiu(d, it) else if (!premuto && eraPremuto) hotCueSu(d, it)
            }
            // come sullo schermo: tocco = acceso / riallinea, tenuto 0,4 s = spento
            AzioneMidi.SYNC -> if (pressione && !a.sorgente.nota && prima == valore) {
                sync(d)  // tasto che non manda il rilascio: niente "tenuto", ogni pressione è un tocco
            } else if (pressione) {
                syncPremutoDa[d] = orologio()
                syncEraAcceso[d] = stato.deck[d].sincro
                if (!syncEraAcceso[d]) sync(d)
            } else if (!premuto && eraPremuto && syncEraAcceso[d]) {
                if (orologio() - syncPremutoDa[d] >= 400_000_000L) syncSpento(d) else sync(d)
            }
            AzioneMidi.JOG -> jog(d, a, valore)
            AzioneMidi.SHIFT -> Unit  // in midi(): vale per il suo controller
            AzioneMidi.LOOP_MANOPOLA -> if (tipo == TipoControllo.MANOPOLA) {
                val verso = (v * (LUNGHEZZE_LOOP.size - 1)).roundToInt() - stato.deck[d].loopIndice
                if (verso != 0) loopLunghezza(d, verso)
            } else {
                passi().let { if (it != 0) loopLunghezza(d, if (it > 0) 1 else -1) }
            }
            AzioneMidi.FX_SCELTA -> if (tipo == TipoControllo.MANOPOLA) {
                val t = (v * EFFETTI.size).toInt().coerceAtMost(EFFETTI.size - 1)
                if (t != stato.deck[d].fx.tipo) fxTipo(d, t)
            } else {
                passi().let { if (it != 0) fxTipo(d, (stato.deck[d].fx.tipo + (if (it > 0) 1 else -1) + EFFETTI.size) % EFFETTI.size) }
            }
            AzioneMidi.JOG_TOCCO -> {
                jogToccato[d] = premuto
                if (!premuto && jogScratch[d]) {
                    jogScratch[d] = false
                    toccoFine(d)
                }
            }
            AzioneMidi.PITCH_MENO, AzioneMidi.PITCH_PIU ->
                if (pressione) spingi(d, if (a.azione == AzioneMidi.PITCH_PIU) 0.04f else -0.04f)
                else if (!premuto && eraPremuto) spingi(d, 0f)
            else -> if (pressione) when (a.azione) {
                AzioneMidi.CURVA -> curvaSuccessiva()
                AzioneMidi.PLAY -> playPausa(d)
                AzioneMidi.KEY -> keylock(d)
                AzioneMidi.SLIP -> slip(d)
                AzioneMidi.QUANTIZE -> quantize(d)
                AzioneMidi.DVS -> dvs(d)
                in AZIONI_CANCELLA_CUE -> cancellaHotCue(d, AZIONI_CANCELLA_CUE.indexOf(a.azione))
                AzioneMidi.PITCH_GIU -> impostaPitch(d, stato.deck[d].pitch - 0.001f)
                AzioneMidi.PITCH_SU -> impostaPitch(d, stato.deck[d].pitch + 0.001f)
                AzioneMidi.LOOP -> loopTocco(d)
                AzioneMidi.LOOP_MEZZO -> loopLunghezza(d, -1)
                AzioneMidi.LOOP_DOPPIO -> loopLunghezza(d, +1)
                AzioneMidi.FX_HOLD -> fxHoldMidi(d)
                AzioneMidi.LIB_APRI -> apriLibreria()
                AzioneMidi.LIB_SU -> libreriaSposta(-1)
                AzioneMidi.LIB_GIU -> libreriaSposta(+1)
                AzioneMidi.LIB_CARICA -> libreriaCarica(d)
                AzioneMidi.CUFFIA -> cuffia(d)
                else -> Unit
            }
        }
    }

    private fun assegna(s: SorgenteMidi, azione: AzioneMidi, deck: Int) {
        val lista = stato.midi.assegnazioni
        // un controllo fa una cosa sola (più una con SHIFT), e ogni comando ha un controllo solo per controller
        fun stessoController(a: Assegnazione) = a.sorgente.controller == s.controller || a.sorgente.controller.isEmpty()
        lista.removeAll { it.sorgente.corrisponde(s) || (it.azione == azione && it.deck == deck && !it.shift && stessoController(it)) }
        lista += Assegnazione(s, azione, deck)
        jogCentrato.remove(s)
        salvaMidi()
        mostra("${nomeComando(azione, deck)} ← ${s.testo}")
        if (stato.midi.procedura != null) {
            assegnatiProcedura += s
            proceduraSalta()
        } else {
            stato.midi.bersaglio = null
        }
    }

    /** LEARN sulla schermata principale: si toccano i comandi e si muovono i controlli. */
    fun learnAttiva(acceso: Boolean) {
        stato.midi.learn = acceso
        stato.midi.bersaglio = null
        stato.midi.procedura = null
        if (acceso) {
            stato.opzioniAperte = false
            if (stato.midi.dispositivo == null) mostra("Nessun controller MIDI collegato: collegalo via USB")
        }
    }

    /** Sceglie il comando che aspetta un controllo (di nuovo lo stesso = annulla). */
    fun learnScegli(azione: AzioneMidi, deck: Int) {
        val nuovo = azione to (if (azione.perDeck) deck else 0)
        stato.midi.bersaglio = if (stato.midi.bersaglio == nuovo) null else nuovo
    }

    fun midiRimuovi(a: Assegnazione) {
        stato.midi.assegnazioni.remove(a)
        salvaMidi()
    }

    /** Toglie le assegnazioni di un controller (null = tutte). */
    fun midiAzzera(controller: String? = null) {
        // anche quelle di prima "per tutti i controller": nella scheda del controller si vedono come sue
        stato.midi.tipi.keys.removeAll { controller == null || it.controller == controller || it.controller.isEmpty() }
        if (controller == null) stato.midi.assegnazioni.clear()
        else stato.midi.assegnazioni.removeAll { it.sorgente.controller == controller || it.sorgente.controller.isEmpty() }
        salvaMidi()
    }

    fun midiScegliController(nome: String) {
        stato.midi.scelto = nome
    }

    /** Configurazione guidata (X-Session Pro, o completa per controller come lo Zomo MC-1000): un controllo alla volta. */
    fun proceduraInizia(procedura: List<Pair<AzioneMidi, Int>>) {
        stato.opzioniAperte = false
        stato.midi.learn = false
        assegnatiProcedura.clear()
        stato.midi.procedura = procedura
        stato.midi.passo = 0
        stato.midi.bersaglio = procedura[0]
    }

    fun proceduraSalta() {
        val procedura = stato.midi.procedura ?: return
        stato.midi.passo++
        if (stato.midi.passo >= procedura.size) {
            proceduraFine()
            mostra("Configurazione finita: ${stato.midi.assegnazioni.size} comandi assegnati")
        } else {
            stato.midi.bersaglio = procedura[stato.midi.passo]
        }
    }

    fun proceduraFine() {
        stato.midi.procedura = null
        stato.midi.bersaglio = null
    }

    /** Assegnazioni e, dopo, il tipo dei loro controlli ("tipo N0.36=TASTO"). */
    private fun testoAssegnazioni(lista: List<Assegnazione>, separatore: String = ";", tipi: Map<SorgenteMidi, TipoControllo> = stato.midi.tipi) =
        (lista.map { "${it.sorgente.codice()}=${it.azione.name},${it.deck}${if (it.shift) ",S" else ""}" } +
            lista.map { it.sorgente }.distinct().mapNotNull { k -> tipi[k]?.let { "tipo ${k.codice()}=${it.name}" } })
            .joinToString(separatore)

    /** Tipi dei controlli scritti nel testo; per le voci di prima senza tipo, quello che il comando voleva. */
    private fun leggiTipi(testo: String): Map<SorgenteMidi, TipoControllo> {
        val tipi = HashMap<SorgenteMidi, TipoControllo>()
        val vecchioFormato = "tipo " !in testo  // salvato prima che i tipi esistessero
        for (riga in testo.split(';', '\n')) {
            val (codice, resto) = riga.trim().split('=').takeIf { it.size == 2 } ?: continue
            if (codice.startsWith("tipo ")) {
                val k = SorgenteMidi.daCodice(codice.removePrefix("tipo ").trim()) ?: continue
                tipi[k] = TipoControllo.entries.firstOrNull { it.name == resto.trim() } ?: continue
            } else {
                val k = SorgenteMidi.daCodice(codice) ?: continue
                val azione = resto.substringBefore(',')
                val vecchio = AZIONI_VECCHIE[azione]?.second ?: when (azione) {
                    "FX_SCELTA", "LOOP_MANOPOLA" -> TipoControllo.ENCODER  // prima erano solo encoder
                    else -> null
                }
                if (vecchio != null && (vecchioFormato || azione in AZIONI_VECCHIE)) tipi.getOrPut(k) { vecchio }
            }
        }
        return tipi
    }

    /** Legge le assegnazioni (separate da ";" o una per riga, le righe con "#" sono commenti); le voci rotte si saltano. */
    private fun leggiAssegnazioni(testo: String): List<Assegnazione> = testo.split(';', '\n').mapNotNull { riga ->
        val voce = riga.trim()
        if (voce.startsWith("#")) return@mapNotNull null
        val (codice, resto) = voce.split('=').takeIf { it.size == 2 } ?: return@mapNotNull null
        val parti = resto.split(',').takeIf { it.size in 2..3 } ?: return@mapNotNull null
        val sorgente = SorgenteMidi.daCodice(codice) ?: return@mapNotNull null
        val azione = AzioneMidi.entries.firstOrNull { it.name == parti[0] } ?: AZIONI_VECCHIE[parti[0]]?.first ?: return@mapNotNull null
        // i comandi comuni (es. la libreria, prima per deck) valgono col deck 0
        val deck = if (azione.perDeck) parti[1].toIntOrNull()?.coerceIn(0, 1) ?: 0 else 0
        Assegnazione(sorgente, azione, deck, parti.getOrNull(2) == "S")
    }.distinct()

    private fun salvaMidi() = piattaforma.salvaPreferenza("midi", testoAssegnazioni(stato.midi.assegnazioni))

    private fun caricaMidi() {
        val testo = piattaforma.leggiPreferenza("midi") ?: return
        stato.midi.assegnazioni += leggiAssegnazioni(testo)
        stato.midi.tipi += leggiTipi(testo)
    }

    // ------------------------------------------------------------------ Mappature salvate (nome + assegnazioni)
    // Un file per mappatura nella cartella interna dell'app (stesso formato dell'esportazione).
    private fun caricaMappature() {
        // quelle salvate nelle preferenze dalle versioni di prima diventano file
        piattaforma.leggiPreferenza("mappature")?.takeIf { it.isNotEmpty() }?.let { vecchie ->
            var tutte = true
            for (riga in vecchie.split('\n')) {
                val (nome, voci) = riga.split('\t').takeIf { it.size == 2 } ?: continue
                tutte = piattaforma.scriviMappatura(nome, testoFileMappatura(nome, voci)) && tutte
            }
            if (tutte) piattaforma.salvaPreferenza("mappature", "")  // se un file non si scrive si riprova al prossimo avvio
        }
        for ((nome, testo) in piattaforma.leggiMappature().sortedBy { it.first.lowercase() }) {
            val voci = leggiAssegnazioni(testo)
            if (voci.isNotEmpty()) stato.midi.mappature += nome to testoAssegnazioni(voci, tipi = leggiTipi(testo))
        }
    }

    private fun testoFileMappatura(nome: String, voci: String) =
        "$INTESTAZIONE_MAPPATURA\n# nome: $nome\n" + testoAssegnazioni(leggiAssegnazioni(voci), "\n", leggiTipi(voci)) + "\n"

    /**
     * Salva con un nome le assegnazioni di un controller (null = tutte); lo stesso nome la sostituisce.
     * Le assegnazioni "per tutti i controller" (di prima) vanno con quelle del controller.
     */
    fun mappaturaSalva(nome: String, controller: String? = null) {
        val pulito = nome.filter { it >= ' ' }.trim().take(40)
        if (pulito.isEmpty()) return mostra("Scrivi un nome per la mappatura")
        val voci = stato.midi.assegnazioni.filter { controller == null || it.sorgente.controller == controller || it.sorgente.controller.isEmpty() }
        if (voci.isEmpty()) return mostra("Nessun comando assegnato da salvare")
        aggiungiMappatura(pulito, testoAssegnazioni(voci))
        mostra("Mappatura salvata: $pulito")
    }

    private fun aggiungiMappatura(nome: String, voci: String) {
        val m = stato.midi.mappature
        val i = m.indexOfFirst { it.first == nome }
        if (i >= 0) m[i] = nome to voci else m += nome to voci
        piattaforma.scriviMappatura(nome, testoFileMappatura(nome, voci))
    }

    /**
     * Carica una mappatura. Con `controller`: tutta la mappatura va a quel controller (anche se è stata fatta con
     * un altro) e prende il posto delle sue assegnazioni. Senza: ogni comando torna al suo controller e si
     * sostituiscono solo i comandi dei controller della mappatura.
     */
    fun mappaturaCarica(nome: String, controller: String? = null) {
        val voci = stato.midi.mappature.firstOrNull { it.first == nome }?.second ?: return
        val lette = leggiAssegnazioni(voci)
        val nuove = if (controller == null) lette else lette.map { it.copy(sorgente = it.sorgente.copy(controller = controller)) }.distinct()
        if (controller == null) {
            val dei = nuove.map { it.sorgente.controller }.toSet()
            stato.midi.assegnazioni.removeAll { "" in dei || it.sorgente.controller.isEmpty() || it.sorgente.controller in dei }
        } else {
            // anche quelle "per tutti" sugli stessi controlli: altrimenti un tasto farebbe due volte la stessa cosa
            val controlli = nuove.map { it.sorgente.copy(controller = "") }.toSet()
            stato.midi.assegnazioni.removeAll { it.sorgente.controller == controller || (it.sorgente.controller.isEmpty() && it.sorgente in controlli) }
        }
        stato.midi.assegnazioni += nuove
        stato.midi.tipi.keys.removeAll { k -> nuove.any { it.sorgente == k } }  // i controlli si riconoscono da capo
        for ((k, t) in leggiTipi(voci)) stato.midi.tipi[if (controller == null) k else k.copy(controller = controller)] = t
        jogCentrato.clear()
        salvaMidi()
        mostra("Mappatura caricata: $nome (${nuove.size} comandi)" + if (controller != null) " su $controller" else "")
    }

    fun mappaturaCancella(nome: String) {
        if (stato.midi.mappature.removeAll { it.first == nome }) piattaforma.scriviMappatura(nome, null)
    }

    fun mappaturaEsporta(nome: String) {
        val voci = stato.midi.mappature.firstOrNull { it.first == nome }?.second ?: return
        piattaforma.esportaFile("DVS - ${nomeFileSicuro(nome)}.txt", testoFileMappatura(nome, voci))
    }

    fun mappaturaImportaScegli() = piattaforma.scegliFile()

    /** Il file scelto dall'utente: diventa una mappatura salvata (nome dal file) e viene caricata. */
    fun mappaturaImporta(nomeFile: String, testo: String) {
        val voci = leggiAssegnazioni(testo)
        if (voci.isEmpty()) return mostra("Il file non contiene una mappatura MIDI di DVS")
        val nome = testo.lineSequence().firstOrNull { it.startsWith("# nome:") }?.substringAfter(':')?.filter { it >= ' ' }?.trim()?.take(40)
            ?.takeIf { it.isNotEmpty() } ?: nomeFile.substringBeforeLast('.').removePrefix("DVS - ").trim().take(40).ifEmpty { "Importata" }
        aggiungiMappatura(nome, testoAssegnazioni(voci, tipi = leggiTipi(testo)))
        mappaturaCarica(nome, stato.midi.scelto)  // sul controller scelto (il file può venire da un altro)
    }

    // ------------------------------------------------------------------ DVS
    private val istantaneaDvs = FloatArray(8 + 2 * StatoDvs.PUNTI_SCOPE)
    private var deckInAttesaPermesso = -1

    /** Tasto DVS del deck: il deck segue il vinile timecode (o torna normale). */
    fun dvs(d: Int) {
        val deck = stato.deck[d]
        if (deck.dvs) {
            deck.dvs = false
            ponte.impostaDeck(d, ParDeck.DVS, 0f)
            if (!stato.dvs.tempoVinile) return
            deck.pitch = tempoDelVinile(d)
            ponte.impostaDeck(d, ParDeck.PITCH, deck.pitch)  // il deck continua al tempo che gli dava il vinile
            return
        }
        if (!apriIngressoDvs(d)) return
        deck.dvs = true
        ponte.impostaDeck(d, ParDeck.DVS, 1f)
        val dvs = stato.dvs
        val coppia = if (dvs.dueInUso && d == 1) dvs.inUsoB else dvs.inUso
        mostra("DVS acceso sul deck ${deck.lettera}: ora segue il giradischi ${if (dvs.dueInUso) d + 1 else 1} (ingressi ${testoCoppia(coppia)})")
    }

    /** Apre l'ingresso della scheda se non è già aperto; false = non si può (e lo dice). */
    fun apriIngressoDvs(deckInAttesa: Int = -1): Boolean {
        val dvs = stato.dvs
        if (dvs.aperto) return true
        if (!piattaforma.haPermessoIngresso()) {
            deckInAttesaPermesso = deckInAttesa
            piattaforma.chiediPermessoIngresso()
            mostra("DVS: consenti l'uso dell'ingresso audio (serve per leggere il giradischi)")
            return false
        }
        dvs.schede = piattaforma.schedeIngresso()
        val scheda = dvs.scheda?.let { s -> dvs.schede.firstOrNull { it.id == s.id || it.nome == s.nome } }
            ?: dvs.schede.firstOrNull { it.usb }
        if (scheda == null) {
            mostra("DVS: collega la scheda audio USB con il giradischi, poi tocca di nuovo DVS")
            return false
        }
        // Si usano gli ingressi che la scheda ha davvero: quelli scelti che non ci sono (o non si aprono) si lasciano
        // perdere, senza errori: prima il giradischi 2, poi il giradischi 1 torna sugli ingressi 1-2.
        val n = coppieDi(scheda.canali)
        var a = if (dvs.coppia < n) dvs.coppia else 0
        var b = if (dvs.coppiaB in 0 until n && dvs.coppiaB != a) dvs.coppiaB else -1
        var errore = piattaforma.apriIngresso(scheda.id, scheda.canali, a, b)
        if (errore.isNotEmpty() && b >= 0) {
            b = -1
            errore = piattaforma.apriIngresso(scheda.id, scheda.canali, a, b)
        }
        if (errore.isNotEmpty() && a != 0) {
            a = 0
            errore = piattaforma.apriIngresso(scheda.id, scheda.canali, a, b)
        }
        if (errore.isNotEmpty()) {
            mostra("DVS: $errore")
            return false
        }
        // avviso: quali ingressi scelti mancano (oltre quelli dichiarati) o non si aprono
        val persa = if (a != dvs.coppia) dvs.coppia else if (dvs.coppiaB >= 0 && b < 0) dvs.coppiaB else -1
        if (persa >= 0) {
            val perche = if (scheda.canali in 1 until 2 * persa + 2) "non ha" else "non apre"
            mostra("DVS: ${scheda.nome} $perche gli ingressi ${testoCoppia(persa)}: giradischi 1 sugli ingressi ${testoCoppia(a)}" +
                if (b >= 0) ", giradischi 2 sui ${testoCoppia(b)}" else "")
        }
        dvs.scheda = scheda
        dvs.aperto = true
        dvs.inUso = a
        dvs.inUsoB = b
        dvs.dueInUso = b >= 0
        if (b < 0) dvs.giradischi = 0
        return true
    }

    fun permessoIngresso(concesso: Boolean) {
        val d = deckInAttesaPermesso
        deckInAttesaPermesso = -1
        if (!concesso) return mostra("Senza il permesso dell'ingresso audio il DVS non può leggere il giradischi")
        if (d >= 0) dvs(d) else apriIngressoDvs()
    }

    /** Schede collegate o scollegate (e all'apertura della scheda DVS delle opzioni). */
    fun dvsAggiornaSchede() {
        // l'uscita sulla scheda nuova si apre DOPO (uscitaSullaScheda): Android registra prima le uscite e poi gli
        // ingressi, e un'uscita già aperta in esclusiva sulla scheda gli faceva fallire la registrazione degli ingressi
        schedeCambiate = orologio()
        stato.opzioni.schedeUscita = piattaforma.schedeUscita()
        val dvs = stato.dvs
        dvs.schede = if (piattaforma.haPermessoIngresso()) piattaforma.schedeIngresso() else emptyList()
    }

    /** Il tempo del vinile (dal motore) come pitch, dentro l'escursione scelta (il fader deve poterlo mostrare). */
    private fun tempoDelVinile(d: Int): Float {
        val e = stato.opzioni.escursione / 100f
        val v = istantanea[d * 8 + 7].toFloat()
        return if (v.isFinite()) v.coerceIn(-e, e) else stato.deck[d].pitch
    }

    private fun chiudiIngressoDvs() {
        piattaforma.chiudiIngresso()
        stato.dvs.aperto = false
        for (deck in stato.deck) if (deck.dvs) {
            deck.dvs = false
            ponte.impostaDeck(deck.indice, ParDeck.DVS, 0f)
            deck.pitch = tempoDelVinile(deck.indice)
            ponte.impostaDeck(deck.indice, ParDeck.PITCH, deck.pitch)
        }
    }

    private fun riapriIngressoDvs() {
        if (!stato.dvs.aperto) return
        piattaforma.chiudiIngresso()
        stato.dvs.aperto = false
        if (!apriIngressoDvs()) chiudiIngressoDvs()
    }

    fun dvsScegliScheda(s: SchedaAudio) {
        stato.dvs.scheda = s
        riapriIngressoDvs()
        salvaDvs()
    }

    /** Ingressi del giradischi 1 (deck A; con un giradischi solo, di tutti i deck in DVS). */
    fun dvsCoppia(coppia: Int) {
        val d = stato.dvs
        d.coppia = coppia.coerceAtLeast(0)
        if (d.coppiaB == d.coppia) d.coppiaB = -1
        riapriIngressoDvs()
        salvaDvs()
    }

    /** Ingressi del giradischi 2 (deck B), -1 = nessuno. */
    fun dvsCoppiaB(coppia: Int) {
        val d = stato.dvs
        d.coppiaB = if (coppia < 0 || coppia == d.coppia) -1 else coppia
        if (d.coppiaB < 0) d.giradischi = 0
        riapriIngressoDvs()
        salvaDvs()
    }

    fun dvsGuadagno(db: Float) {
        stato.dvs.guadagnoDb = db.coerceIn(-12f, 24f)
        ponte.impostaDvs(ParDvs.GUADAGNO, stato.dvs.guadagnoDb)
        salvaDvs()
    }

    /** Tipo di timecode del giradischi 1 (g = 0) o 2 (g = 1). */
    fun dvsTipo(tipo: Int, g: Int = 0) {
        val t = tipo.coerceIn(0, TIPI_TIMECODE.size - 1)
        if (g == 1) stato.dvs.tipoB = t else stato.dvs.tipo = t
        ponte.impostaDvs(if (g == 1) ParDvs.TIPO_B else ParDvs.TIPO, TIPO_MOTORE_TIMECODE[t].toFloat())
        salvaDvs()
    }

    fun dvsGiri45(acceso: Boolean, g: Int = 0) {
        if (g == 1) stato.dvs.giri45B = acceso else stato.dvs.giri45 = acceso
        ponte.impostaDvs(if (g == 1) ParDvs.GIRI45_B else ParDvs.GIRI45, if (acceso) 1f else 0f)
        salvaDvs()
    }

    fun dvsAssoluta(acceso: Boolean) {
        stato.dvs.assoluta = acceso
        ponte.impostaDvs(ParDvs.ASSOLUTA, if (acceso) 1f else 0f)
        salvaDvs()
    }

    fun dvsSensibilita(v: Float) {
        stato.dvs.sensibilita = v.coerceIn(0f, 1f)
        ponte.impostaDvs(ParDvs.SENSIBILITA, stato.dvs.sensibilita)
        salvaDvs()
    }

    fun dvsProtezione(acceso: Boolean) {
        stato.dvs.protezione = acceso
        ponte.impostaDvs(ParDvs.PROTEZIONE, if (acceso) 1f else 0f)
        salvaDvs()
    }

    fun dvsTempoVinile(vinile: Boolean) {
        stato.dvs.tempoVinile = vinile
        ponte.impostaDvs(ParDvs.TEMPO_VINILE, if (vinile) 1f else 0f)
        // al tempo dell'app il fader riparte da 0 (prima mostrava il tempo del vinile: si moltiplicherebbero)
        if (!vinile) for (d in stato.deck) if (d.dvs && !d.sincro) {
            d.pitch = 0f
            ponte.impostaDeck(d.indice, ParDeck.PITCH, 0f)
        }
        salvaDvs()
    }

    fun dvsCalibra() {
        if (!stato.dvs.aperto) return mostra("DVS: prima attiva l'ingresso della scheda")
        ponte.impostaDvs(ParDvs.CALIBRA, giradischiMostrato().toFloat())
        mostra("Calibrazione: lascia girare il disco a velocità normale per un secondo")
    }

    /** 10 s del segnale timecode grezzo in un WAV (Musica/DVS), da mandare per studiare il disco vero. */
    private var registraDvsFino = 0L

    fun dvsRegistra() {
        if (!stato.dvs.aperto) return mostra("DVS: prima attiva l'ingresso della scheda")
        if (stato.mixer.rec || registraDvsFino != 0L) return mostra("C'è già una registrazione in corso")
        ponte.impostaDvs(ParDvs.REGISTRA, giradischiMostrato().toFloat())
        if (piattaforma.avviaRec() == null) {
            ponte.impostaDvs(ParDvs.REGISTRA, -1f)
            return mostra("Non riesco a creare il file")
        }
        registraDvsFino = orologio() + 10_000_000_000L
        mostra("Registro 10 s: play normale, poi piano piano, poi scratch veloce")
    }

    private fun controllaRegistraDvs() {
        if (registraDvsFino != 0L && orologio() >= registraDvsFino) fineRegistraDvs()
    }

    private fun fineRegistraDvs() {
        piattaforma.fermaRec()
        stato.mixer.rec = false
        ponte.impostaDvs(ParDvs.REGISTRA, -1f)
        registraDvsFino = 0L
        mostra("Segnale salvato in Musica/DVS: mandamelo in chat")
    }

    fun dvsAzzera() {
        val g = giradischiMostrato()
        ponte.impostaDvs(ParDvs.AZZERA, g.toFloat())
        dvsInizio(g, 0.0)
    }

    /** Punto 0: la puntina è all'inizio del disco, quel punto diventa l'inizio del brano (modalità assoluta). */
    fun dvsPuntoZero() {
        val dvs = stato.dvs
        if (!dvs.aperto || dvs.posizione < -1e8) return mostra("Punto 0: appoggia la puntina all'inizio del disco e fallo girare finché si legge la Posizione")
        val g = giradischiMostrato()
        dvsInizio(g, (if (g == 1) dvs.inizioB else dvs.inizio) + dvs.posizione)
        mostra("Punto 0 impostato: il brano comincia da qui")
    }

    private fun dvsInizio(g: Int, secondi: Double) {
        if (g == 1) stato.dvs.inizioB = secondi else stato.dvs.inizio = secondi
        ponte.impostaDvs(if (g == 1) ParDvs.INIZIO_B else ParDvs.INIZIO, secondi.toFloat())
        salvaDvs()
    }

    /** Con due giradischi: quale si vede (e si calibra) nella taratura. */
    fun dvsGiradischi(g: Int) {
        stato.dvs.giradischi = if (stato.dvs.dueInUso) g.coerceIn(0, 1) else 0
    }

    private fun giradischiMostrato() = if (stato.dvs.dueInUso) stato.dvs.giradischi else 0

    private fun aggiornaDvs() {
        val dvs = stato.dvs
        if (!dvs.aperto) return
        ponte.statoDvs(istantaneaDvs, giradischiMostrato())
        if (istantaneaDvs[4] < 0.5f) {
            // l'ingresso si è chiuso da solo: si spegne e si dice perché, niente riaperture automatiche (con la
            // Flow 8 ogni riapertura la faceva scollegare di nuovo, in un giro continuo)
            val motivo = piattaforma.erroreIngresso()
            chiudiIngressoDvs()
            return mostra("DVS spento: la scheda audio si è scollegata" + (if (motivo.isNotEmpty()) " ($motivo)" else "") + ". Tocca DVS per riprovare")
        }
        dvs.qualita = istantaneaDvs[0]
        dvs.velocita = istantaneaDvs[1]
        dvs.posizione = istantaneaDvs[2].toDouble()
        dvs.livello = istantaneaDvs[3]
        dvs.calibrato = istantaneaDvs[5] > 0.5f
        dvs.invertiti = istantaneaDvs[6] > 0.5f
        istantaneaDvs.copyInto(dvs.scope, 0, 8, 8 + 2 * StatoDvs.PUNTI_SCOPE)
        dvs.versioneScope++
    }

    private fun applicaDvs() {
        val dvs = stato.dvs
        ponte.impostaDvs(ParDvs.TIPO, TIPO_MOTORE_TIMECODE[dvs.tipo].toFloat())
        ponte.impostaDvs(ParDvs.GIRI45, if (dvs.giri45) 1f else 0f)
        ponte.impostaDvs(ParDvs.TIPO_B, TIPO_MOTORE_TIMECODE[dvs.tipoB].toFloat())
        ponte.impostaDvs(ParDvs.GIRI45_B, if (dvs.giri45B) 1f else 0f)
        ponte.impostaDvs(ParDvs.INIZIO, dvs.inizio.toFloat())
        ponte.impostaDvs(ParDvs.INIZIO_B, dvs.inizioB.toFloat())
        ponte.impostaDvs(ParDvs.ASSOLUTA, if (dvs.assoluta) 1f else 0f)
        ponte.impostaDvs(ParDvs.SENSIBILITA, dvs.sensibilita)
        ponte.impostaDvs(ParDvs.PROTEZIONE, if (dvs.protezione) 1f else 0f)
        ponte.impostaDvs(ParDvs.TEMPO_VINILE, if (dvs.tempoVinile) 1f else 0f)
        ponte.impostaDvs(ParDvs.GUADAGNO, dvs.guadagnoDb)
    }

    private fun salvaDvs() {
        val d = stato.dvs
        piattaforma.salvaPreferenza(
            "dvs",
            listOf(d.coppia.toFloat(), d.guadagnoDb, d.tipo.toFloat(), if (d.giri45) 1f else 0f, if (d.assoluta) 1f else 0f,
                d.sensibilita, if (d.protezione) 1f else 0f, d.coppiaB.toFloat(), d.tipoB.toFloat(), if (d.giri45B) 1f else 0f,
                d.inizio.toFloat(), d.inizioB.toFloat(), if (d.tempoVinile) 1f else 0f).joinToString(","),
        )
        d.scheda?.let { piattaforma.salvaPreferenza("dvsScheda", it.nome) }
    }

    private fun caricaDvs() {
        val d = stato.dvs
        piattaforma.leggiPreferenza("dvsScheda")?.let { d.scheda = SchedaAudio(-1, it, 2, true) }
        val v = piattaforma.leggiPreferenza("dvs")?.split(',')?.mapNotNull { it.toFloatOrNull() } ?: return
        if (v.size < 7) return
        if (v.size >= 8) {
            d.coppia = v[0].toInt().coerceAtLeast(0)
            d.coppiaB = v[7].toInt().coerceAtLeast(-1)
        } else if (v[0].toInt() == 2) {  // salvataggio di prima: "DUE" = 1-2 al deck A, 3-4 al deck B
            d.coppia = 0
            d.coppiaB = 1
        } else {
            d.coppia = v[0].toInt().coerceIn(0, 1)
        }
        d.guadagnoDb = v[1]
        d.tipo = famigliaTimecode(v[2].toInt())
        d.giri45 = v[3] > 0.5f
        d.assoluta = v[4] > 0.5f
        d.sensibilita = v[5]
        d.protezione = v[6] > 0.5f
        // salvataggi di prima: il giradischi 2 come l'1
        d.tipoB = v.getOrNull(8)?.toInt()?.let(::famigliaTimecode) ?: d.tipo
        d.giri45B = v.getOrNull(9)?.let { it > 0.5f } ?: d.giri45
        d.inizio = v.getOrNull(10)?.toDouble() ?: 0.0
        d.inizioB = v.getOrNull(11)?.toDouble() ?: 0.0
        d.tempoVinile = (v.getOrNull(12) ?: 0f) > 0.5f
    }

    // ------------------------------------------------------------------ pre-ascolto
    /** Tasto cuffia del canale: lo si ascolta in cuffia (prima del fader). */
    fun cuffia(canale: Int) {
        val c = stato.mixer.canale[canale]
        c.cuffia = !c.cuffia
        ponte.impostaMixer(ParMixer.CUFFIA, canale, if (c.cuffia) 1f else 0f)
        if (c.cuffia && !stato.cuffieAttive) mostra("Il pre-ascolto si sente con una scheda audio a 4 uscite: Opzioni › Audio")
    }

    fun mixCuffie(v: Float) {
        stato.mixer.mixCuffie = v.coerceIn(0f, 1f)
        ponte.impostaMixer(ParMixer.MIX_CUFFIE, 0, stato.mixer.mixCuffie)
    }

    fun volumeCuffie(v: Float) {
        stato.mixer.volumeCuffie = v.coerceIn(0f, 1f)
        ponte.impostaMixer(ParMixer.VOLUME_CUFFIE, 0, stato.mixer.volumeCuffie)
    }

    private fun nomeScheda() = if (stato.opzioni.mixerEsterno) "Mixer esterno" else "Pre-ascolto"

    /** Mixer esterno: deck A sulle uscite 1-2 della scheda, deck B sulle 3-4 (al posto del pre-ascolto). */
    fun mixerEsterno(acceso: Boolean) {
        if (acceso == stato.opzioni.mixerEsterno) return  // già così: niente da riaprire (né pre-ascolto da spegnere)
        stato.opzioni.mixerEsterno = acceso
        // spegnendo, prima si chiude l'uscita a 4 canali: al mixer vero non arriva per un attimo il mix interno
        if (!acceso) attivaCuffie(false)
        ponte.impostaMixer(ParMixer.ESTERNO, 0, if (acceso) 1f else 0f)
        if (acceso) {
            attivaCuffie(true)
        }
    }

    /** Scheda a 4 uscite da usare (con più schede collegate): si riapre subito se è già in uso. */
    fun scegliSchedaUscita(s: SchedaAudio) {
        stato.opzioni.schedaUscita = s.nome
        piattaforma.salvaPreferenza("uscitaScheda", s.nome)
        if (stato.cuffieAttive) {
            apriStereo(forza = true)
            stato.cuffieAttive = false
            attivaCuffie(true)
        } else apriStereo()
    }

    private var schedeCambiate: Long? = null  // quando è cambiato l'elenco delle schede (orologio), null = fatto

    /** Schede ferme da 3 s: pre-ascolto da riattivare, uscita stereo sulla scheda USB scelta (si riapre solo se cambia). */
    fun uscitaSullaScheda() {
        schedeCambiate = null
        // pre-ascolto scelto ma senza scheda: appena ne arriva una si riprova
        if (stato.opzioni.cuffie && !stato.cuffieAttive) attivaCuffie(true, silenzioso = true)
        // mixer interno: sulla scheda USB scelta, non dove la manda Android
        if (!stato.cuffieAttive) apriStereo()
        stato.opzioni.schedeUscita = piattaforma.schedeUscita()
        if (piattaforma.haPermessoIngresso()) stato.dvs.schede = piattaforma.schedeIngresso()  // ingressi arrivati dopo
    }

    private var uscitaStereo = 0  // scheda su cui è aperta l'uscita stereo (0 = quella di Android)

    /** Uscita stereo sulla scheda USB scelta nelle opzioni, altrimenti la prima; senza schede quella di Android. */
    private fun apriStereo(forza: Boolean = false) {
        val schede = piattaforma.schedeUscita()
        val id = (schede.firstOrNull { it.nome == stato.opzioni.schedaUscita } ?: schede.firstOrNull())?.id ?: 0
        if (!forza && id == uscitaStereo) return
        uscitaStereo = id
        // scheda staccata: il motore è già tornato da solo sull'uscita di Android
        if (!forza && id == 0) return
        piattaforma.apriCuffie(false, id)
    }

    /** Scheda a 4 uscite: master sulle 1-2 e cuffie sulle 3-4, o (mixer esterno) deck A sulle 1-2 e deck B sulle 3-4. */
    fun attivaCuffie(acceso: Boolean, silenzioso: Boolean = false) {
        if (!acceso) {
            stato.opzioni.cuffie = false
            // si torna in stereo sulla scheda USB scelta (non lasciarlo decidere ad Android: col mixer interno
            // l'utente non sentiva niente dalla scheda)
            if (stato.cuffieAttive) apriStereo(forza = true)
            stato.cuffieAttive = false
            return salvaOpzioni()
        }
        stato.opzioni.cuffie = true
        salvaOpzioni()
        val tutte = piattaforma.schedeUscita()
        val schede = tutte.filter { it.canali >= 4 || it.canali == 0 }  // 0 = non dichiarate: si prova
        // quella scelta nelle opzioni (es. il mixer, non il controller); se non c'è, la prima
        val scheda = schede.firstOrNull { it.nome == stato.opzioni.schedaUscita } ?: schede.firstOrNull()
        if (scheda == null) {
            val poche = tutte.firstOrNull()
            if (!silenzioso) mostra(
                if (poche != null) "${nomeScheda()}: ${poche.nome} ha ${poche.canali} uscite, ne servono 4"
                else "${nomeScheda()}: collega una scheda audio USB con 4 uscite",
            )
            return
        }
        val errore = piattaforma.apriCuffie(true, scheda.id)
        if (errore.isNotEmpty()) {
            if (!silenzioso) mostra("${nomeScheda()}: $errore")
            return
        }
        stato.cuffieAttive = true
        if (stato.opzioni.mixerEsterno && stato.mixer.rec) rec()  // col mixer esterno il motore non registra
        ponte.impostaMixer(ParMixer.MIX_CUFFIE, 0, stato.mixer.mixCuffie)
        ponte.impostaMixer(ParMixer.VOLUME_CUFFIE, 0, stato.mixer.volumeCuffie)
        if (!silenzioso) mostra(
            if (stato.opzioni.mixerEsterno) "Mixer esterno su ${scheda.nome}: deck A sulle uscite 1-2, deck B sulle 3-4"
            else "Pre-ascolto attivo su ${scheda.nome}: casse sulle uscite 1-2, cuffie sulle 3-4",
        )
    }

    // ------------------------------------------------------------------ One Deck e campionatore
    /** One Deck: deck A + campionatore al posto del deck B. */
    fun unDeck(acceso: Boolean) {
        stato.opzioni.unDeck = acceso
        // il campionatore cambia uscita (canale B / master): si ferma, così nessun suono salta da un posto all'altro
        ponte.campionatore(CmdCampione.FERMA, 0)
        ponte.impostaMixer(ParMixer.CAMPIONATORE_SU_B, 0, if (acceso) 1f else 0f)
        if (stato.mixer.tab == 2) stato.mixer.tab = 0
        if (acceso) {
            val b = stato.deck[1]
            if (b.inPlay) ponte.comando(1, Cmd.PLAY, 0.0)
            if (b.dvs) dvs(1)
        } else {
            if (stato.campionatore.scegliPer != null) chiudiLibreria()
            stato.campionatore.menu = null
        }
        salvaOpzioni()
    }

    /** Pad premuto: vuoto = sceglie il suono; in MODIFICA = menu del pad; altrimenti suona. */
    fun padCampione(i: Int) {
        val camp = stato.campionatore
        val pad = camp.pad[i]
        when {
            pad.brano == null -> if (pad.caricamento == null) apriSceltaCampione(i)
            camp.modifica -> camp.menu = i
            else -> ponte.campionatore(CmdCampione.PREMI, i)
        }
    }

    fun padCampioneRilascia(i: Int) {
        val camp = stato.campionatore
        if (camp.pad[i].brano != null && !camp.modifica) ponte.campionatore(CmdCampione.LASCIA, i)
    }

    fun modificaCampionatore() {
        val camp = stato.campionatore
        camp.modifica = !camp.modifica
        if (!camp.modifica) camp.menu = null
    }

    fun fermaCampionatore() = ponte.campionatore(CmdCampione.FERMA, 0)

    /** Volume del campionatore fuori da One Deck (0…1, come il master). */
    fun volumeCampionatore(v: Float) {
        stato.campionatore.volume = v.coerceIn(0f, 1f)
        ponte.impostaMixer(ParMixer.VOLUME_CAMPIONATORE, 0, stato.campionatore.volume)
    }

    fun apriSceltaCampione(i: Int) {
        val camp = stato.campionatore
        camp.menu = null
        camp.edit = null
        camp.scegliPer = i
        stato.libreriaAperta = true  // la stessa finestra della libreria, per il pad
        if (!piattaforma.haPermessoLibreria()) piattaforma.chiediPermessoLibreria() else aggiornaLibreria()
    }

    fun chiudiSceltaCampione() = chiudiLibreria()

    fun campioneModo(i: Int, modo: Int) {
        val pad = stato.campionatore.pad[i]
        pad.modo = modo.coerceIn(0, MODI_PAD.size - 1)
        ponte.campionatore(CmdCampione.MODO, i, pad.modo)
        salvaCampionatore()
    }

    fun campioneTogli(i: Int) {
        val pad = stato.campionatore.pad[i]
        caricamentiPad[i]?.cancel()
        pad.caricamento = null
        ponte.campionatore(CmdCampione.TOGLI, i)
        pad.brano = null
        pad.bpm = 0.0
        pad.aTempo = false
        ponte.tempoCampione(i, false, 0f)
        pad.waveform = null
        pad.durata = 0.0
        stato.campionatore.menu = null
        if (stato.campionatore.edit == i) stato.campionatore.edit = null
        campioniSalvati[i] = null  // tolto dall'utente: non torna alla prossima apertura
        aTempoSalvati[i] = false
        tagliSalvati[i] = null
        campioneTaglio(i, 0f, 0f)
    }

    /** EDIT del pad `i` (dal menu di MODIFICA): taglio di inizio e fine. */
    fun apriEditCampione(i: Int) {
        val camp = stato.campionatore
        if (camp.pad[i].brano == null) return
        camp.menu = null
        camp.edit = i
    }

    fun chiudiEditCampione() {
        stato.campionatore.edit = null
        salvaCampionatore()
    }

    /**
     * EDIT: il pad suona da `inizio` a `fine` secondi (fine 0 o oltre la durata = fino alla fine; almeno 10 ms).
     * `salva` = false mentre si trascina (si salva alla fine del gesto).
     */
    fun campioneTaglio(i: Int, inizio: Float, fine: Float, salva: Boolean = true) {
        val pad = stato.campionatore.pad[i]
        val durata = pad.durata.toFloat()
        var b = if (fine <= 0f || (durata > 0f && fine >= durata)) 0f else fine
        val a = inizio.coerceIn(0f, if (durata > 0f) maxOf(0f, durata - 0.01f) else Float.MAX_VALUE)
        if (b != 0f && b < a + 0.01f) b = a + 0.01f
        pad.inizio = a
        pad.fine = b
        ponte.taglioCampione(i, a, b)
        if (salva) salvaCampionatore()
    }

    /** A TEMPO del pad `i`: parte sulla battuta del deck che suona e va ai suoi BPM (serve il BPM del suono). */
    fun campioneATempo(i: Int, acceso: Boolean) {
        val pad = stato.campionatore.pad[i]
        if (acceso && pad.bpm <= 0) return mostra("Questo suono non ha un BPM: suona libero")
        pad.aTempo = acceso
        ponte.tempoCampione(i, acceso, pad.bpm.toFloat())
        salvaCampionatore()
    }

    /** EDIT: griglia magnetica accesa o spenta (taglio libero). */
    fun grigliaCampione(acceso: Boolean) {
        stato.campionatore.griglia = acceso
    }

    /** EDIT: ▶ ascolta il pad come se lo si suonasse (anche in MODIFICA). */
    fun ascoltaCampione(i: Int, giu: Boolean) {
        if (stato.campionatore.pad[i].brano == null) return
        ponte.campionatore(if (giu) CmdCampione.PREMI else CmdCampione.LASCIA, i)
    }

    /** Un brano della libreria va nel pad `i` (decodificato e analizzato come per i deck). */
    fun caricaCampione(i: Int, brano: Brano) {
        val pad = stato.campionatore.pad[i]
        stato.campionatore.scegliPer = null
        stato.libreriaAperta = false
        caricamentiPad[i]?.cancel()  // vale l'ultimo suono scelto, non l'ultimo che finisce di caricarsi
        pad.caricamento = 0f
        caricamentiPad[i] = scope.launch {
            try {
                // il pad suona solo il brano intero
                piattaforma.carica(brano) { c ->
                    pad.caricamento = c.progresso
                    if (c.finito) {
                        piattaforma.mettiNelCampionatore(c, i)
                        ponte.campionatore(CmdCampione.MODO, i, pad.modo)
                        pad.brano = brano
                        pad.bpm = c.bpm
                        pad.durata = c.durata
                        pad.waveform = c.waveform
                        pad.primo = c.primoBattito
                        pad.caricamento = null
                        // il taglio salvato vale solo se torna lo stesso suono; un suono nuovo suona tutto
                        val stesso = campioniSalvati[i] == brano.id
                        val t = tagliSalvati[i]?.takeIf { stesso }
                        pad.aTempo = stesso && aTempoSalvati[i] && c.bpm > 0
                        ponte.tempoCampione(i, pad.aTempo, c.bpm.toFloat())
                        tagliSalvati[i] = null
                        campioniSalvati[i] = null
                        aTempoSalvati[i] = false
                        campioneTaglio(i, t?.first ?: 0f, t?.second ?: 0f)
                    }
                }
            } catch (e: kotlinx.coroutines.CancellationException) {
                throw e
            } catch (e: Exception) {
                pad.caricamento = null
                mostra("Non riesco a leggere \"${brano.titolo}\" (${e.message ?: "formato non supportato"})")
            }
        }
    }

    private fun salvaCampionatore() {
        piattaforma.salvaPreferenza(
            "campionatore",
            stato.campionatore.pad.withIndex().joinToString(";") { (i, p) ->
                // pad non ancora ripristinato (libreria da leggere, file non trovato): resta il suono salvato
                val id = p.brano?.id ?: campioniSalvati[i] ?: -1
                val t = if (p.brano == null) tagliSalvati[i] ?: (0f to 0f) else p.inizio to p.fine
                val aTempo = if (p.brano == null) aTempoSalvati[i] else p.aTempo
                "$id:${p.modo}:${t.first}:${t.second}:${if (aTempo) 1 else 0}"
            },
        )
    }

    private fun caricaCampionatore() {
        val voci = piattaforma.leggiPreferenza("campionatore")?.split(';') ?: return
        for ((i, voce) in voci.take(8).withIndex()) {
            val parti = voce.split(':')
            campioniSalvati[i] = parti.getOrNull(0)?.toLongOrNull()?.takeIf { it >= 0 }
            val modo = parti.getOrNull(1)?.toIntOrNull()?.coerceIn(0, MODI_PAD.size - 1) ?: 0
            stato.campionatore.pad[i].modo = modo
            ponte.campionatore(CmdCampione.MODO, i, modo)
            val a = parti.getOrNull(2)?.toFloatOrNull()
            val b = parti.getOrNull(3)?.toFloatOrNull()
            tagliSalvati[i] = if (a != null && b != null && a.isFinite() && b.isFinite()) a to b else null
            aTempoSalvati[i] = parti.getOrNull(4) == "1"
        }
    }

    /** Dopo aver letto la libreria: i suoni del campionatore della volta prima tornano nei loro pad. */
    private fun ripristinaCampionatore() {
        if (campionatoreRipristinato || stato.libreria.isEmpty()) return
        campionatoreRipristinato = true
        for ((i, id) in campioniSalvati.withIndex()) {
            val brano = stato.libreria.firstOrNull { it.id == id } ?: continue
            if (stato.campionatore.pad[i].brano == null) caricaCampione(i, brano)
        }
    }

    // ------------------------------------------------------------------ opzioni
    fun apriOpzioni() {
        stato.opzioniAperte = true
    }

    fun chiudiOpzioni() {
        stato.opzioniAperte = false
        if (!stato.midi.learn && stato.midi.procedura == null) stato.midi.bersaglio = null
        salvaOpzioni()
    }

    fun aggiornaDiagnostica() {
        stato.diagnostica = piattaforma.diagnostica()
    }

    fun escursione(percento: Int) {
        stato.opzioni.escursione = percento
        faderPitch.clear()  // con la scala nuova i fader del controller devono riagganciare
        // riporta il pitch entro la nuova escursione (col SYNC il tempo lo dà la guida: resta agganciato)
        for (d in stato.deck) if (!d.sincro) impostaPitch(d.indice, d.pitch)
        salvaOpzioni()
    }

    /** Dopo aver cambiato frizione, avvio, frenata: li manda ai due deck. */
    fun applicaOpzioni() {
        val o = stato.opzioni
        for (d in 0..1) {
            ponte.impostaDeck(d, ParDeck.FRIZIONE, o.frizione)
            ponte.impostaDeck(d, ParDeck.AVVIO, o.avvio)
            ponte.impostaDeck(d, ParDeck.FRENATA, o.frenata)
        }
        ponte.impostaMixer(ParMixer.CURVA, 0, stato.mixer.curva.toFloat())
        ponte.impostaMixer(ParMixer.INVERTI, 0, if (stato.mixer.inverti) 1f else 0f)
        ponte.impostaMixer(ParMixer.ESTERNO, 0, if (o.mixerEsterno) 1f else 0f)
        ponte.impostaMixer(ParMixer.CAMPIONATORE_SU_B, 0, if (o.unDeck) 1f else 0f)
        ponte.impostaMixer(ParMixer.VOLUME_CAMPIONATORE, 0, stato.campionatore.volume)
    }

    fun salvaOpzioni() {
        val o = stato.opzioni
        piattaforma.salvaPreferenza(
            "opzioni",
            // il quinto valore era "scratch sulla waveform" (tolto): resta il posto, così le opzioni salvate si rileggono
            listOf(o.frizione, o.avvio, o.frenata, o.sensibilita, 0f, o.escursione.toFloat(),
                2f /* v[6]: ex buffer, ora lo regola il motore */, stato.mixer.curva.toFloat(), if (stato.mixer.inverti) 1f else 0f,
                if (o.unDeck) 1f else 0f, if (o.cuffie) 1f else 0f, if (o.mixerEsterno) 1f else 0f, 0f /* v[12]: ex modo compatibile */, if (o.usbDiretto) 1f else 0f,
                if (o.autogain) 1f else 0f, stato.zoomSecondi).joinToString(","),
        )
    }

    private fun caricaOpzioni() {
        val v = piattaforma.leggiPreferenza("opzioni")?.split(',')?.mapNotNull { it.toFloatOrNull() } ?: return
        if (v.size < 9) return
        val o = stato.opzioni
        o.frizione = v[0]
        o.avvio = v[1]
        o.frenata = v[2]
        o.sensibilita = v[3]
        o.escursione = v[5].toInt()
        stato.mixer.curva = v[7].toInt()
        stato.mixer.inverti = v[8] > 0.5f
        if (v.size >= 11) {
            o.unDeck = v[9] > 0.5f
            o.cuffie = v[10] > 0.5f
        }
        if (v.size >= 12) o.mixerEsterno = v[11] > 0.5f
        if (v.size >= 14) o.usbDiretto = v[13] > 0.5f
        if (v.size >= 15) o.autogain = v[14] > 0.5f
        if (v.size >= 16) stato.zoomSecondi = v[15].coerceIn(1.5f, 60f)
    }
}

/** Fase del lampeggio (250 ms), la stessa per schermo e LED. */
fun lampoCue(): Boolean = System.nanoTime() / 250_000_000L % 2 == 0L

/** Luce del Play: fissa in play, lampeggia mentre suona solo finché si tiene CUE / un hot cue (Play lo fa restare). */
fun lucePlay(deck: StatoDeck, lampo: Boolean): Boolean = deck.inPlay && (!deck.anteprima || lampo)

/** Luce del CUE come sui CDJ: fissa da fermo sul cue, lampeggia (`lampo`) da fermo altrove, spenta in play. */
fun luceCue(deck: StatoDeck, lampo: Boolean): Boolean =
    deck.brano != null && !deck.inPlay && !deck.dvs && (abs(deck.posizione - deck.cue) < 0.02 || lampo)
