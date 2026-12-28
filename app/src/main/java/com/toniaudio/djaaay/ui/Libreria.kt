package com.toniaudio.djaaay.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import com.toniaudio.djaaay.Brano
import com.toniaudio.djaaay.Controllore
import com.toniaudio.djaaay.StatoApp
import com.toniaudio.djaaay.archivi
import com.toniaudio.djaaay.braniVisibili
import com.toniaudio.djaaay.nomeArchivio
import com.toniaudio.djaaay.sottocartelle
import kotlin.math.abs

/**
 * Libreria unica per i due deck (finestra sotto le waveform): ogni brano ha i tasti A e B, che lo caricano in
 * quel deck e restano accesi se il brano è già lì. Aperta da un pad vuoto del campionatore: un tocco sul brano va nel pad.
 */
@Composable
fun Libreria(app: StatoApp, c: Controllore, modifier: Modifier = Modifier) {
    val perCampione = app.campionatore.scegliPer
    // ogni elenco (scheda, cartella, ricerca) ricorda dove era: chiudendo e riaprendo si ritrova lì
    val lista = app.libListe.getOrPut(
        "${app.libScheda}|${app.libArchivio}|${app.libCartella}|${app.libPlaylist}|${app.libOrdine[app.libScheda]}|${app.libCerca}",
    ) { LazyListState() }
    val brani by remember(app) { derivedStateOf { braniVisibili(app) } }
    var playlistPer by remember { mutableStateOf<Brano?>(null) }  // brano da mettere in una playlist (finestra aperta)
    var playlistNuova by remember { mutableStateOf(false) }
    var playlistVia by remember { mutableStateOf<String?>(null) }  // da eliminare, dopo la conferma
    if (playlistPer != null || playlistNuova) FinestraPlaylist(app, c, playlistPer) { playlistPer = null; playlistNuova = false }
    playlistVia?.let { nome ->
        Conferma("Eliminare la playlist «$nome»? I brani restano sul telefono.", { c.playlistElimina(nome); playlistVia = null }) { playlistVia = null }
    }

    Column(
        modifier
            .background(Color(0xFF10131B), RoundedCornerShape(10.dp))
            .border(1.dp, Colori.Linea, RoundedCornerShape(10.dp))
            .pointerInput(Unit) { detectTapGestures { } },  // i tocchi non passano al disco sotto
    ) {
        Row(Modifier.padding(start = 7.dp, end = 7.dp, top = 6.dp, bottom = 4.dp), verticalAlignment = Alignment.CenterVertically) {
            Box(
                Modifier
                    .weight(1f)
                    .height(26.dp)
                    .background(Colori.Pannello, RoundedCornerShape(7.dp))
                    .border(1.dp, Colori.Linea, RoundedCornerShape(7.dp))
                    .padding(horizontal = 8.dp),
                contentAlignment = Alignment.CenterStart,
            ) {
                if (app.libCerca.isEmpty()) {
                    Text(
                        if (perCampione != null) "Cerca un suono per il pad ${perCampione + 1}…" else "Cerca…",
                        color = Colori.Spento, fontSize = 10.sp,
                    )
                }
                BasicTextField(
                    app.libCerca, { app.libCerca = it; app.libSelezione = 0 },
                    singleLine = true,
                    textStyle = TextStyle(color = Colori.Testo, fontSize = 11.sp),
                    cursorBrush = SolidColor(Colori.Testo),
                    modifier = Modifier.fillMaxWidth(),
                )
            }
            Spacer(Modifier.width(6.dp))
            // ordine di questa scheda: tocco = ordina, ancora = al contrario, ancora = com'era
            val ordine = app.libOrdine[app.libScheda]
            Schede(
                listOf("Titolo", "Artista", "BPM").mapIndexed { i, v -> if (ordine == i + 1) "$v ▲" else if (ordine == -i - 1) "$v ▼" else v },
                abs(ordine) - 1, { c.libreriaOrdina(it + 1) }, Modifier.width(210.dp), altezza = 26.dp,
            )
            Spacer(Modifier.width(6.dp))
            Box(
                Modifier.size(26.dp).background(Colori.Pannello2, RoundedCornerShape(6.dp))
                    .pointerInput(perCampione) {
                        detectTapGestures { c.chiudiLibreria() }
                    },
                contentAlignment = Alignment.Center,
            ) { Text("✕", color = Colori.Spento, fontSize = 12.sp) }
        }
        Schede(
            listOf("Tutti", "Cartelle", "Playlist", "Recenti"), app.libScheda,
            { app.libScheda = it; app.libCartella = null; app.libArchivio = null; app.libPlaylist = null; app.libSelezione = 0 },
            Modifier.padding(horizontal = 7.dp).fillMaxWidth(),
        )
        Spacer(Modifier.height(3.dp))

        if (!app.permessoLibreria) {
            Avviso("WAXO ha bisogno del permesso per leggere la musica del telefono.", "Consenti") { c.chiediPermessoLibreria() }
            return@Column
        }
        Box(Modifier.weight(1f)) {
            when {
                app.libreria.isEmpty() -> Avviso("Nessun brano trovato sul telefono.\nCopia dei file musicali (mp3, wav, m4a, flac…) nella memoria del telefono.")
                app.libScheda == 2 && app.libPlaylist == null -> LazyColumn(Modifier.fillMaxSize(), state = lista) {
                    item { RigaCartella("+ Nuova playlist", null) { playlistNuova = true } }
                    items(app.playlist) { p ->
                        RigaCartella(p.nome, p.voci.size, { playlistVia = p.nome }) {
                            app.libPlaylist = p.nome
                            app.libSelezione = 0
                        }
                    }
                }
                app.libScheda == 1 && app.libCartella == null -> {
                    val cartelle = app.libreria.filter { it.archivio.isEmpty() }.groupBy { it.cartella }.toSortedMap(String.CASE_INSENSITIVE_ORDER)
                    LazyColumn(Modifier.fillMaxSize(), state = lista) {
                        // ogni chiavetta USB = una voce sola, dentro si naviga per cartelle
                        items(archivi(app.libreria)) { arch ->
                            RigaCartella(nomeArchivio(app.libreria, arch), app.libreria.count { it.archivio == arch }) {
                                app.libArchivio = arch
                                app.libCartella = ""
                                app.libSelezione = 0
                            }
                        }
                        items(cartelle.keys.toList()) { nome ->
                            RigaCartella(nome.ifEmpty { "Memoria del telefono" }, cartelle[nome]?.size ?: 0) {
                                app.libCartella = nome
                                app.libSelezione = 0
                            }
                        }
                    }
                }
                else -> {
                    val cartella = app.libCartella
                    val arch = app.libArchivio
                    val sotto = if (app.libScheda == 1 && arch != null && cartella != null && app.libCerca.isBlank())
                        sottocartelle(app.libreria, arch, cartella) else emptyList()
                    val playlist = if (app.libScheda == 2) app.playlist.firstOrNull { it.nome == app.libPlaylist } else null
                    val mancanti = remember(playlist, app.libreria) { playlist?.brani(app.libreria)?.count { it.second == null } ?: 0 }
                    val sopra = (if (app.libScheda == 1 || playlist != null) 1 else 0) + sotto.size  // riga "◂ cartella" e sottocartelle in cima
                    // elenco ritrovato a metà: la riga del controller va su quelle che si vedono
                    LaunchedEffect(lista) {
                        val primo = (lista.firstVisibleItemIndex - sopra).coerceAtLeast(0)
                        if (app.libSelezione !in primo..primo + 4) {
                            app.libSelezione = primo
                            app.libSeguita = primo
                        }
                    }
                    // il brano scelto col controller resta visibile (solo quando cambia: riaprendo non si sposta niente)
                    LaunchedEffect(app.libSelezione) {
                        if (app.libSelezione == app.libSeguita) return@LaunchedEffect
                        app.libSeguita = app.libSelezione
                        if (brani.isNotEmpty() && app.libSelezione > 0)
                            lista.animateScrollToItem((app.libSelezione.coerceIn(0, brani.size - 1) + sopra - 3).coerceAtLeast(0))
                    }
                    LazyColumn(Modifier.fillMaxSize(), state = lista) {
                        if (app.libScheda == 1 && cartella != null) {
                            if (arch == null) {
                                item { RigaCartella("◂ ${cartella.ifEmpty { "Memoria del telefono" }}", brani.size) { app.libCartella = null } }
                            } else {
                                // indietro di una cartella; dalla radice della chiavetta all'elenco
                                item {
                                    RigaCartella("◂ ${if (cartella.isEmpty()) nomeArchivio(app.libreria, arch) else cartella.substringAfterLast('/')}", brani.size) {
                                        if (cartella.isEmpty()) { app.libCartella = null; app.libArchivio = null }
                                        else app.libCartella = cartella.substringBeforeLast('/', "")
                                        app.libSelezione = 0
                                    }
                                }
                                items(sotto) { nome ->
                                    val percorso = if (cartella.isEmpty()) nome else "$cartella/$nome"
                                    RigaCartella(nome, app.libreria.count { it.archivio == arch && (it.cartella == percorso || it.cartella.startsWith("$percorso/")) }) {
                                        app.libCartella = percorso
                                        app.libSelezione = 0
                                    }
                                }
                            }
                        }
                        if (playlist != null) {
                            item {
                                RigaCartella("◂ ${playlist.nome}" + if (mancanti > 0) " · $mancanti non trovati (chiavetta staccata?)" else "", brani.size) {
                                    app.libPlaylist = null
                                    app.libSelezione = 0
                                }
                            }
                            if (playlist.voci.isEmpty()) item {
                                Text("Vuota: nelle altre schede tocca + accanto a un brano.", color = Colori.Spento, fontSize = 10.sp,
                                    modifier = Modifier.padding(9.dp))
                            }
                        }
                        itemsIndexed(brani, key = { _, b -> b.id }) { i, b ->
                            val scelto = app.midi.dispositivo != null && i == app.libSelezione
                            if (perCampione != null) {
                                RigaBrano(b, app.bpmNoti[b.chiave], app.campionatore.pad[perCampione].brano?.id == b.id, false, scelto, {
                                    c.caricaCampione(perCampione, b)
                                })
                            } else {
                                // A / B caricano (in One Deck solo A); la riga da sola non fa niente
                                RigaBrano(b, app.bpmNoti[b.chiave], false, b.id in app.usati, scelto, {}, sinistra = {
                                    // nella playlist: − lo toglie; altrove: + lo mette in una playlist
                                    Tasto(Modifier.height(26.dp).width(32.dp), onTocco = {
                                        if (playlist != null) { c.playlistTogli(playlist.nome, b) } else { playlistPer = b }
                                    }) { Text(if (playlist != null) "−" else "+", color = Colori.Spento, fontSize = 13.sp, fontWeight = FontWeight.Bold) }
                                    Spacer(Modifier.width(9.dp))
                                }) {
                                    for (d in if (app.opzioni.unDeck) listOf(0) else listOf(0, 1)) {
                                        Spacer(Modifier.width(if (d == 0) 10.dp else 28.dp))  // A e B ben separati (dito sul telefono)
                                        val qui = app.deck[d].brano?.id == b.id
                                        Tasto(Modifier.height(26.dp).width(38.dp), acceso = qui, onTocco = { c.caricaBrano(d, b) }) {
                                            Text(app.deck[d].lettera, color = if (qui) Colori.Sfondo else Colori.Testo, fontSize = 11.sp,
                                                fontWeight = FontWeight.Bold)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        Row(
            Modifier.fillMaxWidth().background(Colori.Barra).padding(horizontal = 8.dp, vertical = 4.dp),
            horizontalArrangement = Arrangement.SpaceBetween,
        ) {
            Text(
                if (perCampione != null) "tocca un brano: va nel pad ${perCampione + 1}" else "A / B: carica il brano in quel deck (acceso = è già lì) · ${if (app.libScheda == 2) "− lo toglie dalla playlist" else "+ lo mette in una playlist"}",
                color = Colori.Spento, fontSize = 8.5.sp,
            )
            Text("${app.libreria.size} brani", color = Colori.Spento, fontSize = 8.5.sp)
        }
    }
}

@Composable
private fun RigaBrano(
    b: Brano, bpm: Double?, caricato: Boolean, usato: Boolean, scelto: Boolean, onTocco: () -> Unit,
    sinistra: @Composable () -> Unit = {}, tasti: @Composable () -> Unit = {},
) {
    val tocco by rememberUpdatedState(onTocco)  // la riga può cambiare posizione nell'elenco (ricerca)
    Row(
        Modifier
            .fillMaxWidth()
            .height(30.dp)
            .background(
                when {
                    scelto -> Color.White.copy(alpha = 0.10f)
                    caricato -> Color.White.copy(alpha = 0.04f)
                    else -> Color.Transparent
                },
            )
            .pointerInput(b.id) { detectTapGestures { tocco() } }
            .padding(horizontal = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        sinistra()
        val colore = if (caricato) Colori.Spento else Colori.Testo
        val velo = Modifier.alpha(if (usato) 0.4f else 1f)  // già suonato in questa sessione
        Column(Modifier.weight(1f).then(velo)) {
            Text(b.titolo, color = colore, fontSize = 10.sp, fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
            if (b.artista.isNotEmpty()) Text(b.artista, color = Colori.Spento, fontSize = 8.5.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        Text(bpm?.let { "%.1f".format(it) } ?: "—", color = colore, fontSize = 9.5.sp, fontFamily = FontFamily.Monospace,
            modifier = Modifier.width(40.dp).then(velo), textAlign = TextAlign.End)
        Text(durata(b.durataMs / 1000.0), color = Colori.Spento, fontSize = 9.sp, fontFamily = FontFamily.Monospace,
            modifier = Modifier.width(36.dp).then(velo), textAlign = TextAlign.End)
        tasti()
    }
}

@Composable
private fun RigaCartella(nome: String, quanti: Int?, onTogli: (() -> Unit)? = null, onTocco: () -> Unit) {
    val tocco by rememberUpdatedState(onTocco)  // sottocartella con lo stesso nome nella stessa riga
    Row(
        Modifier.fillMaxWidth().height(28.dp).pointerInput(nome) { detectTapGestures { tocco() } }.padding(horizontal = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(nome, color = Colori.Testo, fontSize = 10.sp, fontWeight = FontWeight.SemiBold, maxLines = 1,
            overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
        if (quanti != null) Text("$quanti", color = Colori.Spento, fontSize = 9.sp)
        if (onTogli != null) {
            Spacer(Modifier.width(14.dp))
            Tasto(Modifier.height(24.dp).width(34.dp), onTocco = onTogli) { Text("✕", color = Colori.Spento, fontSize = 11.sp) }
        }
    }
}

/** Playlist nuova (nome) e, con un brano, l'elenco di quelle dove metterlo. */
@Composable
private fun FinestraPlaylist(app: StatoApp, c: Controllore, brano: Brano?, chiudi: () -> Unit) {
    var nome by remember { mutableStateOf("") }
    val crea: () -> Unit = { if (c.playlistNuova(nome, brano)) chiudi() }
    Dialog(onDismissRequest = chiudi) {
        Column(
            Modifier.width(360.dp).background(Colori.Pannello, RoundedCornerShape(10.dp))
                .border(1.dp, Colori.Linea, RoundedCornerShape(10.dp)).padding(14.dp),
        ) {
            Text(if (brano != null) "Aggiungi «${brano.titolo}» a…" else "Nuova playlist", color = Colori.Testo, fontSize = 12.sp,
                fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Row(Modifier.padding(top = 10.dp, bottom = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                Box(
                    Modifier.weight(1f).height(32.dp).background(Colori.Pannello2, RoundedCornerShape(7.dp))
                        .border(1.dp, Colori.Linea, RoundedCornerShape(7.dp)).padding(horizontal = 8.dp),
                    contentAlignment = Alignment.CenterStart,
                ) {
                    if (nome.isEmpty()) Text("nome della playlist nuova…", color = Colori.Spento, fontSize = 11.sp)
                    BasicTextField(
                        nome, { nome = it }, singleLine = true,
                        textStyle = TextStyle(color = Colori.Testo, fontSize = 12.sp),
                        cursorBrush = SolidColor(Colori.Testo),
                        keyboardActions = KeyboardActions(onDone = { crea() }),
                        modifier = Modifier.fillMaxWidth(),
                    )
                }
                Spacer(Modifier.width(8.dp))
                Tasto(Modifier.height(32.dp).width(66.dp), acceso = nome.isNotBlank(), onTocco = crea) {
                    Text("CREA", color = if (nome.isNotBlank()) Colori.Sfondo else Colori.Spento, fontSize = 11.sp, fontWeight = FontWeight.Bold)
                }
            }
            if (app.playlist.any { it.nome.equals(nome.trim(), true) }) Text("Questo nome c'è già", color = Colori.RossoMeter, fontSize = 10.sp)
            if (brano != null) LazyColumn(Modifier.heightIn(max = 170.dp)) {
                items(app.playlist) { p -> RigaCartella(p.nome, p.voci.size) { c.playlistAggiungi(p.nome, brano); chiudi() } }
            }
        }
    }
}

@Composable
private fun Avviso(testo: String, pulsante: String? = null, onPulsante: () -> Unit = {}) {
    Column(Modifier.fillMaxSize().padding(14.dp), verticalArrangement = Arrangement.Center, horizontalAlignment = Alignment.CenterHorizontally) {
        Text(testo, color = Colori.Spento, fontSize = 10.5.sp, textAlign = TextAlign.Center)
        if (pulsante != null) {
            Spacer(Modifier.height(10.dp))
            Tasto(Modifier.height(28.dp).width(110.dp), acceso = true, onTocco = onPulsante) {
                Text(pulsante, color = Colori.Sfondo, fontSize = 11.sp, fontWeight = FontWeight.Bold)
            }
        }
    }
}
