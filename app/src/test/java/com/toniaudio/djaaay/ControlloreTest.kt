package com.toniaudio.djaaay

import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner

@RunWith(RobolectricTestRunner::class)
class ControlloreTest {
    private val ponte = PonteFinto()
    private val piattaforma = PiattaformaFinta()
    private val stato = StatoApp()
    private val c = Controllore(stato, ponte, piattaforma, CoroutineScope(Dispatchers.Unconfined))

    private fun carica(d: Int, bpm: Double, primo: Double) {
        val deck = stato.deck[d]
        deck.brano = branoFinto(d + 1L, "Brano $d", "", 300)
        deck.bpm = bpm
        deck.primoBattito = primo
        deck.durata = 300.0
    }

    @Test
    fun syncEUnInterruttoreCheSegueIlMotore() {
        carica(0, 100.0, 0.0)
        carica(1, 98.0, 0.2)
        c.impostaPitch(0, 0.02f)  // A suona a 102 BPM
        c.sync(1)
        assertTrue(stato.deck[1].sincro)
        assertEquals(1f, ponte.deck[1 to ParDeck.SINCRO])
        assertEquals(102.0 / 98.0 - 1.0, stato.deck[1].pitch.toDouble(), 1e-5)  // subito, prima del motore
        // sul fader resta il pitch nominale anche se il motore corregge un po' (come djay): fermo
        ponte.istantanea[8 + 7] = 0.031
        c.aggiornaDaMotore()
        assertEquals((102.0 / 98.0 - 1.0).toFloat(), stato.deck[1].pitch, 1e-6f)
        assertEquals(stato.deck[0].bpmMostrati, stato.deck[1].bpmMostrati, 1e-3)
        // SYNC su A: B smette di seguire, A segue B
        c.sync(0)
        assertTrue(stato.deck[0].sincro)
        assertTrue(!stato.deck[1].sincro)
        assertEquals(0f, ponte.deck[1 to ParDeck.SINCRO])
        assertEquals(0.031f, ponte.deck[1 to ParDeck.PITCH]!!, 1e-6f)  // B resta al tempo a cui suonava davvero (dal motore)
        // muovere il pitch a mano stacca il SYNC
        c.impostaPitch(0, 0.01f)
        assertTrue(!stato.deck[0].sincro)
        assertEquals(0f, ponte.deck[0 to ParDeck.SINCRO])
        // ritoccato SYNC acceso: resta acceso e chiede di rimettere i kick in fase; tenuto: si spegne
        c.sync(1)
        c.sync(1)
        assertTrue(stato.deck[1].sincro)
        assertEquals(PonteFinto.Comando(1, Cmd.ALLINEA, 0.0, 0.0), ponte.comandi.last())
        c.syncSpento(1)
        assertTrue(!stato.deck[1].sincro)
    }

    @Test
    fun laGrigliaArrivaAlMotoreQuandoSiCaricaUnBrano() {
        c.caricaBrano(0, branoFinto(5, "Mix lungo", "", 600))
        val g = ponte.griglie[0]!!
        assertEquals(60.0 / 98.0, g.first, 1e-9)
        assertEquals(0.37, g.second, 1e-9)
    }

    @Test
    fun syncOltreLEscursioneNonCambiaNiente() {
        carica(0, 128.0, 0.0)
        carica(1, 90.0, 0.0)
        c.sync(1)
        assertEquals(0f, stato.deck[1].pitch)
        assertNotNull(stato.messaggio)
        assertTrue(stato.messaggio!!.contains("±8%"))
    }

    @Test
    fun loopParteDallaBattutaEAccorciaConLeFrecce() {
        carica(0, 120.0, 0.25)  // battuta = 0,5 s, battute a 0,25 0,75 1,25…
        stato.deck[0].posizione = 10.4  // dentro la battuta che inizia a 10,25
        c.loopTocco(0)
        val loop = ponte.comandi.last()
        assertEquals(Cmd.LOOP, loop.tipo)
        assertEquals(10.25, loop.a, 1e-9)
        assertEquals(10.25 + 4 * 0.5, loop.b, 1e-9)  // 4 battute
        c.loopLunghezza(0, -1)
        assertEquals(10.25 + 2 * 0.5, ponte.comandi.last().b, 1e-9)
        assertEquals("2", etichettaLoop(LUNGHEZZE_LOOP[stato.deck[0].loopIndice]))
        repeat(10) { c.loopLunghezza(0, -1) }
        assertEquals("1/32", etichettaLoop(LUNGHEZZE_LOOP[stato.deck[0].loopIndice]))
        c.loopTocco(0)
        assertEquals(0.0, ponte.comandi.last().b, 0.0)
        assertTrue(!stato.deck[0].loopAttivo)
    }

    @Test
    fun loopSullaGrigliaVariabileDallaBattutaPiuVicina() {
        carica(0, 110.0, 0.3)
        val deck = stato.deck[0]
        // brano che rallenta: ogni battuta 10 ms più lunga della precedente
        val b = DoubleArray(60)
        b[0] = 0.3
        for (k in 1 until b.size) b[k] = b[k - 1] + 0.5 + 0.01 * k
        deck.battiti = b
        assertEquals(12.5, deck.battutaA(deck.tempoDellaBattuta(12.5)), 1e-9)
        // premuto un attimo prima della battuta 20: il loop parte da lì e dura 4 battute vere
        deck.posizione = b[20] - 0.03
        c.loopTocco(0)
        assertEquals(b[20], ponte.comandi.last().a, 1e-9)
        assertEquals(b[24], ponte.comandi.last().b, 1e-9)
        c.loopLunghezza(0, -1)
        assertEquals(b[22], ponte.comandi.last().b, 1e-9)
        // mezza battuta: si aggancia alla mezza più vicina
        c.loopTocco(0)
        repeat(2) { c.loopLunghezza(0, -1) }  // 2 → 1 → 1/2
        deck.posizione = b[30] + 0.55 * (b[31] - b[30])
        c.loopTocco(0)
        assertEquals((b[30] + b[31]) / 2, ponte.comandi.last().a, 1e-9)
        assertEquals(b[31], ponte.comandi.last().b, 1e-9)
    }

    @Test
    fun hotCueTenutoDaFermoSuonaLasciatoTorna() {
        carica(0, 120.0, 0.0)
        val deck = stato.deck[0]
        deck.hotCue[1] = 30.0
        // da fermo: premuto = ascolto, lasciato = torna e si ferma (lo fa il motore)
        c.hotCueGiu(0, 1)
        assertEquals(PonteFinto.Comando(0, Cmd.HOT_CUE_GIU, 30.0, 1.0), ponte.comandi.last())
        c.hotCueTieni(0, 1)  // tenuto a lungo mentre suona: non si cancella
        assertEquals(30.0, deck.hotCue[1]!!, 0.0)
        c.hotCueSu(0, 1)
        assertEquals(PonteFinto.Comando(0, Cmd.HOT_CUE_SU, 0.0, 1.0), ponte.comandi.last())
        c.hotCueTocco(0, 1)  // il tocco dello schermo dopo un ascolto non salta
        assertEquals(Cmd.HOT_CUE_SU, ponte.comandi.last().tipo)
        // in play: salta e continua
        deck.inPlay = true
        c.hotCueGiu(0, 1)
        assertEquals(PonteFinto.Comando(0, Cmd.VAI, 30.0, 0.0), ponte.comandi.last())
        c.hotCueSu(0, 1)
        assertEquals(Cmd.VAI, ponte.comandi.last().tipo)
        // luce del Play: lampeggia mentre si ascolta tenendo il tasto, fissa in play vero
        assertTrue(lucePlay(deck, false))
        deck.anteprima = true
        assertEquals(false, lucePlay(deck, false))
        assertTrue(lucePlay(deck, true))
    }

    @Test
    fun hotCuePrimaFissaPoiSalta() {
        carica(0, 120.0, 0.0)
        stato.deck[0].posizione = 42.0
        c.hotCue(0, 2)
        assertEquals(42.0, stato.deck[0].hotCue[2]!!, 0.0)
        stato.deck[0].posizione = 80.0
        c.hotCue(0, 2)
        assertEquals(PonteFinto.Comando(0, Cmd.VAI, 42.0, 0.0), ponte.comandi.last())
        c.cancellaHotCue(0, 2)
        assertNull(stato.deck[0].hotCue[2])
    }

    /** La battuta `x` è la prima di una misura (numero multiplo di 4). */
    private fun primaDellaMisura(x: Double) = kotlin.math.abs(x - 4.0 * kotlin.math.round(x / 4.0)) < 1e-9

    @Test
    fun grigliaCorrettaAManoESalvataPerBrano() {
        carica(0, 120.0, 0.1)
        // ◀ ▶: tutta la griglia si sposta
        c.grigliaSposta(0, 0.005)
        assertEquals(0.105, stato.deck[0].primoBattito, 1e-9)
        assertEquals(0.105, ponte.griglie[0]!!.second, 1e-9)
        // QUI: la battuta più vicina alla puntina va lì ed è la prima della misura
        stato.deck[0].posizione = 10.62
        c.grigliaQui(0)
        assertTrue(primaDellaMisura(stato.deck[0].battutaA(10.62)))
        // ×2 e ÷2
        c.grigliaTempo(0, doppio = true)
        assertEquals(240.0, stato.deck[0].bpm, 0.0)
        c.grigliaTempo(0, doppio = false)
        c.grigliaTempo(0, doppio = false)
        assertEquals(60.0, stato.deck[0].bpm, 0.0)
        assertEquals(1.0, ponte.griglie[0]!!.first, 1e-9)  // periodo in secondi
        // griglia variabile: ×2 mette una battuta in mezzo, QUI toglie le prime per far cadere la misura qui
        stato.deck[1].brano = branoFinto(9L, "Mix", "", 300)
        stato.deck[1].bpm = 100.0
        stato.deck[1].battiti = DoubleArray(40) { 0.5 + 0.6 * it }
        c.grigliaTempo(1, doppio = true)
        assertEquals(79, stato.deck[1].battiti!!.size)
        assertEquals(0.8, stato.deck[1].battiti!![1], 1e-9)
        stato.deck[1].posizione = 3.5  // loop acceso dalla battuta 10: dopo QUI la numerazione cambia, il loop no
        c.loopTocco(1)
        stato.deck[1].posizione = 0.5 + 0.3 * 7 + 0.01
        c.grigliaQui(1)
        assertTrue(primaDellaMisura(stato.deck[1].battutaA(stato.deck[1].posizione)))
        c.loopLunghezza(1, 1)  // 4 → 8 battute dallo stesso inizio (le battute ora sono spostate di 10 ms)
        assertEquals(3.5, ponte.comandi.last().a, 1e-9)
        assertEquals(3.5 + 8 * 0.3, ponte.comandi.last().b, 1e-9)
        // salvata: ricaricando il brano torna la griglia corretta, non quella dell'analisi
        val testo = piattaforma.preferenze["griglia:${stato.deck[0].brano!!.chiave}"]!!
        assertTrue(testo.startsWith("60.0;"))
        // tenendo QUI si torna a quella dell'analisi (qui non c'è: il brano non è passato dal caricamento)
        c.grigliaRipristina(0)
        assertEquals(60.0, stato.deck[0].bpm, 0.0)
    }

    @Test
    fun grigliaCorrettaRicaricandoIlBrano() {
        val brano = branoFinto(5L, "Brano", "", 200)
        piattaforma.brani = listOf(brano)
        c.caricaBrano(0, brano)
        assertEquals(98.0, stato.deck[0].bpm, 0.0)  // dall'analisi (finta)
        c.grigliaTempo(0, doppio = true)
        c.caricaBrano(1, brano)
        assertEquals(196.0, stato.deck[1].bpm, 0.0)  // la correzione è del brano: vale anche sull'altro deck
        c.grigliaRipristina(1)
        assertEquals(98.0, stato.deck[1].bpm, 0.0)
        c.caricaBrano(1, brano)
        assertEquals(98.0, stato.deck[1].bpm, 0.0)
    }

    @Test
    fun quantizeESlip() {
        carica(0, 120.0, 0.0)  // battute ogni 0,5 s
        c.quantize(0)
        stato.deck[0].posizione = 4.12
        c.hotCue(0, 0)
        assertEquals(4.0, stato.deck[0].hotCue[0]!!, 1e-9)  // sulla battuta più vicina
        // in play il salto tiene la fase: lo scarto dalla battuta lo calcola il motore (b = 1)
        stato.deck[0].inPlay = true
        stato.deck[0].posizione = 20.03
        c.hotCue(0, 0)
        assertEquals(PonteFinto.Comando(0, Cmd.VAI, 4.0, 1.0), ponte.comandi.last())
        // senza quantize si salta esattamente all'hot cue
        c.quantize(0)
        c.hotCue(0, 0)
        assertEquals(4.0, ponte.comandi.last().a, 1e-9)
        // SLIP va al motore
        c.slip(0)
        assertEquals(1f, ponte.deck[0 to ParDeck.SLIP])
        c.slip(0)
        assertEquals(0f, ponte.deck[0 to ParDeck.SLIP])
    }

    @Test
    fun escursionePiuPiccolaRiportaIlPitchNelLimite() {
        c.escursione(16)
        c.impostaPitch(0, 0.12f)
        assertEquals(0.12f, stato.deck[0].pitch)
        c.escursione(8)
        assertEquals(0.08f, stato.deck[0].pitch)
        assertEquals(0.08f, ponte.deck[0 to ParDeck.PITCH])
    }

    @Test
    fun nonCaricaSuUnDeckCheSuona() {
        val brano = branoFinto(7, "Funky", "", 200)
        stato.deck[0].inPlay = true
        c.caricaBrano(0, brano)
        assertTrue(piattaforma.caricati.isEmpty())
        stato.deck[0].inPlay = false
        c.caricaBrano(0, brano)
        assertEquals(listOf(7L to 0), piattaforma.caricati)
        assertEquals(98.0, stato.deck[0].bpm, 0.0)
        assertNull(stato.deck[0].caricamento)
        assertEquals(listOf(7L), stato.recenti)
        assertEquals(98.0, stato.bpmNoti[brano.chiave]!!, 0.0)
    }

    @Test
    fun ilBranoSuonaGiaMentreSiCarica() {
        val pausa = kotlinx.coroutines.CompletableDeferred<Unit>()
        piattaforma.pausa = pausa
        c.caricaBrano(1, branoFinto(9, "Lungo", "", 400))
        // l'inizio è pronto: il brano è già nel deck, il resto arriva
        assertEquals(listOf(9L to 1), piattaforma.caricati)
        assertEquals("Lungo", stato.deck[1].brano?.titolo)
        assertEquals(0.1f, stato.deck[1].caricamento)
        assertEquals(0.0, stato.deck[1].bpm, 0.0)
        pausa.complete(Unit)
        assertNull(stato.deck[1].caricamento)
        assertEquals(98.0, stato.deck[1].bpm, 0.0)
        assertEquals(1, piattaforma.caricati.size)  // nel deck una volta sola
    }

    @Test
    fun playPremutoMentreArrivaIlPrimoPezzo() {
        val inizio = kotlinx.coroutines.CompletableDeferred<Unit>()
        piattaforma.pausaInizio = inizio
        c.caricaBrano(0, branoFinto(9, "Lungo", "", 400))
        c.playPausa(0)  // deck ancora vuoto: Play aspetta il brano
        assertTrue(ponte.comandi.none { it.deck == 0 && (it.tipo == Cmd.PLAY || it.tipo == Cmd.PLAY_PAUSA) })
        inizio.complete(Unit)
        assertEquals(listOf(9L to 0), piattaforma.caricati)
        assertTrue(ponte.comandi.any { it.deck == 0 && it.tipo == Cmd.PLAY && it.a == 1.0 })
        c.playPausa(0)  // ora è nel deck: Play/Pausa normale
        assertEquals(Cmd.PLAY_PAUSA, ponte.comandi.last { it.deck == 0 }.tipo)
    }

    @Test
    fun opzioniSalvateERilette() {
        stato.opzioni.frizione = 0.8f
        c.curva(2)
        c.escursione(16)
        c.chiudiOpzioni()
        val nuovo = StatoApp()
        Controllore(nuovo, PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(0.8f, nuovo.opzioni.frizione)
        assertEquals(2, nuovo.mixer.curva)
        assertEquals(16, nuovo.opzioni.escursione)
    }

    @Test
    fun statoDalMotoreAOgniFotogramma() {
        ponte.istantanea[0] = 12.5
        ponte.istantanea[3] = 1.0
        ponte.istantanea[8 + 1] = 200.0
        ponte.istantanea[18] = 1.0
        c.aggiornaDaMotore()
        assertEquals(12.5, stato.deck[0].posizione, 0.0)
        assertTrue(stato.deck[0].inPlay)
        assertEquals(200.0, stato.deck[1].durata, 0.0)
        assertTrue(stato.mixer.rec)
    }

    @Test
    fun effettiIndipendentiCheSuonanoInsieme() {
        val fx = stato.deck[0].fx
        var ora = 0L
        c.orologio = { ora }
        // tocco breve sul tasto A dell'ECHO: resta acceso (HOLD); il ROLL tenuto suona insieme finché è premuto
        c.fxTasto(0, 0, true)
        c.fxTasto(0, 0, false)
        assertTrue(fx.accesi[0] && fx.tenuti[0])
        c.fxTasto(0, 3, true)
        assertTrue(fx.accesi[3])
        assertEquals(1f, ponte.fx[Triple(0, ParFx.ACCESO, 0)])
        assertEquals(1f, ponte.fx[Triple(0, ParFx.ACCESO, 3)])
        ora += 600_000_000L
        c.fxTasto(0, 3, false)
        assertEquals(false, fx.accesi[3])
        assertTrue(fx.accesi[0])
        // un altro tocco sull'ECHO lo spegne (svanisce con la coda)
        c.fxTasto(0, 0, true)
        c.fxTasto(0, 0, false)
        assertEquals(false, fx.accesi[0])
        assertEquals(0f, ponte.fx[Triple(0, ParFx.ACCESO, 0)])
    }

    @Test
    fun fxSuAeBInsiemeConGliStessiKnob() {
        // il REVERB acceso su A e su B: due interruttori indipendenti
        c.fxTasto(0, 2, true); c.fxTasto(0, 2, false)
        c.fxTasto(1, 2, true); c.fxTasto(1, 2, false)
        assertTrue(stato.deck[0].fx.accesi[2] && stato.deck[1].fx.accesi[2])
        assertEquals(1f, ponte.fx[Triple(0, ParFx.ACCESO, 2)])
        assertEquals(1f, ponte.fx[Triple(1, ParFx.ACCESO, 2)])
        // il trackpad regola soltanto: i knob valgono per A e B, l'accensione non cambia
        c.fxTrackpadGiu(2, 0.3f, 0.8f)
        c.fxTrackpadSu(2)
        for (d in 0..1) {
            assertEquals(0.3f, stato.deck[d].fx.knob1[2])
            assertEquals(0.8f, stato.deck[d].fx.param1[2], 1e-6f)
            assertEquals(0.3f, ponte.fx[Triple(d, ParFx.DRY_WET, 2)])
            assertTrue(stato.deck[d].fx.accesi[2])
        }
        // spento su B, resta su A
        c.fxTasto(1, 2, true); c.fxTasto(1, 2, false)
        assertEquals(false, stato.deck[1].fx.accesi[2])
        assertTrue(stato.deck[0].fx.accesi[2])
        // un trackpad toccato da spento non accende niente
        c.fxTrackpadGiu(1, 0.5f, 0.5f)
        c.fxTrackpadSu(1)
        assertTrue(stato.deck.none { it.fx.accesi[1] })
        // knob dal MIDI: comando comune (salvato col deck 0), vale per tutti e due
        assertEquals(false, AzioneMidi.FX_ECHO_1.perDeck)
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(false, 0, 50), AzioneMidi.FX_ECHO_1, 0)
        cc(0, 50, 127)
        assertEquals(1f, stato.deck[0].fx.dryWet[0])
        assertEquals(1f, stato.deck[1].fx.dryWet[0])
    }

    @Test
    fun fxDalMidiToccoAccendeTenutoSuonaFinchePremuto() {
        var ora = 0L
        c.orologio = { ora }
        val fx = stato.deck[0].fx
        c.learnScegli(AzioneMidi.FX_ROLL, 0)
        nota(40, 127)
        nota(40, 0)  // assegnato
        // tocco breve: sceglie il ROLL e resta acceso; il tocco dopo lo spegne
        nota(40, 127)
        assertTrue(fx.acceso)
        assertEquals(3, fx.tipo)
        assertEquals(1f, ponte.fx[Triple(0, ParFx.ACCESO, 3)])
        ora += 100_000_000L
        nota(40, 0)
        assertTrue(fx.acceso)
        nota(40, 127)
        assertEquals(false, fx.acceso)
        assertEquals(0f, ponte.fx[Triple(0, ParFx.ACCESO, 3)])
        nota(40, 0)
        assertEquals(false, fx.acceso)
        // tenuto: suona finché è premuto
        nota(40, 127)
        ora += 600_000_000L
        assertTrue(fx.acceso)
        nota(40, 0)
        assertEquals(false, fx.acceso)
        // tenuto e bloccato col tasto HOLD: resta acceso anche lasciando; HOLD di nuovo lo spegne
        c.learnScegli(AzioneMidi.FX_HOLD, 0)
        nota(41, 127)
        nota(41, 0)
        nota(40, 127)
        nota(41, 127)
        nota(41, 0)
        ora += 1_000_000_000L
        nota(40, 0)
        assertTrue(fx.acceso)
        assertTrue(fx.hold)
        nota(41, 127)
        assertEquals(false, fx.acceso)
        // tasto tenuto e intanto un tocco sul trackpad dello stesso effetto: resta acceso finché il tasto è giù
        nota(40, 127)
        c.fxTrackpadGiu(3, 0.5f, 0.5f)
        c.fxTrackpadSu(3)
        assertTrue(fx.acceso)
        ora += 600_000_000L
        nota(40, 0)
        assertEquals(false, fx.acceso)
        // manopole dell'effetto scelto: knob 1 del roll = dry/wet
        c.learnScegli(AzioneMidi.FX_DRY_WET, 0)
        cc(0, 30, 10)
        cc(0, 30, 0)
        assertEquals(0f, fx.knob1[3])
        assertEquals(0f, fx.dryWet[3])  // knob 1 del roll = dry/wet
    }

    @Test
    fun fxOgniTipoRicordaLeRegolazioniEIlTempoSegueBpmEPitch() {
        c.fxTipo(1, 0)
        c.fxManopola(1, 1, 0.9f)  // knob 2 dell'echo: 1/1 (indice 4 nel motore)
        assertEquals(4f, ponte.fx[Triple(1, ParFx.SCELTA, 0)])
        c.fxTipo(1, 1)
        c.fxManopola(1, 0, 0.2f)  // knob 1 del tape: quantità = livello e feedback insieme
        c.fxManopola(1, 2, 0.7f)  // damp: solo il reverb, sul tape non fa niente
        assertEquals(0.9f, stato.deck[1].fx.knob2[0])
        assertEquals(0.2f, stato.deck[1].fx.param2[1])
        assertEquals(0.2f, ponte.fx[Triple(1, ParFx.PARAM2, 1)])
        assertEquals(0.2f, ponte.fx[Triple(1, ParFx.DRY_WET, 1)])
        carica(1, 100.0, 0.0)
        c.impostaPitch(1, 0.05f)
        c.aggiornaDaMotore()
        assertEquals((0.6 / 1.05).toFloat(), ponte.fx[Triple(1, ParFx.BATTITO, 0)]!!, 1e-5f)
        assertEquals("1/8", testoFx(0, 1, 0f))
        assertEquals("3/16", testoFx(0, 1, 0.3f))
        assertEquals("10 ms", testoFx(1, 1, 0f))
        assertEquals("100 ms", testoFx(1, 1, 0.5f))
        assertEquals("1000 ms", testoFx(1, 1, 1f))
        assertEquals("50%", testoFx(1, 0, 0.5f))
        // slip roll: tono ±12 st, centro normale
        assertEquals("-12 st", testoFx(3, 1, 0f))
        assertEquals("normale", testoFx(3, 1, 0.5f))
        assertEquals("+12 st", testoFx(3, 1, 1f))
    }

    private fun cc(canale: Int, numero: Int, valore: Int) = c.midi(MessaggioMidi(SorgenteMidi(false, canale, numero), valore))
    private fun nota(numero: Int, velocity: Int) = c.midi(MessaggioMidi(SorgenteMidi(true, 0, numero), velocity))

    @Test
    fun lettoreMidiCapisceRunningStatusEIgnoraIlResto() {
        val letti = mutableListOf<MessaggioMidi>()
        val l = LettoreMidi()
        // CC 7 = 100 sul canale 2, poi (running status) CC 8 = 5, clock in mezzo, sysex, note on/off
        val byte = byteArrayOf(0xB1.toByte(), 7, 100, 8, 0xF8.toByte(), 5, 0xF0.toByte(), 1, 2, 3, 0xF7.toByte(),
            0x90.toByte(), 60, 127, 0x80.toByte(), 60, 64, 0x90.toByte(), 61, 0)
        l.leggi(byte, 0, 6) { letti += it }  // arriva a pezzi
        l.leggi(byte, 6, byte.size - 6) { letti += it }
        assertEquals(
            listOf(
                MessaggioMidi(SorgenteMidi(false, 1, 7), 100),
                MessaggioMidi(SorgenteMidi(false, 1, 8), 5),
                MessaggioMidi(SorgenteMidi(true, 0, 60), 127),
                MessaggioMidi(SorgenteMidi(true, 0, 60), 0),
                MessaggioMidi(SorgenteMidi(true, 0, 61), 0),
            ),
            letti,
        )
    }

    @Test
    fun learnAssegnaEPoiIlControllerComanda() {
        c.learnAttiva(true)
        c.learnScegli(AzioneMidi.CROSSFADER, 0)
        cc(0, 8, 64)  // assegnato
        assertNull(stato.midi.bersaglio)
        cc(0, 8, 127)
        assertEquals(1f, stato.mixer.crossfader)
        assertEquals(1f, ponte.mixer[ParMixer.CROSSFADER to 0])
        // Play A su una nota: si assegna alla pressione, il rilascio non fa niente
        c.learnScegli(AzioneMidi.PLAY, 0)
        nota(46, 127)
        nota(46, 0)
        carica(0, 120.0, 0.0)
        nota(46, 100)
        assertEquals(Cmd.PLAY_PAUSA, ponte.comandi.last().tipo)
        // CUE B: premuto e rilasciato
        c.learnScegli(AzioneMidi.CUE, 1)
        cc(0, 20, 127)
        cc(0, 20, 0)
        cc(0, 20, 127)
        assertEquals(Cmd.CUE_GIU, ponte.comandi.last().tipo)
        cc(0, 20, 0)
        assertEquals(Cmd.CUE_SU, ponte.comandi.last().tipo)
        // filtro: 64 = centro (spento)
        c.learnScegli(AzioneMidi.FILTRO, 1)
        cc(0, 14, 10)
        cc(0, 14, 64)
        assertEquals(0f, stato.mixer.canale[1].filtro)
        // lo stesso controllo riassegnato toglie il vecchio comando
        c.learnScegli(AzioneMidi.VOLUME, 0)
        cc(0, 8, 30)
        assertEquals(listOf(AzioneMidi.VOLUME), stato.midi.assegnazioni.filter { it.sorgente == SorgenteMidi(false, 0, 8) }.map { it.azione })
        // salvate e ricaricate
        val altro = Controllore(StatoApp(), PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(stato.midi.assegnazioni.toSet(), altro.stato.midi.assegnazioni.toSet())
    }

    @Test
    fun proceduraGuidataUnControlloAllaVolta() {
        c.proceduraInizia(listOf(AzioneMidi.CROSSFADER to 0, AzioneMidi.VOLUME to 0, AzioneMidi.GAIN to 0, AzioneMidi.ALTI to 0))
        assertEquals(AzioneMidi.CROSSFADER to 0, stato.midi.bersaglio)
        cc(0, 8, 60)
        cc(0, 8, 61)  // il crossfader si sta ancora muovendo: non va al passo dopo
        cc(0, 8, 62)
        assertEquals(AzioneMidi.VOLUME to 0, stato.midi.bersaglio)
        cc(0, 1, 100)
        c.proceduraSalta()  // GAIN A saltato
        assertEquals(AzioneMidi.ALTI to 0, stato.midi.bersaglio)
        c.proceduraFine()
        assertNull(stato.midi.bersaglio)
        assertEquals(2, stato.midi.assegnazioni.size)
        assertEquals(62f / 127f, stato.mixer.crossfader, 1e-6f)
    }

    @Test
    fun jogScratchETastiConLed() {
        val inviati = mutableListOf<List<Int>>()
        c.inviaMidi = { _, m -> inviati += m.map { it.toInt() and 0xFF } }
        c.midiCollegato("Zomo MC-1000")
        c.proceduraInizia(PROCEDURA_COMPLETA)
        nota(10, 127)  // PLAY A
        nota(10, 0)
        c.proceduraSalta()  // CUE
        c.proceduraSalta()  // SYNC
        c.proceduraSalta()  // KEY
        cc(0, 20, 1)        // JOG A
        nota(21, 127)       // JOG A tocco
        nota(21, 0)
        c.proceduraFine()
        // LED: il tasto PLAY si accende quando il deck suona (stesso messaggio del tasto)
        c.aggiornaDaMotore()
        assertEquals(listOf(0x90, 10, 0), inviati.last())
        ponte.istantanea[3] = 1.0
        c.aggiornaDaMotore()
        assertEquals(listOf(0x90, 10, 127), inviati.last())
        val prima = inviati.size
        c.aggiornaDaMotore()
        assertEquals(prima, inviati.size)  // niente di nuovo da mandare
        // jog toccato = scratch: avanti di 2 passi, indietro di 1 (codifica 1…63 / 127…65)
        nota(21, 127)
        cc(0, 20, 2)
        cc(0, 20, 127)
        val sposta = ponte.comandi.filter { it.tipo == Cmd.TOCCO_SPOSTA }.map { it.a }
        assertEquals(2, sposta.size)
        assertTrue(sposta[0] > 0.0 && sposta[1] > 0.0 && sposta[1] < sposta[0])
        nota(21, 0)
        assertEquals(Cmd.TOCCO_FINE, ponte.comandi.last().tipo)
        assertEquals(1, ponte.comandi.count { it.tipo == Cmd.TOCCO_INIZIO })
    }

    @Test
    fun secondaFunzioneConShiftELed() {
        val inviati = mutableListOf<List<Int>>()
        c.inviaMidi = { _, m -> inviati += m.map { it.toInt() and 0xFF } }
        c.midiCollegato("Zomo MC-1000")
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(true, 0, 39), AzioneMidi.SHIFT, 0)
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(true, 0, 36), AzioneMidi.HOT_CUE_1, 0)
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(true, 0, 36), AzioneMidi.CANCELLA_CUE_1, 0, shift = true)
        c.midiRimuovi(Assegnazione(SorgenteMidi(true, 0, 99), AzioneMidi.PLAY, 0))  // salva le assegnazioni
        val cue1 = SorgenteMidi(true, 0, 36)
        assertEquals(
            setOf(Assegnazione(cue1, AzioneMidi.HOT_CUE_1, 0), Assegnazione(cue1, AzioneMidi.CANCELLA_CUE_1, 0, shift = true)),
            stato.midi.assegnazioni.filter { it.sorgente == cue1 }.toSet(),
        )
        // CUE 1 = fissa l'hot cue, SHIFT + CUE 1 = lo cancella
        carica(0, 120.0, 0.0)
        stato.deck[0].posizione = 42.0
        nota(36, 127); nota(36, 0)
        assertEquals(42.0, stato.deck[0].hotCue[0]!!, 0.0)
        nota(39, 127)
        nota(36, 127)
        nota(39, 0)
        nota(36, 0)  // rilasciato dopo SHIFT: resta della seconda funzione
        assertNull(stato.deck[0].hotCue[0])
        // LED: solo la funzione senza SHIFT (un messaggio per controllo)
        inviati.clear()
        c.aggiornaDaMotore()
        assertEquals(1, inviati.count { it[1] == 36 })
        // salvate e ricaricate, seconda funzione compresa
        val altro = Controllore(StatoApp(), PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(stato.midi.assegnazioni.toSet(), altro.stato.midi.assegnazioni.toSet())
    }

    @Test
    fun faderDelPitchDelControllerNonStaccaIlSyncEAggancia() {
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(false, 0, 9), AzioneMidi.PITCH, 1)
        carica(0, 100.0, 0.0)
        carica(1, 98.0, 0.2)
        c.sync(1)
        val pitchSync = stato.deck[1].pitch
        // col SYNC il fader (e il suo tremolio) non conta
        cc(0, 9, 20); cc(0, 9, 21); cc(0, 9, 20)
        assertTrue(stato.deck[1].sincro)
        assertEquals(pitchSync, stato.deck[1].pitch)
        // SYNC spento: il deck resta dov'era finché il fader non arriva al pitch attuale (+2%: 64 + ~16 passi a ±8%)
        ponte.istantanea[8 + 7] = pitchSync.toDouble()
        c.aggiornaDaMotore()
        c.syncSpento(1)
        assertTrue(!stato.deck[1].sincro)
        cc(0, 9, 30)
        assertEquals(pitchSync, stato.deck[1].pitch, 1e-6f)
        cc(0, 9, 100)  // lo attraversa: da qui comanda il fader
        assertEquals((100 - 63.5f) / 63.5f * 0.08f, stato.deck[1].pitch, 1e-5f)
        cc(0, 9, 101)
        assertEquals((101 - 63.5f) / 63.5f * 0.08f, stato.deck[1].pitch, 1e-5f)
    }

    @Test
    fun barraDelTempoFxDaPotenziometro() {
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(false, 0, 12), AzioneMidi.FX_TEMPO, 0)
        val fx = stato.deck[0].fx
        // la barra è la lunghezza dello SLIP ROLL (1/32…1/1), qualunque effetto sia scelto; gli altri non cambiano
        assertEquals(4, fx.scelta[3])
        cc(0, 12, 0); assertEquals(0, fx.scelta[3])
        c.fxTipo(0, 2)
        cc(0, 12, 127); assertEquals(5, fx.scelta[3])
        assertEquals(2, fx.scelta[0])
        assertEquals(1, EFFETTI.count { it.voci.isNotEmpty() })
    }

    @Test
    fun filtroUnicoDegliFx() {
        fun hz(d: Int) = ponte.fx[Triple(d, ParFx.FILTRO, 0)]!!
        c.filtroFx(0.02f)  // zona morta al centro
        assertEquals(0f, hz(0)); assertEquals("spento", testoFiltroFx(stato.filtroFx))
        c.filtroFx(0.52f)  // metà corsa a destra: da 850 Hz in su, per tutti e due i deck
        assertEquals(848.5f, hz(0), 1f); assertEquals(848.5f, hz(1), 1f)
        assertEquals("sopra 850 Hz", testoFiltroFx(stato.filtroFx))
        c.filtroFx(-0.52f)
        assertEquals(-1095f, hz(1), 1f)
        assertEquals("sotto 1,1 kHz", testoFiltroFx(stato.filtroFx))
        c.filtroFx(-3f); assertEquals(-120f, hz(0), 0.1f)
        c.filtroFx(3f); assertEquals(6000f, hz(0), 1f)
        // dal controller: manopola (64 = centro) ed encoder
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(false, 0, 13), AzioneMidi.FX_FILTRO, 0)
        cc(0, 13, 0); assertEquals(-120f, hz(1), 0.1f)
        cc(0, 13, 64); assertEquals(0f, hz(1))
        cc(0, 13, 127); assertEquals(6000f, hz(1), 1f)
        stato.midi.tipi[SorgenteMidi(false, 0, 13)] = TipoControllo.ENCODER
        cc(0, 13, 127); assertEquals(0.98f, stato.filtroFx, 1e-5f)
    }

    @Test
    fun knobDiOgniEffettoDalMidi() {
        val fx = stato.deck[1].fx
        for ((n, a) in AZIONI_KNOB_FX.withIndex()) stato.midi.assegnazioni += Assegnazione(SorgenteMidi(false, 1, 20 + n), a, 1)
        cc(1, 20, 64); assertEquals(64 / 127f, fx.dryWet[0], 1e-6f)            // echo knob 1 = dry/wet
        cc(1, 21, 127); assertEquals(4, fx.scelta[0])                          // echo knob 2 = 1/1
        cc(1, 21, 26); assertEquals(1, fx.scelta[0])                           // 3/16
        cc(1, 22, 32); assertEquals(32 / 127f, fx.param2[1], 1e-6f)            // tape quantità: feedback…
        assertEquals(32 / 127f, fx.dryWet[1], 1e-6f)                           // …e livello
        cc(1, 23, 127); assertEquals(1f, ponte.fx[Triple(1, ParFx.PARAM1, 1)]) // tape tempo
        cc(1, 24, 0); assertEquals(0f, fx.dryWet[2])                           // reverb dry/wet
        cc(1, 25, 127); assertEquals(1f, fx.param1[2])                         // reverb stanza
        cc(1, 26, 0); assertEquals(0f, fx.dryWet[3])                           // roll dry/wet
        cc(1, 27, 0); assertEquals(0f, fx.param1[3])                           // slip roll tono -12
        cc(1, 27, 127); assertEquals(1f, fx.param1[3])                         // tono +12
        assertEquals(4, fx.scelta[3])                                          // lunghezza di base 1/2
        assertEquals(0, fx.tipo)  // le manopole non cambiano l'effetto scelto
    }

    @Test
    fun mappatureSalvateEsportateEImportate() {
        c.learnScegli(AzioneMidi.PLAY, 0)
        nota(31, 127)
        c.learnScegli(AzioneMidi.FILTRO, 1)
        cc(0, 29, 64)
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(true, 0, 36), AzioneMidi.CANCELLA_CUE_1, 0, shift = true)
        val zomo = stato.midi.assegnazioni.toSet()
        c.mappaturaSalva("  Zomo MC-1000 ")
        c.midiAzzera()
        c.mappaturaCarica("Zomo MC-1000")
        assertEquals(zomo, stato.midi.assegnazioni.toSet())
        // il file esportato, reimportato, ridà le stesse assegnazioni (anche in un'app appena aperta)
        c.mappaturaEsporta("Zomo MC-1000")
        val (nomeFile, testo) = piattaforma.esportato!!
        assertEquals("DVS - Zomo MC-1000.txt", nomeFile)
        assertTrue(testo.startsWith(INTESTAZIONE_MAPPATURA))
        c.mappaturaCancella("Zomo MC-1000")
        c.midiAzzera()
        assertTrue(stato.midi.mappature.isEmpty())
        c.mappaturaImporta(nomeFile, testo)
        assertEquals(listOf("Zomo MC-1000"), stato.midi.mappature.map { it.first })
        assertEquals(zomo, stato.midi.assegnazioni.toSet())
        val altro = Controllore(StatoApp(), PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(listOf("Zomo MC-1000"), altro.stato.midi.mappature.map { it.first })
        // un file che non è una mappatura non cambia niente
        c.mappaturaImporta("foto.txt", "ciao\nN0.1=NIENTE,0")
        assertEquals(1, stato.midi.mappature.size)
        assertEquals(zomo, stato.midi.assegnazioni.toSet())
    }

    @Test
    fun piuControllerInsieme() {
        fun da(controller: String, numero: Int, v: Int) = c.midi(MessaggioMidi(SorgenteMidi(true, 0, numero, controller), v))
        val inviati = mutableListOf<Pair<String, Int>>()
        c.inviaMidi = { controller, m -> inviati += controller to (m[1].toInt() and 0xFF) }
        c.midiCollegato("X-Session", "Zomo")
        assertEquals("X-Session + Zomo", stato.midi.dispositivo)
        // lo stesso comando su due controller, e la stessa nota su due controller per due comandi diversi
        c.learnScegli(AzioneMidi.PLAY, 0); da("X-Session", 31, 127); da("X-Session", 31, 0)
        c.learnScegli(AzioneMidi.PLAY, 0); da("Zomo", 10, 127); da("Zomo", 10, 0)
        c.learnScegli(AzioneMidi.SYNC, 0); da("Zomo", 31, 127); da("Zomo", 31, 0)
        assertEquals(3, stato.midi.assegnazioni.size)
        carica(0, 120.0, 0.0)
        carica(1, 120.0, 0.0)
        da("X-Session", 31, 127)
        assertEquals(Cmd.PLAY_PAUSA, ponte.comandi.last().tipo)
        da("Zomo", 31, 127)
        assertTrue(stato.deck[0].sincro)
        // ogni LED va al suo controller
        c.aggiornaDaMotore()
        assertEquals(setOf("X-Session" to 31, "Zomo" to 10, "Zomo" to 31), inviati.toSet())
        // salvate col nome del controller; una mappatura caricata cambia solo i comandi del suo controller
        assertTrue(piattaforma.preferenze["midi"]!!.contains("N0.31@Zomo=SYNC,0"))
        c.mappaturaImporta("solo zomo.txt", "N0.40@Zomo=LOOP,1")
        assertEquals(
            setOf("X-Session" to AzioneMidi.PLAY, "Zomo" to AzioneMidi.LOOP),
            stato.midi.assegnazioni.map { it.sorgente.controller to it.azione }.toSet(),
        )
        // SHIFT del Zomo non cambia i tasti dell'X-Session
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(true, 0, 39, "Zomo"), AzioneMidi.SHIFT, 0)
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(true, 0, 31, "X-Session"), AzioneMidi.CANCELLA_CUE_1, 0, shift = true)
        stato.deck[0].hotCue[0] = 10.0
        da("Zomo", 39, 127)
        da("X-Session", 31, 127); da("X-Session", 31, 0)
        assertEquals(10.0, stato.deck[0].hotCue[0]!!, 0.0)  // ha fatto PLAY, non "cancella hot cue"
        da("Zomo", 39, 0)
        // le assegnazioni di prima (senza controller) valgono per tutti
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(true, 0, 50), AzioneMidi.KEY, 1)
        da("Zomo", 50, 127)
        assertTrue(stato.deck[1].keylock)
    }

    @Test
    fun manopolaInfinitaDellaLibreria() {
        piattaforma.brani = (1..5).map { branoFinto(it.toLong(), "Brano $it", "", 200) }
        c.learnScegli(AzioneMidi.LIB_SCORRI, 0)
        cc(0, 30, 1)  // assegnata
        c.apriLibreria()
        val partenza = stato.libSelezione
        cc(0, 30, 1)  // stesso valore ripetuto: è un encoder, avanti di una riga
        cc(0, 30, 1)
        assertEquals(partenza + 2, stato.libSelezione)
        cc(0, 30, 127)  // indietro
        assertEquals(partenza + 1, stato.libSelezione)
    }

    @Test
    fun jogCentratoSu64() {
        assertEquals(1, passiJog(65, true))
        assertEquals(-2, passiJog(62, true))
        assertEquals(3, passiJog(3, false))
        assertEquals(-1, passiJog(127, false))
    }

    @Test
    fun libreriaColController() {
        piattaforma.brani = (1..5).map { branoFinto(it.toLong(), "Brano $it", "", 200) }  // letti all'apertura
        c.libreriaSposta(2)
        assertTrue(stato.libreriaAperta)
        assertEquals(2, stato.libSelezione)
        c.libreriaSposta(10)
        assertEquals(4, stato.libSelezione)
        c.libreriaCarica(1)
        assertEquals("Brano 5", stato.deck[1].brano?.titolo)
        assertFalse(stato.libreriaAperta)  // caricando si chiude
        // la stessa libreria per l'altro deck: il brano scelto resta quello
        c.libreriaCarica(0)  // chiusa: la apre
        assertTrue(stato.libreriaAperta)
        c.libreriaCarica(0)
        assertEquals("Brano 5", stato.deck[0].brano?.titolo)
        // aperta da un pad vuoto: il brano va nel pad, non nel deck
        c.apriSceltaCampione(2)
        assertTrue(stato.libreriaAperta)
        c.libreriaSposta(-4)
        c.libreriaCarica(0)
        assertEquals("Brano 1", stato.campionatore.pad[2].brano?.titolo)
        assertEquals("Brano 5", stato.deck[0].brano?.titolo)
        // il tasto libreria (barra o MIDI) con la libreria aperta per un pad la passa ai deck
        c.apriSceltaCampione(3)
        c.apriLibreria()
        assertTrue(stato.libreriaAperta)
        assertNull(stato.campionatore.scegliPer)
        c.apriLibreria()
        assertFalse(stato.libreriaAperta)
    }

    @Test
    fun dvsAccendeIlDeckSoloConLaSchedaEIlPermesso() {
        piattaforma.permessoIngresso = false
        c.dvs(0)
        assertEquals(false, stato.deck[0].dvs)  // prima il permesso
        piattaforma.permessoIngresso = true
        c.permessoIngresso(true)  // concesso: il deck A si accende da solo
        assertTrue(stato.deck[0].dvs)
        assertEquals(7 to 0, piattaforma.ingressoAperto)
        assertEquals(1f, ponte.deck[0 to ParDeck.DVS])
        // opzione Tempo = vinile: il tempo dal motore si vede sul fader, e spegnendo il DVS il deck continua così
        stato.dvs.tempoVinile = true
        ponte.istantanea[7] = 0.05
        ponte.istantaneaDvs[4] = 1f  // ingresso aperto
        c.aggiornaDaMotore()
        assertEquals(0.05f, stato.deck[0].pitch, 1e-6f)
        c.dvs(0)
        assertEquals(0.05f, ponte.deck[0 to ParDeck.PITCH]!!, 1e-6f)
        ponte.istantanea[7] = 0.0
        c.dvs(0)
        assertTrue(stato.deck[0].dvs)
        c.dvs(1)
        assertTrue(stato.deck[1].dvs)  // un solo timecode, due deck
        c.dvsCoppia(1)  // ingressi 3-4: si riapre la scheda
        assertEquals(7 to 1, piattaforma.ingressoAperto)
        c.dvsCoppia(0)
        c.dvsCoppiaB(1)  // due giradischi: 1-2 al deck A, 3-4 al deck B; la taratura sceglie quale si vede e si calibra
        assertEquals(7 to 0, piattaforma.ingressoAperto)
        assertEquals(1, piattaforma.coppiaB)
        assertTrue(stato.dvs.dueInUso)
        c.dvsGiradischi(1)
        c.dvsCalibra()
        assertEquals(1f, ponte.dvs[ParDvs.CALIBRA])
        ponte.istantaneaDvs[4] = 1f  // ingresso ancora aperto
        c.aggiornaDaMotore()
        assertEquals(1, ponte.giradischiLetto)  // le letture della taratura sono del giradischi scelto
        // la scheda non apre gli ingressi del giradischi 2: va lo stesso, un giradischi solo
        piattaforma.erroreDue = "la scheda non ha gli ingressi 3-4"
        c.dvsCoppiaB(1)
        assertEquals(7 to 0, piattaforma.ingressoAperto)
        assertEquals(-1, piattaforma.coppiaB)
        assertTrue(stato.dvs.aperto)
        assertEquals(false, stato.dvs.dueInUso)
        assertEquals(0, stato.dvs.giradischi)
        assertTrue(stato.deck[1].dvs)
        // scheda che dichiara 2 ingressi: si offre solo 1-2 e il 3-4 non si prova nemmeno
        piattaforma.erroreDue = ""
        piattaforma.schede = listOf(SchedaAudio(7, "Scheda 2 in", 2, true))
        c.dvsAggiornaSchede()
        assertEquals(1, stato.dvs.coppie)
        c.dvsCoppia(1)  // scelta che la scheda non ha: si usa l'1-2
        assertEquals(7 to 0, piattaforma.ingressoAperto)
        assertEquals(-1, piattaforma.coppiaB)
        // scheda a 10 ingressi (es. un mixer): coppie fino a 9-10, giradischi sui 5-6 e 7-8
        piattaforma.schede = listOf(SchedaAudio(7, "Flow 8", 10, true))
        c.dvsAggiornaSchede()
        assertEquals(5, stato.dvs.coppie)
        c.dvsCoppia(2)
        c.dvsCoppiaB(3)
        assertEquals(7 to 2, piattaforma.ingressoAperto)
        assertEquals(3, piattaforma.coppiaB)
        c.dvsCoppiaB(2)  // la stessa coppia del giradischi 1: niente giradischi 2
        assertEquals(-1, stato.dvs.coppiaB)
        piattaforma.schede = listOf(SchedaAudio(7, "Behringer UMC404HD", 4, true))
        c.dvsCoppia(0)  // tornando a un giradischi si mostra di nuovo quello
        assertEquals(0, stato.dvs.giradischi)
        c.dvs(0)
        assertEquals(false, stato.deck[0].dvs)
        assertEquals(0f, ponte.deck[0 to ParDeck.DVS])
        // scheda scollegata: l'ingresso si chiude, dopo ~1 s si riprova, non c'è: si chiude tutto
        piattaforma.schede = emptyList()
        c.dvsAggiornaSchede()
        ponte.istantaneaDvs[4] = 0f
        repeat(60) { c.aggiornaDaMotore() }
        assertTrue(stato.messaggio!!.contains("scollegata"))
        assertEquals(false, stato.dvs.aperto)
        assertEquals(false, stato.deck[1].dvs)
        assertNull(piattaforma.ingressoAperto)
        // senza scheda il DVS non si accende
        c.dvs(0)
        assertEquals(false, stato.deck[0].dvs)
        assertTrue(stato.messaggio!!.contains("scheda audio USB"))
    }

    @Test
    fun dvsOpzioniSalvateEMandateAlMotore() {
        c.dvsTipo(1)
        c.dvsAssoluta(true)
        c.dvsGuadagno(6f)
        assertEquals(3f, ponte.dvs[ParDvs.TIPO])
        assertEquals(1f, ponte.dvs[ParDvs.ASSOLUTA])
        val altroPonte = PonteFinto()
        val altro = Controllore(StatoApp(), altroPonte, piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(1, altro.stato.dvs.tipo)
        assertTrue(altro.stato.dvs.assoluta)
        assertEquals(6f, altroPonte.dvs[ParDvs.GUADAGNO])
    }

    @Test
    fun trackpadFxRegolaSoltanto() {
        c.fxTrackpadGiu(1, 0.3f, 0.8f)  // TAPE: X = quantità, Y = tempo
        assertEquals(false, stato.deck[0].fx.accesi[1])
        assertEquals(1, stato.deck[0].fx.tipo)  // la riga in basso mostra il tape
        assertEquals(0.3f, stato.deck[0].fx.param2[1])
        assertEquals(0.8f, stato.deck[0].fx.param1[1])
        c.fxTrackpadSposta(1, 0.6f, 0.2f)
        assertEquals(0.2f, ponte.fx[Triple(0, ParFx.PARAM1, 1)])
        assertEquals(0.2f, ponte.fx[Triple(1, ParFx.PARAM1, 1)])
        c.fxTrackpadSu(1)
        assertEquals(false, stato.deck[0].fx.toccati[1])
        // SLIP ROLL: X = dry/wet, Y = tono
        c.fxTrackpadGiu(3, 0.6f, 0.375f)
        assertEquals(0.6f, stato.deck[1].fx.dryWet[3])
        assertEquals(0.375f, stato.deck[1].fx.param1[3])
        c.fxTrackpadSu(3)
    }

    @Test
    fun preascoltoConLaSchedaA4Uscite() {
        c.cuffia(1)
        assertEquals(1f, ponte.mixer[ParMixer.CUFFIA to 1])
        assertTrue(stato.messaggio!!.contains("4 uscite"))  // senza scheda attiva lo dice
        c.attivaCuffie(true)
        assertEquals(true to 9, piattaforma.cuffie)
        assertTrue(stato.cuffieAttive)
        c.mixCuffie(0.3f)
        assertEquals(0.3f, ponte.mixer[ParMixer.MIX_CUFFIE to 0])
        // scheda scollegata: il motore torna stereo e l'app se ne accorge
        ponte.istantanea[36] = 2.0
        c.aggiornaDaMotore()
        assertEquals(false, stato.cuffieAttive)
        assertTrue(stato.opzioni.cuffie)  // la scelta resta: alla prossima scheda si riattiva
        c.dvsAggiornaSchede()
        assertEquals(false, stato.cuffieAttive)  // non subito: Android sta ancora registrando gli ingressi
        c.uscitaSullaScheda()
        assertTrue(stato.cuffieAttive)
        // senza schede a 4 uscite non si attiva
        c.attivaCuffie(false)
        piattaforma.schedeUscita = emptyList()
        c.attivaCuffie(true)
        assertEquals(false, stato.cuffieAttive)
    }

    @Test
    fun ingressoDvsCheSiStaccaSiSpegneSenzaRiprovare() {
        c.dvs(0)
        assertTrue(stato.deck[0].dvs)
        val prima = piattaforma.aperture
        // la scheda si ripresenta con un altro numero: l'app non riapre niente da sola
        piattaforma.schede = listOf(SchedaAudio(8, "Behringer UMC404HD", 4, true))
        c.dvsAggiornaSchede()
        assertEquals(prima, piattaforma.aperture)
        // l'ingresso si chiude da solo: si spegne subito e si dice il motivo
        ponte.istantaneaDvs[4] = 0f
        piattaforma.motivoChiusura = "ErrorDisconnected"
        c.aggiornaDaMotore()
        assertEquals(prima, piattaforma.aperture)
        assertEquals(false, stato.dvs.aperto)
        assertEquals(false, stato.deck[0].dvs)
        assertTrue(stato.messaggio!!.contains("ErrorDisconnected"))
    }

    @Test
    fun sceltaDellaSchedaDelleUscite() {
        // mixer e controller con scheda a 4 uscite: si usa quella scelta, anche dopo il riavvio
        piattaforma.schedeUscita = listOf(SchedaAudio(5, "Zomo MC-1000", 4, true), SchedaAudio(9, "DJ-Tech X10", 4, true))
        c.mixerEsterno(true)
        assertEquals(true to 5, piattaforma.cuffie)  // senza scelta la prima
        c.dvsAggiornaSchede()
        assertEquals(2, stato.opzioni.schedeUscita.size)
        c.scegliSchedaUscita(stato.opzioni.schedeUscita[1])
        assertEquals(true to 9, piattaforma.cuffie)
        assertTrue(stato.cuffieAttive)
        val altro = StatoApp()
        Controllore(altro, PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertEquals("DJ-Tech X10", altro.opzioni.schedaUscita)
        assertEquals(true to 9, piattaforma.cuffie)
    }

    @Test
    fun collegamentoUsbDiretto() {
        piattaforma.erroreUsb = "nessuna scheda audio USB collegata"
        c.usbDiretto(true)
        assertFalse(stato.opzioni.usbDiretto)
        assertTrue(stato.messaggio!!.contains("nessuna scheda"))
        piattaforma.erroreUsb = ""
        c.usbDiretto(true)
        assertTrue(stato.opzioni.usbDiretto)
        // la scelta resta salvata
        val altro = StatoApp()
        Controllore(altro, PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertTrue(altro.opzioni.usbDiretto)
        // scheda staccata: il collegamento si chiude e lo dice
        piattaforma.usbDiretto = -1
        c.aggiornaDaMotore()
        assertFalse(stato.opzioni.usbDiretto)
        assertEquals(0, piattaforma.usbDiretto)
        assertTrue(stato.messaggio!!.contains("interrotto"))
    }

    @Test
    fun mixerEsternoSullaSchedaA4Uscite() {
        c.mixerEsterno(true)
        assertEquals(1f, ponte.mixer[ParMixer.ESTERNO to 0])
        assertEquals(true to 9, piattaforma.cuffie)
        assertTrue(stato.mixerEsternoAttivo)
        assertTrue(stato.messaggio!!.contains("deck A sulle uscite 1-2"))
        // REC: il mix lo fa il mixer vero
        c.rec()
        assertEquals(false, stato.mixer.rec)
        assertTrue(stato.messaggio!!.startsWith("REC"))
        // la scelta resta salvata
        val altro = StatoApp()
        Controllore(altro, PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertTrue(altro.opzioni.mixerEsterno)
        // di nuovo interno: uscita stereo
        c.mixerEsterno(false)
        assertEquals(0f, ponte.mixer[ParMixer.ESTERNO to 0])
        assertEquals(false to 9, piattaforma.cuffie)  // stereo sulla scheda USB, non dove decide Android
        // scheda staccata e riattaccata: l'uscita stereo torna sulla scheda
        var ora = 0L
        c.orologio = { ora }
        piattaforma.schedeUscita = emptyList()
        c.dvsAggiornaSchede()
        c.uscitaSullaScheda()
        piattaforma.cuffie = null
        piattaforma.schedeUscita = listOf(SchedaAudio(9, "Behringer UMC404HD", 4, true))
        c.dvsAggiornaSchede()
        c.aggiornaDaMotore()
        assertEquals(null, piattaforma.cuffie)  // appena collegata non si tocca (Android registra gli ingressi)
        ora = 3_100_000_000L
        c.aggiornaDaMotore()
        assertEquals(false to 9, piattaforma.cuffie)  // dopo 3 s l'uscita va sulla scheda
        piattaforma.cuffie = null
        c.dvsAggiornaSchede()  // niente di cambiato: non si riapre
        c.uscitaSullaScheda()
        assertEquals(null, piattaforma.cuffie)
        // scheda scollegata: si torna al mixer interno
        c.mixerEsterno(true)
        ponte.istantanea[36] = 2.0
        c.aggiornaDaMotore()
        assertEquals(false, stato.mixerEsternoAttivo)
        assertTrue(stato.messaggio!!.startsWith("Mixer esterno"))
    }

    @Test
    fun campionatoreAncheFuoriDaOneDeck() {
        c.applicaOpzioni()
        assertEquals(0f, ponte.mixer[ParMixer.CAMPIONATORE_SU_B to 0])  // modalità normale: al master
        c.volumeCampionatore(0.6f)
        assertEquals(0.6f, ponte.mixer[ParMixer.VOLUME_CAMPIONATORE to 0])
        // pad vuoto dal MIDI: si apre la libreria (la stessa dei deck) per quel pad
        c.padCampione(0)
        assertTrue(stato.libreriaAperta)
        assertEquals(0, stato.campionatore.scegliPer)
        c.chiudiSceltaCampione()
        // One Deck: sul canale B, e la vista SAMPLER non c'è più
        c.unDeck(true)
        assertEquals(1f, ponte.mixer[ParMixer.CAMPIONATORE_SU_B to 0])
        assertEquals(CmdCampione.FERMA, ponte.campioni.last().first)
        assertEquals(0, stato.vista)
        assertEquals(0, stato.mixer.tab)
        c.unDeck(false)
        assertEquals(0f, ponte.mixer[ParMixer.CAMPIONATORE_SU_B to 0])
    }

    @Test
    fun editDelCampionatore() {
        piattaforma.brani = listOf(branoFinto(5L, "Boom Bap Loop", "", 8))
        c.caricaCampione(2, piattaforma.brani[0])
        val pad = stato.campionatore.pad[2]
        assertEquals(0f to 0f, ponte.tagli[2])  // suono nuovo: tutto
        c.apriEditCampione(2)
        assertEquals(2, stato.campionatore.edit)
        c.campioneTaglio(2, 1.5f, 3f)
        assertEquals(1.5f to 3f, ponte.tagli[2])
        c.campioneTaglio(2, 2f, 1f)  // fine prima dell'inizio: 10 ms dopo
        assertEquals(2f, pad.inizio)
        assertEquals(2.01f, pad.fine, 1e-4f)
        c.campioneTaglio(2, -1f, 99f)  // fuori dal suono: da 0 alla fine
        assertEquals(0f to 0f, ponte.tagli[2])
        c.campioneTaglio(2, 1f, 2f)
        c.chiudiEditCampione()
        assertNull(stato.campionatore.edit)
        assertTrue(piattaforma.preferenze["campionatore"]!!.contains("5:0:1.0:2.0"))
        // riaperta l'app: lo stesso suono torna col suo taglio
        val p2 = PonteFinto()
        val c2 = Controllore(StatoApp(), p2, piattaforma, CoroutineScope(Dispatchers.Unconfined))
        c2.aggiornaLibreria()
        assertEquals(1f to 2f, p2.tagli[2])
        c.campioneTogli(2)
        assertEquals(0f to 0f, ponte.tagli[2])
    }

    @Test
    fun grigliaMagneticaEATempo() {
        // 120 BPM, primo battito a 0,1 s: un battito = 0,5 s
        assertEquals(0.125, passoGriglia(120.0, 0.1), 1e-9)  // righe ad almeno 0,1 s: 1/4 di battito
        assertEquals(2.0, passoGriglia(120.0, 1.0), 1e-9)    // ad almeno 1 s: la misura (4 battiti)
        assertEquals(0.6, agganciaGriglia(0.62, 0.1, 0.5, 0.03), 1e-9)   // vicino: si aggancia
        assertEquals(0.70, agganciaGriglia(0.70, 0.1, 0.5, 0.03), 1e-9)  // lontano: libero
        assertEquals(1.1, rigaAccanto(0.6, 0.1, 0.5, 1), 1e-9)
        assertEquals(0.1, rigaAccanto(0.6, 0.1, 0.5, -1), 1e-9)
        assertEquals(1.1, rigaAccanto(0.9, 0.1, 0.5, 1), 1e-9)
        assertEquals(0.0, rigaAccanto(0.05, 0.1, 0.5, -1), 1e-9)

        piattaforma.brani = listOf(branoFinto(5L, "Boom Bap Loop", "", 8))
        c.caricaCampione(2, piattaforma.brani[0])
        assertEquals(false to 98f, ponte.tempi[2])
        c.campioneATempo(2, true)
        assertEquals(true to 98f, ponte.tempi[2])
        assertTrue(piattaforma.preferenze["campionatore"]!!.contains("5:0:0.0:0.0:1"))
        // riaperta l'app: lo stesso suono torna A TEMPO
        val p2 = PonteFinto()
        val c2 = Controllore(StatoApp(), p2, piattaforma, CoroutineScope(Dispatchers.Unconfined))
        c2.aggiornaLibreria()
        assertEquals(true to 98f, p2.tempi[2])
        c.campioneTogli(2)
        assertEquals(false to 0f, ponte.tempi[2])
    }

    @Test
    fun oneDeckECampionatore() {
        carica(1, 120.0, 0.0)
        stato.deck[1].inPlay = true
        c.unDeck(true)
        assertEquals(Cmd.PLAY, ponte.comandi.last().tipo)  // il deck B si ferma
        assertEquals(0.0, ponte.comandi.last().a, 0.0)
        // pad vuoto: si apre la libreria per lui; scelto un brano, il pad si riempie
        piattaforma.brani = listOf(branoFinto(5L, "Boom Bap Loop", "", 8))
        c.padCampione(2)
        assertEquals(2, stato.campionatore.scegliPer)
        c.caricaCampione(2, piattaforma.brani[0])
        assertEquals("Boom Bap Loop", stato.campionatore.pad[2].brano?.titolo)
        assertEquals(5L to 2, piattaforma.nelCampionatore.last())
        assertNull(stato.campionatore.scegliPer)
        // pad pieno: suona (premi e lascia)
        c.padCampione(2)
        c.padCampioneRilascia(2)
        assertEquals(listOf(CmdCampione.PREMI, CmdCampione.LASCIA), ponte.campioni.takeLast(2).map { it.first })
        // MODIFICA: il tocco apre il menu; modo loop, salvato e ricaricato
        c.modificaCampionatore()
        c.padCampione(2)
        assertEquals(2, stato.campionatore.menu)
        c.campioneModo(2, 1)
        assertEquals(Triple(CmdCampione.MODO, 2, 1), ponte.campioni.last())
        val altro = Controllore(StatoApp(), PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertTrue(altro.stato.opzioni.unDeck)
        assertEquals(1, altro.stato.campionatore.pad[2].modo)
        altro.aggiornaLibreria()  // letta la libreria il suono torna nel suo pad
        assertEquals("Boom Bap Loop", altro.stato.campionatore.pad[2].brano?.titolo)
        // togli
        c.campioneTogli(2)
        assertNull(stato.campionatore.pad[2].brano)
        assertEquals(CmdCampione.TOGLI, ponte.campioni.last().first)
    }

    @Test
    fun chiavettaUsbUnaCartellaSola() {
        val app = StatoApp()
        app.libreria = listOf(
            branoFinto(1, "Uno", "A", 200),
            branoFinto(2, "Due", "B", 200, "House").copy(archivio = "SanDisk"),
            branoFinto(3, "Tre", "C", 200, "House/2024").copy(archivio = "SanDisk"),
            branoFinto(4, "Quattro", "D", 200, "").copy(archivio = "SanDisk"),
            branoFinto(5, "Cinque", "E", 200, "Techno").copy(archivio = "SanDisk"),
        )
        assertEquals(listOf("SanDisk"), archivi(app.libreria))
        assertEquals("Archivio esterno", nomeArchivio(app.libreria, "SanDisk"))
        assertEquals(listOf("House", "Techno"), sottocartelle(app.libreria, "SanDisk", ""))
        assertEquals(listOf("2024"), sottocartelle(app.libreria, "SanDisk", "House"))
        assertEquals(emptyList<String>(), sottocartelle(app.libreria, "SanDisk", "House/2024"))
        val d = app
        d.libScheda = 1
        d.libArchivio = "SanDisk"; d.libCartella = ""
        assertEquals(listOf(4L), braniVisibili(app).map { it.id })  // radice: solo i brani lì
        d.libCartella = "House"
        assertEquals(listOf(2L), braniVisibili(app).map { it.id })
        d.libCerca = "tre"
        assertEquals(listOf(3L), braniVisibili(app).map { it.id })  // la ricerca entra nelle sottocartelle
        d.libCerca = ""
        d.libArchivio = null; d.libCartella = "Music"
        assertEquals(listOf(1L), braniVisibili(app).map { it.id })  // le cartelle del telefono non vedono la chiavetta
    }

    @Test
    fun timecodeDiversoPerGiradischi() {
        c.dvsTipo(0)
        c.dvsTipo(1, 1)
        c.dvsGiri45(true, 1)
        assertEquals(0f, ponte.dvs[ParDvs.TIPO])
        assertEquals(3f, ponte.dvs[ParDvs.TIPO_B])  // Traktor = MK2 nel motore
        assertEquals(1f, ponte.dvs[ParDvs.GIRI45_B])
        assertEquals(0, stato.dvs.tipo)
        assertEquals(1, stato.dvs.tipoB)
        assertFalse(stato.dvs.giri45)
        // salvato e riletto
        val altro = StatoApp()
        Controllore(altro, PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(1, altro.dvs.tipoB)
        assertTrue(altro.dvs.giri45B)
        assertEquals(0, altro.dvs.tipo)
    }

    @Test
    fun scritteDelCrashDelMotore() {
        // come nel formato vero: tag e lunghezze, a volte stampabili ("2" e "\"" davanti alle scritte)
        val dati = byteArrayOf(8, 1, 0x12, 7) + "SIGSEGV".toByteArray() + byteArrayOf(0x1A, 20) + "FORTIFY: mutex rotto".toByteArray() +
            byteArrayOf(0x0A, 0x22, 21) + "/system/lib64/libc.so".toByteArray() + byteArrayOf(0x0A) + "\"\u001a_ZN6djaaay4Deck6renderEPfi".toByteArray() +
            byteArrayOf(0x0A, 0x32, 0x2F) + "/data/app/x/lib/arm64/libdjaaay.so".toByteArray() + byteArrayOf(0x0A) + "\"_ZN6djaaay4Deck6renderEPfi".toByteArray()
        assertEquals("SIGSEGV\nFORTIFY: mutex rotto\n_ZN6djaaay4Deck6renderEPfi", righeTombstone(dati))
    }

    @Test
    fun schedaPerControllerEMappatureSuFile() {
        fun da(controller: String, numero: Int, v: Int) = c.midi(MessaggioMidi(SorgenteMidi(true, 0, numero, controller), v))
        c.midiCollegato("X-Session", "Zomo")
        assertEquals(listOf("X-Session", "Zomo"), stato.midi.collegati.toList())
        assertEquals("X-Session", stato.midi.scelto)
        c.learnScegli(AzioneMidi.PLAY, 0); da("X-Session", 31, 127); da("X-Session", 31, 0)
        c.learnScegli(AzioneMidi.CUE, 0); da("X-Session", 32, 127); da("X-Session", 32, 0)
        c.learnScegli(AzioneMidi.SYNC, 1); da("Zomo", 40, 127); da("Zomo", 40, 0)
        // muovere un controllo dello Zomo mostra la sua scheda e lo evidenzia
        val prima = stato.midi.tocchi
        da("Zomo", 40, 127)
        assertEquals("Zomo", stato.midi.scelto)
        assertEquals(SorgenteMidi(true, 0, 40, "Zomo"), stato.midi.toccato)
        assertTrue(stato.midi.tocchi > prima)
        // la mappatura dell'X-Session (solo i suoi comandi) va in un file e si carica sullo Zomo
        c.mappaturaSalva("Base", "X-Session")
        assertTrue(piattaforma.mappature["Base"]!!.contains("N0.31@X-Session=PLAY,0"))
        assertFalse(piattaforma.mappature["Base"]!!.contains("SYNC"))
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(true, 0, 31), AzioneMidi.KEY, 0)  // vecchia "per tutti", stesso tasto
        c.mappaturaCarica("Base", "Zomo")
        val zomo = stato.midi.assegnazioni.filter { it.sorgente.controller == "Zomo" }.map { it.azione to it.sorgente.numero }.toSet()
        assertEquals(setOf(AzioneMidi.PLAY to 31, AzioneMidi.CUE to 32), zomo)  // il SYNC di prima dello Zomo è sostituito
        assertEquals(2, stato.midi.assegnazioni.count { it.sorgente.controller == "X-Session" })  // l'X-Session non cambia
        assertTrue(stato.midi.assegnazioni.none { it.sorgente.controller.isEmpty() })  // niente doppio comando sul 31
        // azzera solo un controller
        c.midiAzzera("Zomo")
        assertTrue(stato.midi.assegnazioni.all { it.sorgente.controller == "X-Session" })
        // riaprendo l'app le mappature si rileggono dalla cartella
        val altro = StatoApp()
        Controllore(altro, PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(listOf("Base"), altro.midi.mappature.map { it.first })
    }

    @Test
    fun mappatureVecchieDiventanoFile() {
        val p = PiattaformaFinta()
        p.preferenze["mappature"] = "Vecchia\tN0.31=PLAY,0;C0.7=VOLUME,1"
        val s = StatoApp()
        Controllore(s, PonteFinto(), p, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(listOf("Vecchia"), s.midi.mappature.map { it.first })
        assertTrue(p.mappature["Vecchia"]!!.startsWith(INTESTAZIONE_MAPPATURA))
        assertEquals("", p.preferenze["mappature"])
    }

    @Test
    fun elencoMidiATreSchedeSenzaDoppioni() {
        val righe = (0..2).flatMap { sc -> righeMidi(sc).mapNotNull { it.second }.map { sc to it } }
        val attese = AzioneMidi.entries.flatMap { a -> if (a.perDeck) listOf(a to 0, a to 1) else listOf(a to 0) }
        assertEquals(attese.toSet(), righe.map { it.second }.toSet())
        assertEquals(attese.size, righe.size)  // ogni comando una volta sola
        for ((sc, r) in righe) assertEquals(sc, schedaMidi(r.first, r.second))
        assertTrue(righe.any { it.first == 1 && it.second == (AzioneMidi.PLAY to 1) })
        assertTrue(righe.any { it.first == 2 && it.second.first == AzioneMidi.CROSSFADER })
        for (sc in 0..2) {
            val nomi = righeMidi(sc).mapNotNull { it.second }.map { (a, d) -> nomeBreve(a) + if (sc == 2 && a.perDeck) d else "" }
            assertEquals(nomi.size, nomi.toSet().size)
        }
        for (a in AzioneMidi.entries) assertTrue(descrizioneMidi(a).isNotBlank())
    }

    @Test
    fun ledSpentoTogliendoLAssegnazione() {
        val inviati = mutableListOf<List<Int>>()
        c.inviaMidi = { _, m -> inviati += m.map { it.toInt() and 0xFF } }
        c.midiCollegato("Zomo")
        val play = Assegnazione(SorgenteMidi(true, 0, 31, "Zomo"), AzioneMidi.KEY, 0)
        stato.midi.assegnazioni += play
        stato.deck[0].keylock = true
        c.aggiornaDaMotore()
        assertEquals(listOf(listOf(0x90, 31, 127)), inviati)
        inviati.clear()
        c.midiRimuovi(play)
        c.aggiornaDaMotore()
        assertEquals(listOf(listOf(0x90, 31, 0)), inviati)
        inviati.clear()
        c.aggiornaDaMotore()
        assertTrue(inviati.isEmpty())
        // assegnazione vecchia "per tutti" sostituita da quella dello Zomo sullo stesso tasto: la luce resta accesa
        val vecchia = Assegnazione(SorgenteMidi(true, 0, 31), AzioneMidi.KEY, 0)
        stato.midi.assegnazioni += vecchia
        c.aggiornaDaMotore()
        stato.midi.assegnazioni.remove(vecchia)
        stato.midi.assegnazioni += play
        inviati.clear()
        c.aggiornaDaMotore()
        assertEquals(listOf(0x90, 31, 127), inviati.last())
        inviati.clear()
        c.aggiornaDaMotore()
        assertTrue(inviati.isEmpty())
    }

    @Test
    fun tipoDelControlloDalSegnale() {
        val T = TipoControllo.TASTO; val M = TipoControllo.MANOPOLA; val E = TipoControllo.ENCODER
        assertEquals(T, tipoDaSegnale(true, 127, null, null))
        assertNull(tipoDaSegnale(false, 127, null, null))   // un solo 127: non si sa ancora
        assertEquals(T, tipoDaSegnale(false, 0, 127, null))  // 127 poi 0: tasto in CC
        assertEquals(M, tipoDaSegnale(false, 40, null, null))
        assertEquals(M, tipoDaSegnale(false, 43, 40, M))
        assertEquals(E, tipoDaSegnale(false, 1, 1, M))      // stesso valore di nuovo: encoder
        assertEquals(E, tipoDaSegnale(false, 127, 127, null))
        assertEquals(E, tipoDaSegnale(false, 80, 20, E))     // e resta encoder
        assertEquals(M, tipoDaSegnale(false, 50, 127, T))    // un tasto che manda valori di mezzo è una manopola
        assertEquals(M, tipoDaSegnale(false, 127, 0, M))     // fader da un capo all'altro: resta fader
        assertEquals(T, tipoDaSegnale(false, 127, 127, T))   // tasto in CC che manda solo 127
    }

    @Test
    fun comandiUniciCheSiAdattanoAlControllo() {
        // crossfader su un encoder: passi; su un fader: posizione
        c.learnScegli(AzioneMidi.CROSSFADER, 0)
        cc(0, 20, 1)
        val partenza = stato.mixer.crossfader
        cc(0, 20, 1)
        assertEquals(TipoControllo.ENCODER, stato.midi.tipi[SorgenteMidi(false, 0, 20)])
        assertEquals(partenza + 0.02f, stato.mixer.crossfader, 1e-4f)
        c.learnScegli(AzioneMidi.CROSSFADER, 0)
        cc(0, 21, 30)
        cc(0, 21, 127)
        assertEquals(TipoControllo.MANOPOLA, stato.midi.tipi[SorgenteMidi(false, 0, 21)])
        assertEquals(1f, stato.mixer.crossfader, 1e-4f)
        // scelta dell'effetto: tasto = il successivo, manopola = dove la metti
        c.learnScegli(AzioneMidi.FX_SCELTA, 0)
        nota(40, 127); nota(40, 0)
        val t0 = stato.deck[0].fx.tipo
        nota(40, 127); nota(40, 0)
        assertEquals((t0 + 1) % EFFETTI.size, stato.deck[0].fx.tipo)
        c.learnScegli(AzioneMidi.FX_SCELTA, 1)
        cc(0, 22, 10)
        cc(0, 22, 0)
        assertEquals(0, stato.deck[1].fx.tipo)
        cc(0, 22, 127)
        assertEquals(EFFETTI.size - 1, stato.deck[1].fx.tipo)
        // il tipo si salva con le assegnazioni e si vede nell'app riaperta
        val altro = Controllore(StatoApp(), PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(TipoControllo.MANOPOLA, altro.stato.midi.tipi[SorgenteMidi(false, 0, 21)])
        assertEquals(TipoControllo.TASTO, altro.stato.midi.tipi[SorgenteMidi(true, 0, 40)])
        assertEquals(TipoControllo.MANOPOLA, altro.stato.midi.tipi[SorgenteMidi(false, 0, 22)])
    }

    @Test
    fun vociDiPrimaDiventanoUna() {
        val p = PiattaformaFinta()
        p.preferenze["midi"] = "C0.5=CROSSFADER_MANOPOLA,0;N0.7=FX_SUCCESSIVO,1;C0.9=FX_SCELTA,0"
        val s = StatoApp()
        Controllore(s, PonteFinto(), p, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(
            setOf(
                Assegnazione(SorgenteMidi(false, 0, 5), AzioneMidi.CROSSFADER, 0),
                Assegnazione(SorgenteMidi(true, 0, 7), AzioneMidi.FX_SCELTA, 1),
                Assegnazione(SorgenteMidi(false, 0, 9), AzioneMidi.FX_SCELTA, 0),
            ),
            s.midi.assegnazioni.toSet(),
        )
        assertEquals(TipoControllo.ENCODER, s.midi.tipi[SorgenteMidi(false, 0, 5)])
        assertEquals(TipoControllo.TASTO, s.midi.tipi[SorgenteMidi(true, 0, 7)])
        assertEquals(TipoControllo.ENCODER, s.midi.tipi[SorgenteMidi(false, 0, 9)])
    }

    @Test
    fun libreriaComuneNelleAssegnazioniVecchie() {
        val p = PiattaformaFinta()
        p.preferenze["midi"] = "C0.3=LIB_NAVIGA,0;N0.4=LIB_CARICA_APERTA,0;N0.6=LIB_APRI,1;C0.8=LIB_SCORRI,1;N0.9=LIB_CARICA,1"
        val s = StatoApp()
        Controllore(s, PonteFinto(), p, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(
            setOf(
                Assegnazione(SorgenteMidi(false, 0, 3), AzioneMidi.LIB_SCORRI, 0),
                Assegnazione(SorgenteMidi(true, 0, 4), AzioneMidi.LIB_CARICA, 0),
                Assegnazione(SorgenteMidi(true, 0, 6), AzioneMidi.LIB_APRI, 0),
                Assegnazione(SorgenteMidi(false, 0, 8), AzioneMidi.LIB_SCORRI, 0),
                Assegnazione(SorgenteMidi(true, 0, 9), AzioneMidi.LIB_CARICA, 1),
            ),
            s.midi.assegnazioni.toSet(),
        )
        assertEquals(TipoControllo.ENCODER, s.midi.tipi[SorgenteMidi(false, 0, 3)])
    }

    @Test
    fun padValeLUltimoSuonoSceltoETogliAnnullaIlCaricamento() {
        val lento = branoFinto(5L, "Lento", "", 60)
        val pronto = branoFinto(6L, "Pronto", "", 8)
        val attesa = kotlinx.coroutines.CompletableDeferred<Unit>()
        piattaforma.pausa = attesa
        c.caricaCampione(2, lento)
        c.caricaCampione(3, lento)
        piattaforma.pausa = null
        c.caricaCampione(2, pronto)
        c.campioneTogli(3)
        attesa.complete(Unit)  // il lento finirebbe adesso
        assertEquals(6L, stato.campionatore.pad[2].brano?.id)
        assertNull(stato.campionatore.pad[3].brano)
        assertNull(stato.campionatore.pad[3].caricamento)
        assertEquals(listOf(6L to 2), piattaforma.nelCampionatore)
    }

    @Test
    fun recFermaAncheLaRegistrazioneDelSegnaleDvs() {
        var ora = 1L
        c.orologio = { ora }
        stato.dvs.aperto = true
        c.dvsRegistra()
        assertTrue(piattaforma.rec)
        c.rec()
        assertFalse(piattaforma.rec)
        assertEquals(-1f, ponte.dvs[ParDvs.REGISTRA])  // da qui REC prende di nuovo il master
        c.rec()
        ora += 20_000_000_000L
        ponte.istantanea[18] = 1.0
        ponte.istantaneaDvs[4] = 1f
        c.aggiornaDaMotore()
        assertTrue(piattaforma.rec)  // la registrazione nuova non si ferma dopo 10 s
    }

    @Test
    fun cambiareEscursioneNonSpegneIlSync() {
        carica(0, 100.0, 0.0)
        carica(1, 98.0, 0.2)
        c.escursione(16)
        c.impostaPitch(0, 0.12f)
        c.sync(1)
        c.escursione(8)
        assertTrue(stato.deck[1].sincro)
        assertEquals(0.08f, stato.deck[0].pitch, 1e-6f)
    }

    @Test
    fun hotCueECueRestanoColBrano() {
        val brano = branoFinto(5L, "Brano", "", 200)
        c.caricaBrano(0, brano)
        ponte.istantanea[4] = 0.37  // auto cue: non è una scelta dell'utente, non si salva
        c.aggiornaDaMotore()
        assertNull(piattaforma.preferenze["cue:${brano.chiave}"])
        stato.deck[0].posizione = 42.0
        c.hotCue(0, 1)
        c.cueGiu(0)
        ponte.istantanea[4] = 30.5  // il motore ha messo il cue dove si è premuto
        c.aggiornaDaMotore()
        // sull'altro deck, anche riaprendo l'app: tornano gli hot cue, e cue e puntina vanno lì
        val altroPonte = PonteFinto()
        val altro = Controllore(StatoApp(), altroPonte, piattaforma, CoroutineScope(Dispatchers.Unconfined))
        altro.caricaBrano(1, brano)
        assertEquals(listOf(null, 42.0, null), altro.stato.deck[1].hotCue.toList())
        assertEquals(
            listOf(PonteFinto.Comando(1, Cmd.IMPOSTA_CUE, 30.5, 0.0), PonteFinto.Comando(1, Cmd.VAI, 30.5, 0.0)),
            altroPonte.comandi.filter { it.deck == 1 && (it.tipo == Cmd.IMPOSTA_CUE || it.tipo == Cmd.VAI) },
        )
        // un altro brano: niente di quello prima
        altro.caricaBrano(1, branoFinto(6L, "Altro", "", 100))
        assertEquals(listOf(null, null, null), altro.stato.deck[1].hotCue.toList())
        altro.caricaBrano(1, brano)
        altro.cancellaHotCue(1, 1)
        c.caricaBrano(0, brano)
        assertNull(stato.deck[0].hotCue[1])
    }

    @Test
    fun stessoBranoSuiDueDeckICueSiSommano() {
        val brano = branoFinto(5L, "Brano", "", 200)
        c.caricaBrano(0, brano)
        c.caricaBrano(1, brano)
        stato.deck[0].posizione = 10.0
        c.hotCue(0, 0)
        stato.deck[1].posizione = 20.0
        c.hotCue(1, 1)
        assertEquals(";10.0;20.0;", piattaforma.preferenze["cue:${brano.chiave}"])
    }

    @Test
    fun playDuranteIlCaricamentoAspettaIlPuntoDelCue() {
        val brano = branoFinto(5L, "Brano", "", 200)
        piattaforma.preferenze["cue:${brano.chiave}"] = "150.0;;;"
        val inizio = kotlinx.coroutines.CompletableDeferred<Unit>()
        val resto = kotlinx.coroutines.CompletableDeferred<Unit>()
        piattaforma.pausaInizio = inizio
        piattaforma.pausa = resto
        c.caricaBrano(0, brano)
        c.playPausa(0)
        inizio.complete(Unit)  // pronti i primi 20 s: il CUE è a 150 s
        assertTrue(ponte.comandi.none { it.tipo == Cmd.PLAY })
        resto.complete(Unit)
        assertEquals(PonteFinto.Comando(0, Cmd.PLAY, 1.0, 0.0), ponte.comandi.last())
    }

    @Test
    fun doppioToccoCancellaLHotCueADeckFermo() {
        var ora = 1_000_000_000L
        c.orologio = { ora }
        fun tocco(dopoMs: Long) {  // schermo: pressione, rilascio, tocco
            ora += dopoMs * 1_000_000L
            c.hotCueGiu(0, 1, salta = false)
            c.hotCueSu(0, 1)
            c.hotCueTocco(0, 1)
        }
        carica(0, 120.0, 0.0)
        val deck = stato.deck[0]
        deck.posizione = 50.0
        tocco(0)  // vuoto: si mette
        tocco(100)  // subito dopo averlo messo: si ascolta, non si cancella
        assertEquals(50.0, deck.hotCue[1]!!, 0.0)
        tocco(400)
        tocco(400)  // due tocchi lontani: ascolti
        assertEquals(50.0, deck.hotCue[1]!!, 0.0)
        tocco(200)  // doppio tocco: cancellato, e il tocco non lo rimette
        assertNull(deck.hotCue[1])
        assertEquals(Cmd.HOT_CUE_SU, ponte.comandi.last().tipo)  // il deck non resta a suonare
        // in play due tocchi vicini sono due salti; dal controller non si cancella mai
        deck.hotCue[1] = 30.0
        deck.inPlay = true
        tocco(1000); tocco(100)
        assertEquals(30.0, deck.hotCue[1]!!, 0.0)
        deck.inPlay = false
        ora += 1_000_000_000L
        repeat(2) { c.hotCueGiu(0, 1); c.hotCueSu(0, 1) }
        assertEquals(30.0, deck.hotCue[1]!!, 0.0)
    }

    @Test
    fun pitchBendConIlSyncAcceso() {
        stato.midi.assegnazioni += Assegnazione(SorgenteMidi(true, 0, 5), AzioneMidi.PITCH_PIU, 1)
        carica(0, 100.0, 0.0)
        carica(1, 98.0, 0.2)
        c.sync(1)
        val pitch = ponte.deck[1 to ParDeck.PITCH]
        // assegnazione vecchia "per tutti i controller", messaggio col nome del controller: tenuto resta acceso
        c.midi(MessaggioMidi(SorgenteMidi(true, 0, 5, "Zomo"), 127))
        c.aggiornaDaMotore()
        assertEquals(0.04f, ponte.deck[1 to ParDeck.SPINTA])
        c.midi(MessaggioMidi(SorgenteMidi(true, 0, 5, "Zomo"), 0))
        assertEquals(0f, ponte.deck[1 to ParDeck.SPINTA])
        assertTrue(stato.deck[1].sincro)
        assertEquals(pitch, ponte.deck[1 to ParDeck.PITCH])  // il pitch non si tocca
    }

    @Test
    fun libreriaOrdinataPerScheda() {
        val a = branoFinto(1L, "beta", "Zed", 100)
        val b = branoFinto(2L, "Alfa", "", 100)
        val z = branoFinto(3L, "Gamma", "Ada", 100)
        stato.libreria = listOf(a, b, z)
        stato.recenti = listOf(3L, 1L, 2L)
        stato.bpmNoti = mapOf(a.chiave to 128.0, z.chiave to 96.0)
        fun ordine() = braniVisibili(stato).map { it.id }
        c.libreriaOrdina(1)
        assertEquals(listOf(2L, 1L, 3L), ordine())  // maiuscole e minuscole uguali
        c.libreriaOrdina(1)
        assertEquals(listOf(3L, 1L, 2L), ordine())  // secondo tocco: al contrario
        c.libreriaOrdina(2)
        assertEquals(listOf(3L, 1L, 2L), ordine())  // senza artista in fondo
        c.libreriaOrdina(3)
        assertEquals(listOf(3L, 1L, 2L), ordine())
        c.libreriaOrdina(3)
        assertEquals(listOf(1L, 3L, 2L), ordine())  // BPM non noto in fondo anche al contrario
        stato.libScheda = 3
        assertEquals(listOf(3L, 1L, 2L), ordine())  // Recenti ha il suo ordine
        val altro = Controllore(StatoApp(), PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(listOf(-3, 0, 0, 0), altro.stato.libOrdine.toList())
        stato.libScheda = 0
        c.libreriaOrdina(3)
        assertEquals(listOf(1L, 2L, 3L), ordine())  // terzo tocco: com'era
    }

    @Test
    fun playlist() {
        val a = branoFinto(1L, "Uno - due", "", 100)
        val b = branoFinto(2L, "Tre\tquattro", "", 200)
        stato.libreria = listOf(a, b)
        assertFalse(c.playlistNuova("  "))
        assertTrue(c.playlistNuova("Sera", b))
        assertFalse(c.playlistNuova("sera"))
        c.playlistAggiungi("Sera", a)
        c.playlistAggiungi("Sera", a)  // già dentro: non due volte
        c.playlistNuova("Altra")
        val s = StatoApp()
        val altro = Controllore(s, PonteFinto(), piattaforma, CoroutineScope(Dispatchers.Unconfined))
        assertEquals(listOf("Altra", "Sera"), s.playlist.map { it.nome })
        s.libScheda = 2
        assertEquals(emptyList<Brano>(), braniVisibili(s))  // elenco delle playlist
        s.libPlaylist = "Sera"
        // la chiavetta torna con id diversi: il brano si ritrova da misura, durata e titolo; l'altro manca ma resta segnato
        val a2 = a.copy(id = 77L)
        s.libreria = listOf(a2)
        assertEquals(listOf(77L), braniVisibili(s).map { it.id })
        assertEquals(2, s.playlist[1].voci.size)
        s.libreria = listOf(a2, b)
        assertEquals(listOf(2L, 77L), braniVisibili(s).map { it.id })  // nell'ordine in cui sono stati messi
        altro.playlistTogli("Sera", a2)
        assertEquals(listOf(2L), braniVisibili(s).map { it.id })
        altro.playlistElimina("Sera")
        assertNull(s.libPlaylist)
        assertEquals(listOf("Altra"), s.playlist.map { it.nome })
    }
}
