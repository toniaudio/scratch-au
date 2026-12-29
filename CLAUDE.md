# DVS (ex Djaaay) — app DJ per Android (Google Pixel)

**Parla con l'utente in italiano.** L'utente non è uno sviluppatore: spiega ogni passaggio pratico (GitHub, installazione
dell'APK, collegamento dell'X-Session) in modo semplice, un passo alla volta.

Il repository si chiamava `scratch-au` (plugin AUv3 per iPad): quel progetto è archiviato nel ramo `ios-scratchau`.
Il 27/10/2026 l'utente ha scelto di passare ad Android: su iPad la firma gratuita scade ogni 7 giorni, su Android l'APK resta.

## Metodo di lavoro (richiesta dell'utente, 11/12)

Per ogni funzione nuova o modifica non banale: scrivo codice e test, poi prima del push un **secondo agente**
(general-purpose) rilegge la modifica a mente fresca cercando errori (logica, thread audio, casi limite, test mancanti,
errori di compilazione Kotlin); correggo quello che trova di vero. Il piano con l'agente Plan solo per le funzioni
grandi (11/12: l'utente ha scelto così per consumare meno, ~110–150 mila token per agente).
Per le correzioni piccole (una riga, un testo) niente agenti. Nella risposta all'utente dire cosa ha trovato la revisione.

## Obiettivo

App DJ "stile djay" (ispirazione, NON copia: nome, grafica e logo nostri) per **Pixel telefono, in orizzontale**:
due deck che suonano i file dell'utente (mp3, wav, m4a, flac…), scratch col dito, mixer, crossfader, BPM e sync,
hot cue, loop, effetti, controller MIDI **M-Audio X-Session Pro** via USB.
Niente streaming (Spotify ecc.: impossibile senza accordi commerciali).

## Vincoli

- Costo zero. Niente Play Store per ora: APK installato a mano.
- Si compila solo su **GitHub Actions** (repo pubblico): in questa sessione cloud `dl.google.com`/maven Google sono
  bloccati, quindi niente Android SDK in locale. Il motore C++ invece si compila e si testa qui (clang, `tests/`).
- Google "developer verification" per app fuori dal Play Store (2026 alcuni paesi, 2027 ovunque): da ricontrollare.

## Nome

L'app si chiama **DVS** (27/10/2026; prima "Djaaay"). Nel codice il package Kotlin resta `com.toniaudio.djaaay`
(nomi delle funzioni JNI), l'applicationId è `com.toniaudio.dvs`, l'APK pubblicato è `DVS.apk`.
Il 28/12/2026 pubblicato come **WAXO** e subito annullato: all'utente non piace, torna DVS. Scartati anche SOLCO, GRAFFIO,
PUNTINA, SLIPMAT, DUEPIATTI, TRENTATRÉ, SKRATTA, DROPPA, VYNKO, GROOVA, FUORIGIRI (proposti, nessuno scelto).

## Grafica decisa (bozze in `design/`, sorgente `design/bozze.html`)

- Tema scuro **neutro** (grigi/bianco). Colore SOLO nelle **waveform** e nel **centro dei dischi**: deck A **rosso**
  (#FF3B47, bassi #9C1F2B), deck B **blu** (#3D7BFF, bassi #1D46AD; toni più vivi dal 28/12); nelle waveform (dal 29/12 5 fasce) bassi = tono scuro del deck,
  medi = colore del deck, alti = quasi bianco. Hot cue (3, dal 15/12): 1 giallo #FFB020, 2 verde #3DDC84, 3 viola #B07CFF (non bianco: si confonderebbe con la puntina).
  Niente bottoni/scritte colorati per deck (eccezione: KEY acceso in verde).
- **Telefono = una pagina sola** (28/12, vedi Stato: onde in piedi al centro, niente dischi né viste). Le voci qui sotto su viste
  DECK/MIXER/PAD/FX/SAMPLER del telefono sono storia; per il tablet valgono ancora.
- In alto: pulsante **libreria** alle due estremità (stessa libreria unica), titolo, artista, BPM, tempo mancante.
  Al centro il nome **DVS**: toccandolo si aprono le **Opzioni** (tablet) o la finestrella REC · OPZIONI (telefono).
- **Waveform alte** (2 strisce, A sopra B), puntina fissa al centro, griglia battute, bandierine hot cue,
  panoramica traccia sotto, **toccabile** (29/10: tocco = vai lì, trascinare = il brano segue il dito; striscia 14 dp,
  zona di tocco +6 dp; **in play il dito va tenuto 2 s** prima del salto, con segno e barretta d'attesa); pinch = zoom. Sul tablet la waveform NON comanda il brano (scratch sul disco); sul telefono lo scratch è sull'onda.
- **LOOP** (tab dei pad): selettore **◀ [ N ] ▶** (solo il numero, niente scritta "battute"); le frecce dimezzano/raddoppiano 1/32…32 battute (1/16 e 1/32 aggiunti l'11/12), il tasto centrale
  accende/spegne il loop dalla **battuta più vicina** (i loop < 1 battuta dalla loro suddivisione più vicina), lunghezza
  contata sulla griglia (anche variabile); cambiare N con loop acceso lo accorcia/allunga subito.
  Loop acceso = tasto verde; sulla waveform la zona del loop è velata di verde con i bordi.
- Deck: disco touch (scratch), CUE / Play / SYNC, pad con tab HOT CUE · LOOP · FX; pitch verticale con valore
  e tasto **DVS** (l'escursione ±8/16/50 si sceglie solo nelle Opzioni). Tasto **KEY** (keylock) in alto a sinistra del disco A e in alto a destra del disco B:
  senza riquadro, scritta+lucchetto grigi da spento, verdi illuminati da acceso.
- **DVS per deck** (richiesta 27/10): un solo segnale timecode (un giradischi) può comandare il deck A, il B o tutti e due
  insieme: ogni deck con DVS acceso segue il timecode, con DVS spento si usa normalmente (touch/MIDI). Scelta manuale.
- Mixer (al centro, tab MIXER / FX): per canale GAIN (manopola piccola e sottile), HI/MID/LOW, FILTRO (manopola grande con
  arco: sinistra LP, destra HP, centro spento). **Volumi al centro** ai lati del MASTER (manopola + meter), REC.
- **Crossfader corto** (curva taglio = netta: canale muto solo col crossfader in fondo dall'altra parte, appena si
  sposta di un passo è pieno; ~1 ms anti-click), lettere A/B ai lati, sotto SOLO il simbolo della curva (taglio ⊓, lineare ×, morbida) in grigio,
  stile scritte EQ; tocco = cambia curva. Inverti (hamster) nelle Opzioni / MIDI.
- **FX**: un pannello solo (dal 15/12): ogni effetto ha i tasti A e B (anche insieme) e un solo paio di knob per i due canali: **BEAT ECHO, TAPE ECHO, REVERB, SLIP ROLL** (19/12; prima TAPE, DUB ROLL),
  trackpad che regola soltanto i 2 knob; si accende coi tasti A e B (tocco = acceso/spento con la coda, tenuto = finché premuto).
  X = knob 1, Y = knob 2 (REVERB: Y da stanza piccola ad ampia; vedi "4 effetti 1 tasto + 2 knob" in Stato); sotto i valori; barra LUNGHEZZA solo per lo SLIP ROLL (19/12).
  **Effetti indipendenti** (richiesta 28/10): ognuno ha acceso e HOLD suoi, possono suonare insieme. **4 trackpad per
  deck** sempre presenti (telefono: in fila; tablet: 2×2), un dito per effetto; sopra ognuno il nome (pieno = suona,
  tocco = sue regolazioni nella riga in basso, che segue l'ultimo effetto toccato).
  Niente FX nei deck (29/10: pad del deck solo HOT CUE · LOOP). Valori comandabili da MIDI. Keylock è separato (tasto KEY).
- **Libreria unica** (13/12, prima una per deck): i pulsanti libreria della barra (A a sinistra, B a destra) aprono
  la STESSA finestra, sotto le waveform, che copre deck e mixer (tablet e telefono, ogni vista). Ricerca, ordine, tab Tutti /
  Cartelle / Playlist / Recenti, BPM e durata; ogni brano ha i tasti **A** e **B** (One Deck: solo A) che lo caricano
  in quel deck e sono accesi se il brano è già lì; caricando la finestra si chiude. Stato in `StatoApp.lib*`
  (`braniVisibili(app)`). Pad vuoto del campionatore → la stessa finestra per il pad (`campionatore.scegliPer`, un
  tocco sul brano). MIDI: LIB_APRI/SU/GIU/SCORRI comuni, LIB_CARICA per deck ("carica nel deck A/B", o nel pad che
  aspetta); LIB_NAVIGA → LIB_SCORRI e LIB_CARICA_APERTA → LIB_CARICA A (`AZIONI_VECCHIE`); i comandi comuni salvati
  con deck 1 diventano deck 0.
- **Opzioni** (si aprono toccando DVS) a schede:
  - *Generale*: frizione slipmat, avvio, frenata, sensibilità piatto, escursione pitch ±8/16/50,
    curva e inverti crossfader, uscita audio, pre-ascolto (scheda USB).
  - *MIDI*: controller collegato, preset di mappatura per controller (X-Session Pro predefinito + personali), LEARN,
    elenco assegnazioni con ✕, azzera. **Tutti i comandi principali sono assegnabili**: crossfader e curva, volumi, gain,
    EQ, filtri, master, Play, Cue, Sync, KEY, DVS, pitch, hot cue 1–4, loop, FX (on/off, scelta, dry/wet, parametri),
    libreria (scorri e carica), in futuro scratch col jog.
  - *Modalità LEARN* sulla schermata principale: barra verde in alto con FINE, comandi assegnabili bordati in verde
    tratteggiato, quello scelto bordato pieno con "in attesa… muovi …".
  - *DVS* (taratura): scope circolare del segnale (anello verde = buono), qualità %, velocità, posizione, Calibra/Azzera;
    scheda audio, ingresso 1–2 / 3–4, livello ingresso con meter, tipo timecode (Serato CV02, Traktor, MixVibes),
    giri 33⅓/45, modalità assoluta/relativa, sensibilità a disco fermo, protezione salto puntina.

## Architettura

- `app/` Kotlin + Jetpack Compose (UI), `engine/` C++17 puro (nessuna dipendenza Android), `app/src/main/cpp/` ponte JNI
  + uscita audio con **Oboe**. Regole real-time nel callback audio: niente allocazioni, lock, log, I/O, JNI.
- Comandi UI → motore: parametri atomici / coda lock-free. Motore → UI: posizioni/livelli atomici letti a ogni frame.
- Decodifica (MediaExtractor/MediaCodec) fuori dal thread audio → PCM 16 bit in memoria nativa; il deck legge alla
  velocità `rate * fileRate / deviceRate` (niente ricampionamento al caricamento). Interpolazione Hermite.
- Ogni deck ha una "sorgente di controllo" del movimento: motore, dito (touch), MIDI e in futuro **timecode (DVS)**.
- Firma APK: chiave fissa nel secret GitHub `DVS_KEYSTORE_B64` (così gli aggiornamenti si installano sopra).

## Tappe

1. Scheletro Android + CI che pubblica `DVS.apk` nella Release `ultima`. 
2. Motore: 2 deck, scratch con frizione/motore, gain, EQ, filtro, volumi, crossfader, master. Test su Linux.
3. Caricamento brani, waveform colorata con zoom, libreria, UI come da bozze, opzioni.
4. BPM + beatgrid + SYNC, keylock. 5. Hot cue, loop. 6. FX (echo, dub delay, reverb, stretch).
7. X-Session via USB MIDI con LEARN. 8. REC del mix. (Fatte tutte, 28/10.)
9. **DVS con timecode** fatto (28/10, decoder nostro coi parametri di xwax, GPL: va bene, il repo è pubblico).
   Futuro: scheda audio USB multicanale → pre-ascolto in cuffia (serve scheda class-compliant con 4 uscite).

## Stato

- 27/10/2026: bozze grafiche approvate (`design/`). Tappa 1 fatta: `DVS.apk` (tono di prova) pubblicato e firmato.
- Motore (tappa 2) scritto e testato: `tests/test_motore.cpp` (~50 verifiche, girano anche in CI con ASan/UBSan).
- Revisione (27/10/2026, sera): corretti Traccia::aggiungi quadratico (51 s → 0,07 s per 5 min), Play durante CUE,
  loop all'indietro e accorciato, salti con dissolvenza 2 ms, fine brano a metà blocco, salto durante lo scratch,
  click del filtro al cambio LP↔HP, doppia apertura del flusso audio, schermo sempre acceso, versione = 100 + commit,
  R8 (APK 3 MB, verificato che `Motore` e i metodi JNI non vengono rinominati), concorrenza CI.
- Verifiche fatte sull'APK: firma = certificato DVS (SHA-256 88f1bd61…0e22).
- Suggerimenti della revisione fatti (27/10/2026, notte): scratch regolare (bug stima velocità del dito), inseguimento
  del dito per interpolazione (niente sbandate), anti-aliasing oltre velocità 1, REC in WAV (Registratore + Musica/DVS
  via MediaStore), waveform salvabile (`salvaWaveform`/`caricaWaveform`), diagnostica (ritardo, xrun, carico, buffer
  1×/2×/4×), servizio in primo piano `ServizioAudio` (mediaPlayback), motore vero collegato al JNI (tono di prova =
  brano di 8 s in loop nel deck A).
- **Keylock fatto** (27/10/2026) con Signalsmith Stretch 1.3.2 (MIT, `engine/terzi/`, inserita col consenso esplicito
  dell'utente). `Keylock` corregge il tono dell'uscita varispeed (trasposizione 1/(1+pitch)); il deck legge in anticipo
  del ritardo della libreria (blocco 80 ms, passo 20 ms, splitComputation) così l'uscita resta allineata alla puntina
  (test: colpo allo stesso campione con e senza keylock). Loop previsti nella lettura anticipata; durante scratch,
  frenate, avvii e per ~120 ms dopo un salto si usa il suono diretto con dissolvenza di 10 ms.
  `splitComputation` è indispensabile: senza, ogni 20 ms un blocco audio impiegava fino a 1–4 ms (su 2 ms disponibili).
  Carico misurato (server): 2 deck con keylock ≈ 4% di un core, 99,9% dei blocchi da 2 ms sotto 0,3 ms.
- **Tappa 3 fatta** (27-28/10/2026): schermata vera (Compose) come da bozze, caricamento brani (MediaStore +
  MediaCodec), waveform e BPM salvati in cache, libreria per deck, opzioni. Foto automatiche della schermata con
  Robolectric + Roborazzi (job `schermate`, prerelease "schermate", `app/src/test/.../SchermateTest.kt`).
  Fader e crossfader ridisegnati "da mixer vero" (fessura, tacche, cappuccio zigrinato), cursori sottili nelle opzioni.
- **FX fatti** (28/10): `engine/Effetti.*`, uno per deck prima del mixer. ECHO (feedback), DUB DELAY (feedback fino
  a 1,1 saturato, tono nel giro, "wow" del nastro), REVERB (Freeverb: stanza, damp, coda corta/media/lunga),
  STRETCH granulare (grana 10–120 ms, tono ±12 st, ½ ¼ ⅛ FREEZE). Ogni tipo ricorda le sue regolazioni; le code
  continuano dopo lo spegnimento. Tempo dagli BPM × pitch (`secondiBattito`). Pad FX: tocco = on/off, tenuto = momentaneo.
- **MIDI fatto** (28/10): `Midi.kt` (azioni, LettoreMidi con running status, procedura guidata), `MidiUsb.kt`
  (android.media.midi). Il preset X-Session Pro NON è precaricato (manuale coi CC non raggiungibile da qui):
  c'è la **configurazione guidata** (un controllo alla volta). LEARN sulla schermata (bordi verdi) e nell'elenco
  delle opzioni (anche comandi senza tasto: libreria su/giù/scorri/carica). Assegnazioni in preferenza "midi".
- **DVS fatto** (28/10): `engine/Timecode.*` (velocità dall'angolo dei canali in quadratura con doppio filtro da
  1,5 ms; bit LFSR come xwax; calibrazione; scope), `Anello.h` (ingresso → thread audio), ingresso Oboe in
  `IngressoDvs` (InputPreset::Unprocessed, stessa frequenza dell'uscita). Deck con `dvs` acceso: velocità dal
  vinile; in assoluta salta alla posizione quando la puntina viene appoggiata (o se salta, senza protezione).
  Provato SOLO con segnale sintetico (round-trip dei formati): da verificare con scheda e vinili veri.
- **Layout telefono + trackpad FX** (28/10): con altezza < 500 dp (telefono in orizzontale) sotto le waveform
  (100 dp) c'è una vista alla volta, `StatoApp.vista`: DECK (dischi, trasporto 44 dp, pad 38 dp; al centro filtri,
  volumi, crossfader), MIXER, PAD (hot cue e loop grandi), FX. Misure in `LocalMisure` (Tema.kt). Su tablet il layout
  di prima. Bozze in `design/telefono.html`. Unità FX: il tasto ON è diventato **PAD** (apre il trackpad al posto
  delle manopole); l'effetto si accende dai pad FX del deck. Trackpad: X = dry/wet, Y = parametro principale
  (`DescrizioneFx.asseY`: echo/dub feedback, reverb stanza, stretch tono); dito giù = suona, su = svanisce (code;
  stretch in dissolvenza ~0,5 s); secondo dito = HOLD, il tocco dopo lo fa svanire; se era già acceso dal pad del
  deck il trackpad lo modula soltanto.
- **Pre-ascolto + One Deck** (29/10): `Mixer` ha la cuffia per canale (prima del fader), CUE/MASTER e volume
  cuffie; `Motore::render(…, canali)`: con 4+ canali master su 1-2 e cuffie su 3-4 (`Uscita::impostaCuffie`,
  Oboe a 4 canali sulla scheda USB, senza conversione; se la scheda sparisce si torna stereo e l'app lo vede da
  `stato[36]`). Si attiva in Opzioni › Audio; tasti cuffia nel mixer (telefono: anche accanto a FILTRO nella vista DECK).
  **One Deck** (Opzioni › Generale): deck A + `Campionatore` (engine) a 8 pad sul canale B (UNA VOLTA / LOOP / TIENI,
  dissolvenze 2/8 ms), pannello al posto del deck B, libreria per i pad, MODIFICA (menu: cambia suono, modo, togli),
  STOP; suoni e modi salvati ("campionatore") e ricaricati dopo la lettura della libreria. MIDI: CUFFIA, MIX/VOLUME
  CUFFIE, CAMPIONE_1…8.
- **Revisione 29/10** (richieste dell'utente dopo la prova):
  - Caricamento progressivo: `Traccia` a blocchi da 64k frame con conteggio atomico e riferimenti (`trattieni`/
    `rilascia`): il deck suona già dal primo secondo decodificato, la decodifica continua (codec sempre pieno, niente
    attese da 10 ms) e un altro thread fa l'analisi (`AnalisiProgressiva`: waveform + attacchi in un passaggio a metà
    frequenza; BPM alla fine). Waveform che cresce, sottile barra di avanzamento; con il file di analisi in cache
    waveform e BPM sono pronti subito. Il deck non si ferma dove la decodifica è arrivata (`lunghezza()` = prevista
    finché non è `completa`). TSan pulito.
  - Barra alta 44 dp sul telefono; testi senza "carattere grande" di Android (fontScale ≤ 1); schermata fuori dal foro
    della fotocamera; tasti libreria lontani dagli angoli arrotondati (`Display.getRoundedCorner`).
  - STRETCH tolto → **ROLL** (ripete 1/16…1 battito dal momento in cui si accende; Y = lunghezza a 5 fasce, riga
    AVANTI/INDIETRO, dissolvenza 4 ms al giro). MIDI: FX_ON/FX_ECHO…FX_ROLL suonano finché premuti, FX_HOLD.
  - Doppio tocco: volumi a 0 dB (in alto), pitch al centro, crossfader al centro (due tocchi brevi e fermi).
  - Poi: FX indipendenti (`Effetto::acceso[4]`, catena ROLL → ECHO/DUB/REVERB in parallelo); ROLL rifatto (era
    "sgranato"): ripete il pezzo appena prima a tempo, Y = tono (lettura più veloce/lenta col ritmo che resta: in su
    il pezzo si ripete più volte nel giro), riga = lunghezza 1/16…1, al contrario solo da MIDI (parametro 2);
    ogni salto è una dissolvenza a potenza costante tra voci (fino a 3 che sfumano, mai uno stacco).
  - Roll "sgranato dopo un po'": la registrazione (10 s) sovrascriveva il pezzo; ora si ferma mentre il roll suona
    (test: roll tenuto 25 s). 4 trackpad per deck. Crossfader taglio netto (`kFondoTaglio`).
  - **Griglia variabile** (loop imprecisi sui brani lunghi a BPM variabile): `trovaBattute` (Analisi.cpp) =
    programmazione dinamica alla Ellis sugli attacchi (rigidità 100, intervalli 0,7–1,3 periodi), battute
    "ritmiche" come ancore (colpo forte anche nelle vicine), nei break ridistribuite uguali, parabola ai minimi
    quadrati su ±8 battute. Se ≥ 8 battute ritmiche di fila stanno a > 20 ms dalla griglia fissa → `Tempo::battiti`
    (file di analisi v3, i vecchi si rifanno da soli). Errore medio ~0,5 ms, peggiore < 2 ms (test 100→108 BPM e
    variazioni ±15%). App: `StatoDeck.battiti`, `battutaA`/`tempoDellaBattuta`/`battitoA`; loop, SYNC, BPM mostrato
    (`bpmQui`), tempo degli FX e righe della griglia usano la griglia vera. `SenzaDenormali` (FTZ) nell'analisi e
    in `Motore::render`: nei silenzi l'analisi era 8× più lenta su x86.
- **SYNC continuo e loop sui colpi** (10/11, "sync ballerino, loop che non segue i transienti"):
  - Il motore ha la griglia di ogni deck (`Griglia.h`, mandata da `Controllore.inviaGriglia` → JNI `grigliaDeck`).
    `Motore::sincronizza()` a ogni blocco: chi ha SYNC acceso va alle battute/s della guida (griglia dove si trova
    ognuno, quindi anche coi tempi che cambiano) e corregge la fase in ~0,4 s (max 6%); dopo Play (finito l'avvio),
    un salto o l'aggancio allinea subito con un salto. Niente correzione di fase con dito/DVS/loop < 1 battuta.
    SYNC = interruttore (tasto acceso), uno solo segue; il fader del pitch mostra il pitch effettivo (istantanea o+7);
    muovere il pitch o spegnere SYNC lascia il deck al tempo che aveva. Test: scarto < 0,3 ms anche su guida 120→126.
  - Loop: inizio e fine agganciati al colpo vero entro ±20 ms dalla griglia (`Deck::attaccoVicino`: energia a
    finestre di 1 ms, salto ≥ 4× sui 6 ms prima), 0,5 ms prima dell'attacco; se un capo non ha colpo si sposta come
    l'altro. Il motore espone i punti veri (`loopInizioSecondi`).
  - Analisi: la lisciatura delle battute non attraversa i cambi di brano dei mix (intervallo che si scosta > 5%);
    test mix 118→124→128 con cambio di fase: 0 battute oltre 5 ms. File di analisi v4.
- **SYNC stabile "come djay"** (10/11, seconda prova dell'utente: pitch che ballava, loop non sui kick):
  - Il SYNC calcolava il tempo battuta per battuta → con le imprecisioni dei brani veri il pitch ballava. Ora:
    tempo di base = rapporto dei tempi medi (±8 battute, `Griglia::durataMediaA`, finestra tenuta dentro il brano),
    lisciato in ~2 s; è quello sul fader (`pitchEffettivo` = base; l'app lo aggiorna solo oltre lo 0,1%). Fase:
    allineamento con salto dopo Play/salto/aggancio, poi correzioni invisibili solo oltre 2 ms, max 0,4%; fuori
    battuta > 40 ms per più di 1 s → riallinea. Test: griglia imprecisa ±4 ms → pitch varia < 0,1%, colpi < 2 ms.
  - Loop agganciato SOLO al corpo di kick/snare (passa-basso 250 Hz, ±15 ms), all'inizio vero del colpo.
  - Analisi: tempi parenti 3/2 e 2/3 controllati (house a 174 era 116); griglia variabile solo con deriva di
    ≥ 16 battute ritmiche di fila (> 20 ms). Test con traccia house sintetica realistica (kick, clap, charleston,
    basso in levare, pad) e mix house 122→125→127: errore medio 0,5 ms. File di analisi v5. BPM mostrato = tempo medio.
- **BPM e pitch fermi come djay** (10/11): il BPM in alto = BPM del brano (uno solo, `bpmMostrati` = bpm × (1+pitch)),
  il deck in SYNC mostra quello della guida; sul fader del deck in SYNC il pitch nominale (BPM guida / BPM brano),
  le correzioni del motore non si vedono. `bpmEffettivi`/`bpmQui` (locali) restano solo per i calcoli.
- **Prova sul mix vero dell'utente** (10/11, hip-hop 16:44 a tempi diversi; il file NON va nel repo, solo nello
  scratchpad): la griglia seguiva il tempo medio (96,8) invece dei brani (95 · 100,05 · 128,8 · 104,92 · 141,8 ·
  115,73 · 112,3). Ora: `periodiLocali` = tempo locale (Viterbi su tempogramma 8 s ogni 2 s, 60–180 BPM, cambio
  costoso); `trovaBattute` col periodo locale; un colpo solo fuori posto (intervalli che si compensano) non spezza
  la lisciatura; `grigliaATratti` = griglia FISSA per ogni brano (tempo al centesimo e fase), verificata a pezzi di
  8 s (≤ 10 ms, altrimenti si divide), tempo fermo se gli spostamenti dei pezzi stanno entro 4 ms (parabola), bordi
  accorciati finché combaciano con le battute trovate, buchi tra due tratti in fase riempiti con battute uguali.
  File di analisi v6. SYNC: niente blocco quando un brano cambia tempo (dentro un mix il DJ accelera): chi segue
  resta sulle battute, mai salti di metà/doppio tempo; base lisciata in 1 s; correzioni invisibili oltre 1 ms (max
  0,4%), più decise se si resta indietro (> 8 ms, fino al 3%). Loop: la fine si sposta come l'inizio (lunghezza
  esatta). Risultati (A a 3:00, B dentro un brano): fase entro 1–1,4 ms per 60 s, pitch fermo; B a 9:00: entro
  3,8 ms fino al passaggio al brano dopo. Strumenti nello scratchpad `brano/` (prova_fase, prova_loop, controlla).
- **Controller completi + LED** (11/12, richiesta: Zomo MC-1000 al 100% con LED): manuale Zomo NON raggiungibile
  (rete; l'utente non ha voluto cambiare l'ambiente), quindi niente numeri fissi: Opzioni › MIDI › "Configurazione
  completa" (`PROCEDURA_COMPLETA`, tutti i comandi dei 2 deck, si salta quello che manca). Nuovi comandi JOG (relativo,
  codifica 1…63/127…65 o centrata su 64 decisa dal primo valore; 128 passi/giro presunti × sensibilità piatto;
  NB: lo Zomo MC-1000 NON ha jog, sta accanto a un mixer: play, cue, 3 hot cue, 4 FX + manopole, loop, filtro,
  pitch bend, manopola infinita della libreria = encoder, riconosciuto alla prima ripetizione del valore),
  JOG_TOCCO (tocco = scratch; senza tasto tocco scratch solo a deck fermo, in play = spinta ±10%), PITCH_MENO/PIU
  (±4% finché premuti). LED: `MidiUsb.invia` sulla porta verso il controller; `Controllore.aggiornaMidi` a ogni
  fotogramma manda lo stesso messaggio del tasto con 127/0 (play, cue, sync, key, dvs, hot cue, loop, FX, cuffia)
  solo quando cambia. Da verificare col controller vero (convenzione LED e passi del jog).
- **Zomo MC-1000 mappatura pronta** (11/12, TOLTA il 13/12, l'utente ha dato il manuale ufficiale): il manuale NON ha numeri MIDI né
  info sui LED, quindi `PASSI_ZOMO` (Midi.kt) = 47 passi con la funzione già decisa per ogni controllo (numeri del
  disegno del manuale nella barra verde) e la seconda funzione con **SHIFT** (`Assegnazione.shift`, salvata con ",S";
  `Controllore.midi`: con SHIFT premuto vale lo strato shift del controllo, il rilascio resta nello strato della
  pressione). Nuove azioni: SHIFT, CANCELLA_CUE_1..3, PITCH_GIU/SU (±0,1%), LOOP_MANOPOLA, FX_SCELTA, LIB_NAVIGA,
  LIB_CARICA_APERTA (libreria aperta), CROSSFADER_MANOPOLA. LED solo per lo strato senza shift. Da verificare col
  controller vero: LED (127/0 sullo stesso messaggio), paletta del pitch (se è un CC solo, il passo "−" va saltato),
  codifica degli encoder. Deck select (5/6) non usati; niente master sullo Zomo.
  Manopole EFFECT PARAMETER 1-4 (12/12, richiesta dell'utente: niente EQ dallo Zomo): 1-2 = BEAT ECHO knob 1-2,
  3-4 = TAPE; con SHIFT 1-2 = REVERB, 3-4 = ROLL (`AZIONI_KNOB_FX`), per ogni deck.
- **Mappature MIDI** (11/12): Opzioni › MIDI › MAPPATURE: salva con nome (preferenza "mappature", righe
  `nome\tassegnazioni`), carica (sostituisce le attuali), ✕, ESPORTA (file .txt scelto col sistema, CreateDocument:
  `# DVS mappatura MIDI`, `# nome: …`, una assegnazione per riga `N0.36=HOT_CUE_1,0[,S]`) e IMPORTA (OpenDocument,
  max 256 KB, diventa una mappatura salvata e viene caricata). Una mappatura Zomo "vera" si potrà inserire
  nell'app quando l'utente esporta la sua (servono i numeri MIDI del controller).
- **Più controller insieme** (11/12): `MidiUsb` apre tutti i dispositivi MIDI (due uguali: "… (2)"); `SorgenteMidi.controller`
  = nome del controller (salvato come `N0.36@Nome`; "" = assegnazioni vecchie, valgono per tutti, `corrisponde`).
  Un comando può stare su più controller (un controllo per comando PER controller); LED al controller giusto
  (`inviaMidi(controller, byte)`); caricare una mappatura sostituisce solo i comandi dei suoi controller.
  SHIFT vale solo per il controller che l'ha premuto (`shiftPremuto` = insieme dei controller).
- **Griglia a mano, SLIP, QUANTIZE, keylock in DVS** (11/12, richiesta dell'utente):
  - Scheda GRIGLIA nei pad del deck: ◀ ▶ = ±5 ms, QUI = la battuta più vicina va sulla puntina e diventa la 1 della
    misura (griglia variabile: si tolgono le prime battute), ÷2 ×2, QUI tenuto = torna quella dell'analisi.
    Salvata per brano (preferenza `griglia:<chiave>` = `bpm;primo;battiti,…`, "" = nessuna) e usata al caricamento.
  - SLIP (`Deck::slip`, ParDeck 7): durante lo scratch il brano scorre in `ombra_` (velocità di motore; col loop acceso
    gira dentro il loop); lasciato il disco si salta lì (`tornaDallOmbra`); solo in play (a deck fermo il dito cerca il
    punto). Il loop si spegne come un loop normale (si continua da lì: richiesta dell'utente 11/12); loop spento col dito
    giù → l'ombra corre libera. Niente slip col DVS. Q (QUANTIZE, solo app): hot cue nuovi
    sulla battuta più vicina; in play il salto tiene la fase (Vai con b = 1: lo scarto lo calcola il motore nel blocco del salto).
    Tasti SLIP e Q sotto KEY (stessa grafica, solo scritta); MIDI SLIP/QUANTIZE con LED.
  - Keylock col DVS: riferimento = velocità del vinile lisciata 50 ms (`velDvs_`), in uso se il vinile gira in avanti
    regolare (scarto < 2%, poi 5%); lettura anticipata e trasposizione dalla velocità lisciata. Test: vinile +8% → 1000 Hz.
- **SYNC rifatto "come djay"** (11/12, l'utente: salta da solo, scivola, il pitch balla, house/techno):
  - Causa principale nell'analisi: un break di 30 s senza cassa (solo pad, o solo charleston/basso in levare) faceva
    "cambiare tempo" al brano → griglia variabile sbagliata fino a mezza battuta (il SYNC inseguiva battute false).
    Ora in `periodiLocali` le finestre senza ritmo (tempo migliore che non spicca: < 0,5 × la mediana) non votano;
    nel controllo della deriva contano solo le battute su un colpo vero (≥ metà del colpo tipico) e non quelle che si
    staccano di colpo dall'ultima contata (> 0,15 battute: controtempi). Tempi parenti 3/2 e 2/3 confrontati
    ognuno al suo tempo esatto (prima, al passo di 0,5 BPM, a caso: 124,3 preso per 82,87). File di analisi v7.
  - `Motore::sincronizza`: tempo = pitch della guida (subito, senza ritardo) × rapporto tra le griglie (lisciato
    ~1 s); correzione di fase continua (niente soglia di 1 ms), max 0,4% (fino al 3% solo se indietro > 8 ms).
    TOLTO il riallineamento automatico "> 40 ms per 1 s". Salto di fase solo per eventi: di chi segue (Play, salto,
    aggancio, fine scratch) sempre; della guida (salto, `Deck::salti()`, o ripartenza) solo se chi segue NON è in
    onda (`Mixer::inOnda`: fader e crossfader; mixer esterno = sempre in onda). Chi segue in onda con la guida fuori
    onda (preparata in cuffia): solo tempo, niente fase (il pitch sul master non si piega).
    Prova (scratchpad `sync/sim.cpp`, house 5 min analizzata): pitch fermo (0,009%), fase < 1 ms, guida +3% col
    fader → 0,7 ms (prima 10,5 ms e rimbalzo). Da provare: mix hip-hop vero dell'utente (file non più nello scratchpad).
- **Griglia fissa sui kick** (11/12, l'utente: "ancora slittamento, spostando il SYNC si perde"): `affinaSuiKick`
  (Analisi.cpp) dopo la ricerca fine del BPM e PRIMA del controllo della deriva: inizio vero del kick (`attaccoKick`,
  la stessa funzione dei loop, ex `Deck::attaccoVicino`) vicino a ogni battuta di tutto il brano, retta ai minimi
  quadrati scartando i colpi fuori posto, finestre crescenti (90 s, 180 s, tutto); BPM esatto (non al centesimo) e fase
  sull'attacco. Solo se ≥ 32 kick e ≥ 25% delle battute, tempo entro lo 0,3%. File di analisi v8. Griglia variabile
  solo se poi i kick derivano davvero. SYNC spento (`sincroSpento`): il deck resta alla velocità vera del motore
  (istantanea o+7), non al pitch nominale del fader. Test: da 125,03 BPM e +9 ms → 125,0000, kick entro 0,7 ms.
  NB: le griglie corrette a mano (`griglia:<chiave>`) restano quelle salvate.
  Prova sui brani veri dell'utente (scratchpad `brani/`, strumenti `strumenti/controlla` e `sim2`): Martinez Brothers
  analizzato 128,0000 ma vero 127,9974 (griglia vecchia +2→+7 ms sui kick, nuova entro 1 ms); Toma Dale 129,0002.
  SYNC col motore: kick entro 0,2 ms anche spostando il SYNC (prima 2 ms). Sospetto per il telefono: il fader del
  pitch del controller staccava il SYNC a ogni messaggio (anche il tremolio) → `pitchDalController`: col SYNC
  ignorato, senza SYNC aggancia solo vicino al pitch attuale o attraversandolo (soft takeover).
- **Mixer esterno** (11/12, richiesta dell'utente): Opzioni › Audio › MIXER interno/esterno (`Opzioni.mixerEsterno`,
  salvata in v[11]). Esterno = scheda a 4 uscite aperta come per il pre-ascolto (`attivaCuffie`, stesso fallback a
  stereo; `opzioni.cuffie` = "4 uscite in uso"): `Mixer::esterno` (ParMixer 16) → `Motore::render` usa `senzaMixer`
  (deck così come sono, limitati a ±1, meter dei canali vivi; anche il GAIN si fa sul mixer, richiesta dell'utente) e manda deck A (+FX) su 1-2, deck B (+FX, campionatore) su 3-4.
  Con 2 uscite si torna al mixer interno. REC bloccato (il mix lo fa il mixer vero). Con `mixerEsternoAttivo` la
  sezione mixer SPARISCE (richiesta dell'utente): tablet = al centro solo FX; telefono = niente vista MIXER (DECK · PAD
  · FX) e al centro della vista DECK solo viste + meter A/B (`CentroEsterno`). Il MIDI di quei comandi arriva al
  motore ma non si sente.
  Tornando a INTERNO si chiude l'uscita a 4 canali (anche il pre-ascolto).
  Più schede a 4 uscite (12/12, es. mixer DJ-Tech X10 + Zomo MC-1000 che ha la sua scheda): Opzioni › Audio › riga
  **Scheda** (compare con 2+ schede), `Opzioni.schedaUscita` = nome, preferenza "uscitaScheda"; se manca, la prima.
- **FX: barra e riverbero** (12/12, richiesta dell'utente): la riga in basso di ogni effetto (tempo, coda, lunghezza)
  è una barra lineare a scatti (`BarraVoci` in PannelloFx.kt, tocco o trascinamento) + MIDI `FX_TEMPO` (potenziometro:
  corsa divisa in parti uguali). Riverbero "naturale e leggero, mai più forte della traccia": entrata 220 Hz–7 kHz (poi 300 Hz–7 kHz),
  normalizzato con 8/(1−fb²), e tetto (inviluppi che calano col RT60 della coda, coda ≤ 0,7 × deck; lasciato il pad il
  riferimento cala soltanto). Prima: fino a +12 dB sui bassi; ora al massimo ≈ −2…−11 dB. Test con note tenute.
  Poi (12/12, "più realistico, tipo Pioneer RMX-500"): Freeverb sostituito da una **piastra di Dattorro** (scritta da
  noi dallo schema del 1997): pre-ritardo 5–50 ms (STANZA), 4 diffusori, anello a due metà con passa-tutto modulati
  (0,9 Hz, ±16 campioni a 29761 Hz), DAMP = passa-basso nell'anello 12 kHz→1,5 kHz, CODA = decadimento 0,38/0,52/0,70
  (RT60 ≈ 1,3/2/3,5 s, STANZA ±0,1), uscita da 7 punti per lato. Stesso filtro d'entrata e stesso tetto. Sui brani
  dell'utente a DRY/WET 50%: Freeverb originale ≈ 0 dB rispetto alla traccia, piastra ≈ −15…−17 dB (100%: ≈ −10…−11 dB;
  il tetto interviene solo da sicurezza). Pre-ritardo che cambia al massimo del 2% (niente tono che scivola muovendo la
  STANZA), decadimento lisciato. Test: RT60 corta < media < lunga, stereo largo (correlazione < 0,3).
- **4 effetti "1 tasto + 2 knob"** (12/12, richiesta dell'utente; nomi neutri): ogni effetto ha 1 tasto MIDI
  (tocco < 0,4 s = acceso/spento con la coda, resta acceso col punto HOLD; tenuto = finché premuto, `fxTasto`) e
  2 knob (MIDI `FX_ECHO_1`…`FX_ROLL_2`, `AZIONI_KNOB_FX`; trackpad X = knob 1, Y = knob 2; `Controllore.fxKnob`
  li traduce nei parametri del motore, `StatoFx.knob1/knob2` = posizione).
  BEAT ECHO: knob 1 dry/wet, knob 2 tempo 1/8 · 3/16 · 1/4 · 1/2 · 1/1 battito a scatti, feedback fisso 0,65,
  passa-banda 200 Hz–7 kHz sulle ripetizioni. TAPE (`kDub`): knob 1 tempo 10–1000 ms esponenziale (non a tempo),
  lettura Hermite, il tempo scivola piano (~0,25 s, max 0,8 campioni/campione) = glissato da nastro senza click;
  knob 2 = feedback fino a 0,95 (tanh) + passa-alto 30 Hz→1,4 kHz sulle ripetizioni; livello fisso. REVERB:
  knob 1 dry/wet, knob 2 STANZA = pre-ritardo E coda (decadimento 0,30 + 0,45 × stanza, RT60 ≈ 1…4 s, fluido;
  barra CODA tolta, richiesta dell'utente), entrata 300 Hz–10 kHz (10 kHz dal 12/12 sera); DAMP solo da MIDI generico.
  ROLL (l'utente ha preferito quello di prima dopo il confronto audio): knob 1 lunghezza 1/32…1/1 a scatti, knob 2
  tono ±12 st (`semitoniRoll`, zona morta al centro), incrocio fino a 10 ms; al contrario da FX_PARAM2; dry/wet nel
  motore. POI (12/12, "macro", scelta dell'utente): ROLL knob 1 = dry/wet, knob 2 = `macroRoll` (primi 3/4 della
  corsa lunghezza 1/1 → 1/16 a scatti col tono normale, ultimo quarto 1/32 col tono che sale a +12: salita prima del
  drop); TAPE knob 1 = QUANTITÀ (dryWet = livello delle ripetizioni, pieno da 0,5, + param2 feedback/passa-alto
  insieme), knob 2 = tempo 10…1000 ms. Tasti: on/off a tempo (il roll cattura l'istante, le code svaniscono).
  POI (12/12, "alla Marco Carola", richiesta dell'utente): ROLL → **DUB ROLL**: ripete 1/2 battito (lunghezza
  fissa, `scelta` = 4) che tenuto si ripete continuo (uguale, richiesta dell'utente), lasciato si consuma (0,8/giro; passa-basso che chiude e
  passa-alto che apre col consumo), lasciato continua la coda; knob 1 = dry/wet, knob 2 = tono ±12 st (centro =
  normale, `semitoniRoll`). Niente abbassamento automatico della traccia. Riacceso durante la coda: la coda sfuma
  (voce con la sua `ancora`) e riparte un pezzo nuovo.
  **REVERB più grande e aperto** (13/12, l'utente: "troppo scatoloso, più stereo"): piastra 1,4× più grande
  (`kGrandezza`, decadimento^1,4 così il RT60 della STANZA resta 1…4 s), pre-ritardo 15–70 ms (prima 5–50), entrata da
  400 Hz (prima 300), uscita centro × 0,9: correlazione sinistra/destra da +0,05…+0,16 a −0,2…+0,02 (più larga
  porterebbe controfase, problemi in mono).
  **Legge del dry/wet "Pioneer"** (13/12, tabelle dell'utente; prima "traccia sempre piena", prima ancora 0–70%):
  manopola ore 9 = 0,2, ore 12 = 0,5, ore 3 = 0,8, volumi in linea retta tra i punti (`traPunti`, Effetti.h).
  ECHO/TAPE/REVERB: effetto 0·20·50·100·100%, traccia 100·100·100·75·0% (`bagnatoDi`/`seccoDi`; la traccia segue
  l'effetto acceso con la manopola più alta, rampa 15 ms; TAPE: la manopola alza anche il feedback, come prima).
  ROLL: stessa tabella (poi, 13/12, l'utente: "fai sentire la traccia sotto il dub roll"; prima la traccia si spegneva
  con la manopola > 0): traccia piena fino a ore 12, 75% a ore 3, via al massimo (rampa 3 ms, `kRampaRoll_`); lasciato,
  la traccia torna subito e la coda sfuma sopra.
  Partenza: tutti a ore 12 (scelta dell'utente). Volume totale: a ore 12 +~1 dB (fino a +3,5 dB sui colpi che
  coincidono), a ore 3 +~2 dB; il limitatore del master protegge.
  Le voci MIDI vecchie restano (FX_DUB = tasto TAPE; FX_DRY_WET/PARAM1 = knob 1/2 dell'effetto scelto,
  FX_PARAM2 = damp / roll al contrario, FX_TEMPO = non usato: le assegnazioni salvate valgono ancora).
  **Manopola e riverbero** (14/12, scelte dell'utente: "giro troppo e perdo la traccia", "riverbero più largo"): traccia
  piena fino al 90% della corsa, poi giù fino a 0 in fondo (`seccoDi`, tutti e 4; l'effetto resta 0·20·50·100·100%).
  REVERB: uscita 0,6 → 0,9 (+3,5 dB; il tetto 0,7 × traccia resta), centro 0,44 e `kLargo` 1,08 (correlazione
  −0,07…−0,29, prima −0,2…+0,02 circa; con 1,15/0,42 arrivava a −0,39: troppo vicino alla controfase).
- **Campionatore anche fuori da One Deck** (12/12, richiesta dell'utente): telefono = vista **SAMPLER** (DECK · MIXER ·
  PAD · FX · SAMPLER, `StatoApp.vista` 4), tablet = scheda SAMPLER accanto a MIXER / FX (`StatoMixer.tab` 2; col mixer
  esterno FX / SAMPLER); in One Deck non ci sono (il campionatore è al posto del deck B). Stesso pannello
  (`PannelloCampionatore`) con manopola VOL (`Mixer::volumeCampionatore`, ParMixer 18, non salvata). Uscita
  (`Mixer::campionatoreSuB`, ParMixer 17 = One Deck): mixer interno = dritto al master dopo il crossfader (sempre
  udibile, entra nel REC); mixer esterno (4 uscite, nessuna libera) = `Motore::instradaCampionatore`, sempre su UN canale
  solo (volume lineare, richiesta dell'utente; diviso su due cambierebbe coi fader del mixer vero, che non si vedono):
  il deck "in onda" = quello che suona da più tempo (il nuovo parte in cuffia col fader giù), si passa all'altro quando
  smette di suonare (niente suono dal deck per 1 s); se sul deck in onda si fa scratch (dito o DVS irregolare, tenuto
  0,5 s) e l'altro gira regolare, intanto sull'altro; nessuno che suona = tutti e due a −3 dB; passaggi in ~¼ s.
  Nessuna indicazione sui pad (richiesta dell'utente). Limiti: il DJ che chiude il fader del deck vecchio lasciandolo
  suonare → il campionatore resta lì finché non si ferma; frenata/avvio del deck in onda contano come scratch (~0,5 s
  sull'altro); col mixer esterno nessun limitatore sulla somma (taglio a ±1: si abbassa VOL); niente pre-ascolto in
  cuffia del campionatore (col mixer interno si sente in cuffia solo dal lato MASTER). La strada (B / master) cambia
  solo a campionatore muto (`Campionatore::inSilenzio`; cambiando One Deck l'app manda FERMA).
- **Due giradischi DVS** (12/12, richiesta dell'utente): Opzioni › DVS › Ingresso **1–2 · 3–4 · DUE** (`StatoDvs.coppia` 2).
  DUE = un flusso d'ingresso a 4 canali: 1-2 → `Motore::ingresso[0]`/`timecode[0]` → deck A, 3-4 → `[1]` → deck B
  (`Motore::dueGiradischi`); con un giradischi tutti i deck in DVS seguono lo 0 (scelta A / B / tutti e due come prima).
  Sensibilità e livello d'ingresso valgono per tutti e due (tipo e giri per giradischi dal 13/12); scope, letture, Calibra/Azzera per il giradischi
  scelto in alto nella taratura (`StatoDvs.giradischi`, `statoDvs(dest, giradischi)`). Test con segnale sintetico.
  POI (12/12, "capisca da solo quanti ingressi e uscite ha la scheda"): niente più 1–2 · 3–4 · DUE. Android dichiara
  i canali (`canaliDi`: channelCounts o maschere a indice; 0 = non dichiarati → si propongono 4 coppie) e Opzioni › DVS
  mostra "N ingressi" e due righe: **Giradischi 1 · deck A** (coppie 1–2, 3–4, 5–6… che la scheda ha) e **Giradischi 2 ·
  deck B** (— = nessuno; `StatoDvs.coppia`/`coppiaB`, salvate in v[0]/v[7]; il vecchio "DUE" diventa 1–2 + 3–4).
  `dvsApri(id, canali, a, b)` apre TUTTI gli ingressi della scheda (niente conversione), poi condiviso, poi solo quelli
  che servono. Coppie che la scheda non ha o non apre: prima si toglie il giradischi 2, poi il giradischi 1 va sull'1-2,
  con un avviso (`inUso`/`inUsoB` = coppie aperte davvero). Opzioni › Audio elenca le schede con le loro uscite; per
  pre-ascolto e mixer esterno valgono quelle con 4+ uscite (o non dichiarate); con solo 2: "X ha 2 uscite, ne servono 4".
  Prova dell'utente (12/12): "attivo la scheda in DVS e si scollega subito". Causa probabile: Android riconfigura la
  scheda USB quando si apre l'ingresso (o cambia l'uscita) → l'ingresso si chiude con ErrorDisconnected e l'app lo
  prendeva per una scheda staccata. Ora: `IngressoDvs::onErrorAfterClose` riapre uguale (in condiviso, max 3 volte di
  fila, conto azzerato dopo 10 s); l'app riprova una volta ogni 10 s (`ultimaRiaperturaDvs`, ritrova la scheda per
  nome se ha cambiato numero, anche in `dvsAggiornaSchede`); se non va spegne e mostra il motivo di Oboe (`dvsErrore`).
  Dopo la revisione: ingresso SEMPRE in condiviso (niente MMAP esclusivo); scheda che sparisce dall'elenco = niente
  spegnimento immediato (Android toglie e rimette); l'app aspetta 60 fotogrammi (~1 s) con l'ingresso chiuso prima di
  riprovare; `aperto()` guarda anche lo stato del flusso; quando l'uscita si riapre da sola (`Uscita::onErrorAfterClose`)
  si riapre anche l'ingresso DVS (`riapriIngressoDvs`, la frequenza può essere cambiata).
  Seconda prova (12/12): "continua così e poi lo disattiva" + col mixer INTERNO nessun suono dalla Flow 8 (esterno sì).
  Ora: **registro eventi audio** (`Registro` nel JNI, ultime 30 righe: aperture/chiusure/errori di uscita e ingresso,
  mai dal thread audio) in coda a Opzioni › Audio › DIAGNOSTICA, con tasto **COPIA** (da incollare in chat). Uscita
  stereo (mixer interno) aperta sulla scheda USB scelta (`apriStereo`, `uscitaStereo`; prima: dove decideva Android);
  esclusiva che non si apre → condivisa. Flow 8 vista anche come MIDI: normale, nessun problema. In attesa del registro.
  Registro dell'utente: la Flow 8 si scollega e ricollega (numero di dispositivo nuovo) ~1 s dopo l'apertura
  dell'ingresso, con l'uscita in esclusivo (MMAP); la riapertura dell'ingresso finiva sul microfono del telefono (id 21).
  Provato: uscita in condiviso col DVS → la Flow si scollega lo stesso (anche senza hub) e il ritardo saliva a 104 ms:
  TOLTO (uscita di nuovo esclusiva). Resta: l'ingresso aperto su un dispositivo diverso da quello chiesto si rifiuta.
  Conclusione: aprire la cattura sulla Flow 8 la fa scollegare (~0,8 s), esclusivo o condiviso. Test chiesto
  all'utente: registrare dalla Flow con un'altra app (Registratore del Pixel); se si stacca anche lì è Flow/Android.
  Terza prova (12/12): telefono RIPARTITO durante il giro di distacchi, dopo non vede più la scheda per il DVS; click.
  Ora: TOLTE tutte le riaperture automatiche dell'ingresso (nativo e app): se si chiude da solo il DVS si spegne e lo
  dice ("Tocca DVS per riprovare"). Diagnostica + "SCHEDE VISTE" (uscite USB, ingressi, permesso). Oboe 1.9.0 → 1.11.2 (scelta
  dell'utente) e `stream_->setPerformanceHintEnabled(true)` sull'uscita (sta su AudioStream, non sul builder). Il Registratore del Pixel usa il microfono:
  test non valido.
  Click "sempre" (12/12, l'utente ha incollato una richiesta di ottimizzazione generica): verificato che il thread
  audio è già pulito (niente lock/allocazioni/I/O/log/JNI in `Motore::render`; decodifica e analisi in altri thread;
  niente ricampionamento al caricamento, lettura Hermite; keylock solo con KEY acceso, già con splitComputation).
  Aggiunti: `setAudioApi(AAudio)`, `oboe::LatencyTuner` nel callback (minimo = opzione Buffer via atomico
  `multiploRichiesto_`, cresce di un burst a ogni interruzione fino a max(16, 2×minimo) burst, scende solo cambiando
  l'opzione), MMAP/burst/capacità nel registro e nella diagnostica, righe "INTERRUZIONI" nel registro. Revisione: gara
  rara su `Timecode::impostaTipo` (interfaccia + prepara) → mutex.
  Diagnostica dell'utente: a 4 canali (pre-ascolto/mixer esterno) Android apre la strada LENTA (niente MMAP, burst 960 =
  20 ms, buffer 1920, ~121 ms) dove ci sono le interruzioni (picco 140%); a 2 canali MMAP pulito. Ora in quel caso
  (`!MMAP && burst >= 256`) **calcolo in anticipo**: un thread nostro (nice −19) fa `motore.render` a pezzi da 96 frame
  in `engine/Anticipo.h` (anello SPSC) fino a max(2 burst, buffer) + ½ burst, riempito prima della partenza; il callback
  copia soltanto (blocchi vuoti contati in diagnostica). DVS in quel modo ~30 ms meno pronto. Flow 8 dopo il riavvio:
  Android non elenca più il suo ingresso. Diagnostica con TUTTI gli ingressi di Android (tipo AudioDeviceInfo): solo
  quelli del Pixel (15, 18, 25, 28), nessun USB, anche con un'altra scheda; uscita Flow vista. Riavvio, opzione
  sviluppatore, accesso microfono, reimposta preferenze app: niente. In attesa: aggiornamento di sistema, poi
  ripristino di fabbrica / altro telefono. Strada di riserva: driver USB diretto (libusb, serve consenso).
  Poi: ripristino di fabbrica fatto, niente. Verificato nel sorgente AOSP (UsbAlsaManager.usbDeviceAdded): l'ingresso
  USB esiste solo se `UsbDescriptorParser.hasInput()` trova nei descrittori della scheda un Input Terminal non USB/uscita
  (o se la scheda è in denylist: solo Sony); le app non c'entrano. Il MIDI 1.0 passa da ALSA (nessun claimInterface),
  quindi aprire il MIDI della Flow non stacca l'audio. Diagnostica "COSA DICHIARANO LE SCHEDE USB" (UsbManager:
  interfacce audio streaming, endpoint dati IN/OUT). Da guardare: USB-MODE della Flow (Recording/Streaming).
  Anche la Focusrite 4i4 3ª gen senza ingressi → probabile BUG NOSTRO: alla comparsa della scheda (onAudioDevicesAdded,
  che arriva dopo la registrazione delle uscite e PRIMA di quella degli ingressi) l'app apriva subito l'uscita
  esclusiva MMAP sulla scheda (`apriStereo`, aggiunto il 12/12) e così anche il nativo (`onErrorAfterClose` riapriva
  subito sull'uscita di Android = la scheda nuova); con le schede a "implicit feedback" la registrazione dell'ingresso
  di Android fallirebbe. Ora: `dvsAggiornaSchede` aggiorna solo gli elenchi, `uscitaSullaScheda()` (pre-ascolto +
  stereo sulla scheda + rilettura elenchi) parte da `aggiornaDaMotore` 3 s dopo l'ultimo cambio; il nativo aspetta 3 s
  prima di riaprire. Da confermare sul telefono.
  Non è bastato (ingressi ancora assenti sul Pixel, anche con DVS chiuso). Su un Samsung A41 la stessa app vede
  l'ingresso della Flow (tipo 11, 10 canali); lì l'uscita è condivisa, MMAP no, burst 960, ~179 ms. Ipotesi
  dell'utente: sul Pixel l'esclusivo MMAP nasconde gli ingressi → Opzioni › Audio › **Modo VELOCE / COMPATIBILE**
  (`Opzioni.condivisa`, salvata in v[12], JNI `impostaCondivisa`: uscita Shared, si riapre subito). Sul Pixel restava
  MMAP sì (MMAP condiviso) → in compatibile anche `OboeExtensions::setMMapEnabled(false)` (per tutto il processo). Da provare.
- **Collegamento USB diretto** (12/12, richiesta dell'utente dopo che il Pixel con Android 17 non elencava più NESSUN
  ingresso USB, nemmeno col ripristino di fabbrica; lo stesso APK su un Samsung A41 vede l'ingresso della Flow 8):
  Opzioni › Audio › **Collegamento ANDROID / DIRETTO** (`Opzioni.usbDiretto`, v[13]). Driver NOSTRO (niente libusb,
  scelta dell'utente): Kotlin (`PiattaformaAndroid.apriUsbDiretto`) chiede il permesso USB (PendingIntent esplicito +
  ricevitore non esportato), `openDevice`, passa fd + `rawDescriptors` a `Motore.usbDirettoApri`. Nativo:
  `engine/DescrittoriUsb.h` (USB Audio 1 e 2: alternativa con più canali, PCM 2/3/4 byte, feedback da "usage" o dal
  bSynchAddress, clock UAC2, altre interfacce come il MIDI; test in test_motore) e `app/src/main/cpp/UsbDiretto.h`
  (usbfs: DISCONNECT del driver, CLAIM di controllo e flussi, frequenza 48k/44,1k valida per uscita e ingresso con
  SET_CUR sull'endpoint UAC1 o sul clock UAC2, SETINTERFACE, thread nice −19 con 3 URB isocroni da ~2 ms per lato,
  feedback esplicito / implicito (pacchetti d'uscita = quelli dell'ingresso, asincrona senza feedback) / nominale).
  `Uscita::apriDiretto` chiude Oboe e il motore lo fa girare il thread USB (render a 2 o 4 canali: pre-ascolto e mixer
  esterno valgono come prima, `impostaCuffie`); `chiudiDiretto` restituisce la scheda (RELEASE, DISCONNECT/CONNECT
  anche del MIDI) e riapre Oboe. Per il DVS la scheda diretta è `ID_DIRETTO` (−2) in testa agli elenchi
  (`IngressoDvs::apriDiretto`). Scheda staccata → `statoUsbDiretto` −1 → si spegne e lo dice. Revisione: feedback a 3 byte
  rifiutato dal kernel (corretto con il wMaxPacketSize vero), feedback UAC1 non riconosciuto, MIDI che non tornava,
  stato letto senza lock (niente scatti), permesso chiesto due volte. Limiti: solo la prima configurazione USB;
  UAC1 a frequenza continua senza controllo dell'intervallo; il MIDI della scheda non c'è mentre è attivo.
  Prova dell'utente (12/12) sul Pixel 8a con la Flow 8: FUNZIONA.
- **DVS: calibra e suono metallico; FX dopo il fader** (12/12, prova dell'utente con la Flow 8 in diretto):
  Calibra faceva diventare arancione l'anello coi canali scambiati (il guadagno `g_` non si invertiva). Suono "finto"
  rallentando col vinile (KEY spento): tremolio della velocità quasi fisso in assoluto, quindi grande a velocità bassa
  (0,1× → 3,3%); ora media mobile dell'incremento di fase su un ciclo del segnale (anello `somme_`), solo a velocità
  stabile (nello scratch finestra minima, niente ritardo): 0,1× → 0,4%, scratch come prima.
  FX "echo out" (scelta dell'utente: code che continuano): col mixer interno ECHO/TAPE/REVERB stanno DOPO fader e
  crossfader (`Mixer::canali` → mandate → `Mixer::somma`; `Effetto::render(…, insert, mandate)`): abbassando il fader la
  traccia sparisce e le code svaniscono da sole; il ROLL resta prima del mixer (legato al fader). L'effetto non passa
  più da EQ/filtro del canale, non si sente in cuffia e non entra nel meter del canale (solo nel master), come le
  Beat FX dei mixer. Mixer esterno: come prima.
- **EDIT del campionatore** (12/12, richiesta dell'utente): MODIFICA › pad › EDIT = forma d'onda del suono con maniglie
  INIZIO/FINE (trascinare o toccare: si muove la più vicina), − / + 10 ms, ▶ tenuto, TUTTO, FATTO. Motore:
  `Campionatore::inizio/fine` (secondi, fine 0 = fino alla fine, almeno 5 ms), fine tagliata in dissolvenza, giro del
  loop tagliato con incrocio (la voce vecchia continua come coda). Il file non cambia: salvato col pad
  ("campionatore" = `id:modo:inizio:fine`), vale solo se torna lo stesso suono. Niente zoom con due dita.
- **Pulizia e debug generale** (12/12, richiesta dell'utente, voci tolte con il suo consenso): via Modo VELOCE/COMPATIBILE
  (v[12] resta vuoto nelle opzioni salvate), diagnostica lunga (schede viste, ingressi di Android, descrittori USB), riga
  REC delle opzioni, configurazione guidata X-Session (`PROCEDURA_XSESSION`: si usa la Configurazione completa), tono di
  prova, `battitoA`, `InArrivo`. Revisione di tutto il codice, corretti: griglia non rimandata ricaricando lo stesso brano
  (SYNC morto), deck bloccati in DVS se alla riapertura la scheda manca, REC fermato se l'uscita cambia frequenza (il
  WAV avrebbe la frequenza sbagliata), suoni del campionatore persi se salvati durante il ripristino, pacchetti USB troppo
  piccoli rifiutati. Lasciati (bassi o da decidere): SYNC con la guida in DVS usa il pitch del fader e non il vinile,
  3 s di silenzio dopo ogni distacco di un dispositivo audio, caricamento che ferma un deck messo in Play nel primo
  secondo, azzeramento delle code FX (~1,8 MB) in un blocco audio, click sostituendo un pad che suona.
- **Keylock fermo e i 5 punti lasciati** (12/12, l'utente: "il keylock si spegne e riaccende a ogni tocco del pitch e
  del loop"): in `Deck::render` il keylock restava solo con la velocità entro l'1% di quella di motore (ogni spostamento
  del pitch, anche le correzioni del SYNC, passava al suono diretto) → ora entro il 10%, trasposizione dalla velocità
  vera; il comando Loop riscalda il keylock (~120 ms di suono diretto) solo se la lettura anticipata attraversa la fine
  del loop (`loopToccaAnticipo`). Hot cue e salti continuano a riscaldarlo (inevitabile senza seek della libreria).
  Revisione: a un salto di pitch il tono sbandava (+8% → da −6% a +17% per ~0,1 s: la lettura anticipata saltava
  avanti). Ora l'anticipo (`anticipoKey_`) segue la velocità al max 2% (subito quando il keylock non si sente) e la
  trasposizione usa la velocità di lettura vera, media dei blocchi letti tra 0,3 e 0,8 × il ritardo fa (misurato,
  storia `velKey_`): ±8% di colpo → tono entro ±1,5%, ±16% entro ~10%. Play durante il primo secondo del caricamento:
  l'app lo tiene (`playInAttesa`) e lo manda quando il brano è nel deck. Tempo del vinile dentro l'escursione del pitch.
  Punti chiusi: DVS → `Deck::rapportoBase` = tempo del vinile (`rapportoDvs_`, lisciato 0,5 s, tenuto da fermo):
  SYNC di chi segue, BPM, tempo FX e fader seguono il vinile; spegnendo il DVS il deck resta a quel tempo. Distacco
  di un dispositivo audio: nei 3 s di attesa il motore gira muto (comandi non persi, brani a tempo). Linee di ritardo azzerate a pezzi (`Linea::daPulire`, 4096
  campioni a pezzo). Campionatore: sostituire/togliere un pad che suona = coda che sfuma (`Voce::tracciaCoda`).
- **Griglia magnetica e A TEMPO nel campionatore** (13/12, richiesta dell'utente): EDIT con la griglia del suono
  (BPM e primo battito dell'analisi, `StatoPad.primo`; righe ad almeno 12 dp: 1/4, 1/2, 1, 4… battiti, più chiare a
  inizio misura) e maniglie che si agganciano entro 10 dp (`agganciaGriglia`); tasto GRIGLIA (spento = taglio libero,
  non salvato); − / + con la griglia saltano alla riga accanto. Tasto A TEMPO per pad (scelta dell'utente: partenza +
  velocità, il tono cambia come col pitch): `Motore::tempoPerCampionatore` = deck con la griglia che suona da più tempo,
  il pad premuto aspetta la sua prossima battuta (`Voce::inAttesa`) e suona a `bpsDeck × 60 / bpm` (0,5…2×). Serve il
  BPM del suono (senza: suona libero). Salvato come 5° campo di "campionatore". Limiti: quantizza solo sul battito
  intero; lo spegnimento del loop è subito; niente keylock sui pad; la fase non si riallinea se il deck salta; il pad in
  attesa della battuta non si illumina; la griglia dell'EDIT è fissa (niente griglia variabile). Deck che si ferma: il
  tocco in attesa parte subito, il pad che suona tiene la sua velocità; la coda di ripartenza va alla stessa velocità.
- **Sezione MIDI per controller** (13/12, richiesta dell'utente): Opzioni › MIDI in 3 colonne: CONTROLLER (collegati con
  LED verde + quelli che hanno solo assegnazioni, tocco = scelto, `StatoMidi.scelto/collegati/controller`), LEARN /
  configurazione completa / Zomo; MAPPATURE = un file .txt per mappatura in `files/mappature` (`Piattaforma.leggiMappature/
  scriviMappatura`, quelle vecchie nella preferenza "mappature" passano ai file al primo avvio), SALVA = assegnazioni del
  controller scelto (+ quelle vecchie "per tutti"), CARICA e IMPORTA = sul controller scelto (sorgenti riportate a lui,
  tolte le sue e quelle "per tutti" sugli stessi controlli), AZZERA del controller; ASSEGNAZIONI del controller scelto
  a gruppi (`GRUPPI_MIDI`/`RIGHE_MIDI`). Muovendo un controllo (tasto premuto o manopola ≥ 3 passi, non il tremolio) si
  passa alla scheda del suo controller e la riga si evidenzia (`toccato`/`tocchi`).
  Poi (13/12, foto dell'utente: nomi tagliati): l'elenco ha solo i nomi corti (`nomeBreve`) con un pallino verde se
  assegnato, diviso in schede **DECK A · DECK B · COMUNI** (`schedaMidi`/`righeMidi`: nei deck trasporto, pitch e jog,
  hot cue, loop, effetti; in COMUNI mixer, cuffie, libreria, campionatore, shift, con A/B nel nome). Sopra un riquadro
  col comando scelto (toccato o mosso sul controller, resta finché non se ne sceglie un altro): nome, `descrizioneMidi`,
  controlli assegnati con ✕, tasto ASSEGNA (= LEARN di quel comando; toccare una riga non assegna più).
  Poi (13/12, richiesta dell'utente): in MAPPATURE si vedono solo i nomi; SALVA / CARICA / ESPORTA / ✕ / IMPORTA dietro
  il tasto ⚙; AZZERA accanto al titolo ASSEGNAZIONI; ogni azione chiede conferma (`Conferma`, Dialog). TOLTA la mappatura
  pronta Zomo (`PASSI_ZOMO`/`PROCEDURA_ZOMO`): le mappature le fa l'utente. LED: un controllo rimasto senza comando
  con la luce (tolto, azzerato, mappatura nuova) riceve lo spegnimento (`aggiornaMidi`).
  **Tipo del controllo dal segnale** (13/12, richiesta dell'utente): `tipoDaSegnale` (Midi.kt): nota = tasto; CC con lo
  stesso valore ripetuto = encoder (resta encoder); solo 0/127 = tasto; valori che cambiano = manopola / fader.
  `StatoMidi.tipi` (per sorgente assegnata; col LEARN si riconosce da capo), salvato con le assegnazioni come righe
  `tipo N0.36=TASTO` (anche nelle mappature/file). Nell'elenco a destra del comando "(tasto)" ecc. Comandi doppi uniti:
  CROSSFADER_MANOPOLA → CROSSFADER (encoder = passi), FX_SUCCESSIVO → FX_SCELTA (tasto = successivo, encoder = passi,
  manopola = posizione); LOOP_MANOPOLA "Loop lunghezza" e LIB_SCORRI/LIB_NAVIGA vanno con manopola, encoder o tasto.
  Le voci vecchie salvate si leggono (`AZIONI_VECCHIE`). Rischio: un fader che manda due volte lo stesso valore di
  fila verrebbe preso per encoder (si rifà col LEARN).
- **Timecode diverso per giradischi** (13/12, richiesta dell'utente: un disco Serato e uno Traktor): con il giradischi 2
  scelto, Opzioni › DVS mostra Timecode e Giri per ognuno (`StatoDvs.tipoB/giri45B`, ParDvs 8/9 → `timecode[1]`,
  salvati in v[8]/v[9]; i salvataggi vecchi copiano l'1). Test: assoluta con Serato sull'1 e Traktor sul 2.
- **Snellimento** (13/12, scelta dell'utente tra 5 proposte: fatti il 2 e il 5): tolta l'opzione Buffer 1×/2×/4× (il minimo
  resta 2 burst e il LatencyTuner cresce da solo; v[6] delle opzioni scritto 2 e non più letto). **Registro degli arresti**
  (`Arresti.kt`): errori Kotlin su file (`ultimo_arresto.txt`, gestore di Java che poi passa a quello di Android), crash
  nativi e ANR da `ApplicationExitInfo` (Android 11+, ultime 8 chiusure; del tombstone binario si tengono segnale, motivo
  e funzioni `djaaay`, `righeTombstone`). In Diagnostica (COPIA) e una volta all'avvio un messaggio ("arrestoVisto").
  Proposte NON fatte: campionatore col mixer esterno sempre su un canale, togliere il calcolo in anticipo, togliere le
  voci MIDI vecchie (FX_DRY_WET, FX_PARAM1/2, FX_TEMPO).
- **DVS preciso nello scratch, Punto 0, USB diretto con più margine** (13/12, prova dell'utente: lo scratch sposta
  l'attacco del vocale, l'assoluta parte a 18–20 s, crack anche senza DVS col collegamento diretto):
  - Soglia "disco fermo" (`Timecode.cpp`) 0,5–6,5% del segnale (prima 3–33%: l'ampiezza segue la velocità e i
    movimenti lenti dei cambi di verso venivano buttati) ma SOLO entro 0,25 s da un movimento; da fermo più a lungo
    la soglia alta (il rumore di fondo muoveva il disco fermo, trovato dalla revisione). Limite: trascinamenti
    lentissimi (< ~1/6 di velocità) più lunghi di 0,25 s si perdono ancora.
  - Lettura della posizione nello scratch: con il segnale che cresce e cala con la velocità la media dei picchi restava
    indietro e la posizione non si leggeva MAI durante lo scratch. Ora due letture del bit in parallelo (`Lettore`):
    com'è (xwax) e primario diviso il picco del secondario appena passato; vale la prima che trova il codice.
  - `Motore::leggiTimecode`: provato un "debito" della strada (blocchi d'ingresso ≠ d'uscita) e TOLTO: con pacchetti
    grandi (960 Oboe condiviso, uscita a 96) faceva ballare la velocità ±10%. La strada la sistema l'aggancio.
  - Aggancio continuo (`Deck::dvsPosizione`, relativa e assoluta): il deck segue la posizione letta + uno scarto
    (`scartoDvs_`, rifatto a hot cue, loop, puntina appoggiata, salto > 0,25 s); scarto lisciato ~0,1 s
    (`erroreDvs_`, i pacchetti lo fanno ballare) e recuperato in ~0,15 s, max 3% (test: velocità ferma entro 0,2% con
    pacchetti 960/96, 480/192, 48/192). In
    assoluta scarto 0 e salto al vinile anche accendendo il DVS e caricando un brano. Test (segnale realistico,
    pacchetti da 48 a caso, uscita 192): 10 s di scratch asimmetrico → prima ~120 ms di deriva, ora ~3–5 ms.
  - **Punto 0** (Opzioni › DVS, sotto Calibra/Azzera, per giradischi): puntina all'inizio del disco → quella posizione
    diventa l'inizio del brano (`Timecode::inizio`, ParDvs 10/11, salvato in v[10]/v[11]; Azzera lo toglie). Codifica
    Serato ricontrollata: un errore di lettura darebbe posizioni a caso, non uno scarto fisso; probabile che il disco
    dell'utente cominci a ~18 s (non verificabile senza il disco/manuale).
  - USB diretto: 6 URB per lato (prima 3: ~4 ms di margine, crack se Android ferma il thread), ritardo +~6 ms;
    diagnostica "uscita senza suono" = URB d'uscita arrivati più tardi del margine e "campioni per pacchetto"
    mandati/nominali. L'utente sentiva anche una qualità peggiore in diretto: RISOLTO con questa versione (conferma dell'utente 14/12,
    Flow 8). Prossima prova: DJ-Tech X10 (USB 1.1, 4 in + 4 out, 16 bit, 44,1/48 kHz) in DIRETTO con mixer esterno + DVS.
- **CUE come i CDJ** (13/12, scelte dell'utente): in play = torna al cue e si ferma; da fermo = nuovo cue lì (con Q
  sulla battuta più vicina, `CueGiu` a = 1), tenuto = ascolto, Play intanto = continua. **Auto cue**: alla prima griglia
  del brano caricato (deck mai mosso, fermo, non in DVS) cue e puntina vanno sulla prima battuta ≥ 0; il Play premuto
  durante il caricamento parte dopo la griglia. Luce CUE (schermo e LED, `luceCue`): fissa da fermo sul cue, lampeggia
  (250 ms, stessa fase su schermo e LED, `lampoCue`) da fermo altrove, spenta in play e in DVS. CUE premuto prima della griglia = niente auto cue (`cueToccato_`).
- **Filtro e SYNC** (13/12, l'utente: "giocando col filtro i brani si sfasano", SYNC acceso, tornano a tempo col filtro al
  centro): non era il SYNC ma il ritardo del filtro sul kick (passa-basso in fondo, Q 1,4: attacco +31 ms). Ora la
  risonanza c'è solo sopra ~1 kHz (`s.q` in Mixer.cpp, Butterworth sotto 200 Hz): attacco ≤ 2,7 ms (test).
- **SYNC "fase a richiesta"** (13/12, scelta dell'utente tra 4: come ora / tempo fisso fase libera / solo tempo / fase a
  richiesta): il tempo segue sempre la guida (pitch della guida subito × rapporto delle griglie lisciato ~1 s); la fase
  si allinea con un salto SOLO all'aggancio e con un tocco su SYNC già acceso (`ComandoDeck::Allinea`, `Cmd.ALLINEA` 12);
  SYNC tenuto (schermo: pressione lunga; MIDI ≥ 0,4 s) = spento. TOLTI: correzione continua della fase, riallineamento
  dopo Play / salto / fine scratch / salto della guida (con SLIP si rientra da soli). La richiesta aspetta che tutti e
  due suonino a motore; si annulla se chi segue suona in onda con la guida ferma. Limite: brani che cambiano tempo
  (mix) scivolano piano (test 120→126: 36 ms in 55 s) → un tocco su SYNC. Revisione: richiesta annullata anche con la
  guida col dito / in DVS / loop corto (chi segue in onda), griglia nuova col SYNC acceso = aggancio (si allinea al
  Play), tasto MIDI senza rilascio = ogni pressione è un tocco.
- **Kick che si perdono in SYNC + waveform a tempo** (13/12, prova dell'utente con due brani Papa Nugs, file solo nello
  scratchpad): "Back To School" riceveva una griglia VARIABILE falsa (nei break la ricerca perdeva/aggiungeva battute:
  fino a 200 ms fuori), quindi il SYNC inseguiva battute sbagliate. Ora `fissaSuiKick` (Analisi.cpp), prima del
  passaggio alla griglia variabile: a gruppi di 16 battute, se nei gruppi con kick la griglia fissa sta sui kick
  (mediana ≤ 8 ms) e nei gruppi senza kick le battute trovate non cadono su kick altrove (controtempi esclusi), la
  griglia resta fissa. File di analisi v9 (i brani si rianalizzano una volta). Risultati: Papa 132,0004 e 139,9997 fissi,
  kick entro 3 ms; Martinez e Toma invariati; il test "tempo che cambia del 3%" resta variabile. Il test sintetico col
  break di basso in levare passava anche prima (il caso vero non si riproduce in sintetico).
  Waveform: la scala segue il tempo del deck (`pxAlSecondo` diviso `1 + pitch`): un battito occupa la stessa larghezza
  sui due deck a tempo, waveform e griglia si "stirano" insieme.
- **Uscita dal loop a tempo in SYNC** (13/12) TOLTA il 16/12 (l'utente: "il loop si comporta sempre come fosse in slip"):
  il loop si spegne sempre come un loop normale (si continua da lì), anche col SYNC (lo SLIP rientra solo dopo lo scratch).
- **CUE sulla waveform** (13/12): riga bianca leggera con triangolino bianco in basso nel punto del CUE.
- **Filtro con risonanza** (13/12, scelta dell'utente: bozzo solo sopra i bassi; prima +6 dB, "troppo aggressivo" → +2 dB
  fisso): Q 1,13 con il taglio sopra 400 Hz, Butterworth sotto 200 Hz (kick sempre entro ~3 ms), raccordo in mezzo.
- **Scope e registrazione del segnale DVS** (14/12, foto dell'utente: Serato a puntini, MK2 con due anelli sfasati,
  "a velocità lentissima e nello scratch veloce perde la posizione pian piano"): lo scope prendeva un punto ogni 4
  campioni = sempre gli stessi 12 punti del ciclo Serato a 48 kHz (anello "tratteggiato", il segnale era buono): ora
  ogni 5. MK2: lo scope mostra la derivata, i due anelli sono i due livelli dei bit (normale). Per la deriva nello
  scratch serve il segnale vero: Opzioni › DVS › **Registra segnale 10 s** (`ParDvs.REGISTRA`,
  `Motore::registraTimecode`: il REC riceve l'ingresso grezzo del giradischi mostrato invece del master, WAV 16 bit in
  Musica/DVS, si ferma da solo). In attesa dei file Serato e MK2 dell'utente.
- **Fine brano** (14/12, richiesta dell'utente): finito suonando (motore, non dito né DVS) il deck torna al CUE
  (di solito la prima battuta, auto cue) e resta fermo lì (`Deck::render`, fine del brano).
  In DVS (`finitoDvs_`): finito col vinile che gira il deck resta fermo alla fine (anche muovendo il vinile); puntina
  alzata e rimessa giù (`dopoSilenzio`, > 0,2 s) → in relativa riparte dal CUE, in assoluta va dove dice il vinile.
  Hot cue / CUE / caricamento (`salta`) o DVS spento lo sbloccano.
- **Blocco alla chiusura** (14/12, registro dell'utente: "app bloccata", 20 s in `MainActivity.onDestroy` →
  `MidiInputPort.close`, Flow 8 in DIRETTO): le porte MIDI si chiudono in un thread a parte (`MidiUsb.chiudi`). Anche l'apertura (14/12, ANR in `openOutputPort` all'avvio): porte aperte in un thread a parte.
- **Passa-alto con volume compensato** (14/12, richiesta dell'utente, "si svuota troppo"; proposti +4 dB, scelti +2):
  sul lato HP il segnale filtrato sale da 0 dB (taglio a 150 Hz) a +2 dB (1 kHz e oltre), curva a S sulla frequenza in
  scala logaritmica, lisciato come le manopole (`Stato::compenso`). LP invariato. Se ancora vuoto: +3 dB (un numero).
- **EQ: taglio bassi/medi a 220 Hz** (13/12, l'utente: "toglie troppo anche sui medi"; prima 250, poi 180), sempre LR4 24 dB/ottava (12 dB scartato: kill meno netto e medi più toccati). Medi/alti a 2,5 kHz. L'analisi (waveform) resta a 250 Hz.
- **EQ "classico + kill in fondo"** (14/12, l'utente: "più musicale"; scelta tra classico / classico+kill / isolatore
  con manopola dolce / isolatore morbido): `BandaEQ` (Filtri.h, SVF di Simper) = BASSI mensola 70 Hz, MEDI campana 1 kHz
  (Q 0,5), ALTI mensola 13 kHz; manopola: centro 0 dB, destra +6 dB, sinistra fino a −26 dB (`dbEQ`, lineare in dB) e
  nell'ultimo 10% della corsa (`kZonaKill`, prima 6%) la banda dell'isolatore (220 Hz / 2,5 kHz) sfuma morbida
  (curva a S) fino al silenzio (`killEQ`).
  Coefficienti ogni 16 campioni raggiunti in linea retta mentre le manopole si muovono (la revisione ha trovato click a
  ogni bordo di blocco; test "manopola che salta senza click"). Costo con FTZ: < 1% di un core.
- **Traktor MK2 e canali del timecode** (14/12, l'utente: "Traktor MK2 va malissimo, Serato (CV02.5) meglio ma non benissimo"):
  il "Traktor" dell'app era il MK1 (2 kHz); l'MK2 è un altro formato (2500 Hz, codice da 110 bit, bit nei salti di
  livello del secondario). Aggiunto `kTraktorMk2` (parametri e lettura dalla versione di xwax di Mixxx, GPL; scelta
  "Traktor MK2" nelle opzioni, "Traktor" → "Traktor MK1"): velocità dalla derivata dei canali, bit dai salti tra picchi
  (e tra valli) del secondario, tabella a 64 bit (~22 MB, si costruisce solo se scelto). All'indietro si prova sia il
  bit invertito (Mixxx) sia no. Provato SOLO con un segnale sintetico (modello nostro): da provare col disco vero.
  Trovato anche: canale primario invertito rispetto a xwax per Serato/MixVibes/Traktor MK1 (senza Calibra la velocità
  si leggeva al contrario e la posizione mai). Ora come xwax, e in più i cavi invertiti si riconoscono da soli
  (−1 regolare per 1,5 s senza posizione → canali scambiati; non per l'MK2); non durante Calibra). Polarità invertita del MK1 solo in avanti (come xwax).
  Revisione: soglie "disco fermo" dell'MK2 sulla radice della derivata (cresce col quadrato della velocità: 0,2× era
  preso per fermo), incrocio letto prima del Savitzky-Golay (lettura sul picco vero), tabelle condivise dai due
  giradischi. Limite: la tabella MK2 (~160 ms, ~50 MB durante la costruzione) si fa sul thread dell'interfaccia.
- **Registrazioni del timecode dell'utente** (14/12, scratchpad `tc/a.wav` Serato, `tc/b.wav` MK2; NON nel repo): il disco
  Serato dell'utente è il **lato B** (xwax `serato_2b`: seme 0x8f3c6, prese 0x4f0d8, 922000 cicli) e l'app conosceva solo il
  lato A → posizione MAI letta (anche "perde la posizione pian piano": la deriva non veniva mai corretta). Aggiunto il tipo
  4 "Serato B" (`kSeratoB`; voci ora Serato A · Trak. MK1 · MixVibes · Trak. MK2 · Serato B). Sulla registrazione: lettura
  dei bit 1170/1170, posizione stabile (errore 0,008 ms). MK2 a velocità normale letto bene (b.wav, ~258 s). Segnale
  Serato debole (picchi ~−31 dBFS). Sotto ~0,1× (movimenti lentissimi) i bit non si leggono (né con soglie locali): la
  posizione torna appena il disco riprende velocità. Nel Serato vero anche il secondario porta il bit (la lettura
  "primario / secondario" non serve lì, innocua). Strumenti: scratchpad `strumenti/tcwav` e `strumenti/bit`.
- **Timecode: solo Serato e Traktor, variante da sola** (14/12, richiesta dell'utente; MixVibes tolto dalle opzioni, resta
  nel motore come tipo 2 per non cambiare gli indici): Opzioni › DVS › Timecode = **Serato · Traktor** (indice = tipo del
  motore 0 / 1; i salvataggi vecchi: 1 e 3 → Traktor, gli altri → Serato, `famigliaTimecode`). `impostaTipo` costruisce
  anche la tabella del gemello (`Timecode::gemello`: Serato A ↔ B, MK1 ↔ MK2). In `processa`: disco regolare (0,5…2×) per
  1,5 s senza posizione → all'indietro (non MK2) scambia i canali come prima, altrimenti passa al gemello (`tipo_`, dal
  blocco dopo). Riscegliendo la stessa famiglia resta la variante trovata. Sulle registrazioni dell'utente: Serato → lato
  B a 3,8 s, Traktor → MK2 a 2,4 s. Revisione: col disco giusto ma i bit illeggibili il Traktor saltava di continuo
  tra 2000 e 2500 Hz (velocità ±25%) → la variante cambia al massimo 2 volte per partenza (azzerato da fermo > 0,5 s) e
  mai più dopo una posizione letta (`varianteTrovata_`, finché non si sceglie l'altra famiglia); cambio con
  compare_exchange (vince la scelta dell'utente); al cambio di tipo si azzera lo stato MK2 e niente salto di fase. Limite: un disco all'indietro > 1,5 s senza posizione scambia i canali (si rimettono
  appena si suona in avanti).
  POI (14/12, richiesta dell'utente): **Traktor = solo MK2** (tipo 3 del motore, `TIPO_MOTORE_TIMECODE` = 0 / 3;
  MK1 tolto dal riconoscimento, resta nel motore come tipo 1); il riconoscimento automatico vale solo per Serato A ↔ B.
- **Chiavetta USB nella libreria** (13/12, richiesta dell'utente): MediaStore legge già tutti i volumi; ora ogni brano
  ha `Brano.archivio` (VOLUME_NAME di MediaStore se non è il principale; "" = telefono) e `nomeArchivio` (descrizione
  da `StorageManager`, Android 11+; altrimenti "Archivio esterno"). Scheda Cartelle: una riga per volume (anche scheda SD), dentro si naviga per cartelle (`sottocartelle`, ◂ = su di una);
  la ricerca dentro la chiavetta guarda anche le sottocartelle. Da provare sul telefono (Android 10+, chiavetta FAT32/exFAT).
- **DVS: tempo dell'app e SLIP** (14/12, richiesta dell'utente: "col DVS lo slip deve restare, il tempo lo dà l'app;
  il vinile solo se lo scelgo"): Opzioni › DVS › **Tempo App / Vinile** (`Deck::tempoVinile`, ParDvs 13, v[12]; di base
  App). App: velocità = vinile × tempo del deck (pitch o SYNC; giradischi a 0% = 1×), posizione seguita sugli spostamenti
  del vinile scalati (`vinileApp_`), in assoluta solo la puntina appoggiata porta al punto del vinile; SYNC (tempo e
  tocco per la fase, `Deck::costante`) funziona anche col deck in DVS che gira regolare. Vinile = come prima (fader che
  mostra il tempo del vinile); passando ad App il fader dei deck in DVS torna a 0. SLIP col DVS: vinile regolare da 0,2 s
  che cambia velocità (> 15%, letta senza media) = ombra; tornato come prima per 20 ms = rientro con incrocio a potenza costante di
  25 ms (anche per lo SLIP col dito; prima 0,15 s + media lenta e salto di 2 ms: "troppo lento e netto", l'utente); regolare a un'altra velocità o fermo per
  1,5 s = l'ombra si chiude; puntina alzata la annulla; niente SLIP in assoluta senza protezione al tempo del vinile.
  Revisione: scarto in assoluta, click al rientro a deck non in Play, cambio d'opzione col DVS acceso, ombra eterna.
  Limiti: al tempo dell'app la deriva del giradischi (pitch non a 0%) non si vede nei BPM / SYNC; in assoluta, con il
  pitch ≠ 0, il punto del brano si stacca da quello stampato sul vinile.
- **Sei richieste del 15/12**:
  - Filtro verso HP con medi/alti in kill "gracchiava": il taglio saltava a ogni blocco. Ora taglio lisciato in scala
    logaritmica e coefficienti del filtro a ogni campione mentre si muove (`FiltroSVF::copiaCoefficienti`); test −87 dB.
  - Hot cue **3** (prima 4): HOT_CUE_4 tolto (nelle mappature salvate si ignora).
  - Campionatore: lasciando TIENI o ripremendo LOOP sfumata morbida ~60–90 ms (`Voce::rilascio`); FERMA resta 8 ms.
  - SLIP: linea verde sulla waveform dove sarebbe il brano (`Deck::ombraSecondi`, stato[37/38]; nel loop gira nel loop).
  - REVERB "come RMX-1000" (non impasta): coda senza bassi (due passa-alto a 650 Hz), più brillante (DAMP a metà = 8 kHz),
    si abbassa sui colpi della traccia (fino a −6 dB rispetto alla media di 1 s).
  - **FX: tasti A e B, knob unici** (15/12, scelte dell'utente dopo una prima versione "una sola unità con MASTER", tolta):
    ogni effetto ha i tasti **A** e **B** sotto il suo trackpad (indipendenti: anche su tutti e due; tocco = acceso/spento,
    tenuto = finché premuto, `fxTasto`; MIDI: i tasti FX per deck come prima) e UN solo paio di knob per A e B: il
    trackpad regola soltanto (non accende più, niente HOLD col secondo dito), `fxKnob`/`fxTipo` scrivono nello StatoFx di
    tutti e due i deck e nelle due unità del motore (`fxTutti`). MIDI FX_ECHO_1…FX_ROLL_2 = comandi COMUNI (perDeck
    false: quelli salvati col deck B diventano del deck A). Niente MASTER (motore `effetto[2]`, tolto).
- **Riverbero, fine brano, hot cue tenuto** (15/12, richieste dell'utente):
  - REVERB: l'abbassamento sui colpi (ducking) cala col dry/wet: profondità 0,5 × (1 − manopola), in fondo niente "pump".
  - Fine brano: torna a **0:00** (non al CUE) e resta fermo; in DVS relativa la puntina rimessa giù riparte da 0:00.
  - **Hot cue come CUE dei CDJ**: da fermo (o mentre si tiene CUE / un altro hot cue) tenuto = suona, lasciato = torna al
    punto e si ferma, Play intanto = continua; in play = salta e continua. Motore `HotCueGiu/HotCueSu` (b = numero),
    `anteprimaDa_` (−1 CUE) e `ritorno_`; stato[39/40] = `inAnteprima`. Schermo: pressione = ascolto, tocco = salto
    (`hotCueTocco`, solo se non era un ascolto), tenuto a lungo = cancella solo se non suona (`hotCueTieni`). In DVS niente
    ascolto (salto). Luce del Play (schermo e LED, `lucePlay`): lampeggia mentre si ascolta tenendo il tasto, fissa in play.
    Revisione: tasto MIDI senza rilascio = salto; tasto che sparisce mentre è premuto = rilascio (`Tasto`, anche CUE); DVS
    acceso durante l'ascolto = niente salto al rilascio. Limiti: a deck fermo sullo schermo l'hot cue non si cancella
    (tenerlo = ascolto: si cancella in play o con SHIFT); due tasti tenuti insieme: il primo lasciato ferma.
- **CUE e hot cue senza click** (15/12, richiesta dell'utente): partendo dal silenzio il suono sale in 1 ms (attacco quasi
  istantaneo, scelta dell'utente), lasciando il tasto (o CUE in play) sfuma in 8 ms prima di fermarsi e saltare
  (`Deck::fermaSfumando`/`completaFerma`, `inviluppo_` applicato anche al keylock). Play durante la sfumata = riparte dal
  punto con la dissolvenza del salto. Revisione: niente azzeramento se il deck suona col dito/frenata/DVS (`muto()`),
  griglia/SYNC/cue durante la sfumata non la interrompono. Limite: per 8 ms il deck risulta ancora in play.
- **Filtro "da mixer professionale"** (15/12, l'utente: "a ore 3 e ore 9 arriva troppo in fretta agli estremi", vuole
  energia sempre presente e niente risonanza fastidiosa): curva lenta (LP 20000·0,006^(q²), HP 20·250^(q^1,8)): a ore 3
  ~3 kHz / ~180 Hz, la parte drastica in fondo; estremi LP 120 Hz (prima 60) e HP 5 kHz (prima 8); compenso anche sul LP
  (+1 dB da 3 kHz a 500 Hz, curva a S); pendenza 12 dB/ottava e risonanza (+2 dB) invariate. Numeri scelti a orecchio
  (stile Pioneer/Reloop), da ritoccare dopo la prova.
- **REVERB "stanza → ampia" a due piastre** (15/12, scelte dell'utente dopo le prove audio sul suo brano, scratchpad
  `demo_rev/`; la prima versione "una piastra che cambia" non gli è piaciuta): due piastre di Dattorro FISSE (`Piastra`
  in Effetti.h: la grandezza non può cambiare mentre suona senza far scivolare il tono). `stanza_`: grandezza 0,6, RT60
  0,5 s, pre-ritardo 3 ms, bassi tolti da 300 Hz, smorzamento 7 kHz, prime riflessioni fino a 33 ms. `ampia_`: grandezza
  1,4, RT60 2,2 s, 25 ms, bassi tolti da 1 kHz ("meno alta" del primo arioso a 1,5 kHz), 12 kHz. Knob 2 (Y, lisciato 50 ms)
  sfuma a potenza costante l'ENTRATA dall'una all'altra: le code già partite finiscono da sole. Livello a manopola 0,6:
  coda ~−9…−12 dB sotto la traccia. Tutto bagnato: resta sempre 0,2 di traccia (`kSeccoMinRev`, se un altro effetto
  acceso non chiede meno). Ducking 0 da manopola 0,8. DAMP (MIDI) = ±1 ottava. Revisione: tetto che calava col RT60
  corto tagliando la coda ampia (ora sempre il più lungo). Lasciato: svuota del reverb ~1 MB in un blocco a 96 kHz.
- **Scratch lento e spin veloce** (16/12, l'utente: "girando piano il disco sul display il suono trema; col timecode
  click e crack; negli scratch aggressivi e nel backspin perde la posizione e a volte si ferma"):
  - Dito: il bersaglio arrivava al punto del dito prima del tocco dopo e si fermava (vai-fermati-vai a 120 Hz: ±3%,
    cali del 37% coi tocchi irregolari) → durata del bersaglio 1,6 × l'intervallo tra i tocchi (~4 ms di ritardo in più).
  - Timecode lento: soglia "fermo" sempre quella bassa (niente più zona morta dopo 0,25 s di sosta: il deck restava fermo
    ~1 s e poi ripartiva con un salto); il rumore lo ferma la **coerenza dell'angolo** (`cohRe_/cohIm_/cohMag_`, ~5 ms:
    il disco che gira fa avanzare l'angolo sempre nello stesso verso), il ronzio di rete la **forma** (`z2*`, ~10 ms: una
    riga, non un cerchio) e i passi di oltre ¼ di giro a disco lento (`salto`). Scratch a 0,15× col rumore: errore
    60% → 21% (gli scatti al contrario ai cambi di verso).
  - Spin veloce: oltre ~7× il Traktor MK2 supera mezzo giro di fase per campione a 48 kHz (leggeva al contrario: −8× →
    deck fuori di 0,56 s per sempre). Ora il passo di fase si sceglie vicino a quello previsto dalla velocità (`previsto`)
    e nei buchi del segnale a disco veloce si tiene la velocità (`omega1_`); letto fino a ~14× (test −12×), dopo il
    backspin −8× il deck resta a ~36 ms. Serato già buono (portante 1 kHz). Il "si ferma" non riprodotto.
  Revisione: col disco fermo un ronzio sfasato tra i canali o il rumble (rumore a bassa frequenza diverso sui canali)
  giravano come un disco lentissimo → fermo da > 0,25 s soglia di nuovo più alta, ma per il Serato 6,5% invece di 16,5%
  (trascinamenti lenti dopo una sosta letti da ~0,07×; MK2 come prima); `ampRif_` si aggiorna solo col disco a 0,5…2×
  (un ronzio fisso lo tirava giù col tempo, già prima); buco del segnale a disco veloce (> 1 rad/campione) = velocità
  tenuta che cala in ~75 ms (la lettura riparte dal verso giusto, puntina alzata = si ferma). Limiti: MK2 oltre ~9× non
  provato su segnale vero (filtri della scheda); nei primi 0,25 s dopo un movimento resta la soglia bassa.
  Tutto provato SOLO su segnali sintetici (strumenti nello scratchpad `lento/` e `cmp/`).
- **Suono a velocità lenta, dito lento, fine brano in DVS** (16/12, l'utente: "i trascinamenti lenti fanno schifo, djay
  sembra un vinile vero", anche col timecode; "a fine brano col DVS torni all'inizio e resti fermo"):
  - Lettura a banda limitata (`leggiSinc`, Deck.cpp: sinc a 32 punti, Kaiser β 6,5, taglio 0,44, 256 fasi) al posto
    dell'Hermite fino a 1,13× (oltre resta la media dei punti; niente cambi di filtro attorno a 1× col SYNC): l'Hermite lasciava le immagini degli acuti (16 kHz trascinato a 0,5× → −1,5 dB, a 0,05× → −12 dB:
    suono metallico); ora −76…−85 dB. Costo +0,3% di un core (server). A velocità normale gli acuti oltre 18 kHz calano un po' (−4 dB a 19 kHz).
  - Dito: lo schermo dà la posizione a scatti di pixel col rumore (a 0,1× ~½ pixel per fotogramma): velocità del dito
    stimata (~40 ms, picco tenuto 0,5 s) e bersaglio in due passa-basso con taglio (2 + 15·v)/(1 − v/1,2) Hz, niente sopra
    1,2× (e niente anche con due tocchi di fila oltre 0,6×: uno scratch che parte da fermo non viene frenato). Simulato
    (522 px/s, scatti di 1 px, rumore 0,3 px): tremolio a 0,1× 35% → 7%, a 0,5–1× ~9% come prima; scratch veloci
    invariati (ritardo 19 ms); avanti-indietro lento (0,3×) ~40 ms più in ritardo. Revisione: da lento (0,1×) a
    1,5× di colpo la velocità sale per un attimo a ~2,3× (recupera il ritardo del filtro): lasciato.
  - DVS: finito il brano col vinile che gira il deck torna a 0:00 e resta fermo; puntina rimessa giù = riparte (relativa
    da 0:00, assoluta dove dice il vinile; in assoluta i salti della puntina senza silenzio non lo sbloccano).
  - Registrazioni Serato dell'utente (scratchpad `tc2/1-4.wav`, NON nel repo; segnale debole: picco −30 dBFS, fondo −79):
    fermo = 0 (niente movimenti col rumore); lenti 0,03–0,07× letti fluidi (±2–5% su 20 ms); scratch: la posizione
    riletta dopo combacia con la velocità entro ~10 ms; backspin a −3,5× velocità giusta, i salti di ~2 s erano la
    puntina che salta un solco (1 giro = 1,8 s; conteggio dei cicli del segnale). Strumenti: `strumenti/tcpos`, `tcvel`.
- **Griglia fuori dai pad** (19/12, richiesta dell'utente: la usa poco): tolta la scheda GRIGLIA dei pad (ora HOT CUE · LOOP); **tocco lungo sul BPM** di un deck nella barra alta apre un pannello piccolo (`StatoApp.grigliaDeck`, `PannelloGriglia` in SchermataDJ.kt) con ◀ ▶ ±5 ms, QUI (tenuto = torna all'analisi), ÷2, ×2; un tocco fuori lo chiude. Da provare sul telefono (gesto).
- **Waveform, colori pieni** (28/12, scelta dell'utente: "troppo in trasparenza rispetto al bianco"): medi nel colore pieno del deck, bassi più vivi, bianco (alti) alto 0,47 invece di 0,7.
- **BEAT ECHO, cambio di tempo morbido** (27/12, richiesta dell'utente: niente suono di passaggio): un salto di tempo (> 2%) non fa più scivolare il ritardo, sfuma in 150 ms a potenza costante dalla distanza vecchia alla nuova; i piccoli cambi (pitch del deck) scivolano come prima. TAPE ECHO invariato (lì lo scivolamento è voluto).
- **Q a mezzo colpo** (27/12, scelta dell'utente dopo pro/contro): hot cue nuovi e CUE da fermo sul mezzo colpo più vicino (fisso, niente opzione). Salto in play: hot cue su un colpo intero = fase contata dai colpi (come prima); a metà colpo = dai mezzi (premendo sul colpo il ritmo si sposta di mezzo). Loop, Slip Roll e auto cue invariati.
- **AUTOGAIN** (27/12, richiesta dell'utente): Opzioni › Generale › VOLUME, spento di base (`Opzioni.autogain`, v[14]). `guadagnoAutomatico` (Analisi.cpp): RMS a finestre di 0,4 s (senza silenzi né parti oltre 10 dB sotto la media) portato a −9 dBFS (28/12, l'utente: "non deve incidere sul volume finale"; prima −12), ±12 dB, picco mai oltre 0 dBFS (28/12, l'utente: "senza distorsioni"; prima +3 dB): chi ha picchi già a fondo scala non si alza. La misura è RMS, non LUFS. Si calcola a fine decodifica (`concludi`, niente cambio del file di analisi), salvato per brano (preferenza "volumi9"); `Motore::volumeAuto` scala il deck prima di FX e mixer (ParDeck 8, lisciato 1 s). Il campionatore è escluso. Al primo caricamento, se si fa Play subito, il volume si assesta a fine decodifica.
- **SLIP ROLL sempre sulla griglia** (27/12, richiesta dell'utente, indipendente da Q): il pezzo finisce sulla suddivisione (lunga quanto il roll; 1/1 = battito) più vicina al tocco; in ritardo si entra dentro il giro, in anticipo si aspetta (tocco e rilascio prima = niente). Motore → `Effetto::battutaQui` a ogni blocco (`Deck::aTempo`: a motore o DVS regolare, anche Tempo vinile). Senza griglia, da fermo o col dito: subito. Loop che non arriva alla suddivisione: parte dopo 0,6 giri.
- **REVERB, passaggio fluido** (27/12, richiesta dell'utente): le due piastre ricevono sempre tutto il suono e la Y sfuma l'USCITA (prima l'entrata): girando cambia subito anche la coda già partita. Volumi avvicinati (stanza 1,3 → 0,9, ampia 1,0 → 1,8: sul segnale di prova la distanza passa da 11 a 8 dB; di più e lavorerebbe il tetto). `picco` conta anche la piastra muta (prima la coda ampia si cancellava). Da provare a orecchio.
- **Waveform precise** (27/12, l'utente: a scatti, transienti poco chiari; layout nuovo proposto in bozza e rifiutato): prima una colonna sola ogni 2 px (le altre saltate: l'onda "friggeva" scorrendo). Ora ogni barra = una colonna dell'analisi (picco), larga 1–2 px, scorre di frazioni di pixel (`drawLines` nativo invece di tre `Path`); altezze potenza 1,6; bassi e medi con coda di 12 ms (attacco netto). Motore e file di analisi invariati. Da provare sul telefono (fluidità).
- **Spia LIM** (19/12, richiesta dell'utente): sotto i meter del MASTER (tablet e telefono) la scritta LIM diventa rossa
  quando il limitatore del master abbassa il volume (`Mixer::limita` = guadagno minimo del blocco, stato[41] < 0,98).
  Col mixer esterno non c'è (niente limitatore, la sezione mixer sparisce).
- **Lista del 16/12 fatta** (19/12, "parti"):
  - Filtro un'ora prima: `quanto` → √quanto (manopola da 270°: ore 2 = 0,43 → 0,66 = la vecchia ore 3), quindi HP
    20·250^(q^0,9), LP 20000·0,006^q; stessi estremi e compenso. Risonanza Q 1,6 sopra 400 Hz (≈ +4 dB sul taglio,
    prima 1,13 = +2 dB), Butterworth sotto 200 Hz come prima.
  - Dry/wet di ECHO / TAPE / REVERB: tabella dell'effetto come prima (0·20·50·100·100%), ma la traccia resta sempre
    piena (in fondo = la vecchia 85%); tolti l'abbassamento della traccia per questi tre e `kSeccoMinRev`. ROLL invariato.
    Con Q 1,6 + compenso il filtro alza un po' il volume: la spia LIM può accendersi di più.
  - **TAPE ECHO** (ex TAPE, `kDub`): ripetizioni nel giro passa-alto 120 Hz e passa-basso 3,5 kHz (scure), wow 0,5 Hz
    ±0,3% + flutter 6,5 Hz ±0,05% come velocità (scarto fisso del ritardo, uguale a ogni tempo), saturazione come
    prima; knob come prima (QUANTITÀ = livello + feedback, TEMPO 10…1000 ms).
  - **SLIP ROLL** (ex DUB ROLL): tenuto ripete, lasciato sfuma in 10 ms a coseno rialzato (`livelloRoll`) e si sente il brano dove è arrivato (il deck
    scorre sotto); tolti consumo a giro e filtri della coda. Knob DRY/WET · TONO ±12 st + barra **LUNGHEZZA**
    1/32…1/1 (`DescrizioneFx.voci`, `scelta[3]`, di base 1/2) sotto il trackpad quando il roll è scelto (con gli altri
    lo spazio resta, invisibile); MIDI `FX_TEMPO` = lunghezza dello Slip Roll (comando comune, qualunque effetto sia scelto).
- **Libreria: posizione e brani usati** (28/12, richiesta dell'utente): ogni elenco (scheda / cartella / ricerca)
  ricorda lo scorrimento (`StatoApp.libListe`); col controller si sposta solo quando cambia la riga scelta
  (`libSeguita`). Brani **suonati** (almeno 1 s in play, non solo caricati né ascoltati col CUE; DVS col vinile in avanti) più
  scuri fino alla chiusura dell'app (`StatoApp.usati`, non salvato). Da provare sul telefono.
- **Slip Roll morbido e tempo rosso** (28/12, richiesta dell'utente): lasciato lo Slip Roll il loop sfuma in 40 ms
  (prima 10; l'utente: "appena appena, solo per togliere i click") e la traccia tolta dal dry/wet rientra intanto. Negli ultimi 30 s il tempo che manca (barra alta) è rosso e
  lampeggia (250 ms, come CUE). Da provare a orecchio e sul telefono.
- **Slip Roll, click a ogni giro** (28/12, l'utente): la dissolvenza al giro leggeva oltre la fine del pezzo (il colpo
  seguente, troncato). Ora comincia PRIMA della fine: la voce nuova parte dalla posizione negativa (audio prima del
  pezzo) e la vecchia finisce sul bordo; oltre la fine (tono poco su, al contrario) si legge a specchio. Test: ai giri non si sente il colpo dopo il pezzo. Da provare a orecchio.
- **Rilettura di tutta l'app** (28/12, richiesta dell'utente: bug e ottimizzazioni; le idee per l'uso solo PROPOSTE):
  - Motore, dimostrati da test che prima fallivano (`testRevisioneGenerale`): brano nuovo fermo a 0:00 in DVS dopo la
    fine del vecchio (`finitoDvs_`); con KEY un pezzetto del brano vecchio al Play di quello nuovo; SLIP ROLL tenuto oltre
    ~6 s e ripremuto subito = audio vecchio (la cattura ora continua: salta il pezzo protetto e prima ne copia l'ultimo
    tratto lì dopo, quindi il pezzo è sempre intero; `catturati_` parte da `cattura`, non da 0: con 0 l'ancora
    andava sotto zero e l'app si chiudeva, trovato dalla revisione); EQ sbagliato dopo un cambio di frequenza d'uscita.
  - Campionatore: stessa lettura dei deck (`Lettura.h`, prima lineare: acuti spenti; `giro` = loop intero).
  - REC: WAV valido ogni 5 s e, se l'app muore, il file torna visibile al riavvio (`Registrazione.recupera`).
  - Uscita: anello del calcolo in anticipo sempre più grande dell'obiettivo; riapertura anche per errori non "Disconnected".
  - App: disco che sparisce mentre è toccato = rilascio (`try/finally`); pad: vale l'ultimo suono scelto, TOGLI annulla il
    caricamento; REC durante "Registra segnale" la chiude; cambiare escursione non spegne il SYNC; cartelle USB omonime.
  - Fluidità: meter, luci CUE/Play e tempo che manca non ricompongono più i pannelli a ogni fotogramma, panoramica e solchi
    del disco in cache.
  - Test completi veloci: divisi in gruppi paralleli (ASan/UBSan) con uno script nello scratchpad (`rev/tutti.sh`).
- **Cinque migliorie scelte dall'utente** (28/12, proposte 1, 3, 5, 6, 8 della rilettura):
  - **Hot cue e CUE per brano** (preferenza `cue:<chiave>` = "cue;1;2;3"): al caricamento tornano, con la puntina sul CUE
    (`IMPOSTA_CUE` + `VAI`; niente auto cue; in DVS la puntina non si sposta). Il CUE si salva solo se l'ha messo l'utente
    (`cueMosso`), non l'auto cue. Si riscrive solo il campo cambiato (stesso brano sui due deck). Play durante il
    caricamento aspetta che il punto del CUE sia decodificato.
  - **Ordine della libreria** Titolo · Artista · BPM accanto alla ricerca (tocco ▲, ancora ▼, ancora com'era), uno per
    scheda (`StatoApp.libOrdine`, `ordinati`); senza BPM (mai analizzati) o artista in fondo.
  - **Playlist** (preferenza "playlist"): + accanto a ogni brano, − dentro la playlist, ✕ elimina con conferma. Voci
    ritrovate per id o per misura + durata + titolo (id nuovi della chiavetta). Mancano: rinomina e riordino a mano.
  - **Hot cue: doppio tocco a deck fermo = cancella** (solo schermo, entro 0,3 s, con avviso; `ultimoAscolto`); prima un
    tasto ✕ accanto, tolto dall'utente. Tenuto in play cancella come prima.
  - **Pitch bend e jog col SYNC**: `Deck::spinta` (ParDeck 9) moltiplica la velocità in `rapportoMotore`, non nel tempo
    dichiarato (`rapportoBase`): chi segue non imita la spinta della guida, BPM e tempo FX non ballano; la fase resta spostata.
  - Test Kotlin anche in locale (senza Android): `revagente2/prova.sh` nello scratchpad (compilatore Kotlin 2.1.0 e Compose
    desktop da Maven Central, stub di Uri e Robolectric): `ControlloreTest` in ~10 s.
- **FILTRO FX unico** (28/12, scelta dell'utente: una barra sola per tutti gli effetti e i due deck, non una per effetto):
  barra sotto i trackpad a sinistra (a destra la LUNGHEZZA dello SLIP ROLL, quando è scelto), sempre lì. Centro =
  spento (suono identico), destra = effetti solo da quella frequenza in su (120 Hz…6 kHz), sinistra = solo in giù
  (10 kHz…120 Hz), doppio tocco = centro (`StatoApp.filtroFx` −1…+1, `hzFiltroFx`; al motore va in Hz col segno, ParFx 7).
  Motore: `Effetto::FiltroFx` (crossover LR4, 24 dB/ottava) sull'uscita degli effetti, quindi agisce anche sulle code già
  partite; per lo SLIP ROLL la traccia fuori dalla zona resta piena anche col dry/wet in fondo (cassa vera sotto il
  roll) e, mentre suona, fa lo stesso giro di fase del filtro (`traccia`: senza, buco fino a −25 dB attorno al taglio,
  trovato dalla revisione; cassa in ritardo ≤ 4 ms coi tagli più bassi). MIDI: `FX_FILTRO` (comune, manopola o encoder). Non salvato: riparte dal centro. Verso sinistra il riverbero quasi
  sparisce (non ha bassi di suo). Da provare a orecchio e sul telefono.
- **Telefono in una pagina** (28/12, disegno scelto dall'utente dopo 11 bozze; `ui/Telefono.kt`): niente viste (`StatoApp.vista`
  tolta) e niente dischi. Al centro due onde in piedi (`OndaVerticale`: stesso disegno di quella sdraiata, girato e nel deck A
  specchiato), lo scratch si fa lì: giù = avanti, 1:1 con l'onda × sensibilità piatto; un terzo dei secondi dell'onda sdraiata
  (`kZoomInPiedi`). Due dita = zoom solo a deck fermo (in play il primo dito fermerebbe il brano); alzato un dito, l'onda passa
  all'altro. Panoramica sul bordo esterno, ora nel colore del deck con gli hot cue e la posizione bianca (anche tablet).
  Accanto a ogni onda il mixer del canale; all'esterno il deck: scritte KEY · SLIP · Q · DVS, CUE/Play/SYNC/cuffia, hot cue,
  loop, 4 pad del campionatore (A 1–4, B 5–8), scritte BEAT · TAPE · VERB · ROLL (gli FX di QUEL deck: qui sono finiti i tasti A e B),
  pitch con STOP (A) / EDIT (B) del campionatore. In basso i 4 trackpad col nome piccolo dentro (toccati: i valori), SLIP ROLL con
  ◀ 1/2 ▶ dentro; in mezzo LIM, FILTRO FX (manopola), curva, crossfader. DVS = finestrella REC · OPZIONI (`StatoApp.menuDvs`).
  Volume master in Opzioni › Audio. Mixer esterno: solo i meter e FILTRO FX. One Deck: un'onda e il campionatore a destra (con la
  sua cuffia). Menu/EDIT del pad sopra tutta la pagina (`FinestraPad`), col volume dei pad. Revisione: EDIT senza uscita in One
  Deck, pizzico in play, cuffia B in One Deck, master nascosto con la scheda esterna scollegata, tocchi che passavano sotto la
  barra LEARN e il numero del roll. Test dei gesti in `SchermateTest`. Da provare sul telefono (scratch, comodità).
- **Onde più dettagliate, lettera in trasparenza, finestra dello zoom** (29/12, richieste dell'utente: "tipo djay pro"):
  - Analisi a **5 fasce** (`Waveform::kFasce`, tagli 150 / 600 / 2500 / 7000 Hz, prima 3 come l'EQ); file di analisi **v10** (i brani
    si rianalizzano una volta; analisi 270 → 434 ms su 5 min, server). Disegno (`disegnaOnda`): fasce una sull'altra, ognuna in 3
    toni (creste chiare, valli scure entro ±15 ms = la grana del suono) con il bordo più scuro; tolta la coda di 12 ms. L'onda si disegna una volta a pezzi di 256 colonne
    (`PezziOnda`, bitmap) che poi scorrono: ridisegnarla a righe erano ~11.000 linee a fotogramma. Solo i colori
    del deck, chiari solo i piatti (l'utente non vuole che prevalga il bianco). Provato su 4 brani veri (scratchpad `onda/`).
    Panoramica con una colonna per riga (prima ≤ 256 per tutto il brano) e più stacco.
  - Lettera A / B senza riquadro, bianca al 50%, con una freccina: tocco = `FinestraZoom` di fianco alle onde (cursore logaritmico,
    − / +, secondi visibili; `StatoApp.zoomDeck`). Lo zoom si salva (v[15] delle opzioni) chiudendola; un solo zoom per i due deck.
- Neural Mix (separazione voce/batteria/basso/strumenti, 12/12): proposto con Demucs al caricamento (ONNX Runtime,
  modello da scaricare); l'utente ha detto NO, lascia stare.
- Analisi in sottofondo di tutta la libreria (11/12): valutata (pro: BPM di tutti i brani subito; contro: batteria,
  tempo alla prima volta, rianalisi a ogni cambio dell'algoritmo). L'utente ha scelto di NO: resta l'analisi al caricamento.
- iOS valutato (28/10): fattibile (motore C++ riusabile, UI con Compose Multiplatform), ma con Apple ID gratuito la
  firma scade ogni 7 giorni (o 99 €/anno). L'utente ha deciso: **per ora resta solo Android**.
- Prossimo: prova vera dell'utente (MIDI con l'X-Session, DVS con scheda USB), poi pre-ascolto in cuffia
  (scheda multicanale), playlist.

## Da ricordare (scelte tecniche)

- **`Sessione`** (object, vive quanto il processo come il motore nativo) tiene StatoApp, Controllore e piattaforma:
  riaprendo l'app la schermata ritrova i brani caricati (prima ripartiva vuota e i dischi muovevano brani
  "invisibili" rimasti nel motore). Chiudendo (isFinishing) `Controllore.chiusura()` ferma deck/campionatore/FX;
  riaprendo `riapertura()` riapre pre-ascolto e ingresso DVS. Permessi chiesti alla MainActivity aperta (WeakReference).

- Il thread dell'interfaccia deve chiamare `Deck::raccogliTracceVecchie()` (es. a ogni frame): libera i brani sostituiti.
- Quando si collega il motore vero al JNI, `Motore::prepara()` va chiamato solo con il flusso fermo (apri/riapri).
- Chiudere Oboe tenendo il mutex mentre arriva un `onErrorAfterClose` potrebbe in teoria bloccarsi: caso rarissimo
  (scollegamento del dispositivo nello stesso istante della chiusura), da rivedere se capita. (L'ingresso DVS usa try_lock.)
- DVS a schermo spento: Android silenzia l'ingresso delle app in background; servirebbe il servizio in primo piano
  di tipo "microphone" (ora solo mediaPlayback). Lo schermo resta acceso durante l'uso, quindi per ora va bene.
