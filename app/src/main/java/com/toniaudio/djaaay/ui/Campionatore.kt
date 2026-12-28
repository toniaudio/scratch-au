package com.toniaudio.djaaay.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.detectDragGestures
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
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.toniaudio.djaaay.AZIONI_CAMPIONE
import com.toniaudio.djaaay.Controllore
import com.toniaudio.djaaay.MODI_PAD
import com.toniaudio.djaaay.SIMBOLI_MODO
import com.toniaudio.djaaay.StatoApp
import com.toniaudio.djaaay.agganciaGriglia
import com.toniaudio.djaaay.passoGriglia
import com.toniaudio.djaaay.rigaAccanto

/**
 * Il campionatore: 8 pad, vuoto = scegli il suono dalla libreria; pieno = suona (una volta / loop / tieni). Con
 * MODIFICA un tocco apre il menu del pad (cambia suono, modo, togli). In One Deck sta al posto del deck B ed esce sul
 * canale B; altrimenti (scheda SAMPLER sul tablet, 4 pad per lato sul telefono) esce sempre: al master col suo VOL, col mixer esterno sul canale in onda.
 */
@Composable
fun PannelloCampionatore(app: StatoApp, c: Controllore, modifier: Modifier = Modifier) {
    val camp = app.campionatore
    val m = LocalMisure.current
    Box(modifier.fillMaxHeight().padding(horizontal = 10.dp, vertical = 6.dp)) {
        Column(Modifier.fillMaxSize(), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                // telefono (One Deck): il titolo è già nella barra in alto, qui c'è il pre-ascolto del canale
                if (!m.telefono) Etichetta("CAMPIONATORE", Colori.Spento, 9.sp)
                else if (!app.mixerEsternoAttivo) TastoCuffia(app, c, 1, Modifier.width(54.dp).height(28.dp), 16.dp)
                Spacer(Modifier.weight(1f))
                if (!app.opzioni.unDeck) {
                    Etichetta("VOL", Colori.Spento, 8.sp)
                    Spacer(Modifier.width(4.dp))
                    Manopola(camp.volume, { c.volumeCampionatore(it) }, diametro = 20.dp, predefinito = 1f)
                    Spacer(Modifier.width(8.dp))
                }
                Tasto(Modifier.width(if (m.telefono) 54.dp else 42.dp).height(if (m.telefono) 28.dp else 20.dp), onTocco = { c.fermaCampionatore() }) {
                    Etichetta("STOP", Colori.Spento, if (m.telefono) 10.5.sp else 8.sp)
                }
                Spacer(Modifier.width(6.dp))
                Tasto(
                    Modifier.width(if (m.telefono) 86.dp else 64.dp).height(if (m.telefono) 28.dp else 20.dp),
                    acceso = camp.modifica, onTocco = { c.modificaCampionatore() },
                ) {
                    Etichetta("MODIFICA", if (camp.modifica) Colori.Sfondo else Colori.Spento, if (m.telefono) 10.5.sp else 8.sp)
                }
            }
            GrigliaCampionatore(app, c, Modifier.weight(1f).fillMaxWidth(), grande = m.telefono)
        }
        if (!m.telefono) FinestraPad(app, c, Modifier.fillMaxSize())  // telefono: sopra tutta la pagina (Telefono.kt)
    }
}

/** Il menu o l'EDIT del pad aperto (in MODIFICA); niente se non ce n'è uno. */
@Composable
fun FinestraPad(app: StatoApp, c: Controllore, modifier: Modifier) {
    val menu = app.campionatore.menu
    val edit = app.campionatore.edit
    if (menu != null) MenuPad(app, c, menu, modifier) else if (edit != null) EditPad(app, c, edit, modifier)
}

/** Gli 8 pad (2 righe × 4). */
@Composable
fun GrigliaCampionatore(app: StatoApp, c: Controllore, modifier: Modifier = Modifier, grande: Boolean) {
    Column(modifier, verticalArrangement = Arrangement.spacedBy(if (grande) 8.dp else 5.dp)) {
        for (riga in 0..1) {
            Row(Modifier.weight(1f).fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(if (grande) 8.dp else 5.dp)) {
                for (colonna in 0..3) {
                    val i = riga * 4 + colonna
                    Assegnabile(app, c, AZIONI_CAMPIONE[i], 0, Modifier.weight(1f).fillMaxHeight()) {
                        PadCampione(app, c, i, Modifier.fillMaxSize(), grande)
                    }
                }
            }
        }
    }
}

/** `basso` = solo il titolo (pad del telefono, alti una riga). */
@Composable
internal fun PadCampione(app: StatoApp, c: Controllore, i: Int, modifier: Modifier, grande: Boolean, basso: Boolean = false) {
    val pad = app.campionatore.pad[i]
    val brano = pad.brano
    // il suono parte appena il dito tocca (onPremi), non al rilascio: niente ritardo
    Tasto(
        modifier,
        bordo = if (pad.suona) Colori.Neutro else if (app.campionatore.modifica && brano != null) Colori.Scuro else null,
        onPremi = { c.padCampione(i) },
        onRilascia = { c.padCampioneRilascia(i) },
    ) {
        Box(Modifier.fillMaxSize()) {
            val carica = pad.caricamento
            when {
                carica != null -> Text(
                    "${(carica * 100).toInt()}%", color = Colori.Spento, fontSize = if (grande) 12.sp else 9.sp,
                    modifier = Modifier.align(Alignment.Center),
                )
                brano == null -> Column(Modifier.align(Alignment.Center), horizontalAlignment = Alignment.CenterHorizontally) {
                    Text("+", color = Colori.Scuro, fontSize = if (grande) 20.sp else 14.sp, fontWeight = FontWeight.Bold)
                    if (!basso) Text("${i + 1}", color = Colori.Scuro, fontSize = if (grande) 10.sp else 8.sp)
                }
                else -> {
                    Text(
                        brano.titolo,
                        color = if (pad.suona) Colori.Testo else Colori.Neutro,
                        fontSize = if (grande) 11.5.sp else 8.5.sp, fontWeight = FontWeight.SemiBold,
                        maxLines = if (basso) 1 else 2, overflow = TextOverflow.Ellipsis, textAlign = TextAlign.Center,
                        modifier = Modifier.align(Alignment.Center).padding(horizontal = 5.dp),
                    )
                    if (!basso) Text(
                        SIMBOLI_MODO[pad.modo], color = Colori.Spento, fontSize = if (grande) 9.sp else 7.sp, fontWeight = FontWeight.Bold,
                        modifier = Modifier.align(Alignment.TopEnd).padding(horizontal = 5.dp, vertical = 3.dp),
                    )
                    if (!basso) Text(
                        "${i + 1}", color = Colori.Scuro, fontSize = if (grande) 9.sp else 7.sp,
                        modifier = Modifier.align(Alignment.TopStart).padding(horizontal = 5.dp, vertical = 3.dp),
                    )
                    if (pad.suona) {
                        // avanzamento del suono, in basso
                        Canvas(Modifier.align(Alignment.BottomCenter).fillMaxWidth().height(3.dp).padding(horizontal = 6.dp)) {
                            drawRect(Colori.Linea, size = size)
                            drawRect(Colori.Neutro, size = Size(size.width * pad.avanzamento, size.height))
                        }
                    }
                }
            }
        }
    }
}

/** Menu di un pad (in MODIFICA): cambia suono, modo, togli. */
@Composable
private fun MenuPad(app: StatoApp, c: Controllore, i: Int, modifier: Modifier) {
    val pad = app.campionatore.pad[i]
    val forma = RoundedCornerShape(10.dp)
    Column(
        modifier
            .background(Color(0xFF10131B), forma)
            .border(1.dp, Colori.Linea, forma)
            .pointerInput(Unit) { detectTapGestures { } }  // i tocchi non passano ai pad sotto
            .padding(12.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Etichetta("PAD ${i + 1}", Colori.Spento, 10.sp)
                Text(pad.brano?.titolo ?: "vuoto", color = Colori.Testo, fontSize = 13.sp, fontWeight = FontWeight.SemiBold, maxLines = 1,
                    overflow = TextOverflow.Ellipsis)
            }
            // telefono: il volume del campionatore sta qui (sul tablet è sopra i pad; in One Deck è quello del canale B)
            if (LocalMisure.current.telefono && !app.opzioni.unDeck) {
                Etichetta("VOLUME DI TUTTI I PAD", Colori.Spento, 10.sp)
                Manopola(app.campionatore.volume, { c.volumeCampionatore(it) }, Modifier.padding(horizontal = 10.dp), diametro = 30.dp, predefinito = 1f)
            }
            Tasto(Modifier.width(34.dp).height(30.dp), onTocco = { app.campionatore.menu = null }) {
                Text("✕", color = Colori.Spento, fontSize = 13.sp)
            }
        }
        Schede(MODI_PAD, pad.modo, { c.campioneModo(i, it) }, Modifier.fillMaxWidth(), 11.sp, altezza = 34.dp)
        Text(
            when (pad.modo) {
                0 -> "Suona tutto il suono; ritoccato riparte dall'inizio."
                1 -> "Si ripete finché non lo ritocchi."
                else -> "Suona finché tieni premuto il pad."
            },
            color = Colori.Spento, fontSize = 10.5.sp,
        )
        Spacer(Modifier.weight(1f))
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Tasto(Modifier.weight(1f).height(36.dp), onTocco = { c.apriSceltaCampione(i) }) {
                Etichetta("CAMBIA SUONO", Colori.Testo, 11.sp)
            }
            if (pad.brano != null) {
                Tasto(Modifier.weight(1f).height(36.dp), onTocco = { c.apriEditCampione(i) }) {
                    Etichetta("EDIT", Colori.Testo, 11.sp)
                }
            }
            Tasto(Modifier.weight(1f).height(36.dp), onTocco = { c.campioneTogli(i) }) {
                Etichetta("TOGLI", Colori.Spento, 11.sp)
            }
        }
    }
}

/** Secondi con due decimali e la virgola: 1,25 s. */
private fun secondi(t: Float) = String.format(java.util.Locale.ITALY, "%.2f s", t)

/**
 * EDIT di un pad: la forma d'onda di tutto il suono con le maniglie INIZIO e FINE (si trascina la più vicina al dito, o
 * si tocca dove metterla), − / + di 10 ms per la precisione, ▶ per sentirlo (tenuto, come il pad), TUTTO = senza taglio.
 * Il file non cambia: il taglio si salva col pad.
 */
@Composable
private fun EditPad(app: StatoApp, c: Controllore, i: Int, modifier: Modifier) {
    val pad = app.campionatore.pad[i]
    val durata = pad.durata.toFloat().coerceAtLeast(0.01f)
    val fine = if (pad.fine <= 0f) durata else pad.fine
    val forma = RoundedCornerShape(10.dp)
    // quale maniglia si muove col dito: 0 = inizio, 1 = fine
    val presa = androidx.compose.runtime.remember { intArrayOf(0) }
    val camp = app.campionatore
    val conGriglia = camp.griglia && pad.bpm > 0
    // larghezza della forma d'onda e densità: la griglia (righe ad almeno 12 dp) vale anche per i tasti − / +
    val misura = androidx.compose.runtime.remember { floatArrayOf(1f, 1f) }
    fun passo(): Double = passoGriglia(pad.bpm, 12f * misura[1] / misura[0] * pad.durata.coerceAtLeast(0.01))
    // tasti − / +: con la griglia alla riga prima/dopo, senza di 10 ms
    fun accanto(t: Float, verso: Int): Float =
        if (conGriglia) rigaAccanto(t.toDouble(), pad.primo, passo(), verso).toFloat() else t + 0.01f * verso
    fun sposta(x: Float, larghezza: Float, scegli: Boolean, salva: Boolean) {
        val d = pad.durata.toFloat().coerceAtLeast(0.01f)  // letta qui: il gesto vive più della composizione
        var t = (x / larghezza).coerceIn(0f, 1f) * d
        // aggancio magnetico: entro 10 dp da una riga la maniglia ci va sopra
        if (camp.griglia && pad.bpm > 0)
            t = agganciaGriglia(t.toDouble(), pad.primo, passo(), 10.0 * misura[1] / larghezza * d).toFloat()
        val fineAttuale = if (pad.fine <= 0f) d else pad.fine
        if (scegli) presa[0] = if (kotlin.math.abs(t - pad.inizio) <= kotlin.math.abs(t - fineAttuale)) 0 else 1
        if (presa[0] == 0) c.campioneTaglio(i, minOf(t, fineAttuale - 0.01f), pad.fine, salva)
        else c.campioneTaglio(i, pad.inizio, maxOf(t, pad.inizio + 0.01f), salva)
    }
    Column(
        modifier
            .background(Color(0xFF10131B), forma)
            .border(1.dp, Colori.Linea, forma)
            .pointerInput(Unit) { detectTapGestures { } }  // i tocchi non passano ai pad sotto
            .padding(10.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Etichetta("EDIT · PAD ${i + 1}", Colori.Spento, 10.sp)
            Spacer(Modifier.width(8.dp))
            Text(pad.brano?.titolo ?: "", color = Colori.Testo, fontSize = 12.sp, fontWeight = FontWeight.SemiBold, maxLines = 1,
                overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
            if (pad.bpm > 0) {
                Tasto(Modifier.width(62.dp).height(30.dp), acceso = camp.griglia, onTocco = { c.grigliaCampione(!camp.griglia) }) {
                    Etichetta("GRIGLIA", if (camp.griglia) Colori.Sfondo else Colori.Spento, 9.sp)
                }
                Spacer(Modifier.width(6.dp))
            }
            Tasto(Modifier.width(62.dp).height(30.dp), acceso = pad.aTempo, onTocco = { c.campioneATempo(i, !pad.aTempo) }) {
                Etichetta("A TEMPO", if (pad.aTempo) Colori.Sfondo else Colori.Spento, 9.sp)
            }
            Spacer(Modifier.width(6.dp))
            Tasto(
                Modifier.width(44.dp).height(30.dp), acceso = pad.suona,
                onPremi = { c.ascoltaCampione(i, true) }, onRilascia = { c.ascoltaCampione(i, false) },
            ) {
                Etichetta("▶", if (pad.suona) Colori.Sfondo else Colori.Testo, 12.sp)
            }
            Spacer(Modifier.width(6.dp))
            Tasto(Modifier.width(54.dp).height(30.dp), onTocco = { c.campioneTaglio(i, 0f, 0f) }) {
                Etichetta("TUTTO", Colori.Spento, 9.sp)
            }
            Spacer(Modifier.width(6.dp))
            Tasto(Modifier.width(54.dp).height(30.dp), onTocco = { c.chiudiEditCampione() }) {
                Etichetta("FATTO", Colori.Testo, 10.sp)
            }
        }
        Canvas(
            Modifier
                .weight(1f)
                .fillMaxWidth()
                .background(Colori.Sfondo, RoundedCornerShape(6.dp))
                .pointerInput(i) {
                    detectTapGestures { o -> sposta(o.x, size.width.toFloat(), scegli = true, salva = true) }
                }
                .pointerInput(i) {
                    detectDragGestures(
                        onDragStart = { o -> sposta(o.x, size.width.toFloat(), scegli = true, salva = false) },
                        onDragEnd = { c.campioneTaglio(i, pad.inizio, pad.fine) },
                        onDragCancel = { c.campioneTaglio(i, pad.inizio, pad.fine) },
                    ) { cambio, _ -> sposta(cambio.position.x, size.width.toFloat(), scegli = false, salva = false) }
                },
        ) {
            val w = size.width
            val h = size.height
            misura[0] = w
            misura[1] = density
            val wf = pad.waveform
            if (wf != null && wf.livelli.isNotEmpty()) {
                // il livello più dettagliato con almeno ~1 colonna ogni 2 px
                var liv = wf.livelli.size - 1
                while (liv > 0 && wf.colonne(liv - 1) <= w / 2f) liv--
                val col = wf.colonne(liv)
                val dati = wf.livelli[liv]
                val totali = maxOf(col.toDouble(), pad.durata * wf.frequenza / wf.framePerColonna(liv))
                var x = 0f
                while (x < w && col > 0) {
                    val k = (x / w * totali).toInt()
                    if (k >= col) break
                    val v = maxOf(dati[k].toInt() and 0xFF, dati[col + k].toInt() and 0xFF, dati[2 * col + k].toInt() and 0xFF) / 255f
                    drawLine(Colori.Neutro.copy(alpha = 0.7f), Offset(x, h / 2 - v * h / 2), Offset(x, h / 2 + v * h / 2), 1.5f)
                    x += 2f
                }
            }
            if (conGriglia) {
                // righe della griglia del suono; più chiare quelle di inizio misura (4 battiti)
                val p = passo()
                val misuraSec = 4 * 60.0 / pad.bpm
                var k = kotlin.math.ceil(-pad.primo / p)
                while (true) {
                    val t = pad.primo + k * p
                    if (t > durata) break
                    val battuta = kotlin.math.abs((t - pad.primo) / misuraSec - kotlin.math.round((t - pad.primo) / misuraSec)) < 1e-6
                    val x = (t / durata * w).toFloat()
                    drawLine(Colori.Testo.copy(alpha = if (battuta) 0.45f else 0.18f), Offset(x, 0f), Offset(x, h), 1f)
                    k += 1.0
                }
            }
            val xa = pad.inizio / durata * w
            val xb = fine / durata * w
            // fuori dal taglio: velato
            drawRect(Color.Black.copy(alpha = 0.65f), Offset.Zero, Size(xa, h))
            drawRect(Color.Black.copy(alpha = 0.65f), Offset(xb, 0f), Size(w - xb, h))
            val maniglia = 3.dp.toPx()
            for (xm in listOf(xa, xb)) {
                drawRect(Colori.Testo, Offset(xm - maniglia / 2, 0f), Size(maniglia, h))
                drawRect(Colori.Testo, Offset(xm - 8.dp.toPx(), 0f), Size(16.dp.toPx(), 10.dp.toPx()))
            }
            if (pad.suona) {
                val xp = xa + (xb - xa) * pad.avanzamento
                drawRect(Colori.Verde, Offset(xp - 1f, 0f), Size(2.dp.toPx(), h))
            }
        }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Etichetta("INIZIO", Colori.Spento, 9.sp)
            Tasto(Modifier.width(30.dp).height(30.dp), onTocco = { c.campioneTaglio(i, accanto(pad.inizio, -1), pad.fine) }) {
                Etichetta("−", Colori.Testo, 12.sp)
            }
            Etichetta(secondi(pad.inizio), Colori.Testo, 10.sp)
            Tasto(Modifier.width(30.dp).height(30.dp), onTocco = { c.campioneTaglio(i, minOf(accanto(pad.inizio, 1), fine - 0.01f), pad.fine) }) {
                Etichetta("+", Colori.Testo, 12.sp)
            }
            Spacer(Modifier.weight(1f))
            Etichetta("FINE", Colori.Spento, 9.sp)
            Tasto(Modifier.width(30.dp).height(30.dp), onTocco = { c.campioneTaglio(i, pad.inizio, maxOf(accanto(fine, -1), pad.inizio + 0.01f)) }) {
                Etichetta("−", Colori.Testo, 12.sp)
            }
            Etichetta(secondi(fine), Colori.Testo, 10.sp)
            Tasto(Modifier.width(30.dp).height(30.dp), onTocco = { c.campioneTaglio(i, pad.inizio, accanto(fine, 1)) }) {
                Etichetta("+", Colori.Testo, 12.sp)
            }
        }
    }
}

/** Icona delle cuffie (pre-ascolto). */
@Composable
fun IconaCuffia(colore: Color, lato: androidx.compose.ui.unit.Dp) {
    Canvas(Modifier.width(lato).height(lato)) {
        val w = size.width
        val h = size.height
        val s = w * 0.12f
        drawArc(colore, 180f, 180f, false, Offset(w * 0.12f, h * 0.1f), Size(w * 0.76f, h * 0.8f),
            style = androidx.compose.ui.graphics.drawscope.Stroke(s))
        drawRoundRect(colore, Offset(w * 0.04f, h * 0.5f), Size(w * 0.24f, h * 0.42f), androidx.compose.ui.geometry.CornerRadius(s))
        drawRoundRect(colore, Offset(w * 0.72f, h * 0.5f), Size(w * 0.24f, h * 0.42f), androidx.compose.ui.geometry.CornerRadius(s))
    }
}

/** Tasto cuffia di un canale: acceso = quel canale si sente in cuffia. */
@Composable
fun TastoCuffia(app: StatoApp, c: Controllore, canale: Int, modifier: Modifier, lato: androidx.compose.ui.unit.Dp = 14.dp) {
    val acceso = app.mixer.canale[canale].cuffia
    Assegnabile(app, c, com.toniaudio.djaaay.AzioneMidi.CUFFIA, canale, modifier) {
        val verde = acceso && LocalMisure.current.telefono  // telefono: acceso = verde, come SYNC
        Tasto(Modifier.fillMaxSize(), acceso = acceso && !verde, bordo = if (verde) Colori.Verde else null, onTocco = { c.cuffia(canale) }) {
            IconaCuffia(if (verde) Colori.Verde else if (acceso) Colori.Sfondo else Colori.Spento, lato)
        }
    }
}
