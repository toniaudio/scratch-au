package com.toniaudio.djaaay

import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.test.performTouchInput
import com.github.takahirom.roborazzi.captureRoboImage
import com.toniaudio.djaaay.ui.SchermataDJ
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

/**
 * "Foto" della schermata vera (stesso codice dell'app) su un Pixel in orizzontale, con brani finti:
 * finiscono in app/build/schermate/ e il workflow le pubblica per confrontarle con le bozze in design/.
 */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [34], qualifiers = "w914dp-h411dp-land-420dpi")
class SchermateTest {
    @get:Rule
    val regola = createComposeRule()

    private val brani = listOf(
        branoFinto(1, "Funky Drummer Break", "Classic Breaks", 252, "Music/Breaks"),
        branoFinto(2, "Ahhh Fresh (Scratch Tool)", "Skratch Sounds", 118, "Music/Scratch tools"),
        branoFinto(3, "Impeach the Groove", "Classic Breaks", 211, "Music/Breaks"),
        branoFinto(4, "Late Night Cuts", "DJ Toni", 305, "Music"),
        branoFinto(5, "Boom Bap Loop 03", "Beat Lab", 140, "Download"),
        branoFinto(6, "Sunday Groove", "Mr Funk", 288, "Music"),
        branoFinto(7, "Battle Weapon Vol.2", "Skratch Sounds", 372, "Music/Scratch tools"),
    )

    private lateinit var ponte: PonteFinto

    private fun prepara(): Pair<StatoApp, Controllore> {
        val stato = StatoApp()
        ponte = PonteFinto()
        val c = Controllore(stato, ponte, PiattaformaFinta(brani), CoroutineScope(Dispatchers.Unconfined))
        stato.libreria = brani
        stato.bpmNoti = mapOf(brani[0].chiave to 98.0, brani[1].chiave to 98.0, brani[2].chiave to 96.4, brani[5].chiave to 104.2)
        stato.recenti = listOf(2, 1)
        val a = stato.deck[0]
        a.brano = brani[0]; a.bpm = 98.0; a.primoBattito = 0.37; a.durata = 252.0; a.posizione = 85.2
        a.waveform = waveformFinta(252.0, 98.0, 0.37, 1); a.inPlay = true; a.livello = 0.55f
        a.hotCue[0] = 80.1; a.hotCue[1] = 88.3; a.hotCue[2] = 91.0
        val b = stato.deck[1]
        b.brano = brani[1]; b.bpm = 96.0; b.primoBattito = 0.1; b.durata = 118.0; b.posizione = 37.4
        b.waveform = waveformFinta(118.0, 96.0, 0.1, 2); b.pitch = 0.021f; b.keylock = true; b.livello = 0.4f
        b.tabPad = 1; b.loopAttivo = true; b.loopInizio = 37.0
        stato.mixer.canale[0].bassi = 0.15f
        stato.mixer.canale[0].filtro = 0.35f
        stato.mixer.canale[1].volume = 0.7f
        stato.mixer.crossfader = 0.12f
        stato.mixer.livelloL = 0.5f
        stato.mixer.livelloR = 0.47f
        return stato to c
    }

    private fun foto(nome: String, prima: (StatoApp, Controllore) -> Unit = { _, _ -> }) {
        val (stato, c) = prepara()
        prima(stato, c)
        regola.setContent { SchermataDJ(stato, c) }
        regola.waitForIdle()
        regola.onRoot().captureRoboImage("build/schermate/$nome.png")
    }

    @Test fun principale() = foto("1-principale")

    // schermo più piccolo: il foro della fotocamera toglie spazio di lato
    @Config(qualifiers = "w866dp-h380dp-land-420dpi")
    @Test fun stretto() = foto("1b-schermo-stretto") { s, c -> campionatoreFinto(s, c); c.unDeck(false) }

    @Test fun menuDvs() = foto("1c-menu-dvs") { s, _ -> s.menuDvs = true }

    @Test fun finestraZoom() = foto("1f-zoom-onde") { s, _ -> s.zoomDeck = 0 }

    @Test fun ondeDaVicino() = foto("1g-onde-vicine") { s, _ -> s.zoomSecondi = 3f; s.zoomDeck = 1 }

    @Test fun registrazione() = foto("1e-registrazione") { s, _ -> s.menuDvs = true; s.mixer.rec = true; s.mixer.recSecondi = 192.0; s.mixer.limita = true }

    @Test fun grigliaSlipQuantize() = foto("1d-griglia-slip") { s, c ->
        s.grigliaDeck = 0
        c.slip(0)
        c.quantize(0)
        c.slip(1)
    }

    // tablet (schermo alto): tutto insieme come nelle prime bozze
    @Config(qualifiers = "w1280dp-h800dp-land-xhdpi")
    @Test fun tablet() = foto("0-tablet") { s, c ->
        s.mixer.tab = 1
        c.fxTrackpadGiu(1, 0.5f, 0.6f)  // TAPE: dito appoggiato
        c.fxTasto(0, 1, true)            // acceso sul deck A
    }

    @Test fun libreria() = foto("2-libreria") { s, _ -> s.libreriaAperta = true }

    @Test fun libreriaCartelle() = foto("3-libreria-cartelle") { s, _ -> s.libreriaAperta = true; s.libScheda = 1; s.deck[1].inPlay = false }

    @Test fun libreriaPlaylist() = foto("3b-libreria-playlist") { s, c ->
        c.playlistNuova("Hip hop", brani[0])
        for (i in listOf(2, 5, 3)) c.playlistAggiungi("Hip hop", brani[i])
        s.messaggio = null
        s.libreriaAperta = true; s.libScheda = 2; s.libPlaylist = "Hip hop"; c.libreriaOrdina(3)
    }

    @Test fun libreriaElencoPlaylist() = foto("3c-libreria-elenco-playlist") { s, c ->
        c.playlistNuova("Hip hop", brani[0]); c.playlistNuova("Scratch")
        s.messaggio = null
        s.libreriaAperta = true; s.libScheda = 2
    }

    @Config(qualifiers = "w1280dp-h800dp-land-xhdpi")
    @Test fun libreriaTablet() = foto("2t-libreria-tablet") { s, _ -> s.libreriaAperta = true }

    @Test fun opzioni() = foto("4-opzioni") { s, _ -> s.opzioniAperte = true }

    @Test fun opzioniAudio() = foto("5-opzioni-audio") { s, c -> s.opzioniAperte = true; s.schedaOpzioni = 1; c.aggiornaDiagnostica() }

    @Test fun fx() = foto("6-fx") { s, c ->
        // REVERB su A e su B, ROLL col tono in su solo su B: suonano insieme
        c.filtroFx(0.45f)
        c.fxTrackpadGiu(2, 0.4f, 0.6f); c.fxTrackpadSu(2)
        c.fxTrackpadGiu(3, 0.7f, 0.8f); c.fxTrackpadSu(3)
        c.fxTasto(0, 2, true); c.fxTasto(0, 2, false)
        c.fxTasto(1, 2, true); c.fxTasto(1, 2, false)
        c.fxTasto(1, 3, true); c.fxTasto(1, 3, false)
    }

    @Test fun fxTrackpad() = foto("6b-fx-trackpad") { s, c ->
        c.fxTrackpadGiu(0, 0.45f, 0.6f)  // due dita su ECHO e ROLL insieme (regolano soltanto)
        c.fxTrackpadGiu(3, 0.8f, 0.3f)
        c.fxTasto(0, 0, true)
    }

    @Test fun midiLearn() = foto("8-midi-learn") { s, c ->
        c.midiCollegato("M-Audio X-Session Pro")
        c.learnAttiva(true)
        c.learnScegli(AzioneMidi.CROSSFADER, 0)
    }

    @Test fun opzioniMidi() = foto("9-opzioni-midi") { s, c ->
        c.midiCollegato("M-Audio X-Session Pro")
        c.learnScegli(AzioneMidi.CROSSFADER, 0)
        c.midi(MessaggioMidi(SorgenteMidi(false, 0, 8), 64))
        c.learnScegli(AzioneMidi.VOLUME, 0)
        c.midi(MessaggioMidi(SorgenteMidi(false, 0, 1), 100))
        c.learnScegli(AzioneMidi.PLAY, 0)
        c.midi(MessaggioMidi(SorgenteMidi(true, 0, 46), 127))
        c.learnScegli(AzioneMidi.GAIN, 0)
        s.messaggio = null
        s.opzioniAperte = true
        s.schedaOpzioni = 2
    }

    @Test fun opzioniDvs() = foto("10-opzioni-dvs") { s, c ->
        c.dvs(0)  // con la scheda finta (Behringer UMC404HD) collegata
        s.messaggio = null
        val d = s.dvs
        d.qualita = 0.96f
        d.velocita = 1.003f
        d.posizione = 102.6
        d.livello = 0.35f
        d.guadagnoDb = 6f
        for (i in 0 until StatoDvs.PUNTI_SCOPE) {
            val a = i * 0.31
            val r = 0.8 + 0.04 * kotlin.math.sin(i * 1.7)
            d.scope[2 * i] = (r * kotlin.math.cos(a)).toFloat()
            d.scope[2 * i + 1] = (r * kotlin.math.sin(a)).toFloat()
        }
        s.opzioniAperte = true
        s.schedaOpzioni = 3
    }

    // One Deck: deck A + campionatore
    private fun campionatoreFinto(s: StatoApp, c: Controllore) {
        c.unDeck(true)
        val nomi = listOf("Fresh!", "Ahhh", "Boom Bap Loop 03", "Funky Drummer Break", null, "Battle Weapon Vol.2", null, null)
        nomi.forEachIndexed { i, n -> if (n != null) s.campionatore.pad[i].brano = branoFinto(100L + i, n, "", 4) }
        s.campionatore.pad[2].modo = 1
        s.campionatore.pad[2].suona = true
        s.campionatore.pad[2].avanzamento = 0.4f
        s.campionatore.pad[1].modo = 2
        s.messaggio = null
    }

    @Test fun oneDeck() = foto("11-one-deck") { s, c -> campionatoreFinto(s, c) }
    @Test fun campionatore() = foto("11e-telefono-sampler") { s, c -> campionatoreFinto(s, c); c.unDeck(false) }
    @Test fun campionatoreMenu() = foto("11f-telefono-sampler-menu") { s, c ->
        campionatoreFinto(s, c); c.unDeck(false); c.modificaCampionatore(); c.padCampione(2)
    }

    @Test fun oneDeckMenu() = foto("11c-one-deck-menu") { s, c ->
        campionatoreFinto(s, c)
        c.modificaCampionatore()
        c.padCampione(2)
    }

    @Test fun editCampione() = foto("11g-sampler-edit") { s, c ->
        campionatoreFinto(s, c)  // One Deck: la finestra copre la pagina anche qui
        val pad = s.campionatore.pad[3]
        pad.durata = 8.0
        pad.waveform = waveformFinta(8.0, 96.0, 0.1, 7)
        c.modificaCampionatore()
        c.apriEditCampione(3)
        c.campioneTaglio(3, 1.25f, 5.5f)
    }

    @Test fun oneDeckLibreria() = foto("11d-one-deck-libreria") { s, c -> campionatoreFinto(s, c); c.padCampione(4) }

    @Test fun mixerCuffie() = foto("12-mixer-cuffie") { s, c ->
        c.attivaCuffie(true)
        c.cuffia(1)
        s.messaggio = null
    }

    @Test fun opzioniPreascolto() = foto("12b-opzioni-audio-cuffie") { s, c ->
        c.attivaCuffie(true)
        s.messaggio = null
        s.opzioniAperte = true
        s.schedaOpzioni = 1
    }

    @Test fun mixerEsterno() = foto("12c-mixer-esterno") { s, c ->
        c.mixerEsterno(true)
        s.messaggio = null
    }

    @Config(qualifiers = "w1280dp-h800dp-land-xhdpi")
    @Test fun tabletMixerEsterno() = foto("12d-tablet-mixer-esterno") { s, c ->
        c.mixerEsterno(true)
        s.messaggio = null
    }

    @Test fun opzioniMixerEsterno() = foto("12e-opzioni-audio-esterno") { s, c ->
        c.mixerEsterno(true)
        s.messaggio = null
        s.opzioniAperte = true
        s.schedaOpzioni = 1
    }

    @Test fun vuoto() = foto("7-appena-aperta") { s, _ ->
        for (d in s.deck) { d.brano = null; d.waveform = null; d.bpm = 0.0; d.posizione = 0.0; d.durata = 0.0; d.inPlay = false; d.livello = 0f }
        s.deck[1].caricamento = 0.4f
        s.mixer.livelloL = 0f; s.mixer.livelloR = 0f
    }

    /** Tocca la schermata del telefono in un punto (dp) e restituisce i comandi arrivati al motore. */
    private fun gesto(inPlay: Boolean = false, azione: androidx.compose.ui.test.TouchInjectionScope.() -> Unit): Pair<StatoApp, List<PonteFinto.Comando>> {
        val (stato, c) = prepara()
        stato.deck[0].inPlay = inPlay
        ponte.comandi.clear()
        regola.setContent { SchermataDJ(stato, c) }
        regola.onRoot().performTouchInput(azione)
        regola.waitForIdle()
        return stato to ponte.comandi.toList()
    }

    private fun androidx.compose.ui.test.TouchInjectionScope.punto(x: Float, y: Float) = Offset(x * density, y * density)

    // l'onda A sta tra 378 e 457 dp, la B tra 457 e 536; la panoramica nei 14 dp esterni
    @Test fun ondaScratchataColDito() {
        val (_, comandi) = gesto {
            down(punto(425f, 150f))
            repeat(6) { moveBy(Offset(0f, 10f * density)) }
            up()
        }
        val a = comandi.filter { it.deck == 0 }
        assertEquals(Cmd.TOCCO_INIZIO, a.first().tipo)
        assertEquals(Cmd.TOCCO_FINE, a.last().tipo)
        // giù = avanti, 1:1 con l'onda: 60 dp su ~268 che valgono 2 s
        assertEquals(0.45, a.last { it.tipo == Cmd.TOCCO_SPOSTA }.a, 0.03)
        assertTrue(comandi.none { it.deck == 1 })
    }

    @Test fun ondaBAlContrario() {
        val (_, comandi) = gesto { down(punto(480f, 250f)); moveBy(Offset(0f, -30f * density)); up() }
        assertTrue(comandi.last { it.tipo == Cmd.TOCCO_SPOSTA }.let { it.deck == 1 && it.a < 0 })
    }

    @Test fun inPlayDueDitaNonFannoLoZoom() {
        val (stato, comandi) = gesto(inPlay = true) {
            down(0, punto(425f, 150f)); down(1, punto(425f, 200f))
            moveTo(1, punto(425f, 260f))
            up(1); up(0)
        }
        assertEquals(6f, stato.zoomSecondi)
        assertEquals(Cmd.TOCCO_FINE, comandi.last { it.deck == 0 }.tipo)
    }

    @Test fun ilSecondoDitoTieneLOnda() {
        val (_, comandi) = gesto(inPlay = true) {
            down(0, punto(425f, 150f)); down(1, punto(425f, 200f))
            up(0)
            moveBy(1, Offset(0f, 30f * density))
            up(1)
        }
        val a = comandi.filter { it.deck == 0 }
        assertEquals(1, a.count { it.tipo == Cmd.TOCCO_INIZIO })
        assertEquals(1, a.count { it.tipo == Cmd.TOCCO_FINE })
        assertEquals(0.22, a.last { it.tipo == Cmd.TOCCO_SPOSTA }.a, 0.02)
    }

    @Test fun dueDitaSullOndaFannoLoZoom() {
        val (stato, comandi) = gesto {
            down(0, punto(425f, 150f)); down(1, punto(425f, 200f))
            moveTo(1, punto(425f, 260f))
            up(0); up(1)
        }
        assertTrue(stato.zoomSecondi < 5f)
        assertEquals(Cmd.TOCCO_FINE, comandi.last { it.deck == 0 }.tipo)  // il deck non resta fermo in mano
        assertTrue(comandi.none { it.tipo == Cmd.TOCCO_SPOSTA })
    }

    @Test fun panoramicaInPiediPortaNelPunto() {
        // in basso l'inizio, in alto la fine: a metà = 126 s su 252
        val (_, comandi) = gesto { down(punto(384f, 38f + 268f / 2)); up() }
        assertEquals(Cmd.VAI, comandi.single { it.deck == 0 }.tipo)
        assertEquals(126.0, comandi.single { it.deck == 0 }.a, 4.0)
    }

    @Test fun panoramicaInPlayUnToccoNonSalta() {
        val (_, comandi) = gesto(inPlay = true) { down(punto(384f, 170f)); up() }
        assertTrue(comandi.none { it.tipo == Cmd.VAI })
    }

    @Test fun laFreccinaDellaLetteraApreLoZoomENonFaScratch() {
        val (stato, comandi) = gesto { down(punto(410f, 53f)); up() }
        assertEquals(0, stato.zoomDeck)
        assertTrue(comandi.none { it.tipo == Cmd.TOCCO_INIZIO })
        // un tocco fuori la chiude, senza toccare l'onda sotto
        ponte.comandi.clear()
        regola.onRoot().performTouchInput { down(punto(425f, 250f)); up() }
        regola.waitForIdle()
        assertEquals(-1, stato.zoomDeck)
        assertTrue(ponte.comandi.none { it.tipo == Cmd.TOCCO_INIZIO })
    }

    @Test fun freccePiccoleDelRollNonToccanoIlTrackpad() {
        val (stato, _) = gesto { down(punto(914f - 8f - 150f + 14f, 411f - 5f - 10f)); up() }
        assertEquals(3, stato.deck[0].fx.scelta[3])   // da 1/2 a 1/4
        assertEquals(3, stato.deck[1].fx.scelta[3])
        assertEquals(0.5f, stato.deck[0].fx.knob1[3])
    }
}
