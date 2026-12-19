package com.toniaudio.djaaay.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.displayCutout
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.Density
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.toniaudio.djaaay.Controllore
import com.toniaudio.djaaay.StatoApp
import com.toniaudio.djaaay.nomeComando
import kotlinx.coroutines.delay

/**
 * La schermata principale, come nelle bozze in design/. Su uno schermo basso (telefono in orizzontale) sotto le
 * waveform c'è una vista alla volta (DECK · MIXER · PAD · FX) con comandi più grandi; su tablet tutto insieme.
 */
@Composable
fun SchermataDJ(app: StatoApp, c: Controllore) {
    // Il "carattere grande" delle impostazioni di Android farebbe uscire le scritte dai loro riquadri (sono misurati al
    // millimetro): qui i testi restano alla dimensione normale. Il foro della fotocamera resta fuori dalla schermata.
    val densita = LocalDensity.current
    CompositionLocalProvider(LocalDensity provides Density(densita.density, minOf(densita.fontScale, 1f))) {
        BoxWithConstraints(
            Modifier.fillMaxSize().background(Colori.Sfondo).windowInsetsPadding(WindowInsets.displayCutout.only(WindowInsetsSides.Horizontal)),
        ) {
            val telefono = maxHeight < 500.dp
            CompositionLocalProvider(LocalMisure provides if (telefono) MISURE_GRANDI else MISURE_NORMALI) {
                Corpo(app, c, telefono)
            }
        }
    }
}

@Composable
private fun Corpo(app: StatoApp, c: Controllore, telefono: Boolean) {
    Box(Modifier.fillMaxSize()) {
        Column(Modifier.fillMaxSize()) {
            BarraAlta(app, c)
            Box(Modifier.fillMaxWidth().height(if (telefono) 108.dp else 140.dp)) {
                Column(Modifier.fillMaxSize()) {
                    // One Deck: solo la waveform del deck A, alta il doppio
                    for (d in if (app.opzioni.unDeck) 0..0 else 0..1) {
                        WaveformDeck(
                            app.deck[d], app.zoomSecondi,
                            onZoom = { app.zoomSecondi = it },
                            onVai = { c.vai(d, it) },
                            modifier = Modifier.weight(1f).fillMaxWidth(),
                        )
                    }
                }
                // la puntina: fissa al centro
                Canvas(Modifier.fillMaxSize()) {
                    drawLine(Color.White.copy(alpha = 0.35f), Offset(size.width / 2, 0f), Offset(size.width / 2, size.height), 6.dp.toPx())
                    drawLine(Color.White, Offset(size.width / 2, 0f), Offset(size.width / 2, size.height), 2.dp.toPx())
                }
            }
            Box(Modifier.weight(1f).fillMaxWidth()) {
                if (telefono) {
                    CorpoTelefono(app, c, Modifier.fillMaxSize())
                } else {
                    Row(Modifier.fillMaxSize()) {
                        PannelloDeck(app, 0, c, Modifier.weight(0.33f))
                        PannelloMixer(app, c, Modifier.weight(0.34f))
                        if (app.opzioni.unDeck) PannelloCampionatore(app, c, Modifier.weight(0.33f))
                        else PannelloDeck(app, 1, c, Modifier.weight(0.33f))
                    }
                }
                // libreria unica: copre deck e mixer sotto le waveform (caricando un brano si chiude)
                if (app.libreriaAperta) Libreria(app, c, Modifier.fillMaxSize())
            }
        }
        if (app.grigliaDeck >= 0 && app.deck[app.grigliaDeck].brano != null) PannelloGriglia(app, app.grigliaDeck, c, if (telefono) 44.dp else 38.dp)
        if (app.midi.learn || app.midi.procedura != null) BarraLearn(app, c)
        if (app.opzioniAperte) FinestraOpzioni(app, c)
        Messaggio(app)
    }
}

/** Avviso in basso che sparisce da solo. */
@Composable
private fun Messaggio(app: StatoApp) {
    val testo = app.messaggio ?: return
    LaunchedEffect(testo) {
        delay(3000)
        if (app.messaggio == testo) app.messaggio = null
    }
    Box(Modifier.fillMaxSize().padding(bottom = 50.dp), contentAlignment = Alignment.BottomCenter) {
        Text(
            testo, color = Colori.Testo, fontSize = 12.sp,
            modifier = Modifier
                .width(420.dp)
                .background(Colori.Pannello2.copy(alpha = 0.97f), RoundedCornerShape(10.dp))
                .padding(horizontal = 14.dp, vertical = 9.dp),
        )
    }
}

/** Barra verde del LEARN MIDI (e della configurazione guidata), sopra le waveform. */
@Composable
private fun BarraLearn(app: StatoApp, c: Controllore) {
    val midi = app.midi
    val procedura = midi.procedura
    val bersaglio = midi.bersaglio
    val testo = when {
        procedura != null && bersaglio != null ->
            "Configurazione ${midi.passo + 1}/${procedura.size} · muovi sul controller: ${nomeComando(bersaglio.first, bersaglio.second)}"
        bersaglio != null -> "In attesa… muovi sul controller il comando per ${nomeComando(bersaglio.first, bersaglio.second)}"
        else -> "LEARN · tocca un comando, poi muovi quello del controller"
    }
    Box(Modifier.fillMaxSize().padding(top = 44.dp), contentAlignment = Alignment.TopCenter) {
        Row(
            Modifier
                .width(520.dp)
                .background(Colori.Verde, RoundedCornerShape(10.dp))
                .padding(start = 14.dp, end = 8.dp, top = 7.dp, bottom = 7.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column(Modifier.weight(1f)) {
                Text(testo, color = Colori.Sfondo, fontSize = 12.sp, fontWeight = FontWeight.Bold)
                val ultimo = midi.ultimo
                Text(
                    if (midi.dispositivo == null) "nessun controller collegato" else "${midi.dispositivo}${if (ultimo.isNotEmpty()) " · ultimo: $ultimo" else ""}",
                    color = Colori.Sfondo.copy(alpha = 0.7f), fontSize = 9.sp,
                )
            }
            if (procedura != null) {
                PillolaLearn("SALTA") { c.proceduraSalta() }
                Spacer(Modifier.width(6.dp))
            }
            PillolaLearn("FINE") { if (procedura != null) c.proceduraFine() else c.learnAttiva(false) }
        }
    }
}

@Composable
private fun PillolaLearn(testo: String, onTocco: () -> Unit) {
    Box(
        Modifier
            .background(Colori.Sfondo, RoundedCornerShape(7.dp))
            .pointerInput(Unit) { detectTapGestures { onTocco() } }
            .padding(horizontal = 10.dp, vertical = 4.dp),
    ) { Text(testo, color = Colori.Verde, fontSize = 11.sp, fontWeight = FontWeight.Bold) }
}

/** Pannello della griglia (tocco lungo sul BPM): ◀ ▶ ±5 ms, QUI, ÷2, ×2. Un tocco fuori lo chiude. */
@Composable
private fun PannelloGriglia(app: StatoApp, d: Int, c: Controllore, barra: androidx.compose.ui.unit.Dp) {
    val m = LocalMisure.current
    Box(Modifier.fillMaxSize().pointerInput(Unit) { detectTapGestures { app.grigliaDeck = -1 } })
    Box(Modifier.fillMaxSize().padding(top = barra + 4.dp, start = 8.dp, end = 8.dp), contentAlignment = if (d == 0) Alignment.TopStart else Alignment.TopEnd) {
        Column(
            Modifier.width(300.dp).background(Colori.Pannello, RoundedCornerShape(10.dp)).padding(10.dp)
                .pointerInput(Unit) { detectTapGestures { } },
        ) {
            Etichetta("GRIGLIA ${if (d == 0) "A" else "B"}", Colori.Testo, m.testoTasto)
            Row(Modifier.fillMaxWidth().height(if (m.telefono) 44.dp else 38.dp).padding(top = 6.dp), horizontalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(6.dp)) {
                val t = Modifier.weight(1f).fillMaxSize()
                Tasto(t, onTocco = { c.grigliaSposta(d, -0.005) }) { Freccia(sinistra = true) }
                Tasto(t, onTocco = { c.grigliaSposta(d, +0.005) }) { Freccia(sinistra = false) }
                Tasto(Modifier.weight(1.3f).fillMaxSize(), onTocco = { c.grigliaQui(d) }, onTieni = { c.grigliaRipristina(d) }) { Etichetta("QUI", Colori.Testo, m.testoTasto) }
                Tasto(t, onTocco = { c.grigliaTempo(d, doppio = false) }) { Etichetta("÷2", Colori.Testo, m.testoTasto) }
                Tasto(t, onTocco = { c.grigliaTempo(d, doppio = true) }) { Etichetta("×2", Colori.Testo, m.testoTasto) }
            }
            Etichetta("QUI tenuto = torna all'analisi", Colori.Spento, 8.sp, Modifier.padding(top = 6.dp))
        }
    }
}
