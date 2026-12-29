package com.toniaudio.djaaay.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.toniaudio.djaaay.AZIONI_CAMPIONE
import com.toniaudio.djaaay.AZIONI_PAD_FX
import com.toniaudio.djaaay.AzioneMidi
import com.toniaudio.djaaay.Controllore
import com.toniaudio.djaaay.EFFETTI
import com.toniaudio.djaaay.ParMixer
import com.toniaudio.djaaay.StatoApp
import com.toniaudio.djaaay.hzFiltroFx
import com.toniaudio.djaaay.testoFiltroFx
import com.toniaudio.djaaay.testoFx
import kotlin.math.exp
import kotlin.math.ln

private val kTrackpad = 80.dp      // altezza della fila in basso
private val kCentro = 272.dp       // crossfader e comandi comuni, tra i trackpad
private val kOnde = 158.dp         // le due onde
private const val kZoomInPiedi = 3f  // l'onda in piedi è un terzo di quella sdraiata: stesso ingrandimento, un terzo dei secondi
private const val kZoomMin = 1.5f    // secondi (dell'onda sdraiata) allo zoom massimo e minimo
private const val kZoomMax = 60f
private const val kRoll = 3        // SLIP ROLL in EFFETTI

/**
 * Telefono (schermo basso): tutto in una pagina, senza viste. Al centro le due onde in piedi, da scratchare; accanto a
 * ognuna il suo mixer, all'esterno il suo deck (tasti, pitch, 4 pad del campionatore e gli effetti di quel deck). In
 * basso i 4 trackpad degli effetti e, in mezzo, LIM, filtro degli effetti, curva e crossfader.
 * Mixer esterno: niente mixer, solo i meter. One Deck: a destra il campionatore, una sola onda.
 */
@Composable
fun CorpoTelefono(app: StatoApp, c: Controllore, modifier: Modifier = Modifier) {
    val esterno = app.mixerEsternoAttivo
    val centro = if (esterno) 140.dp else kCentro
    Box(modifier) {
        Column(Modifier.fillMaxSize().padding(bottom = 5.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Row(Modifier.weight(1f)) {
                DeckTelefono(app, 0, c, Modifier.weight(1f))
                if (esterno) MeterDeck(app, 0) else MixerTelefono(app, 0, c)
                Onde(app, c, Modifier.width(kOnde).fillMaxHeight().padding(bottom = 14.dp))  // sotto comincia il filtro degli effetti
                if (esterno) MeterDeck(app, 1) else MixerTelefono(app, 1, c)
                if (app.opzioni.unDeck) {
                    Column(Modifier.weight(1f)) {
                        PannelloCampionatore(app, c, Modifier.weight(1f))
                        RigaEffetti(app, 1, c)
                    }
                } else {
                    DeckTelefono(app, 1, c, Modifier.weight(1f))
                }
            }
            Row(Modifier.fillMaxWidth().height(kTrackpad).padding(horizontal = 8.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                for (t in EFFETTI.indices) {
                    if (t == 2) Spacer(Modifier.width(centro))
                    TrackpadTelefono(app, t, c, Modifier.weight(1f).fillMaxHeight())
                }
            }
        }
        ComandiComuni(app, c, Modifier.align(Alignment.BottomCenter).width(centro).height(kTrackpad + 18.dp).padding(bottom = 5.dp))
        if (app.zoomDeck >= 0) FinestraZoom(app, c)
        // MODIFICA del campionatore: il menu o l'EDIT del pad sopra la pagina
        val menu = app.campionatore.menu != null
        if (menu || app.campionatore.edit != null) {
            Box(
                Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.5f)).pointerInput(Unit) { detectTapGestures { } },
                contentAlignment = Alignment.Center,
            ) { FinestraPad(app, c, if (menu) Modifier.width(460.dp).height(230.dp) else Modifier.width(680.dp).fillMaxHeight().padding(vertical = 10.dp)) }
        }
    }
}

/** I comandi di un deck; il pitch verso il centro. */
@Composable
private fun DeckTelefono(app: StatoApp, d: Int, c: Controllore, modifier: Modifier) {
    val deck = app.deck[d]
    Column(modifier.fillMaxHeight().padding(horizontal = 6.dp)) {
        Row(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            if (d == 1) PitchTelefono(app, d, c)
            Column(Modifier.weight(1f).padding(top = 2.dp)) {
                Row(Modifier.fillMaxWidth().height(24.dp)) {
                    val cella = Modifier.weight(1f).fillMaxHeight()
                    Assegnabile(app, c, AzioneMidi.KEY, d, cella) { TastoKey(deck.keylock, Modifier.fillMaxSize()) { c.keylock(d) } }
                    Assegnabile(app, c, AzioneMidi.SLIP, d, cella) { TastoScritta("SLIP", deck.slip, Modifier.fillMaxSize(), onTocco = { c.slip(d) }) }
                    Assegnabile(app, c, AzioneMidi.QUANTIZE, d, cella) { TastoScritta("Q", deck.quantize, Modifier.fillMaxSize(), onTocco = { c.quantize(d) }) }
                    Assegnabile(app, c, AzioneMidi.DVS, d, cella) { TastoScritta("DVS", deck.dvs, Modifier.fillMaxSize(), onTocco = { c.dvs(d) }) }
                }
                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Row(Modifier.weight(1.1f), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        TastoCue(app, d, c, Modifier.weight(1f).fillMaxHeight())
                        TastoPlay(app, d, c, Modifier.weight(1f).fillMaxHeight())
                        TastoSync(app, d, c, Modifier.weight(1f).fillMaxHeight())
                        // col mixer esterno il pre-ascolto si fa lì
                        if (!app.mixerEsternoAttivo) TastoCuffia(app, c, d, Modifier.weight(1f).fillMaxHeight(), 20.dp)
                    }
                    Row(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(6.dp)) { TastiHotCue(app, d, c) }
                    Row(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(6.dp)) { TastiLoop(app, d, c) }
                    // i primi 4 pad del campionatore a sinistra, gli altri a destra
                    if (!app.opzioni.unDeck) for (riga in 0..1) {
                        Row(Modifier.weight(0.8f), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                            for (colonna in 0..1) {
                                val i = d * 4 + riga * 2 + colonna
                                Assegnabile(app, c, AZIONI_CAMPIONE[i], 0, Modifier.weight(1f).fillMaxHeight()) {
                                    PadCampione(app, c, i, Modifier.fillMaxSize(), grande = true, basso = true)
                                }
                            }
                        }
                    }
                }
            }
            if (d == 0) PitchTelefono(app, d, c)
        }
        RigaEffetti(app, d, c)
    }
}

/** BEAT · TAPE · VERB · ROLL: accendono l'effetto su questo deck (tocco = acceso/spento, tenuto = finché premuto). */
@Composable
private fun RigaEffetti(app: StatoApp, d: Int, c: Controllore) {
    Row(Modifier.fillMaxWidth().height(26.dp)) {
        for (t in EFFETTI.indices) {
            Assegnabile(app, c, AZIONI_PAD_FX[t], d, Modifier.weight(1f).fillMaxHeight()) {
                TastoScritta(
                    EFFETTI[t].corto, app.deck[d].fx.accesi[t], Modifier.fillMaxSize(),
                    onPremi = { c.fxTasto(d, t, true) }, onRilascia = { c.fxTasto(d, t, false) },
                )
            }
        }
    }
}

/** Fader del pitch, valore in %, e sotto STOP (deck A) o EDIT (deck B) del campionatore. */
@Composable
private fun PitchTelefono(app: StatoApp, d: Int, c: Controllore) {
    val deck = app.deck[d]
    val escursione = app.opzioni.escursione / 100f
    Column(
        Modifier.width(42.dp).fillMaxHeight().padding(top = 6.dp),
        horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(5.dp),
    ) {
        // in alto = più veloce
        Assegnabile(app, c, AzioneMidi.PITCH, d, Modifier.weight(1f)) {
            FaderVerticale(
                valore = 0.5f + deck.pitch / (2 * escursione), onCambia = { c.impostaPitch(d, (it - 0.5f) * 2 * escursione) },
                centrale = true, larghezza = 42.dp, cappuccio = 34.dp, modifier = Modifier.fillMaxHeight(),
            )
        }
        Numero("%+.1f%%".format(deck.pitch * 100), dimensione = 10.5.sp)
        if (!app.opzioni.unDeck) {
            val modifica = app.campionatore.modifica
            Tasto(
                Modifier.fillMaxWidth().height(34.dp), acceso = d == 1 && modifica,
                onTocco = { if (d == 0) c.fermaCampionatore() else c.modificaCampionatore() },
            ) { Etichetta(if (d == 0) "STOP" else "EDIT", if (d == 1 && modifica) Colori.Sfondo else Colori.Spento, 10.sp) }
        }
    }
}

/** Il canale del mixer accanto alla sua onda: GAIN e EQ all'esterno, FILTRO e volume col meter verso l'onda. */
@Composable
private fun MixerTelefono(app: StatoApp, canale: Int, c: Controllore) {
    val s = app.mixer.canale[canale]
    Row(
        Modifier.width(108.dp).fillMaxHeight().background(Colori.Pannello).border(1.dp, Colori.Linea).padding(vertical = 5.dp),
        horizontalArrangement = Arrangement.SpaceEvenly,
    ) {
        val eq = @Composable {
            Column(Modifier.fillMaxHeight(), verticalArrangement = Arrangement.SpaceBetween, horizontalAlignment = Alignment.CenterHorizontally) {
                ManopolaEtichettata(app, c, AzioneMidi.GAIN, canale, "GAIN", s.gain) { c.mixer(ParMixer.GAIN, canale, it) }
                ManopolaEtichettata(app, c, AzioneMidi.ALTI, canale, "HI", s.alti) { c.mixer(ParMixer.ALTI, canale, it) }
                ManopolaEtichettata(app, c, AzioneMidi.MEDI, canale, "MID", s.medi) { c.mixer(ParMixer.MEDI, canale, it) }
                ManopolaEtichettata(app, c, AzioneMidi.BASSI, canale, "LOW", s.bassi) { c.mixer(ParMixer.BASSI, canale, it) }
            }
        }
        if (canale == 0) eq()
        Column(Modifier.fillMaxHeight(), horizontalAlignment = Alignment.CenterHorizontally) {
            ManopolaEtichettata(app, c, AzioneMidi.FILTRO, canale, "FILTRO", s.filtro, TipoManopola.Filtro) { c.mixer(ParMixer.FILTRO, canale, it) }
            Spacer(Modifier.height(5.dp))
            Row(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                val meter = @Composable { Meter({ app.deck[canale].livello }, Modifier.width(6.dp).fillMaxHeight()) }
                if (canale == 1) meter()
                Assegnabile(app, c, AzioneMidi.VOLUME, canale, Modifier.fillMaxHeight()) {
                    FaderVerticale(
                        s.volume, { c.mixer(ParMixer.VOLUME, canale, it) }, Modifier.fillMaxHeight(), larghezza = 36.dp, cappuccio = 30.dp,
                    )
                }
                if (canale == 0) meter()
            }
        }
        if (canale == 1) eq()
    }
}

@Composable
private fun ManopolaEtichettata(
    app: StatoApp, c: Controllore, azione: AzioneMidi, canale: Int, nome: String, valore: Float,
    tipo: TipoManopola = TipoManopola.Normale, onCambia: (Float) -> Unit,
) {
    Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(2.dp)) {
        Assegnabile(app, c, azione, canale) { Manopola(valore, onCambia, tipo = tipo, diametro = 40.dp) }
        Etichetta(nome, Colori.Spento, 9.sp)
    }
}

/** Mixer esterno: al posto del canale solo il livello che esce dal deck. */
@Composable
private fun MeterDeck(app: StatoApp, d: Int) {
    Meter({ app.deck[d].livello }, Modifier.width(20.dp).fillMaxHeight().padding(horizontal = 6.dp, vertical = 6.dp))
}

/** Le due onde in piedi e la puntina; One Deck: solo quella del deck A. */
@Composable
private fun Onde(app: StatoApp, c: Controllore, modifier: Modifier) {
    val deck = if (app.opzioni.unDeck) app.deck.take(1) else app.deck
    Box(modifier) {
        Row(Modifier.fillMaxSize()) {
            for (s in deck) {
                val d = s.indice
                Box(Modifier.weight(1f).fillMaxHeight()) {
                    OndaVerticale(
                        s, app.zoomSecondi / kZoomInPiedi, app.opzioni.sensibilita,
                        onZoom = { app.zoomSecondi = (it * kZoomInPiedi).coerceIn(kZoomMin, kZoomMax) },
                        onVai = { c.vai(d, it) },
                        onToccoInizio = { c.toccoInizio(d) }, onToccoSposta = { c.toccoSposta(d, it) }, onToccoFine = { c.toccoFine(d) },
                        modifier = Modifier.fillMaxSize(),
                    )
                    LetteraZoom(app, d, s.lettera, Modifier.align(if (d == 0) Alignment.TopStart else Alignment.TopEnd))
                }
            }
        }
        Canvas(Modifier.fillMaxSize()) {
            val y = size.height / 2
            val da = kPanoramica.toPx()
            val a = if (deck.size > 1) size.width - da else size.width
            drawLine(Color.White.copy(alpha = 0.35f), Offset(da, y), Offset(a, y), 6.dp.toPx())
            drawLine(Color.White, Offset(da, y), Offset(a, y), 2.dp.toPx())
        }
    }
}

/** La lettera del deck in trasparenza sull'onda, con una freccina: un tocco apre la finestra dello zoom. */
@Composable
private fun LetteraZoom(app: StatoApp, d: Int, lettera: String, modifier: Modifier) {
    Tasto(
        modifier.padding(horizontal = kPanoramica).size(width = 36.dp, height = 24.dp), riquadro = false,
        onTocco = { app.zoomDeck = d },
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            val colore = Color.White.copy(alpha = 0.5f)
            Text(lettera, color = colore, fontSize = 13.sp, fontWeight = FontWeight.Bold)
            Canvas(Modifier.size(width = 8.dp, height = 5.dp)) {
                val punta = Offset(size.width / 2, size.height)
                drawLine(colore, Offset.Zero, punta, 1.5.dp.toPx(), StrokeCap.Round)
                drawLine(colore, Offset(size.width, 0f), punta, 1.5.dp.toPx(), StrokeCap.Round)
            }
        }
    }
}

/**
 * Finestra dello zoom, di fianco alle onde così si vede subito l'effetto: più zoom = meno secondi sullo schermo = l'onda
 * scorre più veloce. Vale per tutti e due i deck (a tempo i battiti restano larghi uguali). Un tocco fuori la chiude.
 */
@Composable
private fun FinestraZoom(app: StatoApp, c: Controllore) {
    // corsa logaritmica: ogni passo cambia della stessa proporzione
    val corsa = ln(kZoomMin / kZoomMax)
    val valore = ln(app.zoomSecondi / kZoomMax) / corsa
    val imposta = { v: Float -> app.zoomSecondi = kZoomMax * exp(v.coerceIn(0f, 1f) * corsa) }
    Box(Modifier.fillMaxSize().pointerInput(Unit) { detectTapGestures { app.zoomDeck = -1; c.salvaOpzioni() } }) {
        // a sinistra o a destra delle onde: spostata dal centro di mezza finestra più mezze onde
        val lato = (250.dp + kOnde) / 2 + 6.dp
        Column(
            Modifier.align(Alignment.TopCenter).offset(x = if (app.zoomDeck == 0) -lato else lato, y = 4.dp).width(250.dp)
                .background(Colori.Pannello, RoundedCornerShape(12.dp)).border(1.dp, Colori.Scuro, RoundedCornerShape(12.dp))
                .pointerInput(Unit) { detectTapGestures { } }.padding(10.dp),
            verticalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                Etichetta("ZOOM ONDE", Colori.Testo, 11.sp)
                Etichetta("%.1f s".format(app.zoomSecondi / kZoomInPiedi), Colori.Spento, 11.sp)
            }
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Tasto(Modifier.size(40.dp), onTocco = { imposta(valore - 0.1f) }) { Etichetta("−", Colori.Testo, 18.sp) }
                CursoreSottile(valore, imposta, Modifier.weight(1f))
                Tasto(Modifier.size(40.dp), onTocco = { imposta(valore + 0.1f) }) { Etichetta("+", Colori.Testo, 18.sp) }
            }
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                Etichetta("scorre piano", Colori.Spento, 9.sp)
                Etichetta("scorre veloce", Colori.Spento, 9.sp)
            }
        }
    }
}

/** In basso al centro: LIM, filtro degli effetti, curva; sotto il crossfader. Col mixer esterno solo il filtro degli effetti. */
@Composable
private fun ComandiComuni(app: StatoApp, c: Controllore, modifier: Modifier) {
    val m = app.mixer
    val esterno = app.mixerEsternoAttivo
    Column(modifier, horizontalAlignment = Alignment.CenterHorizontally) {
        Etichetta("FILTRO FX  ${testoFiltroFx(app.filtroFx)}", if (hzFiltroFx(app.filtroFx) == 0f) Colori.Spento else Colori.Testo, 9.sp)
        Row(
            Modifier.width(kOnde).weight(1f), verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = if (esterno) Arrangement.Center else Arrangement.SpaceBetween,
        ) {
            if (!esterno) Lim(m.limita)
            Assegnabile(app, c, AzioneMidi.FX_FILTRO, 0) {
                Manopola(app.filtroFx, { c.filtroFx(it) }, tipo = TipoManopola.Filtro, diametro = if (esterno) 54.dp else 34.dp)
            }
            if (!esterno) Assegnabile(app, c, AzioneMidi.CURVA, 0) {
                Box(
                    Modifier.size(width = 44.dp, height = 34.dp).pointerInput(Unit) { detectTapGestures { c.curvaSuccessiva() } },
                    contentAlignment = Alignment.Center,
                ) { SimboloCurva(m.curva, Modifier) }
            }
        }
        if (!esterno) Row(Modifier.fillMaxWidth().height(42.dp), verticalAlignment = Alignment.CenterVertically) {
            Etichetta("A", Colori.Spento, 11.sp)
            Assegnabile(app, c, AzioneMidi.CROSSFADER, 0, Modifier.weight(1f).padding(horizontal = 6.dp)) {
                Crossfader(m.crossfader, { c.crossfader(it) }, Modifier.fillMaxWidth().fillMaxHeight())
            }
            Etichetta("B", Colori.Spento, 11.sp)
        }
    }
}

/** Spia del limitatore del master: rossa quando sta abbassando il volume. */
@Composable
private fun Lim(acceso: Boolean) {
    val forma = RoundedCornerShape(6.dp)
    Box(
        Modifier.size(width = 44.dp, height = 22.dp)
            .background(if (acceso) Colori.Rec else Color.Transparent, forma)
            .border(1.dp, if (acceso) Colori.Rec else Colori.Linea, forma),
        contentAlignment = Alignment.Center,
    ) { Etichetta("LIM", if (acceso) Color.White else Colori.Scuro, 12.sp) }
}

/**
 * Trackpad di un effetto col nome in piccolo nell'angolo (mentre il dito regola, al suo posto i valori); nello SLIP ROLL
 * ◀ e ▶ cambiano la lunghezza.
 */
@Composable
private fun TrackpadTelefono(app: StatoApp, t: Int, c: Controllore, modifier: Modifier) {
    val fx = app.deck[0].fx  // i knob sono uguali sui due deck
    val descr = EFFETTI[t]
    Box(modifier) {
        TrackpadFx(app, t, c, Modifier.fillMaxSize(), grande = true)
        Text(
            if (fx.toccati[t]) "${testoFx(t, 0, fx.knob1[t])} · ${testoFx(t, 1, fx.knob2[t])}" else descr.nome,
            Modifier.align(Alignment.BottomEnd).padding(end = 7.dp, bottom = 3.dp),
            color = Colori.Spento.copy(alpha = 0.7f), fontSize = 9.sp, fontWeight = FontWeight.Bold, maxLines = 1,
        )
        if (t == kRoll) Assegnabile(app, c, AzioneMidi.FX_TEMPO, 0, Modifier.align(Alignment.BottomStart)) {
            val voce = descr.indici.indexOf(fx.scelta[t])
            val passo = { verso: Int -> c.fxTipo(0, t); c.fxScelta(0, voce + verso) }
            // il numero non lascia passare il tocco al trackpad sotto
            Row(Modifier.pointerInput(Unit) { detectTapGestures { } }, verticalAlignment = Alignment.Bottom) {
                PassoRoll("◀") { passo(-1) }
                Text(
                    descr.voci[voce], Modifier.padding(bottom = 3.dp),
                    color = Colori.Spento, fontSize = 9.sp, fontWeight = FontWeight.Bold, maxLines = 1,
                )
                PassoRoll("▶") { passo(+1) }
            }
        }
    }
}

/** Freccia piccola con una zona da toccare più grande (28 × 32 dp). */
@Composable
private fun PassoRoll(simbolo: String, onTocco: () -> Unit) {
    Tasto(Modifier.size(width = 28.dp, height = 32.dp), riquadro = false, onTocco = onTocco) {
        Box(Modifier.fillMaxSize().padding(bottom = 3.dp), contentAlignment = Alignment.BottomCenter) {
            Text(simbolo, color = Colori.Spento, fontSize = 9.sp)
        }
    }
}
