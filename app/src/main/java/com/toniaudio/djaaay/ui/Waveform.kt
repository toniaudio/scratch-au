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
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.input.pointer.AwaitPointerEventScope
import androidx.compose.ui.input.pointer.PointerInputChange
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChanged
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.toniaudio.djaaay.FASCE_ONDA
import com.toniaudio.djaaay.LUNGHEZZE_LOOP
import com.toniaudio.djaaay.StatoDeck
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min
import kotlin.math.pow
import kotlin.math.roundToInt
import kotlin.math.sqrt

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
    disegnaOnda(deck, wf, pxAlSecondo, altezza, panoramicaPronta.onda)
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

/**
 * Una fascia dell'onda (cassa, basso, voce, attacchi, piatti): si disegnano una sull'altra, dalla più larga alla più stretta.
 * L'analisi salva la radice quadrata del picco; la potenza 1,6 ridà stacco ai colpi senza far sparire il piano.
 */
private class Fascia(guadagno: Float, ampiezza: Float) {
    val altezza = FloatArray(256) { minOf(1f, it / 255f * sqrt(guadagno)).pow(1.6f) * ampiezza }
}
private val kFasce = arrayOf(Fascia(1f, 0.97f), Fascia(1.5f, 0.92f), Fascia(2.2f, 0.84f), Fascia(1.8f, 0.5f), Fascia(1.8f, 0.32f))
private const val kToni = 3
private const val kCiclo = 0.015f  // ±15 ms: dentro ai cicli dell'onda le creste sono chiare e le valli scure, così si vede la grana
private const val kBordo = 0.62f   // il bordo esterno di ogni fascia è più scuro del cuore (che è largo kCuore)
private const val kCuore = 0.72f

/** Colori per deck, fascia e tono (scuro, medio, chiaro): sempre il colore del deck, quasi bianco solo sui piatti. */
private val kColoriOnda = Array(2) { d ->
    val bassi = Colori.deckBassi(d)
    val deck = Colori.deck(d)
    fun scuro(c: Color, k: Float) = lerp(Color.Black, c, k)
    listOf(
        scuro(bassi, 0.6f) to lerp(bassi, deck, 0.12f),
        scuro(lerp(bassi, deck, 0.5f), 0.75f) to lerp(bassi, deck, 0.8f),
        scuro(deck, 0.75f) to deck,
        lerp(deck, Colori.Alti, 0.15f) to lerp(deck, Colori.Alti, 0.4f),
        lerp(deck, Colori.Alti, 0.6f) to Colori.Alti,
    ).map { (a, b) -> List(kToni) { lerp(a, b, it / (kToni - 1f)) } }
}
private val kColoriBordo = kColoriOnda.map { f -> f.map { t -> IntArray(kToni) { lerp(Color.Black, t[it], kBordo).toArgb() } } }
private val kColoriCuore = kColoriOnda.map { f -> f.map { t -> IntArray(kToni) { t[it].toArgb() } } }

private val pennello = android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG)

private fun riga(v: FloatArray, n: Int, x: Float, centro: Float, mezza: Float) {
    v[n] = x; v[n + 1] = centro - mezza; v[n + 2] = x; v[n + 3] = centro + mezza
}

/**
 * L'onda già disegnata, a pezzi di `kPezzo` colonne (una colonna dell'analisi = una colonna di pixel): a ogni fotogramma si
 * spostano soltanto le immagini, invece di ridisegnare migliaia di righe. Si rifanno se cambiano brano, zoom o misura.
 */
private class PezziOnda {
    private var per: List<Any>? = null
    private val pronti = LinkedHashMap<Int, android.graphics.Bitmap>(16, 0.75f, true)
    private var pixel = IntArray(0)

    fun pezzo(k: Int, wf: com.toniaudio.djaaay.Waveform, livello: Int, alto: Int, deck: Int): android.graphics.Bitmap {
        val adesso = listOf(wf, livello, alto, deck)
        if (per != adesso) {
            per = adesso
            pronti.clear()
        }
        pronti[k]?.let { return it }
        // i meno usati si lasciano al garbage collector (quello schermo potrebbe ancora mostrarli)
        if (pronti.size >= 16) pronti.remove(pronti.keys.first())
        return disegna(k * kPezzo, wf, livello, alto, deck).also { pronti[k] = it }
    }

    private fun disegna(prima: Int, wf: com.toniaudio.djaaay.Waveform, livello: Int, alto: Int, deck: Int): android.graphics.Bitmap {
        val largo = kPezzo + 1  // una colonna in comune col pezzo dopo: niente fessure
        if (pixel.size != largo * alto) pixel = IntArray(largo * alto)
        pixel.fill(Colori.Sfondo.toArgb())
        val dati = wf.livelli[livello]
        val colonne = wf.colonne(livello)
        val vicine = max(1, (kCiclo * wf.frequenza / wf.framePerColonna(livello)).roundToInt())
        val centro = alto / 2
        for (f in 0 until FASCE_ONDA) {
            val base = f * colonne
            for (x in 0 until min(largo, colonne - prima)) {
                val col = prima + x
                val v = dati[base + col].toInt() and 0xFF
                if (v == 0) continue
                var massimo = v
                for (n in max(0, col - vicine)..min(colonne - 1, col + vicine)) massimo = max(massimo, dati[base + n].toInt() and 0xFF)
                val r = v / massimo.toFloat()
                val tono = if (r > 0.91f) 2 else if (r > 0.74f) 1 else 0
                val mezza = kFasce[f].altezza[v] * centro
                // le due fasce chiare in mezzo sono strette: senza bordo scuro
                if (f < 3) {
                    barra(x, largo, centro, mezza, kColoriBordo[deck][f][tono])
                    barra(x, largo, centro, mezza * kCuore, kColoriCuore[deck][f][tono])
                } else barra(x, largo, centro, mezza, kColoriCuore[deck][f][tono])
            }
        }
        return android.graphics.Bitmap.createBitmap(largo, alto, android.graphics.Bitmap.Config.ARGB_8888)
            .apply { setPixels(pixel, 0, largo, 0, 0, largo, alto) }
    }

    /** Una colonna dal centro verso i due bordi, con la punta sfumata. */
    private fun barra(x: Int, largo: Int, centro: Int, mezza: Float, colore: Int) {
        val interi = min(centro, mezza.toInt())
        for (d in 0 until interi) {
            pixel[(centro - 1 - d) * largo + x] = colore
            pixel[(centro + d) * largo + x] = colore
        }
        if (interi < centro) for (y in intArrayOf(centro - 1 - interi, centro + interi)) {
            pixel[y * largo + x] = mescola(pixel[y * largo + x], colore, mezza - interi)
        }
    }

    private fun mescola(sotto: Int, sopra: Int, quanto: Float): Int {
        fun canale(s: Int) = ((sotto ushr s and 0xFF) * (1 - quanto) + (sopra ushr s and 0xFF) * quanto).toInt() shl s
        return (0xFF shl 24) or canale(16) or canale(8) or canale(0)
    }
}
private const val kPezzo = 256
private val pennelloOnda = android.graphics.Paint(android.graphics.Paint.FILTER_BITMAP_FLAG)
private val dove = android.graphics.RectF()

/**
 * Ogni barra è una colonna dell'analisi (il picco di tutto il suo pezzo di brano) e scorre con lui, anche di frazioni
 * di pixel: nessun colpo si perde e l'onda non "frigge" mentre si muove (anche il tono dipende solo dal brano).
 */
private fun DrawScope.disegnaOnda(deck: StatoDeck, wf: com.toniaudio.djaaay.Waveform, pxAlSecondo: Float, altezza: Float, pezzi: PezziOnda) {
    val framePerPx = wf.frequenza / pxAlSecondo
    // il livello più dettagliato con barre larghe almeno un pixel
    var livello = 0
    while (livello + 1 < wf.livelli.size && wf.framePerColonna(livello) < framePerPx) livello++
    val alto = altezza.toInt() / 2 * 2
    val colonne = wf.colonne(livello)
    if (colonne == 0 || alto < 2) return
    val secondi = wf.framePerColonna(livello).toDouble() / wf.frequenza  // durata di una colonna
    val mezzo = size.width / 2 / pxAlSecondo
    val prima = max(0, floor((deck.posizione - mezzo) / secondi / kPezzo).toInt())
    val ultimo = min((colonne - 1) / kPezzo, floor((deck.posizione + mezzo) / secondi / kPezzo).toInt())
    fun x(colonna: Int) = (size.width / 2 + (colonna * secondi - deck.posizione) * pxAlSecondo).toFloat()
    drawIntoCanvas { canvas ->
        for (k in prima..ultimo) {
            dove.set(x(k * kPezzo), 0f, x((k + 1) * kPezzo + 1), altezza)
            canvas.nativeCanvas.drawBitmap(pezzi.pezzo(k, wf, livello, alto, deck.indice), null, dove, pennelloOnda)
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

/** Le righe della panoramica: si ricalcolano solo se cambiano il brano, la sua durata o la misura della striscia. E i pezzi dell'onda. */
private class Panoramica {
    val onda = PezziOnda()
    var per: List<Any>? = null
    var punti = FloatArray(0)
    var n = 0
}

private fun DrawScope.disegnaPanoramica(deck: StatoDeck, wf: com.toniaudio.djaaay.Waveform, y: Float, altezza: Float, pronta: Panoramica) {
    drawRect(Color.Black.copy(alpha = 0.6f), Offset(0f, y), Size(size.width, altezza))
    // il livello più lontano con almeno una colonna per riga (contando il brano intero, anche se è ancora in caricamento)
    var ultimo = wf.livelli.size - 1
    fun intere(l: Int) = if (deck.durata > 0) deck.durata * wf.frequenza / wf.framePerColonna(l) else wf.colonne(l).toDouble()
    while (ultimo > 0 && intere(ultimo) < size.width / 2f) ultimo--
    val colonne = wf.colonne(ultimo)
    if (colonne == 0) return
    // colonne in proporzione alla durata: mentre si decodifica la parte che manca resta vuota
    val colonneTotali = maxOf(colonne.toDouble(), intere(ultimo))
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
            riga(pronta.punti, pronta.n, x, y + altezza / 2, wf.picco(ultimo, col).pow(1.6f) * altezza / 2)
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
