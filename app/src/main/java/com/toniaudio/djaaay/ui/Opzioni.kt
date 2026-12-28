package com.toniaudio.djaaay.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.runtime.remember
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.setValue
import androidx.compose.foundation.background
import androidx.compose.foundation.horizontalScroll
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
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.toniaudio.djaaay.Assegnazione
import com.toniaudio.djaaay.AzioneMidi
import com.toniaudio.djaaay.descrizioneMidi
import com.toniaudio.djaaay.nomeBreve
import com.toniaudio.djaaay.righeMidi
import com.toniaudio.djaaay.schedaMidi
import com.toniaudio.djaaay.SorgenteMidi
import com.toniaudio.djaaay.TipoControllo
import com.toniaudio.djaaay.Controllore
import com.toniaudio.djaaay.PROCEDURA_COMPLETA
import com.toniaudio.djaaay.StatoApp
import com.toniaudio.djaaay.StatoDvs
import com.toniaudio.djaaay.TIPI_TIMECODE
import com.toniaudio.djaaay.testoCoppia
import kotlin.math.abs
import kotlin.math.roundToInt
import kotlinx.coroutines.delay

/** Opzioni, aperte toccando "DVS" in alto: Generale · Audio · MIDI · DVS. */
@Composable
fun FinestraOpzioni(app: StatoApp, c: Controllore) {
    Box(
        Modifier
            .fillMaxSize()
            .background(Color(0xCC05070B))
            .pointerInput(Unit) { detectTapGestures { c.chiudiOpzioni() } },
        contentAlignment = Alignment.Center,
    ) {
        Column(
            Modifier
                .fillMaxSize()
                .padding(horizontal = 60.dp, vertical = 16.dp)
                .background(Colori.Pannello, RoundedCornerShape(14.dp))
                .border(1.dp, Colori.Linea, RoundedCornerShape(14.dp))
                .pointerInput(Unit) { detectTapGestures { } }  // i tocchi dentro non chiudono
                .padding(horizontal = 16.dp, vertical = 12.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("Opzioni", color = Colori.Testo, fontSize = 14.sp, fontWeight = FontWeight.Bold)
                Spacer(Modifier.width(14.dp))
                Schede(listOf("Generale", "Audio", "MIDI", "DVS"), app.schedaOpzioni, { app.schedaOpzioni = it }, Modifier.width(300.dp), 10.sp)
                Spacer(Modifier.weight(1f))
                Box(
                    Modifier.size(28.dp).background(Colori.Pannello2, RoundedCornerShape(7.dp))
                        .pointerInput(Unit) { detectTapGestures { c.chiudiOpzioni() } },
                    contentAlignment = Alignment.Center,
                ) { Text("✕", color = Colori.Spento, fontSize = 13.sp) }
            }
            Spacer(Modifier.height(6.dp))
            Box(Modifier.weight(1f).fillMaxWidth()) {
                when (app.schedaOpzioni) {
                    0 -> SchedaGenerale(app, c)
                    1 -> SchedaAudio(app, c)
                    2 -> SchedaMidi(app, c)
                    else -> SchedaDvs(app, c)
                }
            }
        }
    }
}

@Composable
private fun SchedaGenerale(app: StatoApp, c: Controllore) {
    val o = app.opzioni
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(26.dp)) {
        Column(Modifier.weight(1f).verticalScroll(rememberScrollState())) {
            Titolo("PIATTO E SCRATCH")
            RigaCursore("Frizione slipmat", "quanto scivola il disco rilasciato", o.frizione, "${(o.frizione * 100).toInt()}%") {
                o.frizione = it; c.applicaOpzioni()
            }
            RigaCursore("Avvio motore", "tempo per partire con Play", o.avvio / 2f, "%.2f s".format(o.avvio)) {
                o.avvio = it * 2f; c.applicaOpzioni()
            }
            RigaCursore("Frenata", "tempo per fermarsi con Stop", o.frenata / 2f, "%.2f s".format(o.frenata)) {
                o.frenata = it * 2f; c.applicaOpzioni()
            }
            RigaCursore("Sensibilità piatto", "audio per giro di dito", (o.sensibilita - 0.25f) / 1.75f, "×%.2f".format(o.sensibilita)) {
                o.sensibilita = 0.25f + it * 1.75f
            }
            Titolo("PITCH")
            RigaScelta("Escursione", listOf("±8%", "±16%", "±50%"), listOf(8, 16, 50).indexOf(o.escursione)) {
                c.escursione(listOf(8, 16, 50)[it])
            }
        }
        Column(Modifier.weight(1f).verticalScroll(rememberScrollState())) {
            Titolo("VOLUME")
            Riga("Autogain", "tutti i brani allo stesso volume") {
                Switch(
                    o.autogain, { c.autogain(it) },
                    colors = SwitchDefaults.colors(checkedTrackColor = Colori.Verde, checkedThumbColor = Color.White, uncheckedTrackColor = Colori.Linea),
                )
            }
            Titolo("CROSSFADER")
            RigaScelta("Curva", listOf("Taglio", "Lineare", "Morbida"), app.mixer.curva) { c.curva(it) }
            RigaInterruttore("Inverti (hamster)", app.mixer.inverti) { c.inverti(it) }
            Titolo("ONE DECK")
            Riga("One Deck", "deck A + campionatore (8 pad) al posto del deck B") {
                Switch(
                    o.unDeck, { c.unDeck(it) },
                    colors = SwitchDefaults.colors(checkedTrackColor = Colori.Verde, checkedThumbColor = Color.White, uncheckedTrackColor = Colori.Linea),
                )
            }
        }
    }
}

@Composable
private fun SchedaAudio(app: StatoApp, c: Controllore) {
    LaunchedEffect(Unit) { c.dvsAggiornaSchede() }
    LaunchedEffect(Unit) {
        while (true) {
            c.aggiornaDiagnostica()
            delay(500)
        }
    }
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(26.dp)) {
        Column(Modifier.weight(1f).verticalScroll(rememberScrollState())) {
            Titolo("USCITA")
            RigaScelta("Collegamento", listOf("ANDROID", "DIRETTO"), if (app.opzioni.usbDiretto) 1 else 0) {
                c.usbDiretto(it == 1)
            }
            Text(
                "Diretto = la scheda USB la usa solo DVS, senza Android: per quando Android non vede i suoi ingressi. " +
                    "Spegnendolo, se la scheda non suona staccala e ricollegala.",
                color = Colori.Spento, fontSize = 10.sp, modifier = Modifier.padding(top = 6.dp),
            )
            Titolo("MIXER")
            RigaScelta("Mixer", listOf("INTERNO", "ESTERNO"), if (app.opzioni.mixerEsterno) 1 else 0) { c.mixerEsterno(it == 1) }
            val tutte = app.opzioni.schedeUscita
            val schede = tutte.filter { it.canali >= 4 || it.canali == 0 }
            if (schede.size > 1) {
                // più schede a 4 uscite (es. mixer e controller): si sceglie quale usare
                val scelta = schede.indexOfFirst { it.nome == app.opzioni.schedaUscita }.coerceAtLeast(0)
                RigaScelta("Scheda", schede.map { it.nome.take(12) }, scelta, larghezzaVoce = 90.dp) { c.scegliSchedaUscita(schede[it]) }
            }
            // le schede collegate con le uscite che hanno (lette da Android)
            if (tutte.isNotEmpty()) {
                Text(
                    tutte.joinToString(" · ") { "${it.nome}: ${if (it.canali > 0) "${it.canali} uscite" else "uscite non dichiarate"}" },
                    color = Colori.Testo, fontSize = 10.sp, modifier = Modifier.padding(top = 4.dp),
                )
            }
            Text(
                if (app.mixerEsternoAttivo) "Attivo: deck A sulle uscite 1–2, deck B sulle 3–4. Mixa sul tuo mixer."
                else if (app.opzioni.mixerEsterno) "Collega una scheda audio USB con 4 uscite: deck A su 1–2, deck B su 3–4."
                else "Esterno: ogni deck esce da uscite sue (scheda USB con 4 uscite); gain, EQ, volumi e cuffie sul mixer vero.",
                color = Colori.Spento, fontSize = 10.sp, modifier = Modifier.padding(top = 6.dp),
            )
            if (!app.opzioni.mixerEsterno) {
                RigaCursore("Volume master", "", app.mixer.master, "${(app.mixer.master * 100).toInt()}%") { c.master(it) }
                PreAscolto(app, c)
            }
        }
        Column(Modifier.weight(1f).verticalScroll(rememberScrollState())) {
            val appunti = LocalClipboardManager.current
            Row(verticalAlignment = Alignment.CenterVertically) {
                Titolo("DIAGNOSTICA")
                // da incollare in chat: aperture, chiusure ed errori della scheda audio
                Text(
                    "COPIA", color = Colori.Testo, fontSize = 11.sp, fontWeight = FontWeight.Bold,
                    modifier = Modifier.padding(start = 12.dp).pointerInput(Unit) {
                        detectTapGestures {
                            appunti.setText(AnnotatedString(app.diagnostica))
                            c.mostra("Diagnostica copiata")
                        }
                    },
                )
            }
            Text(app.diagnostica, color = Colori.Spento, fontSize = 11.sp, fontFamily = FontFamily.Monospace)
        }
    }
}

@Composable
private fun PreAscolto(app: StatoApp, c: Controllore) {
    Column {
            Titolo("PRE-ASCOLTO IN CUFFIA")
            Riga(
                "Cuffie sulle uscite 3–4",
                if (app.cuffieAttive) "attivo: casse sulle uscite 1–2, cuffie sulle 3–4"
                else "serve una scheda audio USB con 4 uscite",
            ) {
                Switch(
                    app.opzioni.cuffie, { c.attivaCuffie(it) },
                    colors = SwitchDefaults.colors(checkedTrackColor = Colori.Verde, checkedThumbColor = Color.White, uncheckedTrackColor = Colori.Linea),
                )
            }
            RigaCursore("CUE ↔ MASTER", "cosa senti in cuffia", app.mixer.mixCuffie, "${(app.mixer.mixCuffie * 100).toInt()}%") {
                c.mixCuffie(it)
            }
            RigaCursore("Volume cuffie", "", app.mixer.volumeCuffie, "${(app.mixer.volumeCuffie * 100).toInt()}%") {
                c.volumeCuffie(it)
            }
            Text(
                "Col tasto cuffia di ogni deck scegli cosa pre-ascoltare.",
                color = Colori.Spento, fontSize = 10.sp, modifier = Modifier.padding(top = 4.dp),
            )
    }
}

/** Domanda di conferma (mappature, AZZERA, playlist). */
@Composable
internal fun Conferma(domanda: String, si: () -> Unit, annulla: () -> Unit) {
    Dialog(onDismissRequest = annulla) {
        Column(
            Modifier.width(320.dp).background(Colori.Pannello, RoundedCornerShape(10.dp))
                .border(1.dp, Colori.Linea, RoundedCornerShape(10.dp)).padding(16.dp),
        ) {
            Text(domanda, color = Colori.Testo, fontSize = 12.sp)
            Spacer(Modifier.height(14.dp))
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.End) {
                PulsanteOpzioni("ANNULLA", acceso = false, larghezza = 80.dp, onTocco = annulla)
                Spacer(Modifier.width(8.dp))
                PulsanteOpzioni("SÌ", acceso = true, larghezza = 60.dp, onTocco = si)
            }
        }
    }
}

@Composable
private fun Titolo(testo: String) {
    Etichetta(testo, Colori.Neutro, 9.sp, Modifier.padding(top = 9.dp, bottom = 3.dp))
}

@Composable
private fun Riga(nome: String, sotto: String?, controllo: @Composable () -> Unit) {
    Row(Modifier.fillMaxWidth().padding(vertical = 5.dp), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.width(150.dp)) {
            Text(nome, color = Colori.Testo, fontSize = 11.sp, fontWeight = FontWeight.SemiBold)
            if (sotto != null) Text(sotto, color = Colori.Spento, fontSize = 9.sp)
        }
        Spacer(Modifier.weight(1f))
        controllo()
    }
}

@Composable
private fun RigaCursore(nome: String, sotto: String, valore: Float, testo: String, onCambia: (Float) -> Unit) {
    Riga(nome, sotto) {
        CursoreSottile(valore, onCambia, Modifier.width(150.dp))
        Text(testo, color = Colori.Testo, fontSize = 10.5.sp, fontFamily = FontFamily.Monospace, modifier = Modifier.width(58.dp).padding(start = 6.dp))
    }
}

@Composable
private fun RigaInterruttore(nome: String, acceso: Boolean, onCambia: (Boolean) -> Unit) {
    Riga(nome, null) {
        Switch(
            acceso, onCambia,
            colors = SwitchDefaults.colors(checkedTrackColor = Colori.Verde, checkedThumbColor = Color.White, uncheckedTrackColor = Colori.Linea),
        )
    }
}

@Composable
private fun RigaScelta(nome: String, voci: List<String>, scelta: Int, larghezzaVoce: Dp = 60.dp, onScegli: (Int) -> Unit) {
    Riga(nome, null) {
        Schede(voci, scelta, onScegli, Modifier.width(larghezzaVoce * voci.size), 10.sp)
    }
}

@Composable
private fun SchedaMidi(app: StatoApp, c: Controllore) {
    val midi = app.midi
    val scelto = midi.scelto
    // ogni azione sulle mappature e AZZERA passa da qui: domanda → SÌ / ANNULLA
    var conferma by remember { mutableStateOf<Pair<String, () -> Unit>?>(null) }
    conferma?.let { (domanda, azione) -> Conferma(domanda, { conferma = null; azione() }, { conferma = null }) }
    fun chiedi(domanda: String, azione: () -> Unit) { conferma = domanda to azione }
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(18.dp)) {
        // 1) i controller: tocco = la sua scheda
        Column(Modifier.width(170.dp).verticalScroll(rememberScrollState())) {
            Titolo("CONTROLLER")
            if (midi.controller.isEmpty()) {
                Text("Nessun controller. Collegalo con il cavo USB (adattatore USB-C).", color = Colori.Spento, fontSize = 10.sp)
            }
            for (n in midi.controller) {
                val collegato = n in midi.collegati
                Row(
                    Modifier.fillMaxWidth().height(30.dp)
                        .background(if (n == scelto) Colori.Pannello else Color.Transparent, RoundedCornerShape(7.dp))
                        .border(1.dp, if (n == scelto) Colori.Linea else Color.Transparent, RoundedCornerShape(7.dp))
                        .pointerInput(n) { detectTapGestures { c.midiScegliController(n) } }
                        .padding(horizontal = 8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Box(Modifier.size(7.dp).background(if (collegato) Colori.Verde else Colori.Scuro, RoundedCornerShape(4.dp)))
                    Spacer(Modifier.width(7.dp))
                    Text(n, color = if (collegato) Colori.Testo else Colori.Spento, fontSize = 10.5.sp, maxLines = 1, modifier = Modifier.weight(1f))
                    Text("${midi.assegnazioni.count { it.sorgente.controller == n }}", color = Colori.Spento, fontSize = 9.sp)
                }
            }
            Titolo("ASSEGNA")
            PulsanteOpzioni("LEARN", acceso = true, larghezza = 160.dp) { c.learnAttiva(true) }
            Text("tocchi un comando dell'app (o nell'elenco) e muovi quello del controller", color = Colori.Spento, fontSize = 9.sp,
                modifier = Modifier.padding(top = 3.dp, bottom = 8.dp))
            PulsanteOpzioni("CONFIGURAZIONE COMPLETA", acceso = false, larghezza = 160.dp) { c.proceduraInizia(PROCEDURA_COMPLETA) }
            Text("tutti i comandi dei 2 deck, uno alla volta (salta quello che non c'è)", color = Colori.Spento, fontSize = 9.sp,
                modifier = Modifier.padding(top = 3.dp))
        }
        // 2) mappature salvate nell'app: si caricano sul controller scelto; i comandi stanno dietro l'ingranaggio
        Column(Modifier.weight(1f).verticalScroll(rememberScrollState())) {
            var gestisci by remember { mutableStateOf(false) }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.weight(1f)) { Titolo("MAPPATURE") }
                PulsanteOpzioni("⚙", acceso = gestisci, larghezza = 34.dp) { gestisci = !gestisci }
            }
            val su = scelto ?: "tutti i controller"
            if (gestisci) {
                var nome by remember(scelto) { mutableStateOf(scelto ?: "") }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(
                        Modifier.weight(1f).height(26.dp)
                            .background(Colori.Pannello, RoundedCornerShape(7.dp))
                            .border(1.dp, Colori.Linea, RoundedCornerShape(7.dp))
                            .padding(horizontal = 8.dp),
                        contentAlignment = Alignment.CenterStart,
                    ) {
                        if (nome.isEmpty()) Text("nome…", color = Colori.Spento, fontSize = 10.sp)
                        BasicTextField(
                            nome, { nome = it },
                            singleLine = true,
                            textStyle = TextStyle(color = Colori.Testo, fontSize = 11.sp),
                            cursorBrush = SolidColor(Colori.Testo),
                            modifier = Modifier.fillMaxWidth(),
                        )
                    }
                    Spacer(Modifier.width(6.dp))
                    PulsanteOpzioni("SALVA", acceso = false, larghezza = 62.dp) {
                        val n = nome.trim()
                        if (n.isEmpty()) c.mappaturaSalva(n, scelto)  // dice di scrivere un nome
                        else chiedi(
                            "Salvare le assegnazioni di $su come «$n»?" +
                                if (midi.mappature.any { it.first == n }) " Quella con lo stesso nome viene sostituita." else "",
                        ) { c.mappaturaSalva(n, scelto) }
                    }
                }
                Text(
                    if (scelto != null) "salva le assegnazioni di $scelto; CARICA le mette su $scelto" else "salva tutte le assegnazioni",
                    color = Colori.Spento, fontSize = 9.sp, modifier = Modifier.padding(top = 3.dp, bottom = 4.dp),
                )
            }
            if (midi.mappature.isEmpty()) Text("Nessuna mappatura salvata", color = Colori.Spento, fontSize = 10.sp)
            for ((n, voci) in midi.mappature) {
                Row(Modifier.fillMaxWidth().padding(vertical = 3.dp), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text(n, color = Colori.Testo, fontSize = 10.5.sp, maxLines = 1)
                        Text("${voci.split(';').count { !it.startsWith("tipo ") }} comandi", color = Colori.Spento, fontSize = 8.5.sp)
                    }
                    if (gestisci) {
                        PulsanteOpzioni("CARICA", acceso = false, larghezza = 56.dp) {
                            chiedi("Caricare «$n» su $su? Le assegnazioni attuali sugli stessi controlli vengono sostituite.") { c.mappaturaCarica(n, scelto) }
                        }
                        Spacer(Modifier.width(4.dp))
                        PulsanteOpzioni("ESPORTA", acceso = false, larghezza = 60.dp) {
                            chiedi("Esportare «$n» in un file .txt?") { c.mappaturaEsporta(n) }
                        }
                        Spacer(Modifier.width(4.dp))
                        PulsanteOpzioni("✕", acceso = false, larghezza = 26.dp) {
                            chiedi("Cancellare la mappatura «$n»?") { c.mappaturaCancella(n) }
                        }
                    }
                }
            }
            if (gestisci) {
                Spacer(Modifier.height(6.dp))
                Riga("Importa da file", "un file .txt esportato da DVS") {
                    PulsanteOpzioni("IMPORTA", acceso = false, larghezza = 66.dp) {
                        chiedi("Importare una mappatura da file e caricarla su $su?") { c.mappaturaImportaScegli() }
                    }
                }
            }
        }
        // 3) le assegnazioni del controller scelto: schede DECK A · DECK B · COMUNI, riquadro col comando scelto
        Column(Modifier.weight(1.3f)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.weight(1f)) { Titolo(if (scelto != null) "ASSEGNAZIONI · $scelto" else "ASSEGNAZIONI") }
                PulsanteOpzioni("AZZERA", acceso = false, larghezza = 66.dp) {
                    chiedi((if (scelto != null) "Togliere tutte le assegnazioni di $scelto?" else "Togliere tutte le assegnazioni MIDI?")) { c.midiAzzera(scelto) }
                }
            }
            fun diQuesto(a: Assegnazione) = scelto == null || a.sorgente.controller == scelto || a.sorgente.controller.isEmpty()
            // tipo del controllo (capito dal segnale): "tasto", "manopola / fader", "encoder"; null = non ancora capito
            fun tipo(a: Assegnazione) = (midi.tipi[a.sorgente] ?: if (a.sorgente.nota) TipoControllo.TASTO else null)?.nome
            val lista = rememberLazyListState()
            var scheda by remember { mutableIntStateOf(0) }
            // comando scelto: toccato nell'elenco o mosso sul controller; resta finché non se ne sceglie un altro
            var selezione by remember { mutableStateOf<Pair<AzioneMidi, Int>?>(null) }
            var nonAssegnato by remember { mutableStateOf<SorgenteMidi?>(null) }
            val righe = righeMidi(scheda)
            val tocchiAllApertura = remember { midi.tocchi }
            LaunchedEffect(midi.tocchi) {
                if (midi.tocchi == tocchiAllApertura) return@LaunchedEffect  // solo i controlli mossi con la scheda aperta
                val t = midi.toccato ?: return@LaunchedEffect
                val a = midi.assegnazioni.firstOrNull { diQuesto(it) && it.sorgente.corrisponde(t) && !it.shift }
                    ?: midi.assegnazioni.firstOrNull { diQuesto(it) && it.sorgente.corrisponde(t) }
                if (a == null) {
                    nonAssegnato = t
                    return@LaunchedEffect
                }
                nonAssegnato = null
                selezione = a.azione to a.deck
                scheda = schedaMidi(a.azione, a.deck)
                val riga = righeMidi(scheda).indexOfFirst { it.second == selezione }
                if (riga >= 0) lista.animateScrollToItem((riga - 2).coerceAtLeast(0))
            }
            // riquadro: cosa fa il comando scelto, i controlli assegnati, ASSEGNA
            Column(
                Modifier.fillMaxWidth().height(92.dp).padding(bottom = 6.dp)
                    .background(Colori.Pannello, RoundedCornerShape(8.dp))
                    .border(1.dp, Colori.Linea, RoundedCornerShape(8.dp))
                    .padding(horizontal = 10.dp, vertical = 6.dp),
            ) {
                val sel = selezione
                val na = nonAssegnato
                when {
                    na != null -> {
                        Text("${na.testo}: non assegnato", color = Colori.Testo, fontSize = 11.sp, fontWeight = FontWeight.Bold)
                        Text("Tocca un comando nell'elenco, premi ASSEGNA e muovi questo controllo.", color = Colori.Spento, fontSize = 9.5.sp)
                    }
                    sel == null -> Text(
                        "Tocca un comando dell'elenco per vedere cosa fa, oppure muovi un controllo del controller per trovarlo.",
                        color = Colori.Spento, fontSize = 9.5.sp,
                    )
                    else -> {
                        val (azione, deck) = sel
                        val assegnate = midi.assegnazioni.filter { it.azione == azione && it.deck == deck && diQuesto(it) }.sortedBy { it.shift }
                        val inAttesa = midi.bersaglio == sel
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Text(nomeBreve(azione) + if (azione.perDeck) " · deck ${if (deck == 0) "A" else "B"}" else "", color = Colori.Testo, fontSize = 11.sp,
                                fontWeight = FontWeight.Bold, maxLines = 1, modifier = Modifier.weight(1f))
                            PulsanteOpzioni(if (inAttesa) "MUOVI…" else "ASSEGNA", acceso = inAttesa, larghezza = 70.dp) { c.learnScegli(azione, deck) }
                        }
                        Text(descrizioneMidi(azione), color = Colori.Spento, fontSize = 9.5.sp, maxLines = 2)
                        Row(Modifier.horizontalScroll(rememberScrollState()), verticalAlignment = Alignment.CenterVertically) {
                            if (assegnate.isEmpty()) Text("nessun controllo", color = Colori.Scuro, fontSize = 9.5.sp, fontFamily = FontFamily.Monospace)
                            for (a in assegnate) {
                                Text((if (a.shift) "SHIFT + " else "") + a.sorgente.testo + (tipo(a)?.let { " ($it)" } ?: ""), color = Colori.Verde, fontSize = 9.5.sp,
                                    fontFamily = FontFamily.Monospace, maxLines = 1, softWrap = false)
                                Box(
                                    Modifier.size(22.dp).pointerInput(a) { detectTapGestures { c.midiRimuovi(a) } },
                                    contentAlignment = Alignment.Center,
                                ) { Text("✕", color = Colori.Spento, fontSize = 10.sp) }
                                Spacer(Modifier.width(6.dp))
                            }
                        }
                    }
                }
            }
            Schede(listOf("DECK A", "DECK B", "COMUNI"), scheda, { scheda = it }, Modifier.fillMaxWidth().padding(bottom = 4.dp), 10.sp)
            Column(Modifier.fillMaxSize().border(1.dp, Colori.Linea, RoundedCornerShape(8.dp))) {
                LazyColumn(Modifier.fillMaxSize(), state = lista) {
                    items(righe) { (gruppo, riga) ->
                        if (riga == null) {
                            Etichetta(gruppo, Colori.Spento, 8.sp, Modifier.fillMaxWidth().padding(start = 10.dp, top = 8.dp, bottom = 2.dp))
                            return@items
                        }
                        val (azione, deck) = riga
                        val assegnata = midi.assegnazioni.filter { it.azione == azione && it.deck == deck && diQuesto(it) }
                            .minByOrNull { it.shift }
                        val scelta = selezione == riga
                        Row(
                            Modifier
                                .fillMaxWidth()
                                .height(26.dp)
                                .background(if (scelta) Colori.Verde.copy(alpha = 0.18f) else Color.Transparent)
                                .pointerInput(azione, deck) { detectTapGestures { selezione = riga; nonAssegnato = null } }
                                .padding(horizontal = 10.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            // pallino: verde = ha un controllo assegnato
                            Box(Modifier.size(6.dp).background(if (assegnata != null) Colori.Verde else Colori.Scuro, RoundedCornerShape(3.dp)))
                            Spacer(Modifier.width(8.dp))
                            val nome = nomeBreve(azione) + if (scheda == 2 && azione.perDeck) " ${if (deck == 0) "A" else "B"}" else ""
                            Text(nome, color = if (scelta) Colori.Verde else Colori.Testo, fontSize = 10.5.sp, maxLines = 1, modifier = Modifier.weight(1f))
                            assegnata?.let { tipo(it) }?.let { Text("($it)", color = Colori.Spento, fontSize = 9.5.sp, maxLines = 1) }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun PulsanteOpzioni(testo: String, acceso: Boolean, larghezza: Dp = 78.dp, onTocco: () -> Unit) {
    Tasto(Modifier.height(26.dp).width(larghezza), acceso = acceso, onTocco = onTocco) {
        Text(testo, color = if (acceso) Colori.Sfondo else Colori.Testo, fontSize = 10.5.sp, fontWeight = FontWeight.Bold)
    }
}

@Composable
private fun SchedaDvs(app: StatoApp, c: Controllore) {
    val dvs = app.dvs
    LaunchedEffect(Unit) { c.dvsAggiornaSchede() }
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(26.dp)) {
        // a sinistra: scope circolare del segnale e letture
        Column(Modifier.width(190.dp).verticalScroll(rememberScrollState()), horizontalAlignment = Alignment.CenterHorizontally) {
            if (dvs.dueInUso) {
                Schede(listOf("1 · DECK A", "2 · DECK B"), dvs.giradischi, { c.dvsGiradischi(it) }, Modifier.width(170.dp).padding(bottom = 6.dp), 10.sp)
            }
            ScopeTimecode(app, Modifier.size(150.dp))
            Spacer(Modifier.height(6.dp))
            val buono = dvs.qualita >= 0.7f
            RigaLettura(
                "Segnale",
                if (!dvs.aperto) "—" else "${(dvs.qualita * 100).roundToInt()}% · ${if (buono) "buono" else if (dvs.qualita > 0.3f) "debole" else "assente"}",
                if (buono) Colori.Verde else Colori.Testo,
            )
            // scarto dalla velocità normale e verso (▶ avanti, ◀ indietro, ■ fermo)
            val verso = if (dvs.velocita < -0.01f) "◀" else if (dvs.velocita > 0.01f) "▶" else "■"
            RigaLettura("Velocità", if (!dvs.aperto || verso == "■") "— $verso" else "%+.1f%% %s".format((abs(dvs.velocita) - 1f) * 100f, verso))
            RigaLettura("Posizione", if (dvs.posizione < -1e8) "—" else durataDecimi(dvs.posizione))
            Spacer(Modifier.height(8.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                PulsanteOpzioni("Calibra", acceso = true) { c.dvsCalibra() }
                PulsanteOpzioni("Azzera", acceso = false) { c.dvsAzzera() }
            }
            // punto 0 per la modalità assoluta: dove comincia il brano sul disco
            val inizio = if (dvs.dueInUso && dvs.giradischi == 1) dvs.inizioB else dvs.inizio
            Spacer(Modifier.height(6.dp))
            PulsanteOpzioni("Punto 0", acceso = false, larghezza = 164.dp) { c.dvsPuntoZero() }
            Text(
                if (inizio != 0.0) "il brano comincia al ${durataDecimi(inizio)} del disco" else "puntina all'inizio del disco, poi tocca",
                color = Colori.Spento, fontSize = 9.sp, modifier = Modifier.padding(top = 4.dp),
            )
            Spacer(Modifier.height(8.dp))
            PulsanteOpzioni("Registra segnale 10 s", acceso = false, larghezza = 164.dp) { c.dvsRegistra() }
            if (dvs.calibrato) {
                Text(
                    if (dvs.invertiti) "calibrato · canali scambiati e corretti" else "calibrato",
                    color = Colori.Spento, fontSize = 9.sp, modifier = Modifier.padding(top = 4.dp),
                )
            }
        }
        // a destra: scheda, ingresso, livello, formato, come segue il vinile
        Column(Modifier.weight(1f).verticalScroll(rememberScrollState())) {
            Titolo("SEGNALE TIMECODE")
            val scheda = dvs.scheda
            Riga(
                "Scheda audio",
                when {
                    dvs.aperto && scheda != null ->
                        "${scheda.nome} · ${if (scheda.usb) "USB" else "linea"}" + if (dvs.ingressiScheda > 0) " · ${dvs.ingressiScheda} ingressi" else ""
                    dvs.schede.isEmpty() -> "collega una scheda audio USB (es. con ingressi phono)"
                    else -> dvs.schede.joinToString(" · ") { it.nome }
                },
            ) {
                if (dvs.aperto) {
                    Row(
                        Modifier.background(Colori.Verde.copy(alpha = 0.15f), RoundedCornerShape(12.dp)).padding(horizontal = 8.dp, vertical = 3.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Box(Modifier.size(6.dp).background(Colori.Verde, RoundedCornerShape(3.dp)))
                        Spacer(Modifier.width(5.dp))
                        Text("collegata", color = Colori.Verde, fontSize = 10.sp, fontWeight = FontWeight.Bold)
                    }
                } else {
                    PulsanteOpzioni("Attiva", acceso = true) { c.apriIngressoDvs() }
                }
            }
            if (dvs.schede.size > 1) {
                RigaScelta("Scheda", dvs.schede.map { it.nome.take(12) }, dvs.schede.indexOfFirst { it.id == dvs.scheda?.id }, larghezzaVoce = 90.dp) {
                    c.dvsScegliScheda(dvs.schede[it])
                }
            }
            // le coppie di ingressi che la scheda ha davvero (1–2, 3–4, 5–6, …)
            val coppie = (0 until dvs.coppie).map { testoCoppia(it).replace('-', '–') }
            RigaScelta("Giradischi 1 · deck A", coppie, dvs.coppia, larghezzaVoce = 46.dp) { c.dvsCoppia(it) }
            RigaScelta("Giradischi 2 · deck B", listOf("—") + coppie, dvs.coppiaB + 1, larghezzaVoce = 46.dp) { c.dvsCoppiaB(it - 1) }
            Riga("Livello ingresso", "porta il segnale nel verde") {
                MeterOrizzontale(dvs.livello, Modifier.width(90.dp).height(6.dp))
                Spacer(Modifier.width(10.dp))
                CursoreSottile((dvs.guadagnoDb + 12f) / 36f, { c.dvsGuadagno(it * 36f - 12f) }, Modifier.width(110.dp))
                Text("%+d dB".format(dvs.guadagnoDb.roundToInt()), color = Colori.Testo, fontSize = 10.5.sp,
                    fontFamily = FontFamily.Monospace, modifier = Modifier.width(52.dp).padding(start = 6.dp))
            }
            // con il giradischi 2 ognuno ha il suo disco (es. Serato sull'1, Traktor sul 2)
            val due = dvs.coppiaB >= 0
            RigaScelta(if (due) "Timecode · giradischi 1" else "Tipo di timecode", TIPI_TIMECODE, dvs.tipo, larghezzaVoce = 76.dp) { c.dvsTipo(it) }
            RigaScelta(if (due) "Giri · giradischi 1" else "Giri", listOf("33⅓", "45"), if (dvs.giri45) 1 else 0) { c.dvsGiri45(it == 1) }
            if (due) {
                RigaScelta("Timecode · giradischi 2", TIPI_TIMECODE, dvs.tipoB, larghezzaVoce = 76.dp) { c.dvsTipo(it, 1) }
                RigaScelta("Giri · giradischi 2", listOf("33⅓", "45"), if (dvs.giri45B) 1 else 0) { c.dvsGiri45(it == 1, 1) }
            }
            Titolo("COME SEGUE IL VINILE")
            Riga("Modalità", "assoluta = posizione del vinile; relativa = solo velocità") {
                Schede(listOf("Assoluta", "Relativa"), if (dvs.assoluta) 0 else 1, { c.dvsAssoluta(it == 0) }, Modifier.width(140.dp), 10.sp)
            }
            Riga("Tempo", "app = pitch del deck e SYNC (giradischi a 0%); vinile = il pitch del giradischi") {
                Schede(listOf("App", "Vinile"), if (dvs.tempoVinile) 1 else 0, { c.dvsTempoVinile(it == 1) }, Modifier.width(140.dp), 10.sp)
            }
            RigaCursore("Sensibilità a disco fermo", "più alta = si ferma prima", dvs.sensibilita, "${(dvs.sensibilita * 100).roundToInt()}%") {
                c.dvsSensibilita(it)
            }
            Riga("Protezione salto puntina", "in assoluta: se la puntina salta mentre suona, il brano non salta") {
                Switch(
                    dvs.protezione, { c.dvsProtezione(it) },
                    colors = SwitchDefaults.colors(checkedTrackColor = Colori.Verde, checkedThumbColor = Color.White, uncheckedTrackColor = Colori.Linea),
                )
            }
            Text(
                if (dvs.coppiaB >= 0 && dvs.aperto && !dvs.dueInUso) "La scheda non apre gli ingressi del giradischi 2: va il giradischi 1, segue i deck con DVS acceso."
                else if (dvs.coppiaB >= 0) "Due giradischi: il deck A segue il giradischi 1, il deck B il 2 (tocca DVS sul deck)."
                else "Un giradischi: tocca DVS sul deck A, sul B o su tutti e due: quei deck lo seguono.",
                color = Colori.Spento, fontSize = 10.sp, modifier = Modifier.padding(top = 6.dp),
            )
        }
    }
}

/** Scope circolare: un buon segnale timecode è un anello verde regolare. */
@Composable
private fun ScopeTimecode(app: StatoApp, modifier: Modifier = Modifier) {
    val dvs = app.dvs
    val versione = dvs.versioneScope  // si ridisegna a ogni lettura
    Canvas(modifier) {
        if (versione < 0) return@Canvas
        val r = size.minDimension / 2
        val centro = Offset(size.width / 2, size.height / 2)
        drawCircle(Color(0xFF0B0E14), r, centro)
        drawCircle(Colori.Linea, r, centro, style = Stroke(1.dp.toPx()))
        drawLine(Colori.Linea, Offset(centro.x, centro.y - r), Offset(centro.x, centro.y + r), 0.5.dp.toPx())
        drawLine(Colori.Linea, Offset(centro.x - r, centro.y), Offset(centro.x + r, centro.y), 0.5.dp.toPx())
        val colore = if (dvs.qualita >= 0.7f) Colori.Verde else if (dvs.qualita > 0.3f) Colori.Arancio else Colori.Spento
        val raggioPunti = r * 0.85f
        val punto = 1.6.dp.toPx()
        for (i in 0 until StatoDvs.PUNTI_SCOPE) {
            val x = dvs.scope[2 * i]
            val y = dvs.scope[2 * i + 1]
            drawCircle(colore.copy(alpha = 0.3f + 0.7f * i / StatoDvs.PUNTI_SCOPE), punto, Offset(centro.x + x * raggioPunti, centro.y - y * raggioPunti))
        }
    }
}

@Composable
private fun RigaLettura(nome: String, valore: String, colore: Color = Colori.Testo) {
    Row(Modifier.fillMaxWidth().padding(vertical = 3.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(nome, color = Colori.Testo, fontSize = 11.sp, modifier = Modifier.weight(1f))
        Text(valore, color = colore, fontSize = 11.sp, fontFamily = FontFamily.Monospace)
    }
}

/** Meter orizzontale del livello d'ingresso: verde fino a −6 dB, poi arancio, rosso vicino al massimo. */
@Composable
private fun MeterOrizzontale(livello: Float, modifier: Modifier = Modifier) {
    Canvas(modifier) {
        drawRoundRect(Colori.Linea, cornerRadius = androidx.compose.ui.geometry.CornerRadius(size.height / 2))
        val v = kotlin.math.sqrt(livello.coerceIn(0f, 1f))
        val colore = if (livello > 0.9f) Colori.RossoMeter else if (livello > 0.5f) Colori.Arancio else Colori.Verde
        drawRoundRect(colore, size = androidx.compose.ui.geometry.Size(size.width * v, size.height),
            cornerRadius = androidx.compose.ui.geometry.CornerRadius(size.height / 2))
    }
}

private fun durataDecimi(secondi: Double): String {
    val s = secondi.coerceAtLeast(0.0)
    return "%02d:%04.1f".format((s / 60).toInt(), s % 60)
}
