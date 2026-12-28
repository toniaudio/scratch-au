package com.toniaudio.djaaay.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import kotlinx.coroutines.delay
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.material3.Text
import com.toniaudio.djaaay.AZIONI_HOT_CUE
import com.toniaudio.djaaay.AzioneMidi
import com.toniaudio.djaaay.Controllore
import com.toniaudio.djaaay.LUNGHEZZE_LOOP
import com.toniaudio.djaaay.StatoApp
import com.toniaudio.djaaay.etichettaLoop
import com.toniaudio.djaaay.lampoCue
import com.toniaudio.djaaay.luceCue
import com.toniaudio.djaaay.lucePlay

/** Un deck del tablet: disco, trasporto, pad e pitch. Il deck B è lo specchio del deck A. La libreria si apre qui dentro. */
@Composable
fun PannelloDeck(app: StatoApp, d: Int, c: Controllore, modifier: Modifier = Modifier) {
    val deck = app.deck[d]
    Box(modifier.fillMaxHeight().padding(horizontal = 10.dp, vertical = 6.dp)) {
        Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            if (d == 1) ColonnaPitch(app, d, c)
            Column(
                Modifier.weight(1f).fillMaxHeight(),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.spacedBy(5.dp),
            ) {
                Box(Modifier.weight(1f).fillMaxWidth(), contentAlignment = Alignment.Center) {
                    Piatto(
                        deck, app.opzioni.sensibilita,
                        onToccoInizio = { c.toccoInizio(d) },
                        onToccoSposta = { c.toccoSposta(d, it) },
                        onToccoFine = { c.toccoFine(d) },
                        modifier = Modifier.fillMaxHeight(),
                    )
                    Column(
                        Modifier.align(if (d == 0) Alignment.TopStart else Alignment.TopEnd),
                        horizontalAlignment = if (d == 0) Alignment.Start else Alignment.End,
                    ) {
                        Assegnabile(app, c, AzioneMidi.KEY, d) {
                            TastoKey(acceso = deck.keylock, onTocco = { c.keylock(d) })
                        }
                        Assegnabile(app, c, AzioneMidi.SLIP, d) {
                            TastoScritta("SLIP", acceso = deck.slip, onTocco = { c.slip(d) })
                        }
                        Assegnabile(app, c, AzioneMidi.QUANTIZE, d) {
                            TastoScritta("Q", acceso = deck.quantize, onTocco = { c.quantize(d) })
                        }
                    }
                }
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    TastoCue(app, d, c, Modifier.weight(1f).height(26.dp))
                    TastoPlay(app, d, c, Modifier.weight(1f).height(26.dp))
                    TastoSync(app, d, c, Modifier.weight(1f).height(26.dp))
                }
                Schede(listOf("HOT CUE", "LOOP"), deck.tabPad, { deck.tabPad = it }, Modifier.fillMaxWidth(), 9.sp)
                Pad(app, d, c)
            }
            if (d == 0) ColonnaPitch(app, d, c)
        }
    }
}

@Composable
internal fun TastoCue(app: StatoApp, d: Int, c: Controllore, modifier: Modifier) {
    val deck = app.deck[d]
    Assegnabile(app, c, AzioneMidi.CUE, d, modifier) {
        val lampo by produceState(false) { while (true) { delay(25); value = lampoCue() } }
        val luce by remember(deck) { derivedStateOf { luceCue(deck, lampo) } }
        Tasto(Modifier.fillMaxSize(), acceso = luce, onPremi = { c.cueGiu(d) }, onRilascia = { c.cueSu(d) }) {
            Etichetta("CUE", if (luce) Colori.Sfondo else Colori.Testo, LocalMisure.current.testoTasto)
        }
    }
}

@Composable
internal fun TastoPlay(app: StatoApp, d: Int, c: Controllore, modifier: Modifier) {
    val deck = app.deck[d]
    Assegnabile(app, c, AzioneMidi.PLAY, d, modifier) {
        val lampo by produceState(false) { while (true) { delay(25); value = lampoCue() } }
        val luce by remember(deck) { derivedStateOf { lucePlay(deck, lampo) } }
        Tasto(Modifier.fillMaxSize(), acceso = luce, onTocco = { c.playPausa(d) }) {
            SimboloPlay(luce, if (LocalMisure.current.telefono) 17.dp else 12.dp)
        }
    }
}

/** SYNC: acceso = bordo verde sul telefono, pieno sul tablet. */
@Composable
internal fun TastoSync(app: StatoApp, d: Int, c: Controllore, modifier: Modifier) {
    val m = LocalMisure.current
    val acceso = app.deck[d].sincro
    Assegnabile(app, c, AzioneMidi.SYNC, d, modifier) {
        Tasto(
            Modifier.fillMaxSize(), acceso = acceso && !m.telefono, bordo = if (acceso && m.telefono) Colori.Verde else null,
            onTocco = { c.sync(d) }, onTieni = { c.syncSpento(d) },
        ) {
            Etichetta("SYNC", if (!acceso) Colori.Testo else if (m.telefono) Colori.Verde else Colori.Sfondo, m.testoTasto)
        }
    }
}

@Composable
private fun SimboloPlay(inPlay: Boolean, lato: androidx.compose.ui.unit.Dp) {
    Canvas(Modifier.size(lato)) {
        val colore = if (inPlay) Colori.Sfondo else Colori.Testo
        if (inPlay) {
            drawRect(colore, Offset(size.width * 0.15f, 0f), androidx.compose.ui.geometry.Size(size.width * 0.25f, size.height))
            drawRect(colore, Offset(size.width * 0.6f, 0f), androidx.compose.ui.geometry.Size(size.width * 0.25f, size.height))
        } else {
            drawPath(Path().apply { moveTo(size.width * 0.15f, 0f); lineTo(size.width, size.height / 2); lineTo(size.width * 0.15f, size.height); close() }, colore)
        }
    }
}

@Composable
private fun coloreScritta(acceso: Boolean) = if (acceso) Colori.Verde else if (LocalMisure.current.telefono) Colori.Spento else Colori.Scuro

/** KEY (keylock): senza riquadro, lucchetto e scritta grigi da spento, verdi da acceso. */
@Composable
internal fun TastoKey(acceso: Boolean, modifier: Modifier = Modifier, onTocco: () -> Unit) = Tasto(modifier, riquadro = false, onTocco = onTocco) {
    val colore = coloreScritta(acceso)
    val m = LocalMisure.current
    val scala = if (m.telefono) 1.2f else 1f
    Row(Modifier.padding(4.dp), verticalAlignment = Alignment.CenterVertically) {
        Canvas(Modifier.size(width = 9.dp * scala, height = 11.dp * scala)) {
            val w = size.width
            val h = size.height
            drawArc(colore, 180f, 180f, false, Offset(w * 0.18f, 0f), androidx.compose.ui.geometry.Size(w * 0.64f, h * 0.7f),
                style = androidx.compose.ui.graphics.drawscope.Stroke(1.6.dp.toPx()))
            drawRect(colore, Offset(0f, h * 0.42f), androidx.compose.ui.geometry.Size(w, h * 0.58f))
        }
        Spacer(Modifier.width(3.dp))
        Etichetta("KEY", colore, m.key)
    }
}

/** SLIP, Q, effetti: come KEY ma solo scritta (grigia da spento, verde da acceso). */
@Composable
internal fun TastoScritta(
    testo: String, acceso: Boolean, modifier: Modifier = Modifier,
    onTocco: (() -> Unit)? = null, onPremi: (() -> Unit)? = null, onRilascia: (() -> Unit)? = null,
) = Tasto(modifier, riquadro = false, onTocco = onTocco, onPremi = onPremi, onRilascia = onRilascia) {
    Etichetta(testo, coloreScritta(acceso), LocalMisure.current.key, Modifier.padding(horizontal = 4.dp, vertical = 3.dp))
}

@Composable
private fun Pad(app: StatoApp, d: Int, c: Controllore) {
    Row(Modifier.fillMaxWidth().height(24.dp), horizontalArrangement = Arrangement.spacedBy(5.dp)) {
        if (app.deck[d].tabPad == 0) TastiHotCue(app, d, c) else TastiLoop(app, d, c)
    }
}

/** I 3 hot cue. Tocco = fissa/salta, tenuto = ascolto o cancella (vedi Controllore). */
@Composable
internal fun RowScope.TastiHotCue(app: StatoApp, d: Int, c: Controllore) {
    val deck = app.deck[d]
    for (i in deck.hotCue.indices) {
        val punto = deck.hotCue[i]
        Assegnabile(app, c, AZIONI_HOT_CUE[i], d, Modifier.weight(1f).fillMaxHeight()) {
            Tasto(
                Modifier.fillMaxSize(), onPremi = { c.hotCueGiu(d, i, salta = false) }, onRilascia = { c.hotCueSu(d, i) },
                onTocco = { c.hotCueTocco(d, i) }, onTieni = { c.hotCueTieni(d, i) },
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    if (punto != null) {
                        Canvas(Modifier.size(if (LocalMisure.current.telefono) 7.dp else 5.dp)) { drawCircle(Colori.HotCue[i]) }
                        Spacer(Modifier.width(4.dp))
                    }
                    Etichetta("${i + 1}", if (punto != null) Colori.Testo else Colori.Spento, LocalMisure.current.testoPad)
                }
            }
        }
    }
}

/** ◀ [ N ] ▶: dimezza, acceso/spento, raddoppia. */
@Composable
internal fun RowScope.TastiLoop(app: StatoApp, d: Int, c: Controllore) {
    val deck = app.deck[d]
    Assegnabile(app, c, AzioneMidi.LOOP_MEZZO, d, Modifier.weight(1f).fillMaxHeight()) {
        Tasto(Modifier.fillMaxSize(), onTocco = { c.loopLunghezza(d, -1) }) { Freccia(sinistra = true) }
    }
    Assegnabile(app, c, AzioneMidi.LOOP, d, Modifier.weight(2f).fillMaxHeight()) {
        Tasto(Modifier.fillMaxSize(), bordo = if (deck.loopAttivo) Colori.Verde else null, onTocco = { c.loopTocco(d) }) {
            Text(
                etichettaLoop(LUNGHEZZE_LOOP[deck.loopIndice]),
                color = if (deck.loopAttivo) Colori.Verde else Colori.Testo,
                fontSize = if (LocalMisure.current.telefono) 18.sp else 14.sp, fontFamily = FontFamily.Monospace, fontWeight = FontWeight.ExtraBold,
            )
        }
    }
    Assegnabile(app, c, AzioneMidi.LOOP_DOPPIO, d, Modifier.weight(1f).fillMaxHeight()) {
        Tasto(Modifier.fillMaxSize(), onTocco = { c.loopLunghezza(d, +1) }) { Freccia(sinistra = false) }
    }
}

@Composable
internal fun Freccia(sinistra: Boolean, lato: androidx.compose.ui.unit.Dp = if (LocalMisure.current.telefono) 14.dp else 10.dp) {
    Canvas(Modifier.size(lato)) {
        val p = Path()
        if (sinistra) { p.moveTo(size.width * 0.75f, 0f); p.lineTo(size.width * 0.15f, size.height / 2); p.lineTo(size.width * 0.75f, size.height) }
        else { p.moveTo(size.width * 0.25f, 0f); p.lineTo(size.width * 0.85f, size.height / 2); p.lineTo(size.width * 0.25f, size.height) }
        p.close()
        drawPath(p, Colori.Testo)
    }
}

/** PITCH: fader con lo zero al centro, valore in %, e sotto il tasto DVS. */
@Composable
private fun ColonnaPitch(app: StatoApp, d: Int, c: Controllore) {
    val deck = app.deck[d]
    val escursione = app.opzioni.escursione / 100f
    Column(
        Modifier.width(52.dp).fillMaxHeight(),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        Etichetta("PITCH", Colori.Spento, 8.5.sp)
        // in alto = più veloce
        Assegnabile(app, c, AzioneMidi.PITCH, d, Modifier.weight(1f)) {
            FaderVerticale(
                valore = 0.5f + deck.pitch / (2 * escursione),
                onCambia = { c.impostaPitch(d, (it - 0.5f) * 2 * escursione) },
                centrale = true,
                larghezza = 30.dp,
                cappuccio = 22.dp,
                modifier = Modifier.fillMaxHeight(),
            )
        }
        Numero("%+.1f%%".format(deck.pitch * 100), dimensione = 10.sp)
        // DVS acceso: il deck segue il vinile timecode
        Assegnabile(app, c, AzioneMidi.DVS, d) {
            Tasto(Modifier.width(44.dp).height(22.dp), acceso = deck.dvs, onTocco = { c.dvs(d) }) {
                val colore = if (deck.dvs) Colori.Sfondo else Colori.Spento
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Canvas(Modifier.size(9.dp)) {
                        drawCircle(colore, style = androidx.compose.ui.graphics.drawscope.Stroke(1.5.dp.toPx()))
                        drawCircle(colore, size.minDimension * 0.18f)
                    }
                    Spacer(Modifier.width(3.dp))
                    Etichetta("DVS", colore, 8.sp)
                }
            }
        }
    }
}
