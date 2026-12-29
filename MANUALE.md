# DVS — Manuale d'uso

DVS è un'app DJ per telefono Android (pensata per il Pixel, **in orizzontale**): due deck che suonano i tuoi file
(mp3, wav, m4a, flac…), scratch col dito, mixer, crossfader, SYNC, hot cue, loop, effetti, campionatore, controller
MIDI e vinili timecode (Serato e Traktor MK2).

Non c'è streaming (Spotify ecc.): suona solo i file che hai nel telefono o su una chiavetta USB.

> **Nota onesta.** Alcune parti (controller MIDI, vinili timecode, schede audio USB) sono state provate con segnali
> di prova e con le tue registrazioni, non con ogni apparecchio esistente. Dove una cosa è da verificare lo dico.

---

## 1. Installare e aggiornare

1. Dal telefono apri il link: https://github.com/toniaudio/scratch-au/releases/download/ultima/DVS.apk
2. Scarica il file `DVS.apk` e aprilo. Android ti chiede il permesso di installare app da questa fonte: consentilo.
3. Gli **aggiornamenti si installano sopra** la versione che hai (la firma è sempre la stessa): non perdi brani
   caricati né impostazioni.
4. Alla prima apertura l'app chiede il permesso di leggere la **musica**. Senza, la libreria resta vuota.
   Se il DVS usa un ingresso audio, chiede anche il permesso del microfono/ingresso audio.

---

## 2. La schermata


![La schermata sul telefono: tutto in una pagina, le due onde in piedi al centro](manuale/1-principale.png)
*La schermata sul telefono: tutto in una pagina, le due onde in piedi al centro*

**Barra in alto:** pulsante libreria a sinistra (A) e a destra (B), titolo, artista, BPM e tempo che manca (negli ultimi 30 secondi
diventa rosso e lampeggia).
Al centro c'è il nome **DVS**: toccandolo si apre una finestrella con **REC** e **OPZIONI**. Mentre registri, al posto di
DVS vedi il tempo in rosso: toccalo e premi **STOP**.

Sul **telefono** è tutto in una pagina, senza viste da cambiare:

| Dove | Cosa c'è |
|---|---|
| **Al centro** | le due onde in piedi (A a sinistra, B a destra) con la puntina ferma a metà: qui fai scratch |
| **Accanto a ogni onda** | il mixer di quel deck: GAIN, HI, MID, LOW, FILTRO, volume e meter |
| **All'esterno** | i comandi del deck: KEY · SLIP · Q · DVS, CUE, Play, SYNC, cuffia, hot cue, loop, pitch, 4 pad del campionatore e gli effetti (BEAT · TAPE · VERB · ROLL) |
| **In basso** | i 4 trackpad degli effetti; in mezzo LIM, FILTRO FX, curva e crossfader |

Su un **tablet** le waveform sono sdraiate in alto, ci sono i dischi e al centro le schede MIXER / FX / SAMPLER; lì DVS
apre subito le Opzioni.


![Layout tablet: tutto sulla stessa schermata](manuale/0-tablet.png)
*Layout tablet: tutto sulla stessa schermata*

**Colori:** il resto è grigio. Il colore c'è solo nelle waveform e al centro dei dischi: **deck A rosso, deck B blu**.

---

## 3. Caricare un brano


![La libreria: cerca, schede Tutti / Cartelle / Playlist / Recenti, tasti A e B per caricare](manuale/2-libreria.png)
*La libreria: cerca, schede Tutti / Cartelle / Playlist / Recenti, tasti A e B per caricare*

1. Tocca il pulsante **libreria** in alto (A a sinistra, B a destra): si apre la stessa finestra per entrambi.
2. Cerca per nome oppure usa le schede **Tutti · Cartelle · Playlist · Recenti**. Vedi anche BPM e durata.
3. Ogni brano ha i tasti **A** e **B**: toccane uno per caricarlo in quel deck. Il tasto è acceso se il brano è già lì.
   La finestra si chiude da sola.

Riaprendo la libreria la ritrovi **dove l'avevi lasciata** (scheda, cartella, ricerca e punto dell'elenco). I brani già
**suonati** in questa sessione sono **più scuri**: restano caricabili; chiudendo l'app si azzerano.

**Chiavetta USB o scheda SD:** nella scheda *Cartelle* compare una riga per ogni archivio; ci entri e navighi per
cartelle (◂ = torna su). *(Da provare sul tuo telefono con la chiavetta.)*


![Scheda Cartelle](manuale/3-libreria-cartelle.png)
*Scheda Cartelle*

Al caricamento il brano **suona già dopo il primo secondo**, mentre il resto si decodifica. La waveform cresce man
mano; BPM e griglia arrivano a fine analisi (la prima volta per ogni brano; le volte dopo sono subito pronti).

**Auto cue:** a brano caricato e deck fermo, il CUE e la puntina vanno sulla prima battuta del brano.

---

## 4. Il deck

### Scratch
Sul telefono si fa **sull'onda del deck**: appoggia il dito e trascina, **giù = avanti, su = indietro**. Se lo tieni fermo il
brano si ferma, se lo lasci riparte. Sul tablet si fa sul disco.

- **Dito lento:** il suono è a banda limitata, quindi anche i trascinamenti lentissimi suonano puliti.
- **SLIP** (tasto accanto a KEY): durante lo scratch il brano continua a scorrere "nell'ombra"; tolto il dito si
  torna dov'è arrivato. Sulla waveform vedi una **linea verde** dove sarebbe il brano.

### CUE, Play, SYNC
| Tasto | Cosa fa |
|---|---|
| **Play** | avvia / ferma. Lampeggia mentre ascolti un punto tenendo premuto CUE o un hot cue, fisso in play |
| **CUE** | **In play:** torna al cue e si ferma. **Da fermo:** mette un nuovo cue lì. **Tenuto:** ascolti finché premi (lasciato torna al cue). Se intanto premi Play, continua a suonare |
| **SYNC** | vedi sotto |

La luce CUE è fissa quando sei fermo sul cue, lampeggia quando sei fermo altrove, spenta in play.

**Niente click:** quando parti dal silenzio il suono sale in 1 ms; quando lasci il tasto sfuma in 8 ms.

### SYNC
- **Primo tocco:** il deck si aggancia al tempo dell'altro deck (la "guida") e si allinea alle sue battute.
- **Tocco con SYNC già acceso:** riallinea la fase (le battute) con un salto.
- **Tenuto premuto:** spegne SYNC.
- Dopo il SYNC il tempo segue sempre la guida; **la fase non viene corretta in continuo**. Se due brani cambiano
  tempo e piano piano scivolano, tocca SYNC.
- Il BPM in alto mostra quello del brano; il deck in SYNC mostra quello della guida.

### Pitch (tempo)
Fader verticale con il valore. L'escursione (±8 / ±16 / ±50%) si sceglie solo nelle **Opzioni › Generale**.
**Doppio tocco** sul fader = torna al centro. Il fader mostra il pitch che hai impostato, non le piccole
correzioni che fa il motore.

### Tasti KEY, SLIP, Q
- **KEY (keylock):** mantiene il tono quando cambi il pitch. Spento = grigio, acceso = verde.
- **SLIP:** vedi sopra.
- **Q (quantize):** hot cue e CUE nuovi si piazzano sul **mezzo colpo** più vicino (sulla cassa o esattamente in levare)
  e, in play, i salti restano a tempo.

### DVS
Tasto **DVS** del deck: il deck segue il vinile timecode. Vedi la sezione 11.

---

## 5. Waveform

- Puntina fissa al centro, griglia delle battute, bandierine degli hot cue, riga bianca col triangolino per il CUE.
- Sul bordo esterno (sul tablet: sotto) c'è la **panoramica dell'intero brano**, con i segni degli hot cue; in piedi va dal
  basso (inizio) all'alto (fine).
- **Tocco sulla panoramica:** salta in quel punto. **Trascina:** il brano segue il dito.
  **In play** il dito va **tenuto 2 secondi** prima del salto (c'è un segno e una barretta che si riempie): serve
  a non saltare per sbaglio.
- **Zoom (telefono):** tocca la **lettera con la freccina** in cima all'onda: si apre una finestrella col cursore e i tasti
  − / +. Più zoom = l'onda **scorre più veloce** e si vede più da vicino. Vale per i due deck e resta salvato.
- **Due dita sull'onda:** zoom. Sul telefono funziona **a deck fermo** (in play le dita fanno scratch); lo zoom vale per
  tutti e due i deck.
- Il **loop** attivo è velato di verde con i bordi.
- **Colori:** dal più scuro (cassa) al più chiaro (piatti), in 5 fasce, sempre nel colore del deck.
- I due deck a tempo hanno battiti larghi uguali: waveform e griglia si "stirano" col pitch.

![La finestra dello zoom, aperta dalla lettera con la freccina](manuale/1f-zoom-onde.png)

---

## 6. Hot cue, loop, griglia

### Hot cue (3, colori giallo / verde / viola)
- **Pad vuoto, tocco:** salva il punto.
- **Tocco su pad pieno:** salta lì (in play continua a suonare).
- **Da fermo, tenuto:** ascolti finché tieni premuto, lasciato torna al punto e si ferma. Se premi Play intanto, continua.
- **Cancellare:** in play, tenere premuto a lungo; oppure con SHIFT da MIDI. A deck fermo, tenere premuto
  è "ascolto", quindi lì non si cancella.

### Loop
Selettore **◀ [ N ] ▶**: le frecce dimezzano o raddoppiano la lunghezza da **1/32 a 32 battute**; il tasto centrale
**accende/spegne** il loop partendo dalla battuta più vicina. Cambiando N a loop acceso, il loop si accorcia o
allunga subito. L'inizio e la fine si agganciano al colpo vero (kick/snare). Spegnendo il loop il brano
**continua da lì**.

### Griglia a mano (tocco lungo sul BPM in alto)


![Pannello della griglia, con SLIP e Q attivi](manuale/1d-griglia-slip.png)
*Pannello della griglia, con SLIP e Q attivi*
- **◀ ▶** spostano la griglia di 5 ms.
- **QUI** = la battuta più vicina va sulla puntina e diventa la "1". Tenuto = torna alla griglia dell'analisi.
- **÷2 ×2** correggono un BPM trovato a metà o a doppio.
- Si salva per brano e viene riusata alle volte dopo.

---

## 7. Mixer

Per ogni canale (sul telefono accanto alla sua onda):

- **GAIN:** il livello del brano prima di tutto il resto.
- **EQ HI / MID / LOW:** centro = nessun cambio, a destra fino a +6 dB, a sinistra scende fino a −26 dB e **negli
  ultimi 10% della corsa l'intera banda si taglia (kill)**.
- **FILTRO:** manopola con arco. **A sinistra passa-basso (LP), a destra passa-alto (HP), al centro è spento.**
  Il filtro è "anticipato": già verso ore 2 e ore 10 senti ciò che prima sentivi a ore 3 e ore 9, con una risonanza
  ben udibile. Il volume è compensato così non "si svuota". Gli estremi sono LP 120 Hz e HP 5 kHz.
- **Volumi:** fader con il meter accanto. **Doppio tocco** = torna a 0 dB.
- **LIM:** diventa **rosso** quando il limiter di sicurezza sta abbassando il volume = stai andando troppo forte; abbassa
  GAIN o il volume master.
- **Volume master:** sul telefono è in **Opzioni › Audio**; sul tablet è una manopola coi due meter.
- **Cuffie:** tasto cuffia su ogni deck (verde = acceso); CUE/MASTER e volume cuffie in Opzioni › Audio (vedi sezione 10).
- **REC:** registra il mix in un file **WAV** nella cartella *Musica/DVS*. Sul telefono: tocca **DVS** in alto, poi REC.

### Crossfader
Corto, con le lettere A/B ai lati. La curva di base è a **taglio netto**: il canale è muto solo col crossfader
tutto dall'altra parte. **Toccando il simbolo** della curva la cambi (taglio ⊓, lineare ×, morbida). **Doppio tocco**
sul cursore = torna al centro. "Inverti" (hamster) è nelle Opzioni.

---

## 8. Effetti (FX)

Ci sono **4 effetti**. Si accendono sul deck che vuoi con le scritte **BEAT · TAPE · VERB · ROLL** (verdi = accesi), anche
sui due deck insieme e più effetti insieme:
- **tocco** = acceso/spento (le code continuano a svanire da sole);
- **tenuto** = suona finché tieni premuto.

Ogni effetto ha il suo **trackpad**, che regola i suoi **2 knob** per tutti e due i deck: **X = knob 1, Y = knob 2**. Mentre lo
tocchi, al posto del nome vedi i valori; il bordo chiaro dice che l'effetto sta suonando. (Sul tablet i tasti A e B sono
sotto ogni trackpad.)


![I trackpad degli effetti](manuale/6b-fx-trackpad.png)
*I trackpad degli effetti*

| Effetto | Knob 1 (X) | Knob 2 (Y) |
|---|---|---|
| **BEAT ECHO** | DRY/WET | TEMPO a scatti: 1/8 · 3/16 · 1/4 · 1/2 · 1/1 battito |
| **TAPE ECHO** | DRY/WET (regola insieme livello e ripetizioni) | TEMPO libero 10…1000 ms, con effetto "nastro" (ripetizioni più scure) |
| **REVERB** | DRY/WET | STANZA da piccola a ampia (cambia anche la coda) |
| **SLIP ROLL** | DRY/WET | TONO ±12 semitoni (al centro normale) |

**SLIP ROLL:** finché lo tieni ripete un pezzetto del brano, a tempo e **sempre agganciato alla griglia** (se premi un
filo prima o dopo, parte comunque sul punto giusto; non serve il tasto Q). Quando lo lasci, in ~40 ms **torna il brano
dal punto dove sarebbe arrivato** (il deck continua a scorrere sotto). Le frecce **◀ ▶** dentro il trackpad cambiano la
**lunghezza** (1/32 … 1/1 battito).

**FILTRO FX** (manopola sopra il crossfader, una sola per tutti gli effetti e per i due deck): al centro è spento. Verso
destra gli effetti si applicano **solo da quella frequenza in su** ("sopra 600 Hz"), verso sinistra **solo da lì in
giù**. Il resto della traccia non viene toccato: con lo SLIP ROLL e il filtro verso destra si ripetono voci e piatti
mentre la cassa continua. Doppio tocco = torna al centro. Verso sinistra il riverbero quasi sparisce: di suo non ha bassi.

**Dry/wet:** a metà manopola l'effetto è circa a metà; in fondo l'effetto è al massimo e **la traccia resta sempre
piena sotto** (non senti mai solo l'effetto). Le code (eco, riverbero) dopo il fader svaniscono da sole.

---

## 9. Campionatore e One Deck


![Gli 8 pad del campionatore, 4 per lato](manuale/11e-telefono-sampler.png)
*Gli 8 pad del campionatore, 4 per lato*

Il **campionatore** ha **8 pad**. Pad vuoto: ti si apre la stessa libreria, tocca un brano per assegnarlo.
Ogni pad ha un modo: **UNA VOLTA · LOOP · TIENI**. Con **EDIT** (sul tablet e in One Deck: MODIFICA) e un
tocco sul pad cambi suono/modo o togli il suono.

- **EDIT** dentro la finestra del pad: mostra la forma d'onda con le maniglie **INIZIO** e **FINE** (trascina o tocca, la più vicina si
  muove), − / + di 10 ms, ▶ tenuto per ascoltare, TUTTO, FATTO. Il tasto **GRIGLIA** fa agganciare le maniglie
  alle battute del suono. Il file originale non viene toccato.


![EDIT del campionatore](manuale/11g-sampler-edit.png)
*EDIT del campionatore*
- **A TEMPO** (per pad): il pad aspetta la prossima battuta di un deck e suona alla velocità del brano che gira
  (il tono cambia come col pitch). Serve il BPM del suono.
- **Volume:** sul telefono nella finestra di un pad (vale per tutti); sul tablet manopola VOL nel pannello.
- **STOP** ferma tutti i pad.

**One Deck** (Opzioni › Generale): c'è solo il deck A e il campionatore prende il posto del deck B.

---

## 10. Cuffie e uscite audio

### Pre-ascolto in cuffia


![Le cuffie attive sul deck B](manuale/12-mixer-cuffie.png)
*Le cuffie attive sul deck B*
Serve una **scheda audio USB con almeno 4 uscite** (1-2 = master, 3-4 = cuffie). Si attiva in
**Opzioni › Audio**. Poi usi il tasto cuffia di ogni deck; **CUE/MASTER** (solo pre-ascolto … solo master) e il
volume cuffie stanno nella stessa scheda delle Opzioni.

### Mixer esterno


![Con il mixer esterno la parte mixer sparisce](manuale/12c-mixer-esterno.png)
*Con il mixer esterno la parte mixer sparisce*
Sempre in Opzioni › Audio: **MIXER interno / esterno**. Con il mixer esterno (scheda a 4 uscite) il deck A esce
su 1-2 e il deck B su 3-4; **la parte mixer dell'app sparisce** (restano FX e meter), il gain lo fai sul tuo mixer
e **REC è bloccato**. Se hai più schede a 4 uscite compare la riga **Scheda** per sceglierla.

### Collegamento ANDROID / DIRETTO
Opzioni › Audio. Se il telefono non mostra gli ingressi della tua scheda USB, scegli **DIRETTO**: l'app parla da
sola con la scheda (chiede un permesso USB). Con la Flow 8 funziona. Il MIDI della scheda non è disponibile mentre
il collegamento diretto è attivo.

### Diagnostica


![Opzioni › Audio](manuale/5-opzioni-audio.png)
*Opzioni › Audio*
In Opzioni › Audio c'è la **Diagnostica** (ritardo, interruzioni, carico, eventi audio) e il tasto **COPIA** per
incollare il testo in chat se qualcosa non va.

---

## 11. DVS — vinili timecode


![Opzioni › DVS: scope del segnale, taratura, timecode, modalità](manuale/10-opzioni-dvs.png)
*Opzioni › DVS: scope del segnale, taratura, timecode, modalità*

Per suonare i brani con un giradischi e un vinile **Serato** o **Traktor MK2** serve una scheda audio con ingresso.

1. **Opzioni › DVS.** Scegli la **scheda** e gli **ingressi** (coppie 1–2, 3–4…). Si possono usare **due
   giradischi**: *Giradischi 1 · deck A* e *Giradischi 2 · deck B*.
2. **Timecode:** Serato o Traktor (per ogni giradischi). Le varianti (Serato lato A/B, MK2) le riconosce da sola.
   **Giri:** 33⅓ o 45.
3. Controlla lo **scope**: un anello **verde** = segnale buono. Usa **Calibra** con puntina appoggiata e disco che
   gira; **Azzera** cancella la taratura.
4. Tocca **DVS** sul deck per accenderlo.
5. Modalità: **assoluta** (il brano va dove dice il vinile; salta quando appoggi la puntina) o **relativa** (parte da
   dove è). **Protezione salto puntina** evita salti improvvisi.
6. **Tempo App / Vinile:** *App* (di base) = la velocità è quella del vinile × il tempo scelto nell'app (pitch o
   SYNC), e lo SLIP funziona anche col DVS. *Vinile* = vale il tempo del giradischi.
7. **Punto 0:** metti la puntina all'inizio del disco e premi: quella posizione diventa l'inizio del brano.
8. **Registra segnale 10 s:** salva in *Musica/DVS* il segnale grezzo, utile per capire un problema.

**Fine brano:** il deck torna a 0:00 e resta fermo; alzi e riabbassi la puntina e riparte (in relativa da 0:00, in
assoluta dove dice il vinile).

---

## 12. Controller MIDI


![Opzioni › MIDI: controller, mappature, assegnazioni](manuale/9-opzioni-midi.png)
*Opzioni › MIDI: controller, mappature, assegnazioni*

Collega il controller via USB (anche con un hub). Opzioni › **MIDI**:

- **CONTROLLER:** i controller collegati (pallino verde) o con assegnazioni salvate. Ne puoi usare **più insieme**.
- **LEARN:** scegli un comando, poi muovi il controllo sul controller. Sulla schermata principale puoi anche usare
  la **modalità LEARN** (barra verde in alto, comandi bordati di verde): tocchi un comando sullo schermo e muovi il
  controllo.

![Modalità LEARN](manuale/8-midi-learn.png)
*Modalità LEARN sulla schermata principale*
- **Configurazione completa:** una procedura guidata, un controllo alla volta (si salta quello che manca).
- **Assegnazioni:** schede **DECK A · DECK B · COMUNI**. Un pallino verde = comando già assegnato. Il riquadro in
  alto mostra il comando scelto, i controlli assegnati (✕ per toglierli) e il tasto **ASSEGNA**.
- **Mappature:** salvi, carichi, esporti (file .txt) e importi mappature. Le azioni più delicate (⚙) chiedono conferma.
- **Tipo di controllo:** l'app capisce da sola se è un tasto, una manopola/fader o un encoder.
- **LED:** i controller con le luci ricevono lo stato (play, cue, sync, key, hot cue, loop, FX…).
- **SHIFT** per la seconda funzione di un comando, dove assegnato.

*(Da verificare col tuo controller: convenzione dei LED e passi degli encoder.)*

---

## 13. Opzioni


![Le Opzioni](manuale/4-opzioni.png)
*Le Opzioni*

Si aprono **toccando DVS in alto al centro** (sul telefono poi OPZIONI). Schede:
- **Generale:** frizione slipmat, avvio, frenata, sensibilità del piatto, escursione pitch ±8/16/50, curva e
  inverti crossfader, One Deck, **Autogain** (tutti i brani allo stesso volume: il programma misura ogni brano mentre lo
  carica e alza o abbassa il deck; spento di base, non tocca il campionatore; riferimento −9 dBFS RMS, senza mai distorcere: un brano piano ma con
  picchi già al massimo resta un po' più basso).
- **Audio:** scheda e uscite, volume master, pre-ascolto, mixer interno/esterno, collegamento Android/diretto, diagnostica.
- **MIDI** e **DVS:** vedi sopra.

---

## 14. Se qualcosa non va

| Problema | Cosa provare |
|---|---|
| Nessun brano nella libreria | Controlla il permesso della musica nelle impostazioni del telefono |
| LIM sempre rosso | Abbassa GAIN o il volume master (Opzioni › Audio) |
| Clic o suono "rotto" | Opzioni › Audio › Diagnostica: guarda le interruzioni e usa COPIA per mandarmi il testo |
| La scheda USB non ha ingressi | Prova Collegamento **DIRETTO** |
| DVS si spegne da solo | Tocca di nuovo DVS: l'app ti scrive il motivo; con la scheda che si scollega, prova DIRETTO |
| Scope arancione/rosso | Premi Calibra; controlla cavi e livello d'ingresso |
| SYNC scivola dopo un po' | Tocca SYNC per riallineare |
| L'app si è chiusa | Alla riapertura mostra un messaggio; in Diagnostica c'è il registro degli arresti |

---

## 15. Cose da sapere

- Il telefono tiene lo **schermo sempre acceso** mentre usi l'app.
- Con il DVS e lo schermo spento Android silenzia l'ingresso: tieni lo schermo acceso.
- La prima analisi di un brano richiede un po' di tempo; poi i dati restano salvati.
- Griglie corrette a mano, hot cue, suoni del campionatore e assegnazioni MIDI sono **salvati** e tornano
  all'apertura successiva.
- Chiudendo l'app si fermano deck, campionatore e effetti; riaprendo ritrovi i brani caricati.
