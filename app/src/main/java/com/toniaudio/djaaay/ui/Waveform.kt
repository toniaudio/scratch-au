package com.toniaudio.djaaay.ui

import android.os.SystemClock
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.calculateZoom
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.drawIntoCanvas
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.input.pointer.AwaitPointerEventScope
import androidx.compose.ui.input.pointer.PointerInputChange
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChanged
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.toniaudio.djaaay.LUNGHEZZE_LOOP
import com.toniaudio.djaaay.StatoDeck
import kotlin.math.ceil
import kotlin.math.exp
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min
import kotlin.math.pow

/** Col brano in play, quanto tenere il dito sulla panoramica prima del salto. */
private const val kAttesaSalto = 2000L

/** Se il secondo dito arriva entro questo tempo è un pizzico (zoom), dopo non conta: lo scratch continua. */
private const val kPizzico = 200L

/** Pixel per secondo di brano. A tempo reale (÷ velocità): più veloce = onda più stretta, così le battute dei due deck hanno
 *  la stessa distanza sullo schermo; il pitch, non la velocità istantanea (scratch e frenate non la fanno ballare). */
private fun pxAlSecondo(lunghezza: Float, zoomSecondi: Float, pitch: Float) =
    lunghezza / zoomSecondi / (1f + pitch).coerceAtLeast(0.25f)

/**
 * Dito sulla panoramica: il brano va in quel punto e segue il dito. Col brano in play il dito va tenuto 2 secondi prima
 * del salto (può spostarsi: si salta dove si trova alla fine). `frazione` = dito → 0…1 del brano.
 */
private suspend fun AwaitPointerEventScope.ditoSuPanoramica(
    giu: PointerInputChange, inPlay: Boolean, frazione: (Offset) -> Float, onAttesa: (Pair<Float, Float>?) -> Unit, vai: (Float) -> Unit,
) {
    giu.consume()
    var dove = giu.position
    if (inPlay) {
        val inizio = SystemClock.uptimeMillis()
        try {
            while (true) {
                val trascorsi = SystemClock.uptimeMillis() - inizio
                onAttesa(frazione(dove) to (trascorsi / kAttesaSalto.toFloat()).coerceIn(0f, 1f))
                if (trascorsi >= kAttesaSalto) break
                // un'occhiata al dito ogni fotogramma (anche se è fermo l'attesa deve avanzare)
                val e = withTimeoutOrNull(16L) { awaitPointerEvent() } ?: continue
                val p = e.changes.firstOrNull { it.id == giu.id }
                e.changes.forEach { it.consume() }
                if (p == null || !p.pressed) return  // alzato prima dei 2 s: niente salto
                dove = p.position
            }
        } finally {
            onAttesa(null)
        }
    }
    vai(frazione(dove))
    do {
        val e = awaitPointerEvent()
        val p = e.changes.firstOrNull { it.id == giu.id }
        if (p != null && p.pressed && p.positionChanged()) vai(frazione(p.position))
        e.changes.forEach { it.consume() }
    } while (e.changes.any { it.pressed })
}

/** Due dita: finché ce n'è uno giù, la distanza cambia lo zoom. */
private suspend fun AwaitPointerEventScope.pizzico(zoom: (Float) -> Unit) {
    do {
        val e = awaitPointerEvent()
        if (e.changes.count { it.pressed } >= 2) {
            val z = e.calculateZoom()
            if (z != 1f) zoom(z)
        }
        e.changes.forEach { it.consume() }
    } while (e.changes.any { it.pressed })
}

/**
 * Waveform di un deck che scorre sotto la puntina (al centro, disegnata da chi la contiene), sdraiata: tablet. Qui la
 * waveform non comanda il brano (lo scratch si fa sul disco): due dita = zoom. Sotto, la panoramica di tutto il brano: un tocco porta
 * il deck in quel punto (inizio, metà…), trascinando il brano segue il dito. Col brano in play il dito va tenuto
 * fermo 2 secondi prima del salto (un tocco per sbaglio durante il set non fa niente): intanto si vede l'attesa.
 */
@Composable
fun WaveformDeck(
    deck: StatoDeck,
    zoomSecondi: Float,
    onZoom: (Float) -> Unit,
    onVai: (Double) -> Unit,
    modifier: Modifier = Modifier,
) {
    val zoom by rememberUpdatedState(zoomSecondi)
    val cambiaZoom by rememberUpdatedState(onZoom)
    val vai by rememberUpdatedState(onVai)
    val durata by rememberUpdatedState(if (deck.brano != null) deck.durata else 0.0)
    val inPlay by rememberUpdatedState(deck.inPlay)
    // attesa prima del salto (in play): dove è il dito (0…1 della larghezza) e quanto manca (0…1); null = niente
    var attesa by remember { mutableStateOf<Pair<Float, Float>?>(null) }
    val panoramicaPronta = remember { Panoramica() }

    Canvas(
        modifier.pointerInput(Unit) {
            awaitEachGesture {
                val giu = awaitFirstDown(requireUnconsumed = false)
                // la zona da toccare è un po' più alta della striscia disegnata: si prende bene col dito
                if (giu.position.y >= size.height - (kPanoramicaTablet + 6.dp).toPx() && durata > 0.0) {
                    ditoSuPanoramica(giu, inPlay, { (it.x / size.width).coerceIn(0f, 1f) }, { attesa = it }) { vai(it * durata) }
                } else {
                    pizzico { cambiaZoom((zoom / it).coerceIn(1.5f, 60f)) }
                }
            }
        },
    ) { disegnaDeck(deck, zoomSecondi, attesa, panoramicaPronta, kPanoramicaTablet) }
}

/**
 * La stessa waveform in piedi, da scratchare col dito (telefono): il brano scende verso la puntina, sopra c'è quello che
 * deve arrivare. Il dito prende l'onda come un vinile: giù = avanti, su = indietro, lasciata riparte. Due dita insieme =
 * zoom, solo a deck fermo (in play il primo dito fermerebbe il brano, che resterebbe indietro). La panoramica è sul bordo esterno (a sinistra nel deck A, a destra nel B), dal basso all'alto.
 */
@Composable
fun OndaVerticale(
    deck: StatoDeck,
    zoomSecondi: Float,
    sensibilita: Float,
    onZoom: (Float) -> Unit,
    onVai: (Double) -> Unit,
    onToccoInizio: () -> Unit,
    onToccoSposta: (Double) -> Unit,
    onToccoFine: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val zoom by rememberUpdatedState(zoomSecondi)
    val sens by rememberUpdatedState(sensibilita)
    val cambiaZoom by rememberUpdatedState(onZoom)
    val vai by rememberUpdatedState(onVai)
    val inizio by rememberUpdatedState(onToccoInizio)
    val sposta by rememberUpdatedState(onToccoSposta)
    val fine by rememberUpdatedState(onToccoFine)
    var attesa by remember { mutableStateOf<Pair<Float, Float>?>(null) }
    val panoramicaPronta = remember { Panoramica() }

    Canvas(
        modifier.clipToBounds().pointerInput(deck) {
            awaitEachGesture {
                val giu = awaitFirstDown()
                val dalBordo = if (deck.indice == 0) giu.position.x else size.width - giu.position.x
                if (dalBordo <= (kPanoramica + 6.dp).toPx()) {
                    if (deck.brano != null && deck.durata > 0.0)
                        ditoSuPanoramica(giu, deck.inPlay, { (1f - it.y / size.height).coerceIn(0f, 1f) }, { attesa = it }) { vai(it * deck.durata) }
                    return@awaitEachGesture
                }
                giu.consume()
                val fermo = !deck.inPlay
                var dito = giu.id
                var y = giu.position.y
                var secondi = 0.0
                var dueDita = false
                inizio()
                // anche se l'onda sparisce mentre è toccata (libreria, opzioni): il deck non resta fermo in mano
                try {
                    while (true) {
                        val e = awaitPointerEvent()
                        val p = e.changes.firstOrNull { it.id == dito } ?: break
                        if (fermo && p.uptimeMillis - giu.uptimeMillis < kPizzico && e.changes.count { it.pressed } >= 2) {
                            dueDita = true
                            break
                        }
                        val dy = p.position.y - y
                        y = p.position.y
                        if (dy != 0f) {
                            secondi += dy / pxAlSecondo(size.height.toFloat(), zoom, deck.pitch)
                            sposta(secondi * sens)
                        }
                        e.changes.forEach { it.consume() }
                        if (!p.pressed) {
                            // alzato: se ce n'è un altro giù, l'onda resta in mano a lui
                            val altro = e.changes.firstOrNull { it.pressed } ?: break
                            dito = altro.id
                            y = altro.position.y
                        }
                    }
                } finally {
                    fine()
                }
                if (dueDita) pizzico { cambiaZoom(zoom / it) }
            }
        },
    ) {
        val w = size.width
        val h = size.height
        withTransform({
            // il disegno sdraiato (tempo verso destra) girato di 90°: tempo verso l'alto, panoramica a destra…
            translate(0f, h)
            rotate(-90f, Offset.Zero)
            if (deck.indice == 0) {  // …e nel deck A specchiato: panoramica a sinistra
                translate(0f, w)
                scale(1f, -1f, Offset.Zero)
            }
        }) {
            drawContext.size = Size(h, w)
            disegnaDeck(deck, zoomSecondi, attesa, panoramicaPronta, kPanoramica)
        }
    }
}

/** Spessore della striscia della panoramica (in piedi; sdraiata sul tablet). */
val kPanoramica = 14.dp
private val kPanoramicaTablet = 16.dp

private fun DrawScope.disegnaDeck(
    deck: StatoDeck, zoomSecondi: Float, attesa: Pair<Float, Float>?, panoramicaPronta: Panoramica, altaPanoramica: Dp,
) {
    val panoramica = altaPanoramica.toPx()
    val altezza = size.height - panoramica
    drawRect(Colori.Sfondo)
    val wf = deck.waveform
    val caricamento = deck.caricamento
    if (wf == null || wf.livelli.isEmpty()) {
        drawLine(Colori.Linea, Offset(0f, altezza / 2), Offset(size.width, altezza / 2), 1.dp.toPx())
        if (caricamento != null) {
            drawRect(Colori.deck(deck.indice).copy(alpha = 0.5f), Offset(0f, altezza / 2 - 1.5.dp.toPx()), Size(size.width * caricamento, 3.dp.toPx()))
        }
        return
    }
    // mentre il brano si decodifica la waveform cresce (il brano si può già suonare)
    val pxAlSecondo = pxAlSecondo(size.width, zoomSecondi, deck.pitch)
    disegnaOnda(deck, wf, pxAlSecondo, altezza)
    disegnaGriglia(deck, pxAlSecondo, altezza)
    // la parte già suonata è più scura
    drawRect(Colori.Sfondo.copy(alpha = 0.4f), size = Size(size.width / 2, altezza))
    disegnaPanoramica(deck, wf, altezza, panoramica, panoramicaPronta)
    attesa?.let { (x, p) ->
        // attesa del salto: segno dove andrà il brano e una barretta che si riempie in 2 s
        val px = x * size.width
        drawRect(Color.White.copy(alpha = 0.5f + 0.5f * p), Offset(px - 1.dp.toPx(), altezza), Size(2.dp.toPx(), panoramica))
        val largo = 44.dp.toPx()
        val sx = (px - largo / 2).coerceIn(0f, size.width - largo)
        val sy = altezza - 5.dp.toPx()
        drawRect(Color.Black.copy(alpha = 0.6f), Offset(sx, sy), Size(largo, 3.dp.toPx()))
        drawRect(Color.White, Offset(sx, sy), Size(largo * p, 3.dp.toPx()))
    }
    if (caricamento != null) {
        drawRect(Colori.deck(deck.indice).copy(alpha = 0.7f), Offset(0f, size.height - 1.5.dp.toPx()), Size(size.width * caricamento, 1.5.dp.toPx()))
    }
}

// Altezze: l'analisi salva la radice quadrata del picco; la potenza 1,6 ridà stacco ai colpi senza far sparire il piano.
private val kAltezza = FloatArray(256) { (it / 255f).pow(1.6f) }
private const val kCodaSecondi = 0.012f  // bassi e medi scendono in ~12 ms: attacco netto, niente dentini dell'onda

// buffer riusati a ogni fotogramma (solo thread dell'interfaccia; il canvas copia i punti quando disegna)
private var righe = Array(3) { FloatArray(0) }
private val pennello = android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG)

private fun riga(v: FloatArray, n: Int, x: Float, centro: Float, mezza: Float) {
    v[n] = x; v[n + 1] = centro - mezza; v[n + 2] = x; v[n + 3] = centro + mezza
}

/**
 * Ogni barra è una colonna dell'analisi (il picco di tutto il suo pezzo di brano) e scorre con lui, anche di frazioni
 * di pixel: nessun colpo si perde e l'onda non "frigge" mentre si muove.
 */
private fun DrawScope.disegnaOnda(deck: StatoDeck, wf: com.toniaudio.djaaay.Waveform, pxAlSecondo: Float, altezza: Float) {
    val framePerPx = wf.frequenza / pxAlSecondo
    // il livello più dettagliato con barre larghe almeno un pixel
    var livello = 0
    while (livello + 1 < wf.livelli.size && wf.framePerColonna(livello) < framePerPx) livello++
    val dati = wf.livelli[livello]
    val colonne = wf.colonne(livello)
    val secondi = wf.framePerColonna(livello).toDouble() / wf.frequenza  // durata di una colonna
    val largo = (secondi * pxAlSecondo).toFloat()
    val mezzo = size.width / 2 / pxAlSecondo
    val prima = max(0, floor((deck.posizione - mezzo) / secondi).toInt())
    val dopo = min(colonne, ceil((deck.posizione + mezzo) / secondi).toInt() + 1)
    if (dopo <= prima) return
    val coda = exp(-secondi.toFloat() / kCodaSecondi)
    val inizio = max(0, prima - (3 * kCodaSecondi / secondi).toInt())  // le code cominciano prima del bordo sinistro
    val punti = (dopo - prima) * 4
    if (righe[0].size < punti) righe = Array(3) { FloatArray(punti * 2) }
    val centro = altezza / 2
    var b = 0f
    var m = 0f
    var n = 0
    for (col in inizio until dopo) {
        b = max(kAltezza[dati[col].toInt() and 0xFF], b * coda)
        m = max(kAltezza[dati[colonne + col].toInt() and 0xFF], m * coda)
        if (col < prima) continue
        val a = kAltezza[dati[2 * colonne + col].toInt() and 0xFF]
        val x = (size.width / 2 + ((col + 0.5) * secondi - deck.posizione) * pxAlSecondo).toFloat()
        riga(righe[0], n, x, centro, b * 0.95f * centro)
        riga(righe[1], n, x, centro, m * 0.8f * centro)
        riga(righe[2], n, x, centro, a * 0.47f * centro)  // bianco basso: prevale il colore del deck
        n += 4
    }
    pennello.strokeWidth = largo + 0.3f  // un filo di sovrapposizione: niente fessure tra le barre
    val colori = intArrayOf(
        Colori.deckBassi(deck.indice).toArgb(), Colori.deck(deck.indice).toArgb(), Colori.Alti.toArgb(),
    )
    drawIntoCanvas { canvas ->
        for (banda in 0..2) {
            pennello.color = colori[banda]
            canvas.nativeCanvas.drawLines(righe[banda], 0, n, pennello)
        }
    }
}

private fun DrawScope.disegnaGriglia(deck: StatoDeck, pxAlSecondo: Float, altezza: Float) {
    fun xDi(t: Double) = (size.width / 2 + (t - deck.posizione) * pxAlSecondo).toFloat()
    val inizioVisibile = deck.posizione - size.width / 2 / pxAlSecondo
    val fineVisibile = deck.posizione + size.width / 2 / pxAlSecondo
    if (deck.bpm > 0) {
        // si disegna la griglia vera (fissa o variabile): una riga per battuta, più marcata ogni 4
        val pxBattito = deck.battitoSecondi * pxAlSecondo
        if (pxBattito > 4) {  // con zoom molto lontano la griglia sarebbe solo rumore
            var k = ceil(deck.battutaA(inizioVisibile)).toInt()
            while (true) {
                val t = deck.tempoDellaBattuta(k.toDouble())
                if (t > fineVisibile) break
                val forte = Math.floorMod(k, 4) == 0
                drawLine(Color.White.copy(alpha = if (forte) 0.45f else 0.19f), Offset(xDi(t), 0f), Offset(xDi(t), altezza), 1.dp.toPx())
                k++
            }
        }
    }
    if (deck.loopAttivo) {
        val a = xDi(deck.loopInizio)
        val b = xDi(if (deck.bpm > 0) deck.tempoDellaBattuta(deck.loopBattuta + LUNGHEZZE_LOOP[deck.loopIndice])
                    else deck.loopInizio + LUNGHEZZE_LOOP[deck.loopIndice] * 0.5)
        drawRect(Colori.Verde.copy(alpha = 0.16f), Offset(a, 0f), Size(max(0f, b - a), altezza))
        drawLine(Colori.Verde, Offset(a, 0f), Offset(a, altezza), 2.dp.toPx())
        drawLine(Colori.Verde, Offset(b, 0f), Offset(b, altezza), 2.dp.toPx())
    }
    // CUE: riga bianca leggera con un triangolino in basso (la puntina è una riga piena, gli hot cue hanno la bandierina in alto)
    if (deck.brano != null) {
        val x = xDi(deck.cue)
        drawLine(Color.White.copy(alpha = 0.55f), Offset(x, 0f), Offset(x, altezza), 1.5.dp.toPx())
        val triangolo = Path().apply {
            moveTo(x, altezza - 8.dp.toPx()); lineTo(x + 6.dp.toPx(), altezza); lineTo(x - 6.dp.toPx(), altezza); close()
        }
        drawPath(triangolo, Color.White)
    }
    deck.hotCue.forEachIndexed { i, punto ->
        if (punto != null) {
            val x = xDi(punto)
            val colore = Colori.HotCue[i]
            drawLine(colore, Offset(x, 0f), Offset(x, altezza), 2.dp.toPx())
            val bandiera = Path().apply {
                moveTo(x, 0f); lineTo(x + 9.dp.toPx(), 0f); lineTo(x + 2.dp.toPx(), 8.dp.toPx()); close()
            }
            drawPath(bandiera, colore)
        }
    }
    // SLIP: linea verde dove sarebbe il brano se continuasse (anche dentro il loop); sparisce al rientro
    deck.ombra?.let { t ->
        val x = xDi(t)
        drawLine(Colori.Verde, Offset(x, 0f), Offset(x, altezza), 2.dp.toPx())
        val punta = Path().apply { moveTo(x - 5.dp.toPx(), 0f); lineTo(x + 5.dp.toPx(), 0f); lineTo(x, 7.dp.toPx()); close() }
        drawPath(punta, Colori.Verde)
    }
}

/** Le righe della panoramica: si ricalcolano solo se cambiano il brano, la sua durata o la misura della striscia. */
private class Panoramica {
    var per: List<Any>? = null
    var punti = FloatArray(0)
    var n = 0
}

private fun DrawScope.disegnaPanoramica(deck: StatoDeck, wf: com.toniaudio.djaaay.Waveform, y: Float, altezza: Float, pronta: Panoramica) {
    drawRect(Color.Black.copy(alpha = 0.6f), Offset(0f, y), Size(size.width, altezza))
    val ultimo = wf.livelli.size - 1
    val dati = wf.livelli[ultimo]
    val colonne = wf.colonne(ultimo)
    if (colonne == 0) return
    // colonne in proporzione alla durata: mentre si decodifica la parte che manca resta vuota
    val colonneTotali = if (deck.durata > 0) maxOf(colonne.toDouble(), deck.durata * wf.frequenza / wf.framePerColonna(ultimo)) else colonne.toDouble()
    val per = listOf<Any>(wf, colonneTotali, size.width, y, altezza)
    if (pronta.per != per) {
        pronta.per = per
        pronta.n = 0
        val quante = ceil(size.width / 2f).toInt()
        if (pronta.punti.size < quante * 4) pronta.punti = FloatArray(quante * 4)
        for (i in 0 until quante) {
            val x = i * 2f
            val col = (x / size.width * colonneTotali).toInt()
            if (col >= colonne) break
            val v = maxOf(dati[col].toInt() and 0xFF, dati[colonne + col].toInt() and 0xFF, dati[2 * colonne + col].toInt() and 0xFF) / 255f
            riga(pronta.punti, pronta.n, x, y + altezza / 2, v * altezza / 2)
            pronta.n += 4
        }
    }
    pennello.strokeWidth = 1.5f
    pennello.color = Colori.deck(deck.indice).copy(alpha = 0.6f).toArgb()
    drawIntoCanvas { it.nativeCanvas.drawLines(pronta.punti, 0, pronta.n, pennello) }
    if (deck.durata > 0) {
        fun x(secondi: Double) = (secondi / deck.durata).toFloat().coerceIn(0f, 1f) * size.width
        deck.hotCue.forEachIndexed { i, s ->
            if (s != null) drawRect(Colori.HotCue[i], Offset(x(s) - 1f, y), Size(2.dp.toPx(), altezza))
        }
        val px = x(deck.posizione)
        drawRect(Color.White, Offset(px - 1f, y), Size(2.dp.toPx(), altezza))
    }
}
