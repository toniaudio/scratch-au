// Test del motore audio, senza Android:
//   g++ -std=c++17 -Iengine tests/*.cpp engine/*.cpp -o test_motore -lpthread && ./test_motore
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "Analisi.h"
#include "Anticipo.h"
#include "DescrittoriUsb.h"
#include "Motore.h"

using namespace djaaay;

static int errori = 0;

static void verifica(bool ok, const char* cosa) {
    std::printf("%s %s\n", ok ? "ok  " : "ERR ", cosa);
    if (!ok) ++errori;
}

// Brano di prova: sinusoide stereo a `hz`, `secondi` di durata.
static Traccia* sinusoide(double hz, double secondi, double sr = 44100.0, float ampiezza = 0.5f) {
    auto* t = new Traccia();
    t->sampleRate = sr;
    const int64_t n = static_cast<int64_t>(secondi * sr);
    std::vector<int16_t> buf(static_cast<size_t>(n) * 2);
    for (int64_t i = 0; i < n; ++i) {
        const auto v = static_cast<int16_t>(std::lround(ampiezza * 32767.0 * std::sin(2.0 * M_PI * hz * i / sr)));
        buf[static_cast<size_t>(i) * 2] = v;
        buf[static_cast<size_t>(i) * 2 + 1] = v;
    }
    t->aggiungi(buf.data(), n, 2);
    return t;
}

static ComandoDeck cmd(ComandoDeck::Tipo tipo, double a = 0.0, double b = 0.0) {
    ComandoDeck c;
    c.tipo = tipo;
    c.a = a;
    c.b = b;
    return c;
}

// Fa girare il motore per `secondi`; restituisce il picco dell'uscita e segnala NaN.
struct Esito {
    float picco = 0.0f;
    bool nan = false;
};
static Esito gira(Motore& m, double secondi, int blocco = 192) {
    Esito e;
    std::vector<float> out(static_cast<size_t>(blocco) * 2);
    const int64_t totale = static_cast<int64_t>(secondi * m.sampleRate());
    for (int64_t fatti = 0; fatti < totale; fatti += blocco) {
        m.render(out.data(), blocco);
        for (float v : out) {
            if (!std::isfinite(v)) e.nan = true;
            e.picco = std::max(e.picco, std::fabs(v));
        }
    }
    return e;
}

static bool vicino(double a, double b, double tol) { return std::fabs(a - b) <= tol; }

static void testDeck() {
    Motore m;
    m.prepara(48000.0);
    Deck& d = m.deck[0];
    d.avvioSecondi = 0.1f;
    d.frenataSecondi = 0.3f;
    d.carica(sinusoide(440.0, 20.0));
    m.mixer.crossfader = 0.0f;  // tutto sul deck A

    gira(m, 0.05);
    verifica(vicino(d.durataSecondi(), 20.0, 0.01), "durata della traccia letta dal deck");
    verifica(!d.inPlay() && d.velocita() == 0.0f, "dopo il caricamento il deck è fermo");

    d.invia(cmd(ComandoDeck::Play, 1.0));
    Esito e = gira(m, 1.0);
    verifica(d.inPlay(), "Play avvia il motore");
    verifica(vicino(d.velocita(), 1.0, 1e-3), "a regime la velocità è quella normale");
    verifica(vicino(d.posizioneSecondi(), 1.0 - 0.05, 0.08), "in un secondo si avanza di circa un secondo (meno l'avvio)");
    verifica(e.picco > 0.2f && !e.nan, "si sente il brano, nessun NaN");

    d.pitch = 0.08f;
    gira(m, 0.5);
    verifica(vicino(d.velocita(), 1.08, 2e-3), "pitch +8% → velocità 1,08");
    d.pitch = 0.0f;
    gira(m, 0.5);

    d.invia(cmd(ComandoDeck::Play, 0.0));
    gira(m, 0.15);
    const float aMeta = d.velocita();
    verifica(aMeta > 0.2f && aMeta < 0.8f, "la frenata rallenta gradualmente (a metà tempo velocità intermedia)");
    gira(m, 0.3);
    verifica(d.velocita() == 0.0f, "dopo il tempo di frenata il disco è fermo");

    // Dito sul disco: tenendo fermo il dito il disco si ferma anche col motore acceso
    d.invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 0.5);
    d.invia(cmd(ComandoDeck::ToccoInizio));
    gira(m, 0.05);
    verifica(std::fabs(d.velocita()) < 0.05f, "dito fermo sul disco: il disco si ferma");

    // Il disco segue il dito: spostamento di +0,5 s in 0,25 s
    const double partenza = d.posizioneSecondi();
    for (int i = 1; i <= 25; ++i) {
        d.invia(cmd(ComandoDeck::ToccoSposta, 0.5 * i / 25.0));
        gira(m, 0.01);
    }
    gira(m, 0.05);
    verifica(vicino(d.posizioneSecondi() - partenza, 0.5, 0.02), "il disco segue il dito in avanti");
    for (int i = 1; i <= 25; ++i) {
        d.invia(cmd(ComandoDeck::ToccoSposta, 0.5 - 1.0 * i / 25.0));
        gira(m, 0.01);
    }
    gira(m, 0.05);
    verifica(vicino(d.posizioneSecondi() - partenza, -0.5, 0.02), "e anche all'indietro");

    // Rilascio: torna alla velocità del motore con la frizione
    d.frizione = 1.0f;  // riparte subito
    d.invia(cmd(ComandoDeck::ToccoFine));
    gira(m, 0.15);
    verifica(vicino(d.velocita(), 1.0, 0.01), "frizione alta: dopo il rilascio riparte quasi subito");

    d.frizione = 0.0f;  // scivola a lungo
    d.invia(cmd(ComandoDeck::ToccoInizio));
    gira(m, 0.05);
    d.invia(cmd(ComandoDeck::ToccoFine));
    gira(m, 0.15);
    const float lenta = d.velocita();
    verifica(lenta > 0.05f && lenta < 0.5f, "frizione bassa: dopo 0,15 s è ancora lento");
    gira(m, 3.0);
    verifica(vicino(d.velocita(), 1.0, 0.01), "frizione bassa: alla fine torna alla velocità normale");
}

// CUE e hot cue tenuti da fermo: niente click quando partono e quando si lasciano (sfumate di 1 / 8 ms)
static void testCueSenzaClick() {
    Motore m;
    m.prepara(48000.0);
    Deck& d = m.deck[0];
    d.avvioSecondi = 0.0f;
    d.frenataSecondi = 0.0f;
    d.carica(sinusoide(440.0, 30.0, 48000.0));
    std::vector<float> l(480), r(480), tutto;
    auto suona = [&](double secondi) {
        for (int k = 0; k < static_cast<int>(secondi * 100); ++k) {
            d.render(l.data(), r.data(), 480);
            tutto.insert(tutto.end(), l.begin(), l.end());
        }
    };
    suona(0.01);
    const double picco = 5.0 + 1.0 / (4.0 * 440.0);  // la sinusoide al massimo: il caso peggiore
    d.invia(cmd(ComandoDeck::Vai, picco));
    suona(0.05);
    d.invia(cmd(ComandoDeck::CueGiu));
    suona(0.2);
    d.invia(cmd(ComandoDeck::CueSu));
    suona(0.1);
    d.invia(cmd(ComandoDeck::HotCueGiu, picco + 1.0, 1.0));
    suona(0.2);
    d.invia(cmd(ComandoDeck::HotCueSu, 0.0, 1.0));
    suona(0.1);
    d.invia(cmd(ComandoDeck::Play, 1.0));
    suona(0.2);
    d.invia(cmd(ComandoDeck::CueGiu));  // in play: torna al cue e si ferma
    d.invia(cmd(ComandoDeck::CueSu));
    suona(0.1);
    d.invia(cmd(ComandoDeck::CueGiu));  // CUE tenuto, lasciato e subito Play (durante la sfumata)
    suona(0.2);
    d.invia(cmd(ComandoDeck::CueSu));
    d.render(l.data(), r.data(), 96);
    tutto.insert(tutto.end(), l.begin(), l.begin() + 96);
    d.invia(cmd(ComandoDeck::Play, 1.0));
    suona(0.2);
    d.invia(cmd(ComandoDeck::CueGiu));
    d.invia(cmd(ComandoDeck::CueSu));
    suona(0.1);
    float salto = 0.0f;
    for (size_t i = 1; i < tutto.size(); ++i) salto = std::max(salto, std::fabs(tutto[i] - tutto[i - 1]));
    const float pendenza = 0.5f * 2.0f * static_cast<float>(M_PI) * 440.0f / 48000.0f;
    verifica(salto < 1.3f * pendenza, "CUE / hot cue: partenza e rilascio senza click");
    verifica(!d.inPlay() && std::fabs(d.posizioneSecondi() - picco) < 1e-3, "e alla fine si è fermi sul cue");
}

static void testCueLoop() {
    Motore m;
    m.prepara(48000.0);
    Deck& d = m.deck[0];
    d.avvioSecondi = 0.0f;
    d.frenataSecondi = 0.0f;
    d.carica(sinusoide(440.0, 30.0));
    gira(m, 0.01);

    d.invia(cmd(ComandoDeck::Vai, 5.0));
    d.invia(cmd(ComandoDeck::CueGiu));
    gira(m, 0.5);
    verifica(vicino(d.cueSecondi(), 5.0, 1e-6), "CUE da fermo fissa il punto di cue");
    verifica(d.inPlay() && d.posizioneSecondi() > 5.3, "tenendo premuto CUE si ascolta da lì");
    d.invia(cmd(ComandoDeck::CueSu));
    gira(m, 0.05);
    verifica(!d.inPlay() && vicino(d.posizioneSecondi(), 5.0, 1e-3), "rilasciando CUE si torna al cue e ci si ferma");

    d.invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 1.0);
    d.invia(cmd(ComandoDeck::CueGiu));
    d.invia(cmd(ComandoDeck::CueSu));
    gira(m, 0.05);
    verifica(!d.inPlay() && vicino(d.posizioneSecondi(), 5.0, 1e-3), "CUE durante il play: torna al cue e si ferma");

    d.invia(cmd(ComandoDeck::Loop, 5.0, 6.0));
    d.invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 3.5);
    const double p = d.posizioneSecondi();
    verifica(p >= 5.0 && p < 6.0, "il loop di 1 s fa ripetere la stessa zona");
    d.invia(cmd(ComandoDeck::Loop, 0.0, 0.0));
    gira(m, 1.5);
    verifica(d.posizioneSecondi() > 6.0, "spento il loop si prosegue");

    d.invia(cmd(ComandoDeck::Vai, 29.5));
    gira(m, 1.0);
    verifica(!d.inPlay() && vicino(d.posizioneSecondi(), 0.0, 1e-3), "a fine brano il deck torna a 0:00 e si ferma");

    // hot cue da fermo: tenuto suona, lasciato torna al punto e si ferma; Play intanto = continua
    d.invia(cmd(ComandoDeck::HotCueGiu, 10.0, 1.0));
    gira(m, 0.5);
    verifica(d.inPlay() && d.inAnteprima() && d.posizioneSecondi() > 10.3, "hot cue tenuto da fermo: suona da lì");
    d.invia(cmd(ComandoDeck::HotCueSu, 0.0, 2.0));  // un altro hot cue lasciato non c'entra
    d.invia(cmd(ComandoDeck::CueSu));
    gira(m, 0.05);
    verifica(d.inPlay(), "lasciare un altro tasto non ferma l'ascolto dell'hot cue");
    d.invia(cmd(ComandoDeck::HotCueSu, 0.0, 1.0));
    gira(m, 0.05);
    verifica(!d.inPlay() && !d.inAnteprima() && vicino(d.posizioneSecondi(), 10.0, 1e-3),
             "hot cue lasciato: torna al punto e si ferma");
    verifica(vicino(d.cueSecondi(), 5.0, 1e-6), "l'hot cue tenuto non sposta il CUE");
    d.invia(cmd(ComandoDeck::HotCueGiu, 10.0, 1.0));
    d.invia(cmd(ComandoDeck::PlayPausa));
    d.invia(cmd(ComandoDeck::HotCueSu, 0.0, 1.0));
    gira(m, 0.5);
    verifica(d.inPlay() && !d.inAnteprima() && d.posizioneSecondi() > 10.3, "hot cue tenuto + Play: resta in play");
    d.invia(cmd(ComandoDeck::Play, 0.0));
    gira(m, 0.05);

    // come i CDJ: auto cue sulla prima battuta al caricamento, CUE con QUANTIZE sul mezzo colpo più vicino
    d.carica(sinusoide(440.0, 30.0));
    auto* g = new Griglia();
    g->periodo = 0.5;
    g->primo = 0.3;  // battute a 0,3 · 0,8 · 1,3 …
    d.impostaGriglia(g);
    gira(m, 0.05);
    verifica(vicino(d.cueSecondi(), 0.3, 1e-6) && vicino(d.posizioneSecondi(), 0.3, 1e-3),
             "auto cue: brano caricato, cue e puntina sulla prima battuta");
    d.invia(cmd(ComandoDeck::Vai, 1.15));
    d.invia(cmd(ComandoDeck::CueGiu, 1.0));
    d.invia(cmd(ComandoDeck::CueSu));
    gira(m, 0.05);
    verifica(vicino(d.cueSecondi(), 1.05, 1e-6) && vicino(d.posizioneSecondi(), 1.05, 1e-3),
             "CUE con QUANTIZE: il cue va sul mezzo colpo più vicino");
    d.invia(cmd(ComandoDeck::Vai, 1.27));
    d.invia(cmd(ComandoDeck::CueGiu, 1.0));
    d.invia(cmd(ComandoDeck::CueSu));
    gira(m, 0.05);
    verifica(vicino(d.cueSecondi(), 1.3, 1e-6), "CUE con QUANTIZE vicino al colpo: sul colpo");
    d.impostaGriglia(new Griglia(*g));  // griglia rimandata (es. corretta a mano): il cue non si sposta
    gira(m, 0.05);
    verifica(vicino(d.cueSecondi(), 1.3, 1e-6), "griglia rimandata: niente auto cue");
    d.invia(cmd(ComandoDeck::Vai, 2.15));
    d.invia(cmd(ComandoDeck::CueGiu));
    d.invia(cmd(ComandoDeck::CueSu));
    gira(m, 0.05);
    verifica(vicino(d.cueSecondi(), 2.15, 1e-6), "CUE senza QUANTIZE: il cue resta dov'è la puntina");
    d.carica(sinusoide(440.0, 30.0));
    d.invia(cmd(ComandoDeck::Play, 1.0));
    d.impostaGriglia(new Griglia(*g));
    gira(m, 0.05);
    verifica(vicino(d.cueSecondi(), 0.0, 1e-6), "griglia arrivata col deck in play: niente auto cue");
    gira(m, 1.0);
    verifica(vicino(m.effetto[0].battutaQui, (d.posizioneSecondi() - 0.3) / 0.5, 0.02) &&
                 m.effetto[1].battutaQui == Effetto::kSenzaGriglia,
             "motore: allo slip roll arriva la battuta del deck che suona");
    d.carica(sinusoide(440.0, 30.0));
    d.invia(cmd(ComandoDeck::CueGiu));
    d.invia(cmd(ComandoDeck::CueSu));
    d.impostaGriglia(new Griglia(*g));
    gira(m, 0.05);
    verifica(vicino(d.cueSecondi(), 0.0, 1e-6), "CUE messo a 0:00 prima della griglia: l'auto cue non lo sposta");
    for (double salvato : {0.0, 12.5}) {  // CUE salvato del brano: la griglia che arriva dopo non lo sposta
        d.carica(sinusoide(440.0, 30.0));
        d.invia(cmd(ComandoDeck::ImpostaCue, salvato));
        d.invia(cmd(ComandoDeck::Vai, salvato));
        d.impostaGriglia(new Griglia(*g));
        gira(m, 0.05);
        verifica(vicino(d.cueSecondi(), salvato, 1e-6) && vicino(d.posizioneSecondi(), salvato, 1e-3) && !d.inPlay(),
                 "CUE salvato: cue e puntina lì, niente auto cue");
    }
}

static void testRevisione() {
    // Play premuto mentre si tiene CUE: lasciando CUE si continua a suonare
    {
        Motore m;
        m.prepara(48000.0);
        Deck& d = m.deck[0];
        d.avvioSecondi = 0.0f;
        d.carica(sinusoide(440.0, 30.0));
        gira(m, 0.01);
        d.invia(cmd(ComandoDeck::CueGiu));
        gira(m, 0.2);
        d.invia(cmd(ComandoDeck::PlayPausa));
        d.invia(cmd(ComandoDeck::CueSu));
        gira(m, 0.3);
        verifica(d.inPlay() && d.posizioneSecondi() > 0.4, "Play mentre si tiene CUE: continua a suonare dopo CUE");
    }
    // Loop all'indietro: scratchando indietro dentro il loop si rientra dalla fine
    {
        Motore m;
        m.prepara(48000.0);
        Deck& d = m.deck[0];
        d.carica(sinusoide(440.0, 30.0));
        gira(m, 0.01);
        d.invia(cmd(ComandoDeck::Vai, 10.2));
        d.invia(cmd(ComandoDeck::Loop, 10.0, 11.0));
        d.invia(cmd(ComandoDeck::ToccoInizio));
        for (int i = 1; i <= 30; ++i) {
            d.invia(cmd(ComandoDeck::ToccoSposta, -0.5 * i / 30.0));
            gira(m, 0.01);
        }
        gira(m, 0.05);
        const double p = d.posizioneSecondi();
        verifica(p > 10.6 && p < 10.8, "scratch indietro oltre l'inizio del loop: si rientra dalla fine");
        d.invia(cmd(ComandoDeck::ToccoFine));
    }
    // Loop accorciato mentre si è oltre la nuova fine: si rientra allo stesso punto della battuta
    {
        Motore m;
        m.prepara(48000.0);
        Deck& d = m.deck[0];
        d.carica(sinusoide(440.0, 30.0));
        gira(m, 0.01);
        d.invia(cmd(ComandoDeck::Vai, 13.5));
        d.invia(cmd(ComandoDeck::Loop, 10.0, 14.0));
        d.invia(cmd(ComandoDeck::Loop, 10.0, 12.0));  // ◀: da 4 a 2
        gira(m, 0.01);
        verifica(vicino(d.posizioneSecondi(), 11.5, 0.01), "loop accorciato con le frecce: si rientra nel loop");
    }
    // Salto di posizione mentre il dito è sul disco: il disco resta dove è saltato
    {
        Motore m;
        m.prepara(48000.0);
        Deck& d = m.deck[0];
        d.carica(sinusoide(440.0, 30.0));
        gira(m, 0.01);
        d.invia(cmd(ComandoDeck::ToccoInizio));
        gira(m, 0.05);
        d.invia(cmd(ComandoDeck::Vai, 10.0));
        gira(m, 0.2);
        verifica(vicino(d.posizioneSecondi(), 10.0, 0.01), "salto durante lo scratch: il dito non riporta indietro");
    }
    // Nessun click sui salti: dissolvenza di ~2 ms
    {
        Motore m;
        m.prepara(48000.0);
        Deck& d = m.deck[0];
        d.avvioSecondi = 0.0f;
        d.carica(sinusoide(100.0, 30.0));
        m.mixer.crossfader = 0.0f;
        d.invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 0.5);
        std::vector<float> out(2 * 512);
        float salto = 0.0f, prec = 0.0f;
        bool primo = true;
        for (int blocco = 0; blocco < 20; ++blocco) {
            if (blocco == 10) d.invia(cmd(ComandoDeck::Vai, 7.0037));  // fase della sinusoide diversa
            m.render(out.data(), 512);
            for (int i = 0; i < 512; ++i) {
                if (!primo) salto = std::max(salto, std::fabs(out[2 * i] - prec));
                prec = out[2 * i];
                primo = false;
            }
        }
        char testo[80];
        std::snprintf(testo, sizeof testo, "salto di posizione senza click (salto massimo %.3f)", salto);
        verifica(salto < 0.03f, testo);
    }
    // Caricamento a pezzi veloce (prima ogni pezzo ricopiava tutto il brano)
    {
        Traccia t;
        std::vector<int16_t> pezzo(4096 * 2, 1000);
        for (int i = 0; i < 3229; ++i) t.aggiungi(pezzo.data(), 4096, 2);  // 5 minuti
        verifica(t.frame() == 3229LL * 4096 && t.campione(3229LL * 4096 - 1, 1) > 0.03f && t.campione(3229LL * 4096, 0) == 0.0f,
                 "caricamento a pezzi: dimensione giusta");
        Traccia mono;
        const int16_t m3[3] = {1, 2, 3};
        mono.aggiungi(m3, 3, 1);
        verifica(mono.frame() == 3 && mono.campione(1, 0) == 2.0f / 32768.0f && mono.campione(1, 1) == 2.0f / 32768.0f, "un file mono diventa stereo");
    }
}

static void testScratchRegolare() {
    // Dito che si muove a velocità costante (aggiornamenti ogni 10 ms): il disco deve andare regolare, non a scatti
    Motore m;
    m.prepara(48000.0);
    Deck& d = m.deck[0];
    d.carica(sinusoide(440.0, 30.0));
    gira(m, 0.01);
    const double ancora = d.posizioneSecondi();  // punto in cui si appoggia il dito
    d.invia(cmd(ComandoDeck::ToccoInizio));
    float vmin = 1e9f, vmax = -1e9f;
    for (int i = 1; i <= 100; ++i) {
        d.invia(cmd(ComandoDeck::ToccoSposta, 2.0 * i / 100.0));  // 2 s di brano in 1 s
        gira(m, 0.005, 240);
        if (i > 20) {
            vmin = std::min(vmin, d.velocita());
            vmax = std::max(vmax, d.velocita());
        }
        gira(m, 0.005, 240);
    }
    char testo[96];
    std::snprintf(testo, sizeof testo, "scratch a velocità costante: disco regolare (%.2f…%.2f, atteso 2)", vmin, vmax);
    verifica(vmin > 1.9f && vmax < 2.1f, testo);

    // Dito veloce che si ferma di colpo (a 2,6 s dal punto d'appoggio): il disco si ferma lì, senza andare oltre
    const double inizio = ancora + 2.0;
    for (int i = 1; i <= 20; ++i) {
        d.invia(cmd(ComandoDeck::ToccoSposta, 2.0 + 0.6 * i / 20.0));  // 3 volte la velocità normale
        gira(m, 0.008, 192);
    }
    double massimo = 0.0;
    for (int i = 0; i < 40; ++i) {
        gira(m, 0.002, 96);
        massimo = std::max(massimo, d.posizioneSecondi() - inizio);
    }
    std::snprintf(testo, sizeof testo, "dito che si ferma: il disco non va oltre (massimo %.4f, fine %.4f s)", massimo,
                  d.posizioneSecondi() - inizio);
    verifica(massimo < 0.6 + 0.003 && vicino(d.posizioneSecondi() - inizio, 0.6, 0.002) && std::fabs(d.velocita()) < 0.01,
             testo);
    d.invia(cmd(ComandoDeck::ToccoFine));
}

static void testAntiAliasing() {
    // Un 15 kHz scratchato a 3 volte la velocità finirebbe a 45 kHz e si ripiegherebbe a ~3 kHz (fruscio metallico):
    // con l'anti-aliasing quasi non si sente.
    Motore m;
    m.prepara(48000.0);
    Deck& d = m.deck[0];
    d.carica(sinusoide(15000.0, 30.0, 44100.0, 0.5f));
    m.mixer.crossfader = 0.0f;
    m.mixer.canale[0].volume = 1.0f;
    m.mixer.master = 1.0f;
    gira(m, 0.01);
    d.invia(cmd(ComandoDeck::ToccoInizio));
    float picco = 0.0f;
    std::vector<float> out(2 * 240);
    for (int i = 1; i <= 100; ++i) {  // 3 secondi di brano in 1 secondo
        d.invia(cmd(ComandoDeck::ToccoSposta, 3.0 * i / 100.0));
        for (int b = 0; b < 2; ++b) {  // 2 × 240 frame = 10 ms per spostamento del dito
            m.render(out.data(), 240);
            if (i > 30)
                for (float v : out) picco = std::max(picco, std::fabs(v));
        }
    }
    char testo[96];
    std::snprintf(testo, sizeof testo, "scratch veloce: acuti ripiegati quasi spariti (%.3f su 0,5)", picco);
    verifica(picco < 0.08f, testo);
    d.invia(cmd(ComandoDeck::ToccoFine));
}

// Anello del calcolo in anticipo: ordine, limite di capacità, silenzio (contato) quando manca suono.
static void testAnticipo() {
    Anticipo a;
    a.prepara(8, 2);
    float in[20], out[20];
    for (int i = 0; i < 20; ++i) in[i] = static_cast<float>(i + 1);
    verifica(a.scrivi(in, 10) == 8 && a.pieni() == 8, "anticipo: si scrive solo fino alla capacità");
    a.leggi(out, 5);
    verifica(out[0] == 1 && out[9] == 10 && a.pieni() == 3 && a.vuoti() == 0, "anticipo: lettura in ordine");
    verifica(a.scrivi(in + 16, 2) == 2, "anticipo: dopo la lettura c'è di nuovo posto");
    a.leggi(out, 6);  // 3 + 2 frame veri (anche oltre il giro dell'anello), poi 1 di silenzio
    verifica(out[0] == 11 && out[5] == 16 && out[6] == 17 && out[9] == 20 && out[10] == 0 && out[11] == 0 &&
                 a.vuoti() == 1 && a.pieni() == 0,
             "anticipo: giro dell'anello e silenzio quando manca suono");
}

static void testMixer() {
    verifica(vicino(guadagniCrossfader(0.5f, kCurvaTaglio, false).a, 1.0, 1e-6) &&
                 vicino(guadagniCrossfader(0.5f, kCurvaTaglio, false).b, 1.0, 1e-6),
             "taglio: al centro entrambi pieni");
    verifica(vicino(guadagniCrossfader(0.0f, kCurvaTaglio, false).b, 0.0, 1e-6), "taglio: tutto a sinistra B muto");
    verifica(guadagniCrossfader(1.0f / 127.0f, kCurvaTaglio, false).b == 1.0f &&
                 guadagniCrossfader(126.0f / 127.0f, kCurvaTaglio, false).a == 1.0f &&
                 guadagniCrossfader(1.0f, kCurvaTaglio, false).a == 0.0f,
             "taglio: muto solo in fondo, un passo MIDI dopo è a volume pieno");
    verifica(vicino(guadagniCrossfader(0.0f, kCurvaTaglio, true).a, 0.0, 1e-6), "inverti scambia i lati");
    const Guadagni g = guadagniCrossfader(0.5f, kCurvaMorbida, false);
    verifica(vicino(g.a * g.a + g.b * g.b, 1.0, 1e-5), "morbida: potenza costante");
    verifica(dbEQ(0.5f) == 0.0f && killEQ(0.5f) == 1.0f && vicino(dbEQ(1.0f), 6.0, 1e-5) &&
                 vicino(dbEQ(kZonaKill), -26.0, 1e-4) && killEQ(kZonaKill) == 1.0f && killEQ(0.0f) == 0.0f,
             "EQ: centro neutro, +6 dB a destra, −26 dB all'inizio della zona kill, kill in fondo");

    // EQ classico: a metà corsa le curve sono morbide (BASSI −13 dB: 40 Hz scende molto, 1 kHz resta; MEDI +3 dB su 1 kHz)
    {
        auto livello = [](double hz, float bassi, float medi) {
            Motore m;
            m.prepara(48000.0);
            m.deck[0].avvioSecondi = 0.0f;
            m.deck[0].carica(sinusoide(hz, 10.0));
            m.mixer.crossfader = 0.0f;
            m.mixer.canale[0].volume = 1.0f;
            m.mixer.master = 1.0f;
            m.mixer.canale[0].bassi = bassi;
            m.mixer.canale[0].medi = medi;
            m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
            gira(m, 0.5);
            return 20.0 * std::log10(gira(m, 0.5).picco / 0.5);
        };
        const float metaSinistra = 0.5f - 0.5f * (0.5f - kZonaKill);
        const double b40 = livello(40.0, metaSinistra, 0.5f), b1k = livello(1000.0, metaSinistra, 0.5f);
        const double m1k = livello(1000.0, 0.5f, 0.75f);
        char testo[140];
        std::snprintf(testo, sizeof testo, "EQ classico: BASSI −13 dB → 40 Hz %.1f dB, 1 kHz %.1f dB; MEDI +3 dB → 1 kHz %.1f dB",
                      b40, b1k, m1k);
        verifica(b40 < -9.0 && b40 > -14.0 && std::fabs(b1k) < 0.3 && std::fabs(m1k - 3.0) < 0.3, testo);
    }

    // EQ: kill dei bassi su 50 Hz, kill degli alti su 6 kHz; neutro lascia passare
    struct Caso {
        double hz;
        int banda;  // 0 bassi, 2 alti
    };
    for (Caso c : {Caso{50.0, 0}, Caso{6000.0, 2}}) {
        Motore m;
        m.prepara(48000.0);
        m.deck[0].avvioSecondi = 0.0f;
        m.deck[0].carica(sinusoide(c.hz, 10.0));
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        m.mixer.master = 1.0f;
        m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 0.5);
        const float neutro = gira(m, 0.5).picco;
        (c.banda == 0 ? m.mixer.canale[0].bassi : m.mixer.canale[0].alti) = 0.0f;
        gira(m, 0.5);
        const float kill = gira(m, 0.5).picco;
        char testo[96];
        std::snprintf(testo, sizeof testo, "EQ: neutro passa (%.2f), kill a %.0f Hz toglie (%.3f)", neutro, c.hz, kill);
        verifica(neutro > 0.45f && kill < 0.1f * neutro, testo);
    }

    // BASSI in kill: i medi restano (taglio a 220 Hz)
    for (double hz : {500.0, 1000.0}) {
        Motore m;
        m.prepara(48000.0);
        m.deck[0].avvioSecondi = 0.0f;
        m.deck[0].carica(sinusoide(hz, 10.0));
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        m.mixer.master = 1.0f;
        m.mixer.canale[0].bassi = 0.0f;
        m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 0.5);
        const float p = gira(m, 0.5).picco;
        char testo[80];
        std::snprintf(testo, sizeof testo, "EQ bassi in kill: %.0f Hz resta (%.3f)", hz, p);
        verifica(p > 0.5 * 0.85, testo);
    }

    // EQ: BASSI che salta da −26 dB al centro (doppio tocco) con un basso a 50 Hz: niente click ai bordi dei blocchi
    {
        Mixer mx;
        mx.prepara(48000.0);
        mx.crossfader = 0.0f;
        mx.canale[0].volume = 1.0f;
        mx.canale[0].bassi = kZonaKill;
        const int n = 256, blocchi = 200;
        std::vector<float> l(n), r(n), z(n, 0.0f), z2(n, 0.0f), out(2 * n), uscita;
        for (int k = 0; k < blocchi; ++k) {
            if (k == 100) mx.canale[0].bassi = 0.5f;
            for (int i = 0; i < n; ++i) l[i] = r[i] = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * 50.0 * (k * n + i) / 48000.0));
            mx.render(l.data(), r.data(), z.data(), z2.data(), out.data(), n);
            for (int i = 0; i < n; ++i) uscita.push_back(out[2 * i]);
        }
        float salto = 0.0f;  // derivata seconda (scalini): coefficienti a blocchi 0,065, ogni 8 campioni 0,003, a rampa 0,0001
        for (size_t i = 100 * n; i + 2 < uscita.size(); ++i)
            salto = std::max(salto, std::fabs(uscita[i + 2] - 2.0f * uscita[i + 1] + uscita[i]));
        char testo[96];
        std::snprintf(testo, sizeof testo, "EQ: manopola che salta senza click (scalino %.4f)", salto);
        verifica(salto < 0.001f, testo);
    }

    // EQ al centro: volume invariato anche sulle frequenze di confine tra le bande
    for (double hz : {100.0, 220.0, 300.0, 1000.0, 2500.0}) {
        Motore m;
        m.prepara(48000.0);
        m.deck[0].avvioSecondi = 0.0f;
        m.deck[0].carica(sinusoide(hz, 10.0));
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        m.mixer.master = 1.0f;
        m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 0.5);
        const float p = gira(m, 0.5).picco;
        char testo[80];
        std::snprintf(testo, sizeof testo, "EQ al centro: %.0f Hz passa invariato (%.3f)", hz, p);
        verifica(vicino(p, 0.5, 0.02), testo);
    }

    // Filtro: tutto a sinistra (passa-basso) toglie un 5 kHz, tutto a destra (passa-alto) toglie un 60 Hz
    for (double hz : {5000.0, 60.0}) {
        Motore m;
        m.prepara(48000.0);
        m.deck[0].avvioSecondi = 0.0f;
        m.deck[0].carica(sinusoide(hz, 10.0));
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        m.mixer.master = 1.0f;
        m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 0.5);
        m.mixer.canale[0].filtro = hz > 1000.0 ? -1.0f : 1.0f;
        gira(m, 0.5);
        const float filtrato = gira(m, 0.5).picco;
        char testo[80];
        std::snprintf(testo, sizeof testo, "filtro %s toglie %.0f Hz (%.3f)", hz > 1000.0 ? "LP" : "HP", hz, filtrato);
        verifica(filtrato < 0.05f, testo);
    }

    // Filtro sui bassi: il kick non deve arrivare in ritardo (sembrerebbe fuori SYNC rispetto all'altro deck)
    {
        const int n = 24000;
        auto attacco = [&](float filtro) {
            Mixer mx;
            mx.prepara(48000.0);
            mx.crossfader = 0.0f;
            mx.canale[0].volume = 1.0f;
            mx.canale[0].filtro = filtro;
            std::vector<float> l(n, 0.0f), r(n, 0.0f), z(n, 0.0f), z2(n, 0.0f), out(2 * n);
            double fase = 0.0;
            for (int i = 4800; i < n; ++i) {  // kick a 0,1 s: 150 → 50 Hz, coda 0,15 s
                const double t = (i - 4800) / 48000.0;
                fase += 2.0 * M_PI * (50.0 + 100.0 * std::exp(-t / 0.03)) / 48000.0;
                l[i] = r[i] = static_cast<float>(0.5 * std::sin(fase) * std::exp(-t / 0.15));
            }
            for (int k = 0; k < n; k += 240) mx.render(&l[k], &r[k], &z[k], &z2[k], &out[2 * k], 240);
            float inv = 0.0f, picco = 0.0f;
            std::vector<float> e(n);
            for (int i = 0; i < n; ++i) e[i] = inv += (std::fabs(out[2 * i]) - inv) * 0.0104f, picco = std::max(picco, inv);
            int i = 0;
            while (e[i] < 0.5f * picco) ++i;
            return i / 48.0;  // ms
        };
        const double secco = attacco(0.0f);
        for (float f : {-0.85f, -1.0f}) {
            const double ms = attacco(f) - secco;
            char testo[96];
            std::snprintf(testo, sizeof testo, "filtro LP %.2f: attacco del kick spostato di %.1f ms (< 4)", f, ms);
            verifica(std::fabs(ms) < 4.0, testo);
        }
    }

    // Passa-alto: volume compensato, 0 dB sotto 150 Hz, +2 dB da 1 kHz (sinusoide a 7,1 kHz, lontana dal taglio)
    {
        auto picco = [](float filtro) {
            Mixer mx;
            mx.prepara(48000.0);
            mx.crossfader = 0.0f;
            mx.canale[0].volume = 1.0f;
            mx.canale[0].filtro = filtro;
            const int n = 240;
            std::vector<float> l(n), r(n), z(n, 0.0f), z2(n, 0.0f), out(2 * n);
            float p = 0.0f;
            for (int k = 0; k < 400; ++k) {
                for (int i = 0; i < n; ++i) l[i] = r[i] = 0.1f * static_cast<float>(std::sin(2.0 * M_PI * 7100.0 * (k * n + i) / 48000.0));
                mx.render(l.data(), r.data(), z.data(), z2.data(), out.data(), n);
                if (k > 300) for (int i = 0; i < n; ++i) p = std::max(p, std::fabs(out[2 * i]));
            }
            return p;
        };
        // manopola per il taglio fc: 20·250^(q^0,9) = fc
        auto manopola = [](double fc) {
            return static_cast<float>(0.02 + 0.98 * std::pow(std::log(fc / 20.0) / std::log(250.0), 1.0 / 0.9));
        };
        const double zero = picco(0.0f);
        const double a100 = 20.0 * std::log10(picco(manopola(100.0)) / zero);
        const double a1k = 20.0 * std::log10(picco(manopola(1000.0)) / zero);
        const double a3k = 20.0 * std::log10(picco(manopola(1500.0)) / zero);  // 7,1 kHz ancora un po' sul bozzo della risonanza
        char testo[120];
        std::snprintf(testo, sizeof testo, "filtro HP: compenso 100 Hz %+.2f, 1 kHz %+.2f, 1,5 kHz %+.2f dB (0 / +2 / +2)", a100, a1k, a3k);
        verifica(std::fabs(a100) < 0.15 && std::fabs(a1k - 2.0) < 0.3 && std::fabs(a3k - 2.0) < 0.5, testo);
    }
    // Risonanza sul taglio: LP a 2 kHz, una sinusoide a 2 kHz esce ~+4 dB (= Q 1,6)
    {
        auto picco = [](float filtro) {
            Mixer mx;
            mx.prepara(48000.0);
            mx.crossfader = 0.0f;
            mx.canale[0].volume = 1.0f;
            mx.canale[0].filtro = filtro;
            const int n = 240;
            std::vector<float> l(n), r(n), z(n, 0.0f), z2(n, 0.0f), out(2 * n);
            float p = 0.0f;
            for (int k = 0; k < 400; ++k) {
                for (int i = 0; i < n; ++i) l[i] = r[i] = 0.1f * static_cast<float>(std::sin(2.0 * M_PI * 2000.0 * (k * n + i) / 48000.0));
                mx.render(l.data(), r.data(), z.data(), z2.data(), out.data(), n);
                if (k > 300) for (int i = 0; i < n; ++i) p = std::max(p, std::fabs(out[2 * i]));
            }
            return p;
        };
        const double db = 20.0 * std::log10(picco(-(0.02f + 0.98f * 0.4506f)) / picco(0.0f));  // 20000·0,006^q = 2 kHz
        char testo[80];
        std::snprintf(testo, sizeof testo, "filtro LP: risonanza sul taglio %+.1f dB (+3,5…+4,6)", db);
        verifica(db > 3.5 && db < 4.6, testo);
    }

    // Passa-alto girato a scatti (fotogrammi a 60 Hz) su un basso pieno con medi e alti in kill: niente gracchio
    // (acuti spuri sopra 3 kHz come col filtro fermo; con il taglio a scalini erano +50 dB)
    {
        auto acuti = [](bool gira) {
            Mixer mx;
            mx.prepara(48000.0);
            mx.crossfader = 0.0f;
            mx.canale[0].volume = 1.0f;
            mx.canale[0].medi = 0.0f;
            mx.canale[0].alti = 0.0f;
            mx.canale[0].filtro = gira ? 0.05f : 0.3f;
            FiltroSVF h1, h2;
            h1.imposta(3000.0f, 0.7071f, 48000.0f);
            h2.imposta(3000.0f, 0.7071f, 48000.0f);
            const int n = 192;
            std::vector<float> l(n), r(n), z(n, 0.0f), z2(n, 0.0f), out(2 * n);
            double e = 0.0;
            long t = 0;
            while (t < 48000 * 3) {
                for (int i = 0; i < n; ++i, ++t) {
                    const double s = t / 48000.0;
                    l[i] = r[i] = static_cast<float>(0.4 * std::sin(2 * M_PI * 60 * s) + 0.2 * std::sin(2 * M_PI * 120 * s));
                    if (gira && t % 800 == 0) mx.canale[0].filtro = 0.05f + 0.6f * static_cast<float>(std::fabs(std::sin(M_PI * s / 1.5)));
                }
                mx.render(l.data(), r.data(), z.data(), z2.data(), out.data(), n);
                for (int i = 0; i < n; ++i) {
                    float lp, hp, lp2, hp2;
                    h1.processa(out[2 * i], lp, hp);
                    h2.processa(hp, lp2, hp2);
                    if (t > 24000) e += static_cast<double>(hp2) * hp2;
                }
            }
            return 10.0 * std::log10(e + 1e-20);
        };
        const double fermo = acuti(false), gira = acuti(true);
        char testo[112];
        std::snprintf(testo, sizeof testo, "filtro HP girato sui bassi senza gracchio (acuti %.1f dB, fermo %.1f dB)", gira, fermo);
        verifica(gira < fermo + 10.0, testo);
    }

    // Filtro che salta da passa-basso a passa-alto (es. da MIDI): niente click
    {
        Motore m;
        m.prepara(48000.0);
        m.deck[0].avvioSecondi = 0.0f;
        m.deck[0].carica(sinusoide(200.0, 20.0, 48000.0, 0.37f));
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        m.mixer.master = 1.0f;
        m.mixer.canale[0].filtro = -0.3f;
        m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
        std::vector<float> out(2 * 256);
        float prec = 0.0f, normale = 0.0f, cambio = 0.0f;
        for (int k = 0; k < 400; ++k) {
            if (k == 300) m.mixer.canale[0].filtro = 0.3f;
            m.render(out.data(), 256);
            for (int i = 0; i < 256; ++i) {
                const float d = std::fabs(out[2 * i] - prec);
                prec = out[2 * i];
                if (k > 200 && k < 300) normale = std::max(normale, d);
                if (k >= 300) cambio = std::max(cambio, d);
            }
        }
        char testo[96];
        std::snprintf(testo, sizeof testo, "filtro da LP a HP senza click (%.4f, normale %.4f)", cambio, normale);
        verifica(cambio < 1.5f * normale, testo);
    }

    // Due deck a tutto volume con gain al massimo: il limitatore tiene l'uscita entro ±1
    Motore m;
    m.prepara(48000.0);
    for (auto& d : m.deck) {
        d.avvioSecondi = 0.0f;
        d.carica(sinusoide(100.0, 5.0, 44100.0, 0.99f));
        d.invia(cmd(ComandoDeck::Play, 1.0));
    }
    for (auto& c : m.mixer.canale) {
        c.gain = 1.0f;
        c.volume = 1.0f;
        c.bassi = 1.0f;
    }
    m.mixer.master = 1.0f;
    const Esito e = gira(m, 1.0);
    verifica(e.picco <= 1.0f && !e.nan, "limitatore: niente oltre ±1 e nessun NaN");
    verifica(m.mixer.livelloL.load() > 0.5f, "il meter del master si muove");
    verifica(m.mixer.limita.load() < 0.9f, "spia LIM: il limitatore lavora coi deck al massimo");
    m.mixer.master = 0.2f;
    gira(m, 1.0);
    verifica(m.mixer.limita.load() > 0.98f, "spia LIM spenta col master basso");
}

static void testWaveform() {
    Traccia* t = sinusoide(100.0, 3.0);
    const Waveform w = analizzaWaveform(*t);
    const size_t attese = static_cast<size_t>((t->frame() + 63) / 64);
    verifica(!w.livelli.empty() && w.livelli[0].colonne() == attese, "waveform: una colonna ogni 64 frame");
    verifica(w.livelli.back().colonne() <= 256 && w.livelli.size() > 3, "waveform: livelli di zoom fino a ≤256 colonne");
    const size_t c = attese / 2;
    verifica(w.livelli[0].fasce[0][c] > 150 && w.livelli[0].fasce[4][c] < 40, "waveform: un 100 Hz è nei bassi, non negli alti");
    delete t;
    // un suono in mezzo a ogni fascia finisce in quella e poco nelle altre
    const double note[Waveform::kFasce] = {60.0, 300.0, 1200.0, 4200.0, 10000.0};
    for (int k = 0; k < Waveform::kFasce; ++k) {
        Traccia* s = sinusoide(note[k], 1.0);
        const Waveform::Livello l = analizzaWaveform(*s).livelli[0];
        bool giusta = true;
        for (int j = 0; j < Waveform::kFasce; ++j)
            if (j != k) giusta = giusta && l.fasce[j][l.colonne() / 2] * 2 < l.fasce[k][l.colonne() / 2];
        verifica(giusta, "waveform: ogni suono nella sua fascia");
        delete s;
    }
}

// Frequenza dominante stimata contando i passaggi per lo zero (canale sinistro)
static double frequenza(const std::vector<float>& stereo, double sr) {
    int passaggi = 0;
    for (size_t i = 2; i < stereo.size(); i += 2)
        if (stereo[i - 2] < 0.0f && stereo[i] >= 0.0f) ++passaggi;
    return passaggi * sr / (stereo.size() / 2.0);
}

// Brano di silenzio con un "colpo" (5 ms di 2 kHz) ogni mezzo secondo: serve a misurare l'allineamento nel tempo
// Brano a 140 BPM fisso con kick e, nel mezzo, 30 s di break con solo un basso in levare (55 Hz): l'analisi non deve
// prendere i controtempi del break per una deriva (griglia variabile sbagliata)
static Traccia* kickConBreak(double secondi, double sr = 44100.0) {
    auto* t = new Traccia();
    t->sampleRate = sr;
    const int64_t n = static_cast<int64_t>(secondi * sr);
    const double battito = 60.0 / 140.0;
    std::vector<int16_t> buf(static_cast<size_t>(n) * 2, 0);
    for (int64_t i = 0; i < n; ++i) {
        const double s = i / sr, inBattito = std::fmod(s - 0.1 + 10 * battito, battito);
        const bool rottura = s > 60.0 && s < 90.0;
        double x = 0.0;
        if (!rottura && inBattito < 0.25)
            x += 0.8 * std::sin(2.0 * M_PI * (50.0 + 100.0 * std::exp(-inBattito / 0.03)) * inBattito) * std::exp(-inBattito / 0.15);
        const double levare = inBattito - 0.5 * battito;
        if (levare >= 0.0 && levare < 0.2) x += 0.5 * std::sin(2.0 * M_PI * 55.0 * levare) * std::min(1.0, levare / 0.005) * std::exp(-levare / 0.1);
        x += 0.03 * std::sin(2.0 * M_PI * 6000.0 * s) * (std::fmod(s, battito / 4) < 0.01 ? 1.0 : 0.0);  // charleston
        buf[static_cast<size_t>(i) * 2] = buf[static_cast<size_t>(i) * 2 + 1] = static_cast<int16_t>(std::tanh(x) * 26000.0);
    }
    t->aggiungi(buf.data(), n, 2);
    return t;
}

static Traccia* colpi(double secondi, double sr = 48000.0) {
    auto* t = new Traccia();
    t->sampleRate = sr;
    const int64_t n = static_cast<int64_t>(secondi * sr);
    std::vector<int16_t> buf(static_cast<size_t>(n) * 2, 0);
    for (int64_t i = 0; i < n; ++i) {
        const double inMezzo = std::fmod(i / sr, 0.5);
        if (inMezzo < 0.005) {
            const auto v = static_cast<int16_t>(16000 * std::sin(2.0 * M_PI * 2000.0 * i / sr));
            buf[static_cast<size_t>(i) * 2] = buf[static_cast<size_t>(i) * 2 + 1] = v;
        }
    }
    t->aggiungi(buf.data(), n, 2);
    return t;
}

// Caricamento progressivo: il deck suona mentre il brano arriva a pezzi, l'analisi a pezzi è identica a quella in un colpo
static void testCaricamentoProgressivo() {
    Traccia* intero = sinusoide(220.0, 12.0);
    const int64_t n = intero->frame();
    std::vector<int16_t> pcm(static_cast<size_t>(n) * 2);
    for (int64_t i = 0; i < n; ++i)
        for (int c = 0; c < 2; ++c) pcm[static_cast<size_t>(i * 2 + c)] = static_cast<int16_t>(std::lround(intero->campione(i, c) * 32768.0f));

    auto* t = new Traccia();
    t->riserva(n);
    AnalisiProgressiva a(t->sampleRate);
    int64_t fatti = 0;
    const int64_t pezzo = 44100 / 2 + 37;  // pezzi "storti", non multipli delle colonne
    auto aggiungi = [&](int64_t quanti) {
        quanti = std::min(quanti, n - fatti);
        t->aggiungi(pcm.data() + fatti * 2, quanti, 2);
        fatti += quanti;
        a.aggiorna(*t);
    };
    aggiungi(pezzo);

    Motore m;
    m.prepara(48000.0);
    Deck& d = m.deck[0];
    t->trattieni();  // il deck ha il suo riferimento, il caricamento il suo
    d.carica(t);
    m.mixer.crossfader = 0.0f;
    gira(m, 0.02);
    verifica(vicino(d.durataSecondi(), 12.0, 0.01), "caricamento progressivo: durata prevista già dall'inizio");
    d.invia(cmd(ComandoDeck::Play, 1.0));
    // la decodifica va più veloce della puntina: un pezzo ogni 0,1 s
    float piccoOltre = 0.0f;
    while (fatti < n) {
        gira(m, 0.1);
        aggiungi(pezzo);
    }
    gira(m, 2.0);
    verifica(d.inPlay() && d.posizioneSecondi() > 3.0, "caricamento progressivo: il deck suona e avanza mentre il brano arriva");
    // salto oltre il punto decodificato: silenzio ma il deck non si ferma
    auto* t2 = new Traccia();
    t2->riserva(n);
    t2->aggiungi(pcm.data(), 44100, 2);
    Motore m2;
    m2.prepara(48000.0);
    m2.mixer.crossfader = 0.0f;
    t2->trattieni();
    m2.deck[0].carica(t2);
    gira(m2, 0.02);
    m2.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    gira(m2, 0.3);
    m2.deck[0].invia(cmd(ComandoDeck::Vai, 5.0));
    gira(m2, 0.1);
    piccoOltre = gira(m2, 0.5).picco;
    verifica(m2.deck[0].inPlay() && piccoOltre < 1e-3f, "oltre la parte decodificata: silenzio, il deck non si ferma");
    t2->concludi();
    gira(m2, 0.1);
    verifica(!m2.deck[0].inPlay(), "decodifica finita prima: la fine vera del brano ferma il deck");
    Traccia::rilascia(t2);

    a.finisci(*t);
    t->concludi();
    const Waveform w1 = a.waveform();
    const Waveform w2 = analizzaWaveform(*intero);
    bool uguali = w1.livelli.size() == w2.livelli.size();
    for (size_t k = 0; uguali && k < w1.livelli.size(); ++k)
        uguali = w1.livelli[k].fasce == w2.livelli[k].fasce;
    verifica(uguali, "analisi a pezzi: waveform identica a quella in un colpo");
    Traccia::rilascia(t);  // il deck ha ancora il suo: la traccia resta viva
    gira(m, 0.1);
    verifica(d.inPlay() || d.posizioneSecondi() > 0.0, "il deck continua a usare la traccia dopo il rilascio del caricamento");
    delete intero;
}

static void testKeylock() {
    // 1) tono: pitch +8% su un 1000 Hz → senza keylock ~1080 Hz, con keylock ~1000 Hz
    for (bool key : {false, true}) {
        Motore m;
        m.prepara(48000.0);
        Deck& d = m.deck[0];
        d.avvioSecondi = 0.0f;
        d.carica(sinusoide(1000.0, 30.0, 48000.0, 0.5f));
        d.pitch = 0.08f;
        d.keylock = key;
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        m.mixer.master = 1.0f;
        d.invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 1.0);
        std::vector<float> out(2 * 48000);
        m.render(out.data(), 48000);
        const double f = frequenza(out, 48000.0);
        char testo[96];
        std::snprintf(testo, sizeof testo, "pitch +8%% %s keylock: %.0f Hz (atteso %s)", key ? "con" : "senza", f,
                      key ? "1000" : "1080");
        verifica(key ? vicino(f, 1000.0, 10.0) : vicino(f, 1080.0, 10.0), testo);
        if (key) verifica(d.keylockInUso(), "keylock in uso mentre il disco gira al motore");
        if (key) verifica(vicino(d.velocita(), 1.08, 1e-3), "con keylock la velocità resta +8%");
    }

    // 1a) il keylock resta acceso muovendo il pitch e accendendo/spegnendo un loop lontano dalla sua fine
    {
        Motore m;
        m.prepara(48000.0);
        Deck& d = m.deck[0];
        d.avvioSecondi = 0.0f;
        d.carica(sinusoide(1000.0, 30.0, 48000.0, 0.5f));
        d.keylock = true;
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        d.invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 1.0);
        bool sempre = d.keylockInUso();
        std::vector<float> blocco(2 * 96);
        for (int i = 0; i < 1000; ++i) {  // ~2 s: pitch che sale e scende, loop acceso e spento
            if (i % 100 == 0) d.pitch = (i / 100) % 2 ? 0.03f : -0.02f;
            if (i == 300) d.invia(cmd(ComandoDeck::Loop, d.posizioneSecondi(), d.posizioneSecondi() + 2.0));
            if (i == 500) d.invia(cmd(ComandoDeck::Loop, 0.0, 0.0));
            m.render(blocco.data(), 96);
            sempre = sempre && d.keylockInUso();
        }
        verifica(sempre, "keylock sempre in uso muovendo il pitch e col loop acceso/spento");
    }
    // 1a-bis) a un salto di pitch il tono non sbanda (prima: da −6% a +17% per un attimo)
    for (float salto : {0.08f, -0.08f}) {
        Deck d;
        d.prepara(48000.0);
        d.avvioSecondi = 0.0f;
        d.carica(sinusoide(1000.0, 30.0, 48000.0, 0.5f));
        d.keylock = true;
        d.invia(cmd(ComandoDeck::Play, 1.0));
        std::vector<float> l(96), r(96), out;
        for (int i = 0; i < 1000; ++i) d.render(l.data(), r.data(), 96, nullptr);
        d.pitch = salto;
        for (int i = 0; i < 300; ++i) {
            d.render(l.data(), r.data(), 96, nullptr);
            out.insert(out.end(), l.begin(), l.end());
        }
        double fmin = 1e9, fmax = 0.0;
        for (size_t w = 0; w + 480 <= out.size(); w += 480) {  // frequenza a finestre di 10 ms
            std::vector<double> zc;
            for (size_t i = w + 1; i < w + 480; ++i)
                if (out[i - 1] < 0.0f && out[i] >= 0.0f) zc.push_back(static_cast<double>(i - 1) + out[i - 1] / (out[i - 1] - out[i]));
            if (zc.size() < 2) continue;
            const double f = static_cast<double>(zc.size() - 1) / ((zc.back() - zc.front()) / 48000.0);
            fmin = std::min(fmin, f);
            fmax = std::max(fmax, f);
        }
        char testo[96];
        std::snprintf(testo, sizeof testo, "keylock: pitch %+.0f%% di colpo, tono %.0f…%.0f Hz (entro ±2,5%%)", salto * 100.0, fmin, fmax);
        verifica(fmin > 975.0 && fmax < 1025.0, testo);
    }

    // 1b) anche a escursioni grandi (±16%, ±50%) il tono resta quello originale
    for (float pitch : {0.16f, -0.16f, 0.5f, -0.5f}) {
        Motore m;
        m.prepara(48000.0);
        Deck& d = m.deck[0];
        d.avvioSecondi = 0.0f;
        d.carica(sinusoide(1000.0, 30.0, 48000.0, 0.5f));
        d.pitch = pitch;
        d.keylock = true;
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        m.mixer.master = 1.0f;
        d.invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 1.0);
        std::vector<float> out(2 * 48000);
        m.render(out.data(), 48000);
        const double f = frequenza(out, 48000.0);
        char testo[80];
        std::snprintf(testo, sizeof testo, "keylock con pitch %+.0f%%: %.0f Hz (atteso 1000)", pitch * 100.0, f);
        verifica(vicino(f, 1000.0, 10.0) && vicino(d.velocita(), 1.0 + pitch, 1e-3), testo);
    }

    // 2) allineamento: il colpo deve uscire nello stesso istante con e senza keylock (ritardo compensato)
    long momento[2] = {-1, -1};
    for (int k = 0; k < 2; ++k) {
        Motore m;
        m.prepara(48000.0);
        Deck& d = m.deck[0];
        d.avvioSecondi = 0.0f;
        d.carica(colpi(20.0));
        d.keylock = (k == 1);
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        m.mixer.master = 1.0f;
        d.invia(cmd(ComandoDeck::Vai, 2.55));  // a deck fermo: la dissolvenza del salto è muta
        gira(m, 0.05);
        d.invia(cmd(ComandoDeck::Play, 1.0));
        std::vector<float> out(2 * 48000);
        m.render(out.data(), 48000);  // da 2,55 s: il colpo dei 3,0 s arriva dopo 0,45 s = 21600 campioni
        for (long i = 0; i < 48000 && momento[k] < 0; ++i)
            if (std::fabs(out[2 * i]) > 0.1f) momento[k] = i;
        if (k == 1) verifica(d.keylockInUso(), "keylock in uso durante la misura dell'allineamento");
    }
    char testo[112];
    std::snprintf(testo, sizeof testo, "keylock allineato alla puntina (colpo a %ld vs %ld campioni)", momento[1], momento[0]);
    verifica(std::labs(momento[0] - 21600) < 48 && std::labs(momento[1] - momento[0]) < 240, testo);

    // 3) accenderlo mentre suona: niente click; 4) dito sul disco: keylock da parte
    {
        Motore m;
        m.prepara(48000.0);
        Deck& d = m.deck[0];
        d.avvioSecondi = 0.0f;
        d.carica(sinusoide(200.0, 30.0, 48000.0, 0.4f));
        d.pitch = 0.05f;
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        m.mixer.master = 1.0f;
        d.invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 0.5);
        std::vector<float> out(2 * 256);
        float prec = 0.0f, salto = 0.0f;
        for (int b = 0; b < 400; ++b) {
            if (b == 50) d.keylock = true;
            m.render(out.data(), 256);
            for (int i = 0; i < 256; ++i) {
                if (b > 0 || i > 0) salto = std::max(salto, std::fabs(out[2 * i] - prec));
                prec = out[2 * i];
            }
        }
        std::snprintf(testo, sizeof testo, "accendere il keylock mentre suona: niente click (%.4f)", salto);
        verifica(salto < 0.03f && d.keylockInUso(), testo);
        d.invia(cmd(ComandoDeck::ToccoInizio));
        gira(m, 0.05);
        verifica(!d.keylockInUso(), "dito sul disco: il keylock si fa da parte (scratch naturale)");
        d.invia(cmd(ComandoDeck::ToccoFine));
        gira(m, 1.5);
        verifica(d.keylockInUso(), "rilasciato il disco il keylock torna");
    }

    // 5) loop con keylock: continua a suonare, niente buchi
    {
        Motore m;
        m.prepara(48000.0);
        Deck& d = m.deck[0];
        d.avvioSecondi = 0.0f;
        d.carica(sinusoide(300.0, 30.0, 48000.0, 0.4f));
        d.keylock = true;
        d.pitch = 0.04f;
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        m.mixer.master = 1.0f;
        d.invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 1.0);
        d.invia(cmd(ComandoDeck::Loop, 2.0, 3.0));
        std::vector<float> out(2 * 480);
        float minimo = 1.0f;
        for (int b = 0; b < 300; ++b) {  // 3 secondi
            m.render(out.data(), 480);
            float p = 0.0f;
            for (float v : out) p = std::max(p, std::fabs(v));
            if (b > 20) minimo = std::min(minimo, p);
        }
        const double pos = d.posizioneSecondi();
        std::snprintf(testo, sizeof testo, "loop con keylock: resta nel loop (%.2f s) e suona sempre (minimo %.2f)", pos, minimo);
        verifica(pos >= 2.0 && pos < 3.0 && minimo > 0.2f, testo);
    }
}

// Batteria finta: cassa su ogni battito, rullante sul 2 e sul 4, charleston in levare; prima battuta a `inizio` s
// Batteria su battute date (istanti in secondi): cassa su ogni battuta, rullante sui pari, charleston a metà
static Traccia* batteriaSu(const std::vector<double>& battute, double secondi, double sr = 44100.0);

static Traccia* batteria(double bpm, double secondi, double inizio, double sr = 44100.0) {
    std::vector<double> battute;
    for (int k = 0; inizio + k * 60.0 / bpm < secondi; ++k) battute.push_back(inizio + k * 60.0 / bpm);
    return batteriaSu(battute, secondi, sr);
}

static Traccia* batteriaSu(const std::vector<double>& battute, double secondi, double sr) {
    auto* t = new Traccia();
    t->sampleRate = sr;
    const int64_t n = static_cast<int64_t>(secondi * sr);
    std::vector<float> x(static_cast<size_t>(n), 0.0f);
    uint32_t caso = 12345;
    auto rumore = [&caso] {
        caso = caso * 1664525u + 1013904223u;
        return static_cast<float>(caso >> 8) / 8388608.0f - 1.0f;
    };
    for (size_t k = 0; k < battute.size(); ++k) {
        const double tb = battute[k];
        const double battito = k + 1 < battute.size() ? battute[k + 1] - tb : (k > 0 ? tb - battute[k - 1] : 0.5);
        auto aggiungi = [&](double quando, double durata, auto suono) {
            const int64_t a = static_cast<int64_t>(quando * sr);
            for (int64_t i = 0; i < static_cast<int64_t>(durata * sr) && a + i < n; ++i)
                if (a + i >= 0) x[static_cast<size_t>(a + i)] += suono(i / sr);
        };
        aggiungi(tb, 0.25, [](double s) { return 0.8f * static_cast<float>(std::sin(2 * M_PI * 55 * s) * std::exp(-s / 0.08)); });
        if (k % 2 == 1)
            aggiungi(tb, 0.15, [&](double s) { return 0.35f * rumore() * static_cast<float>(std::exp(-s / 0.04)); });
        aggiungi(tb + battito / 2, 0.04, [&](double s) { return 0.15f * rumore() * static_cast<float>(std::exp(-s / 0.01)); });
    }
    std::vector<int16_t> pcm(static_cast<size_t>(n) * 2);
    for (int64_t i = 0; i < n; ++i)
        pcm[static_cast<size_t>(i) * 2] = pcm[static_cast<size_t>(i) * 2 + 1] =
            static_cast<int16_t>(std::clamp(x[static_cast<size_t>(i)], -1.0f, 1.0f) * 32000.0f);
    t->aggiungi(pcm.data(), n, 2);
    return t;
}

// Traccia "vera" per le prove: house con kick (che scende di tono, con click), clap sul 2 e sul 4, charleston sui
// sedicesimi con accenti in levare, charleston aperto e basso in levare (il caso che inganna i rilevatori), pad.
// Tra `breakDa` e `breakA` un break senza cassa né clap (con `soloPad` resta solo il pad).
static Traccia* house(const std::vector<double>& battute, double secondi, double sr, unsigned seme, double breakDa = -1.0,
                      double breakA = -1.0, bool soloPad = false) {
    auto* t = new Traccia(); t->sampleRate = sr;
    const int64_t n = (int64_t)(secondi * sr);
    std::vector<float> x(n, 0.0f);
    uint32_t c = seme;
    auto rnd = [&c] { c = c * 1664525u + 1013904223u; return (float)(c >> 8) / 8388608.0f - 1.0f; };
    auto metti = [&](double quando, double durata, auto suono) {
        int64_t a = (int64_t)(quando * sr);
        for (int64_t i = 0; i < (int64_t)(durata * sr) && a + i < n; ++i) if (a + i >= 0) x[a + i] += suono(i / sr);
    };
    float hpPrec = 0, hpOut = 0;
    for (size_t k = 0; k + 1 < battute.size(); ++k) {
        double tb = battute[k], T = battute[k + 1] - tb;
        const bool inBreak = tb >= breakDa && tb < breakA;
        if (inBreak && soloPad) continue;
        // kick: sinusoide che scende da 150 a 50 Hz, decadimento 250 ms, click iniziale
        double fase = 0;
        if (!inBreak) metti(tb, 0.35, [&](double s) { double f = 50 + 100 * std::exp(-s / 0.03); fase += 2 * M_PI * f / sr; return 0.9f * (float)(std::sin(fase) * std::exp(-s / 0.18)) + (s < 0.002 ? 0.3f * rnd() : 0.0f); });
        // clap sul 2 e sul 4: rumore filtrato con tre colpetti
        if (k % 2 == 1 && !inBreak) metti(tb, 0.2, [&](double s) { float e = (float)(std::exp(-s / 0.05) * (s < 0.03 ? 0.6 + 0.4 * std::cos(2 * M_PI * s / 0.01) : 1.0)); return 0.45f * rnd() * e; });
        // charleston chiusi sui sedicesimi (accenti sul levare), aperto sul levare
        for (int q = 0; q < 4; ++q) {
            double tq = tb + q * T / 4, amp = q == 2 ? 0.0 : (q % 2 ? 0.25 : 0.12);
            if (amp > 0) metti(tq, 0.04, [&](double s) { float r = rnd(); float h = r - hpPrec; hpPrec = r; hpOut = h; return (float)amp * h * (float)std::exp(-s / 0.012); });
        }
        metti(tb + T / 2, 0.18, [&](double s) { float r = rnd(); float h = r - hpPrec; hpPrec = r; return 0.3f * h * (float)std::exp(-s / 0.07); });
        // basso in levare: dente di sega 55 Hz su ogni ottavo in levare
        metti(tb + T / 2, T / 2 * 0.9, [&](double s) { double f = 55.0; double ph = std::fmod(s * f, 1.0); return 0.35f * (float)((2 * ph - 1) * std::min(1.0, s / 0.005) * std::exp(-s / 0.2)); });
    }
    // pad continuo (accordo)
    for (int64_t i = 0; i < n; ++i) { double s = i / sr; x[i] += 0.06f * (float)(std::sin(2 * M_PI * 220 * s) + std::sin(2 * M_PI * 277.2 * s) + std::sin(2 * M_PI * 329.6 * s)); }
    std::vector<int16_t> pcm(n * 2);
    for (int64_t i = 0; i < n; ++i) pcm[2 * i] = pcm[2 * i + 1] = (int16_t)(std::tanh(x[i]) * 30000.0f);
    t->aggiungi(pcm.data(), n, 2);
    return t;
}

static void testBpm() {
    struct Caso {
        double bpm, inizio;
    };
    for (Caso c : {Caso{98.0, 0.37}, Caso{128.0, 0.05}, Caso{90.0, 1.2}, Caso{140.0, 0.6}, Caso{85.5, 0.0}, Caso{121.3, 0.25}}) {
        Traccia* t = batteria(c.bpm, 60.0, c.inizio);
        const Tempo tempo = analizzaTempo(*t);
        // la prima battuta trovata può essere una qualsiasi della griglia: si confronta la fase
        const double battito = 60.0 / c.bpm;
        double scarto = std::fmod(tempo.primoBattito - c.inizio, battito);
        if (scarto < 0) scarto += battito;
        scarto = std::min(scarto, battito - scarto);
        char testo[112];
        std::snprintf(testo, sizeof testo, "BPM %.1f: trovato %.2f, prima battuta sfasata di %.1f ms", c.bpm, tempo.bpm,
                      scarto * 1000.0);
        verifica(vicino(tempo.bpm, c.bpm, 0.1) && scarto < 0.015 && tempo.battiti.empty(), testo);
        delete t;
    }
    // Brano che accelera piano (batterista vero): da 100 a 108 BPM in 3 minuti. La griglia fissa sbaglierebbe di
    // parecchio; quella variabile deve stare sulle battute vere
    {
        std::vector<double> vere;
        double fase = 0.0;
        const double durata = 180.0, passo = 1e-4;
        double prossima = 0.3;
        for (double t = 0.0; t < durata; t += passo) {
            if (t >= prossima) {
                vere.push_back(t);
                prossima = 1e9;
            }
            fase += (100.0 + 8.0 * t / durata) / 60.0 * passo;
            if (fase >= 1.0) {
                fase -= 1.0;
                prossima = t + passo;
            }
        }
        // la prima a 0,3 s, poi una ogni volta che la fase fa un giro
        Traccia* t = batteriaSu(vere, durata);
        const Tempo tempo = analizzaTempo(*t);
        int prese = 0;
        double peggiore = 0.0;
        for (double v : vere) {
            if (v < 2.0 || v > durata - 2.0) continue;
            double vicina = 1e9;
            for (double b : tempo.battiti) vicina = std::min(vicina, std::fabs(b - v));
            if (vicina < 0.005) ++prese;
            peggiore = std::max(peggiore, vicina);
        }
        int contate = 0;
        for (double v : vere) contate += v >= 2.0 && v <= durata - 2.0;
        char testo[140];
        std::snprintf(testo, sizeof testo, "tempo che cambia (100→108 BPM): griglia variabile, %d/%d battute entro 5 ms (peggiore %.1f ms)",
                      prese, contate, peggiore * 1000.0);
        verifica(!tempo.battiti.empty() && prese == contate && peggiore < 0.004, testo);
        delete t;
        // Lo stesso brano con qualche colpo suonato fuori posto (uno ogni 10, 25 ms in ritardo, come in un break o in
        // un campione "storto"): la griglia non deve spezzarsi lì, deve restare sulle battute vere
        std::vector<double> storte = vere;
        for (size_t k = 5; k < storte.size(); k += 10) storte[k] += 0.025;
        Traccia* ts = batteriaSu(storte, durata);
        const Tempo ts_tempo = analizzaTempo(*ts);
        double peggioreS = 0.0, somma = 0.0;
        int quante = 0;
        for (double v : vere) {
            if (v < 2.0 || v > durata - 2.0) continue;
            double vicina = 1e9;
            for (double b : ts_tempo.battiti) vicina = std::min(vicina, std::fabs(b - v));
            peggioreS = std::max(peggioreS, vicina);
            somma += vicina;
            ++quante;
        }
        std::snprintf(testo, sizeof testo, "tempo che cambia con colpi fuori posto: errore medio %.1f ms, peggiore %.1f ms",
                      somma / quante * 1000.0, peggioreS * 1000.0);
        verifica(!ts_tempo.battiti.empty() && somma / quante < 0.003 && peggioreS < 0.008, testo);
        delete ts;
    }
    {  // mix di più brani: 118 BPM, rampa a 124, poi un brano nuovo a 128 sfasato di mezza battuta
        std::vector<double> vere;
        double f = 0.0, prossima = 0.25;
        const double durata = 360.0;
        for (double t = 0.0; t < durata; t += 1e-4) {
            if (t >= prossima) {
                vere.push_back(t);
                prossima = 1e9;
            }
            const double bpm = t < 120.0 ? 118.0 : t < 128.0 ? 118.0 + 6.0 * (t - 120.0) / 8.0 : t < 240.0 ? 124.0 : 128.0;
            if (t >= 240.0 && t - 1e-4 < 240.0) f += 0.5;
            f += bpm / 60.0 * 1e-4;
            if (f >= 1.0) {
                f -= 1.0;
                prossima = t + 1e-4;
            }
        }
        Traccia* t = batteriaSu(vere, durata);
        const Tempo tempo = analizzaTempo(*t);
        int fuori = 0, contate = 0;
        double peggiore = 0.0;
        for (double v : vere) {
            if (v < 2.0 || v > durata - 2.0 || std::fabs(v - 240.0) < 3.0) continue;
            double vicina = 1e9;
            for (double b : tempo.battiti) vicina = std::min(vicina, std::fabs(b - v));
            ++contate;
            fuori += vicina > 0.005;
            peggiore = std::max(peggiore, vicina);
        }
        char testo[140];
        std::snprintf(testo, sizeof testo, "mix (118 → 124 → 128 con cambio di brano): %d/%d battute oltre 5 ms (peggiore %.1f ms)",
                      fuori, contate, peggiore * 1000.0);
        verifica(!tempo.battiti.empty() && fuori == 0, testo);
        delete t;
    }
    {  // tempo fisso con 30 s di pausa (niente batteria) in mezzo: resta la griglia fissa, giusta
        std::vector<double> battute;
        for (int k = 0; 0.2 + k * 60.0 / 124.0 < 150.0; ++k) {
            const double t = 0.2 + k * 60.0 / 124.0;
            if (t < 60.0 || t > 90.0) battute.push_back(t);
        }
        Traccia* t = batteriaSu(battute, 150.0);
        const Tempo tempo = analizzaTempo(*t);
        verifica(vicino(tempo.bpm, 124.0, 0.05) && tempo.battiti.empty(), "BPM fisso con una pausa in mezzo: griglia fissa");
        delete t;
    }
    // traccia house "vera": tempo giusto, griglia fissa sul kick (anche a 174, che sembrava 116)
    for (const double bpm : {124.0, 174.0}) {
        std::vector<double> battute;
        for (double t = 0.31; t < 120.0; t += 60.0 / bpm) battute.push_back(t);
        Traccia* t = house(battute, 120.0, 44100.0, 7);
        const Tempo tempo = analizzaTempo(*t);
        double peggiore = 0.0;
        for (double v : battute) {
            if (v < 2.0 || v > 118.0) continue;
            const double T = 60.0 / tempo.bpm;
            peggiore = std::max(peggiore, std::fabs(tempo.primoBattito + std::round((v - tempo.primoBattito) / T) * T - v));
        }
        char testo[120];
        std::snprintf(testo, sizeof testo, "house %.0f BPM: trovato %.2f, griglia sul kick (peggiore %.1f ms)", bpm, tempo.bpm,
                      peggiore * 1000.0);
        verifica(vicino(tempo.bpm, bpm, 0.05) && tempo.battiti.empty() && peggiore < 0.002, testo);
        delete t;
    }
    // house/techno con un break di 30 s senza cassa (solo pad, oppure solo charleston e basso in levare): il tempo è
    // fisso, la griglia deve restare fissa e sui colpi (prima nel break "cambiava tempo" e perdeva battute: il SYNC
    // saltava e il pitch ballava)
    for (const bool soloPad : {true, false}) {
        std::vector<double> battute;
        for (double t = 0.21; t < 181.0; t += 60.0 / 124.02) battute.push_back(t);
        Traccia* t = house(battute, 180.0, 44100.0, 7, 60.0, 90.0, soloPad);
        const Tempo tempo = analizzaTempo(*t);
        Griglia g;
        g.periodo = 60.0 / tempo.bpm;
        g.primo = tempo.primoBattito;
        if (tempo.battiti.size() >= 2) g.battiti = tempo.battiti;
        double peggiore = 0.0;
        for (size_t k = 4; k + 4 < battute.size(); ++k) {
            double x = g.battutaA(battute[k]) - static_cast<double>(k);
            x -= std::round(g.battutaA(battute[4])) - 4.0;  // la prima battuta trovata può essere un'altra
            peggiore = std::max(peggiore, std::fabs(x) * 60.0 / 124.02);
        }
        char testo[140];
        std::snprintf(testo, sizeof testo, "house con break senza cassa (%s): %.2f BPM, griglia %s, peggiore %.1f ms",
                      soloPad ? "solo pad" : "charleston e basso", tempo.bpm, tempo.battiti.empty() ? "fissa" : "VARIABILE",
                      peggiore * 1000.0);
        verifica(tempo.battiti.empty() && peggiore < 0.003, testo);
        delete t;
    }
    {
        // il tempo cambia del 3% (120 → 123,5): una deriva vera, la griglia deve diventare variabile
        std::vector<double> battute;
        for (double t = 0.2; t < 180.0; t += t < 90.0 ? 0.5 : 60.0 / 123.5) battute.push_back(t);
        Traccia* t = batteriaSu(battute, 180.0);
        const Tempo tempo = analizzaTempo(*t);
        Griglia g;
        g.battiti = tempo.battiti;
        double peggiore = 0.0;
        for (double v : battute) {
            if (v < 2.0 || v > 178.0 || !g.variabile()) continue;
            peggiore = std::max(peggiore, std::fabs(g.tempoDi(std::round(g.battutaA(v))) - v));
        }
        char testo[120];
        std::snprintf(testo, sizeof testo, "tempo che cambia del 3%% (120 → 123,5): griglia %s, peggiore %.1f ms",
                      g.variabile() ? "variabile" : "FISSA", peggiore * 1000.0);
        verifica(g.variabile() && peggiore < 0.015, testo);
        delete t;
    }
    {
        // 140 BPM fisso con un break di solo basso in levare: le battute trovate nel break cadono sui controtempi,
        // ma non è una deriva → griglia fissa
        Traccia* t = kickConBreak(180.0);
        const Tempo tempo = analizzaTempo(*t);
        char testo[120];
        std::snprintf(testo, sizeof testo, "break di basso in levare: %.3f BPM, griglia %s", tempo.bpm,
                      tempo.battiti.empty() ? "fissa" : "VARIABILE");
        verifica(tempo.battiti.empty() && std::fabs(tempo.bpm - 140.0) < 0.05, testo);
        delete t;
    }
    {
        // griglia di partenza sbagliata (0,03 BPM e 9 ms: su 4 minuti ~60 ms di scivolamento): rimessa sui kick veri
        std::vector<double> battute;
        for (double t = 0.33; t < 241.0; t += 60.0 / 125.0) battute.push_back(t);
        Traccia* t = house(battute, 240.0, 44100.0, 3);
        Tempo tempo;
        tempo.bpm = 125.03;
        tempo.primoBattito = 0.33 + 0.009;
        affinaSuiKick(tempo, *t);
        double peggiore = 0.0;
        const double T = 60.0 / tempo.bpm;
        for (double v : battute) {
            if (v > 239.0) continue;
            peggiore = std::max(peggiore, std::fabs(tempo.primoBattito + std::round((v - tempo.primoBattito) / T) * T - v));
        }
        char testo[140];
        std::snprintf(testo, sizeof testo, "griglia sui kick: da 125,03 BPM e +9 ms a %.4f BPM, kick entro %.2f ms per 4 minuti",
                      tempo.bpm, peggiore * 1000.0);
        verifica(vicino(tempo.bpm, 125.0, 0.0005) && peggiore < 0.0015, testo);
        delete t;
    }
    Traccia* tono = sinusoide(440.0, 20.0);
    verifica(analizzaTempo(*tono).bpm == 0.0, "BPM: un tono continuo non ha tempo (0)");
    delete tono;
}

// SYNC continuo: il deck B segue tempo e battute del deck A, anche se il brano di A cambia tempo
static void testSincro() {
    auto griglia = [](double bpm, double primo) {
        auto* g = new Griglia();
        g->periodo = 60.0 / bpm;
        g->primo = primo;
        return g;
    };
    auto fase = [](const Griglia& ga, double pa, const Griglia& gb, double pb) {
        double x = ga.battutaA(pa) - gb.battutaA(pb);
        return x - std::round(x);
    };
    {
        Motore m;
        m.prepara(48000.0);
        m.deck[0].carica(batteria(124.0, 40.0, 0.1, 48000.0));
        m.deck[1].carica(batteria(118.0, 40.0, 0.37, 48000.0));
        Griglia ga, gb;
        ga.periodo = 60.0 / 124.0;
        ga.primo = 0.1;
        gb.periodo = 60.0 / 118.0;
        gb.primo = 0.37;
        m.deck[0].impostaGriglia(griglia(124.0, 0.1));
        m.deck[1].impostaGriglia(griglia(118.0, 0.37));
        m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 1.0);
        m.deck[1].invia(cmd(ComandoDeck::Vai, 3.3));  // fuori fase apposta
        m.deck[1].sincro = true;
        m.deck[1].invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 1.0);
        double peggiore = 0.0;
        for (int k = 0; k < 40; ++k) {
            gira(m, 0.5);
            peggiore = std::max(peggiore, std::fabs(fase(ga, m.deck[0].posizioneSecondi(), gb, m.deck[1].posizioneSecondi())));
        }
        char testo[120];
        std::snprintf(testo, sizeof testo, "SYNC: 118 → 124 BPM, velocità %.4f, battute allineate (scarto massimo %.1f ms)",
                      m.deck[1].velocita(), peggiore * 60.0 / 124.0 * 1000.0);
        verifica(vicino(m.deck[1].velocita(), 124.0 / 118.0, 0.002) && peggiore * 60.0 / 124.0 < 0.003, testo);
        verifica(vicino(m.deck[1].pitchEffettivo(), 124.0 / 118.0 - 1.0, 0.002), "SYNC: il pitch effettivo si legge (per il fader)");
        // spento: torna il pitch del fader
        m.deck[1].sincro = false;
        gira(m, 0.1);
        verifica(vicino(m.deck[1].velocita(), 1.0, 0.002), "SYNC spento: torna il pitch del fader");
    }
    {
        // guida che accelera piano da 120 a 126 BPM in 60 s (griglia variabile), chi segue è a 122 fisso
        std::vector<double> vere;
        double f = 0.0, prossima = 0.2;
        for (double t = 0.2; t < 70.0; t += 1e-4) {  // la fase parte con la prima battuta
            if (t >= prossima) {
                vere.push_back(t);
                prossima = 1e9;
            }
            f += (120.0 + 6.0 * std::min(t, 60.0) / 60.0) / 60.0 * 1e-4;
            if (f >= 1.0) {
                f -= 1.0;
                prossima = t + 1e-4;
            }
        }
        Motore m;
        m.prepara(48000.0);
        m.deck[0].carica(batteriaSu(vere, 70.0, 48000.0));
        m.deck[1].carica(batteria(122.0, 70.0, 0.05, 48000.0));
        auto* gv = new Griglia();
        gv->battiti = vere;
        Griglia ga = *gv, gb;
        gb.periodo = 60.0 / 122.0;
        gb.primo = 0.05;
        m.deck[0].impostaGriglia(gv);
        m.deck[1].impostaGriglia(griglia(122.0, 0.05));
        m.deck[1].sincro = true;
        m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
        m.deck[1].invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 2.0);
        double peggiore = 0.0;
        for (int k = 0; k < 110; ++k) {
            gira(m, 0.5);
            peggiore = std::max(peggiore, std::fabs(fase(ga, m.deck[0].posizioneSecondi(), gb, m.deck[1].posizioneSecondi())));
        }
        // fase libera (scelta dell'utente): segue il tempo ma può scivolare; un tocco su SYNC la rimette a posto
        verifica(peggiore * 0.49 > 0.0035, "SYNC fase libera: sul brano che accelera nessuna correzione automatica");
        m.deck[1].invia(cmd(ComandoDeck::Allinea));
        gira(m, 0.05);
        const double ora = std::fabs(fase(ga, m.deck[0].posizioneSecondi(), gb, m.deck[1].posizioneSecondi()));
        char testo[120];
        std::snprintf(testo, sizeof testo, "SYNC: tocco su SYNC acceso, battute di nuovo insieme (%.1f ms; prima fino a %.1f ms)",
                      ora * 0.49 * 1000.0, peggiore * 0.49 * 1000.0);
        verifica(ora * 0.49 < 0.0015, testo);
    }
}

// SYNC stabile come sui programmi da DJ: anche se la griglia della guida ha le piccole imprecisioni di un brano vero
// (battute spostate a caso di ±4 ms), il pitch di chi segue (quello sul fader) non balla e le battute restano insieme
static void testSincroStabile() {
    std::vector<double> imprecise;
    uint32_t caso = 99;
    for (int k = 0; 0.3 + k * 60.0 / 124.0 < 90.0; ++k) {
        caso = caso * 1664525u + 1013904223u;
        const double rumore = (static_cast<double>(caso >> 8) / 8388608.0 - 1.0) * 0.004;
        imprecise.push_back(0.3 + k * 60.0 / 124.0 + rumore);
    }
    std::vector<double> vere;
    for (int k = 0; 0.3 + k * 60.0 / 124.0 < 90.0; ++k) vere.push_back(0.3 + k * 60.0 / 124.0);
    Motore m;
    m.prepara(48000.0);
    m.deck[0].carica(batteriaSu(vere, 90.0, 48000.0));
    m.deck[1].carica(batteria(120.0, 90.0, 0.1, 48000.0));
    auto* ga = new Griglia();
    ga->battiti = imprecise;
    auto* gb = new Griglia();
    gb->periodo = 0.5;
    gb->primo = 0.1;
    m.deck[0].impostaGriglia(ga);
    m.deck[1].impostaGriglia(gb);
    m.deck[1].sincro = true;
    m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    m.deck[1].invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 5.0);
    float minimo = 1.0f, massimo = -1.0f;
    double peggiore = 0.0;
    for (int k = 0; k < 160; ++k) {
        gira(m, 0.5);
        minimo = std::min(minimo, m.deck[1].pitchEffettivo());
        massimo = std::max(massimo, m.deck[1].pitchEffettivo());
        // scarto tra i colpi veri: battute vere di A contro la griglia fissa (giusta) di B
        Griglia veraA;
        veraA.periodo = 60.0 / 124.0;
        veraA.primo = 0.3;
        double x = veraA.battutaA(m.deck[0].posizioneSecondi()) - gb->battutaA(m.deck[1].posizioneSecondi());
        x -= std::round(x);
        peggiore = std::max(peggiore, std::fabs(x) * 60.0 / 124.0);
    }
    char testo[140];
    std::snprintf(testo, sizeof testo, "SYNC stabile: il pitch sul fader varia di %.3f%% (griglia imprecisa ±4 ms), colpi insieme entro %.1f ms",
                  (massimo - minimo) * 100.0, peggiore * 1000.0);
    verifica(massimo - minimo < 0.001f && vicino(massimo, 124.0 / 120.0 - 1.0, 0.002) && peggiore < 0.006, testo);
}

// SYNC che non perde il flow: la guida muove il pitch (+4% in 2 s, poi uno scatto di +2% come un fader MIDI): chi
// segue la segue nello stesso istante (fase sempre entro 1 ms, niente salti, nessun "rimbalzo" di velocità). Poi la
// guida salta fuori fase (hot cue senza quantize): se chi segue è in onda NON salta (si rimette piano); se ha il fader
// abbassato (lo si prepara in cuffia) si rimette in battuta subito, con un salto.
static void testSincroGuidaMossa() {
    Motore m;
    m.prepara(48000.0);
    m.deck[0].carica(batteria(124.0, 60.0, 0.1, 48000.0));
    m.deck[1].carica(batteria(118.0, 60.0, 0.37, 48000.0));
    auto* ga = new Griglia();
    ga->periodo = 60.0 / 124.0;
    ga->primo = 0.1;
    auto* gb = new Griglia();
    gb->periodo = 60.0 / 118.0;
    gb->primo = 0.37;
    const Griglia a = *ga, b = *gb;
    m.deck[0].impostaGriglia(ga);
    m.deck[1].impostaGriglia(gb);
    m.deck[1].sincro = true;
    m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    m.deck[1].invia(cmd(ComandoDeck::Vai, 5.3));
    m.deck[1].invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 2.0);
    const int blocco = 192;
    std::vector<float> out(blocco * 2);
    auto fase = [&] {
        double x = a.battutaA(m.deck[0].posizioneSecondi()) - b.battutaA(m.deck[1].posizioneSecondi());
        return (x - std::round(x)) * 60.0 / 124.0 / (1.0 + m.deck[0].pitch.load());
    };
    double peggiore = 0.0, vMax = 0.0, prima = 0.0, vPrima = 0.0;
    int salti = 0;
    // fa girare il motore contando i salti di chi segue; `mossa(t)` cambia qualcosa prima di ogni blocco
    auto suona = [&](double secondi, auto mossa) {
        prima = m.deck[1].posizioneSecondi();
        vPrima = m.deck[1].velocita();
        for (int i = 0; i < static_cast<int>(48000 * secondi / blocco); ++i) {
            mossa(i * blocco / 48000.0, i);
            m.render(out.data(), blocco);
            const double v = m.deck[1].velocita(), pos = m.deck[1].posizioneSecondi();
            if (std::fabs(pos - prima - 0.5 * (v + vPrima) * blocco / 48000.0) > 0.001) ++salti;
            prima = pos;
            vPrima = v;
            vMax = std::max(vMax, static_cast<double>(v));
            peggiore = std::max(peggiore, std::fabs(fase()));
        }
    };
    suona(6.0, [&](double t, int i) {
        if (t >= 1.0 && i % 5 == 0) m.deck[0].pitch = static_cast<float>(0.04 * std::min(1.0, (t - 1.0) / 2.0));
        if (t >= 4.5) m.deck[0].pitch = 0.06f;  // scatto di +2%
    });
    const double atteso = 1.06 * 124.0 / 118.0;
    char testo[160];
    std::snprintf(testo, sizeof testo, "SYNC: guida +4%% col fader e scatto di +2%%, chi segue resta in battuta (peggiore %.2f ms, salti %d, velocità max %.4f su %.4f)",
                  peggiore * 1000.0, salti, vMax, atteso);
    verifica(peggiore < 0.001 && salti == 0 && vMax < atteso * 1.001, testo);
    // chi segue è in onda: la guida salta, lui no
    salti = 0;
    m.deck[0].invia(cmd(ComandoDeck::Vai, m.deck[0].posizioneSecondi() + 0.137));  // fuori fase di 137 ms
    suona(1.0, [](double, int) {});
    std::snprintf(testo, sizeof testo, "SYNC: la guida salta, chi segue in onda non salta (salti %d)", salti);
    verifica(salti == 0, testo);
    // fase a richiesta: anche col fader giù chi segue resta dov'è finché non si tocca SYNC, poi si riallinea subito
    m.mixer.canale[1].volume = 0.0f;
    m.deck[0].invia(cmd(ComandoDeck::Vai, m.deck[0].posizioneSecondi() + 0.137));
    gira(m, 0.5);
    const double fuori = std::fabs(fase());
    m.deck[1].invia(cmd(ComandoDeck::Allinea));
    gira(m, 0.03);
    std::snprintf(testo, sizeof testo, "SYNC: la guida salta, chi segue resta fuori fase (%.1f ms) finché non si tocca SYNC (poi %.2f ms)",
                  fuori * 1000.0, std::fabs(fase()) * 1000.0);
    verifica(fuori > 0.05 && std::fabs(fase()) < 0.001, testo);
    // chi segue in onda, la guida ferma e preparata in cuffia (fader giù): parte fuori fase, chi segue non si muove
    m.mixer.canale[1].volume = 0.8f;
    m.mixer.canale[0].volume = 0.0f;
    m.deck[0].invia(cmd(ComandoDeck::Play, 0.0));
    gira(m, 0.5);
    m.deck[0].invia(cmd(ComandoDeck::Vai, 20.0 + 0.2));
    m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    salti = 0;
    vMax = 0.0;
    double vMin = 9.0;
    for (int k = 0; k < 20; ++k) {
        suona(0.1, [](double, int) {});
        vMin = std::min(vMin, static_cast<double>(m.deck[1].velocita()));
    }
    std::snprintf(testo, sizeof testo, "SYNC: la guida parte in cuffia, chi segue in onda non salta e non piega il pitch (salti %d, %.4f…%.4f)",
                  salti, vMin, vMax);
    verifica(salti == 0 && vMax - vMin < 0.0005, testo);
}

// SYNC con fase libera: uno scratch su chi segue lo lascia spostato (come due giradischi), Play non lo rimette a posto
static void testSincroFaseLibera() {
    Motore m;
    m.prepara(48000.0);
    m.deck[0].carica(batteria(124.0, 60.0, 0.1, 48000.0));
    m.deck[1].carica(batteria(124.0, 60.0, 0.1, 48000.0));
    auto* ga = new Griglia();
    ga->periodo = 60.0 / 124.0;
    ga->primo = 0.1;
    auto* gb = new Griglia(*ga);
    const Griglia a = *ga;
    m.deck[0].impostaGriglia(ga);
    m.deck[1].impostaGriglia(gb);
    m.deck[1].sincro = true;
    m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    m.deck[1].invia(cmd(ComandoDeck::Vai, 5.2));
    m.deck[1].invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 2.0);
    auto fase = [&] {
        double x = a.battutaA(m.deck[0].posizioneSecondi()) - a.battutaA(m.deck[1].posizioneSecondi());
        return std::fabs(x - std::round(x)) * 60.0 / 124.0;
    };
    verifica(fase() < 0.001, "SYNC fase libera: all'aggancio le battute si allineano");
    m.deck[1].invia(cmd(ComandoDeck::ToccoInizio));
    m.deck[1].invia(cmd(ComandoDeck::ToccoSposta, -0.08));
    gira(m, 0.3);
    m.deck[1].invia(cmd(ComandoDeck::ToccoFine));
    gira(m, 3.0);
    const double dopo = fase();
    m.deck[1].invia(cmd(ComandoDeck::Play, 0.0));
    gira(m, 0.2);
    m.deck[1].invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 2.0);
    char testo[140];
    std::snprintf(testo, sizeof testo, "SYNC fase libera: dopo uno scratch resta spostato (%.1f ms) anche ripartendo (%.1f ms)",
                  dopo * 1000.0, fase() * 1000.0);
    verifica(dopo > 0.02 && fase() > 0.02, testo);

    // pitch bend col SYNC acceso: sposta le battute (su chi segue e sulla guida) e il tempo torna quello di prima
    for (int d = 0; d < 2; ++d) {
        m.deck[1].invia(cmd(ComandoDeck::Allinea));
        gira(m, 0.1);
        m.deck[d].spinta = 0.04f;
        gira(m, 1.0);
        m.deck[d].spinta = 0.0f;
        gira(m, 0.3);
        const double spinto = fase();
        gira(m, 2.0);
        std::snprintf(testo, sizeof testo, "SYNC: pitch bend +4%% per 1 s sul deck %c sposta di %.1f ms e poi resta lì (%.1f ms)",
                      d == 0 ? 'A' : 'B', spinto * 1000.0, fase() * 1000.0);
        verifica(std::fabs(spinto - 0.04) < 0.003 && std::fabs(fase() - spinto) < 0.002, testo);
    }

    // con SLIP lo scratch non sposta: lasciato il disco si torna dove il brano sarebbe arrivato, in battuta
    m.deck[1].invia(cmd(ComandoDeck::Allinea));
    gira(m, 0.1);
    m.deck[1].slip = true;
    m.deck[1].invia(cmd(ComandoDeck::ToccoInizio));
    m.deck[1].invia(cmd(ComandoDeck::ToccoSposta, -0.08));
    gira(m, 0.3);
    m.deck[1].invia(cmd(ComandoDeck::ToccoFine));
    gira(m, 1.0);
    std::snprintf(testo, sizeof testo, "SYNC + SLIP: dopo lo scratch di nuovo in battuta (%.2f ms)", fase() * 1000.0);
    verifica(fase() < 0.001, testo);
    m.deck[1].slip = false;

    // richiesta che non si può fare (guida col dito) con chi segue in onda: si annulla, niente salto più tardi
    m.deck[0].invia(cmd(ComandoDeck::Vai, m.deck[0].posizioneSecondi() + 0.137));
    m.deck[0].invia(cmd(ComandoDeck::ToccoInizio));
    m.deck[1].invia(cmd(ComandoDeck::Allinea));
    gira(m, 0.2);
    m.deck[0].invia(cmd(ComandoDeck::ToccoFine));
    gira(m, 1.5);  // la guida riprende la velocità (frizione)
    const double primaDiPoi = fase();
    gira(m, 2.0);
    std::snprintf(testo, sizeof testo, "SYNC: richiesta con la guida sotto il dito annullata, niente salto dopo (%.1f → %.1f ms)",
                  primaDiPoi * 1000.0, fase() * 1000.0);
    verifica(primaDiPoi > 0.02 && std::fabs(fase() - primaDiPoi) < 0.002, testo);

    // brano nuovo su un deck col SYNC acceso, poi Play: si allinea (è come un aggancio)
    m.deck[1].carica(batteria(124.0, 60.0, 0.1, 48000.0));
    m.deck[1].impostaGriglia(new Griglia(a));
    gira(m, 0.05);
    m.deck[1].invia(cmd(ComandoDeck::Vai, 9.33));
    m.deck[1].invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 1.5);
    std::snprintf(testo, sizeof testo, "SYNC: brano nuovo col SYNC acceso, al Play le battute si allineano (%.2f ms)", fase() * 1000.0);
    verifica(fase() < 0.001, testo);

    // SYNC acceso a deck fermo: l'allineamento aspetta il Play
    m.deck[1].sincro = false;
    m.deck[1].invia(cmd(ComandoDeck::Play, 0.0));
    gira(m, 0.5);
    m.deck[1].invia(cmd(ComandoDeck::Vai, 12.21));
    gira(m, 0.05);
    m.deck[1].sincro = true;
    gira(m, 1.0);
    m.deck[1].invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 1.5);
    std::snprintf(testo, sizeof testo, "SYNC acceso da fermo: al Play le battute si allineano (%.2f ms)", fase() * 1000.0);
    verifica(fase() < 0.001, testo);
}

// SYNC spostato da un deck all'altro (come fa l'app: chi seguiva resta al pitch che aveva, l'altro diventa chi segue):
// le battute restano insieme, nessuno dei due salta o cambia velocità
static void testSincroScambiato() {
    Motore m;
    m.prepara(48000.0);
    m.deck[0].carica(batteria(124.0, 90.0, 0.1, 48000.0));
    m.deck[1].carica(batteria(118.0, 90.0, 0.37, 48000.0));
    auto* ga = new Griglia();
    ga->periodo = 60.0 / 124.0;
    ga->primo = 0.1;
    auto* gb = new Griglia();
    gb->periodo = 60.0 / 118.0;
    gb->primo = 0.37;
    const Griglia a = *ga, b = *gb;
    m.deck[0].impostaGriglia(ga);
    m.deck[1].impostaGriglia(gb);
    m.deck[0].pitch = 0.02f;
    m.deck[1].sincro = true;
    m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    m.deck[1].invia(cmd(ComandoDeck::Vai, 7.7));
    m.deck[1].invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 5.0);
    // l'app: B resta al tempo a cui suonava davvero (pitch effettivo del motore), SYNC spento su B, acceso su A
    m.deck[1].pitch = m.deck[1].pitchEffettivo();
    m.deck[1].sincro = false;
    m.deck[0].sincro = true;
    const int blocco = 192;
    std::vector<float> out(blocco * 2);
    double peggiore = 0.0, prima[2], vPrima[2];
    float vMin[2] = {9, 9}, vMax[2] = {0, 0};
    int salti = 0;
    for (int d = 0; d < 2; ++d) {
        prima[d] = m.deck[d].posizioneSecondi();
        vPrima[d] = m.deck[d].velocita();
    }
    for (int i = 0; i < 48000 * 30 / blocco; ++i) {
        m.render(out.data(), blocco);
        for (int d = 0; d < 2; ++d) {
            const double v = m.deck[d].velocita(), pos = m.deck[d].posizioneSecondi();
            if (std::fabs(pos - prima[d] - 0.5 * (v + vPrima[d]) * blocco / 48000.0) > 0.001) ++salti;
            prima[d] = pos;
            vPrima[d] = v;
            if (i > 10) {
                vMin[d] = std::min(vMin[d], static_cast<float>(v));
                vMax[d] = std::max(vMax[d], static_cast<float>(v));
            }
        }
        double x = a.battutaA(m.deck[0].posizioneSecondi()) - b.battutaA(m.deck[1].posizioneSecondi());
        peggiore = std::max(peggiore, std::fabs(x - std::round(x)) * 60.0 / 124.0);
    }
    char testo[180];
    std::snprintf(testo, sizeof testo, "SYNC spostato da B ad A: battute insieme (peggiore %.2f ms), salti %d, velocità A ±%.3f%%, B ±%.3f%%",
                  peggiore * 1000.0, salti, (vMax[0] - vMin[0]) * 50.0, (vMax[1] - vMin[1]) * 50.0);
    verifica(peggiore < 0.001 && salti == 0 && vMax[0] - vMin[0] < 0.001f && vMax[1] - vMin[1] < 2e-5f, testo);
}

// Loop agganciato ai colpi veri: la griglia chiesta è 12 ms in ritardo, il loop va sui colpi (un attimo prima)
static void testLoopAgganciato() {
    Motore m;
    m.prepara(48000.0);
    m.deck[0].carica(batteria(120.0, 20.0, 0.2, 48000.0));
    gira(m, 0.01);
    ComandoDeck c = cmd(ComandoDeck::Loop, 0.2 + 5 * 0.5 + 0.012, 0.2 + 9 * 0.5 + 0.012);
    c.aggancia = true;
    m.deck[0].invia(c);
    gira(m, 0.01);
    const double inizio = m.deck[0].loopInizioSecondi(), fine = m.deck[0].loopFineSecondi();
    char testo[140];
    std::snprintf(testo, sizeof testo, "loop agganciato ai colpi: inizio %+.1f ms, fine %+.1f ms dal colpo vero",
                  (inizio - (0.2 + 2.5)) * 1000.0, (fine - (0.2 + 4.5)) * 1000.0);
    verifica(inizio > 2.7 - 0.002 && inizio <= 2.7 && fine > 4.7 - 0.002 && fine <= 4.7, testo);
    // traccia house: griglia 10 ms in ritardo, il loop va sul kick (non sul charleston né sul basso)
    {
        std::vector<double> battute;
        for (double t = 0.31; t < 20.0; t += 60.0 / 124.0) battute.push_back(t);
        Motore mh;
        mh.prepara(48000.0);
        mh.deck[0].carica(house(battute, 20.0, 48000.0, 5));
        gira(mh, 0.01);
        ComandoDeck ch = cmd(ComandoDeck::Loop, battute[8] + 0.010, battute[12] + 0.010);
        ch.aggancia = true;
        mh.deck[0].invia(ch);
        gira(mh, 0.01);
        const double i = mh.deck[0].loopInizioSecondi() - battute[8], f = mh.deck[0].loopFineSecondi() - battute[12];
        std::snprintf(testo, sizeof testo, "loop su traccia house: sul kick (inizio %+.1f ms, fine %+.1f ms)", i * 1000.0, f * 1000.0);
        verifica(i > -0.002 && i <= 0.0005 && f > -0.002 && f <= 0.0005, testo);
    }
    // senza aggancio resta dove chiesto
    m.deck[0].invia(cmd(ComandoDeck::Loop, 2.712, 4.712));
    gira(m, 0.01);
    verifica(vicino(m.deck[0].loopInizioSecondi(), 2.712, 1e-9), "loop senza aggancio: dove chiesto");
    // nel silenzio (nessun colpo vicino) resta dove chiesto
    Motore m2;
    m2.prepara(48000.0);
    m2.deck[0].carica(sinusoide(220.0, 10.0, 48000.0));
    gira(m2, 0.01);
    ComandoDeck c2 = cmd(ComandoDeck::Loop, 2.0, 4.0);
    c2.aggancia = true;
    m2.deck[0].invia(c2);
    gira(m2, 0.01);
    verifica(vicino(m2.deck[0].loopInizioSecondi(), 2.0, 1e-9) && vicino(m2.deck[0].loopFineSecondi(), 4.0, 1e-9),
             "loop agganciato su un suono senza colpi: resta sulla griglia");
}

static std::string fileTemporaneo(const char* nome) {
    const char* dir = std::getenv("TMPDIR");
    return std::string(dir ? dir : "/tmp") + "/" + nome;
}

static void testRegistrazione() {
    Motore m;
    m.prepara(48000.0);
    m.deck[0].avvioSecondi = 0.0f;
    m.deck[0].carica(sinusoide(440.0, 30.0));
    m.mixer.crossfader = 0.0f;
    m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 0.2);

    const std::string percorso = fileTemporaneo("dvs_test_rec.wav");
    verifica(m.registratore.avviaSuFile(percorso.c_str(), 48000), "REC: si avvia");
    verifica(!m.registratore.avviaSuFile(percorso.c_str(), 48000), "REC: non si avvia due volte");
    // 2 secondi di mix, tenendo una copia di quello che esce
    std::vector<float> atteso;
    std::vector<float> out(2 * 192);
    for (int i = 0; i < 500; ++i) {
        m.render(out.data(), 192);
        atteso.insert(atteso.end(), out.begin(), out.end());
    }
    m.registratore.ferma();
    verifica(!m.registratore.attiva() && m.registratore.framePersi() == 0, "REC: fermata, nessun frame perso");

    FILE* f = std::fopen(percorso.c_str(), "rb");
    std::vector<unsigned char> wav;
    if (f) {
        unsigned char buf[65536];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) wav.insert(wav.end(), buf, buf + n);
        std::fclose(f);
    }
    auto u32 = [&](size_t o) { return wav[o] | (wav[o + 1] << 8) | (wav[o + 2] << 16) | (uint32_t(wav[o + 3]) << 24); };
    const bool intestazioneOk = wav.size() > 44 && std::memcmp(wav.data(), "RIFF", 4) == 0 &&
                                std::memcmp(wav.data() + 8, "WAVE", 4) == 0 && u32(24) == 48000 &&
                                u32(40) == wav.size() - 44 && u32(4) == wav.size() - 8;
    verifica(intestazioneOk, "REC: file WAV valido con le dimensioni giuste");
    const size_t frame = (wav.size() - 44) / 4;
    verifica(frame == atteso.size() / 2, "REC: durata giusta (2 secondi)");
    float diff = 0.0f;
    for (size_t i = 0; i < std::min(frame * 2, atteso.size()); ++i) {
        const int16_t v = static_cast<int16_t>(wav[44 + 2 * i] | (wav[44 + 2 * i + 1] << 8));
        diff = std::max(diff, std::fabs(v / 32767.0f - atteso[i]));
    }
    verifica(diff < 1e-3f, "REC: il file contiene esattamente il mix");
    std::remove(percorso.c_str());
}

static void testCacheWaveform() {
    Traccia* t = sinusoide(3000.0, 4.0);
    const Waveform w = analizzaWaveform(*t);
    const std::string percorso = fileTemporaneo("dvs_test.wavef");
    Tempo tempo;
    tempo.bpm = 98.5;
    tempo.primoBattito = 0.37;
    tempo.battiti = {0.37, 0.98, 1.6, 2.21};
    Waveform letta;
    Tempo tempoLetto;
    const bool ok = salvaWaveform(w, tempo, percorso.c_str()) && caricaWaveform(percorso.c_str(), letta, tempoLetto);
    bool uguale = ok && letta.livelli.size() == w.livelli.size();
    for (size_t i = 0; uguale && i < w.livelli.size(); ++i)
        uguale = letta.livelli[i].fasce == w.livelli[i].fasce && letta.livelli[i].framePerColonna == w.livelli[i].framePerColonna;
    verifica(uguale && tempoLetto.bpm == 98.5 && tempoLetto.primoBattito == 0.37 && tempoLetto.battiti == tempo.battiti,
             "waveform e tempo salvati e ricaricati identici (tutti i livelli)");
    // file rovinato: rifiutato senza danni
    if (FILE* f = std::fopen(percorso.c_str(), "r+b")) {
        std::fseek(f, 0, SEEK_SET);
        std::fputc('X', f);
        std::fclose(f);
    }
    Waveform rovinata;
    verifica(!caricaWaveform(percorso.c_str(), rovinata, tempoLetto), "waveform: file rovinato rifiutato");
    verifica(!caricaWaveform(fileTemporaneo("non_esiste.wavef").c_str(), rovinata, tempoLetto),
             "waveform: file mancante rifiutato");
    std::remove(percorso.c_str());
    delete t;
}

// --- Effetti ---------------------------------------------------------------------------------------------------

// Passa `in` (stereo uguale sui due canali) dall'effetto a blocchi da 192; `cambia(campione)` può toccare i comandi.
template <class F>
static std::vector<float> passaEffetto(Effetto& e, const std::vector<float>& in, F cambia) {
    std::vector<float> l(in), r(in);
    for (size_t i = 0; i < in.size(); i += 192) {
        cambia(i);
        const int n = static_cast<int>(std::min<size_t>(192, in.size() - i));
        e.render(l.data() + i, r.data() + i, n);
    }
    for (size_t i = 0; i < l.size(); ++i) l[i] = 0.5f * (l[i] + r[i]);
    return l;
}

// Somiglianza tra due segnali (correlazione, 1 = stessa forma anche se uno è più basso)
struct Somiglia {
    double xy = 0, xx = 0, yy = 0;
    void add(float a, float b) { xy += double(a) * b; xx += double(a) * a; yy += double(b) * b; }
    double r() const { return xy / std::sqrt(xx * yy + 1e-30); }
};

static float piccoTra(const std::vector<float>& v, double da, double a, double sr) {
    float p = 0.0f;
    for (size_t i = static_cast<size_t>(da * sr); i < std::min(v.size(), static_cast<size_t>(a * sr)); ++i)
        p = std::max(p, std::fabs(v[i]));
    return p;
}

static bool tuttiFiniti(const std::vector<float>& v) {
    for (float x : v)
        if (!std::isfinite(x)) return false;
    return true;
}

static void testEffetti() {
    const double sr = 48000.0;
    // colpo a 50 ms: l'effetto acceso entra con una dissolvenza di ~15 ms
    std::vector<float> click(static_cast<size_t>(3 * sr), 0.0f);
    click[2400] = 1.0f;

    {  // ECHO a 1 battito con battito da 0,25 s: eco a 0,25 s, poi a 0,5 s più piano
        Effetto e;
        e.prepara(sr);
        e.scelta[kEcho] = 4;
        e.secondiBattito = 0.25f;
        e.param1[kEcho] = 0.5f;
        e.dryWet[kEcho] = 1.0f;
        e.acceso[kEcho] = true;
        const auto y = passaEffetto(e, click, [](size_t) {});
        size_t dove = 1000;
        for (size_t i = 3000; i < static_cast<size_t>(0.45 * sr); ++i)
            if (std::fabs(y[i]) > std::fabs(y[dove])) dove = i;
        verifica(std::labs(static_cast<long>(dove) - static_cast<long>(0.30 * sr)) <= 2, "echo: prima eco dopo 1 battito");
        const float p1 = piccoTra(y, 0.25, 0.35, sr), p2 = piccoTra(y, 0.5, 0.6, sr);
        verifica(p1 > 0.3f && p2 > 0.05f && p2 < p1, "echo: la seconda eco è più piano della prima");
        verifica(tuttiFiniti(y), "echo: nessun valore non valido");
    }
    {  // spento subito dopo il colpo: la coda continua (come sui mixer), ma riaccendendo dopo non torna l'eco vecchia
        Effetto e;
        e.prepara(sr);
        e.scelta[kEcho] = 4;
        e.secondiBattito = 0.25f;
        e.param1[kEcho] = 0.3f;
        e.dryWet[kEcho] = 1.0f;
        e.acceso[kEcho] = true;
        const auto y = passaEffetto(e, click, [&](size_t i) { if (i >= 9600) e.acceso[kEcho] = false; });
        verifica(piccoTra(y, 0.25, 0.35, sr) > 0.3f, "echo: la coda continua dopo lo spegnimento");
        std::vector<float> silenzio(static_cast<size_t>(sr), 0.0f);
        passaEffetto(e, silenzio, [](size_t) {});
        e.acceso[kEcho] = true;
        const auto z = passaEffetto(e, silenzio, [](size_t) {});
        verifica(piccoTra(z, 0.0, 1.0, sr) < 1e-4f, "echo: riaccesa, niente eco vecchia");
    }
    {  // spento e senza code: il suono passa identico
        Effetto e;
        e.prepara(sr);
        e.dryWet[kEcho] = 0.8f;
        std::vector<float> in(48000);
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.5f * static_cast<float>(std::sin(0.03 * static_cast<double>(i)));
        const auto y = passaEffetto(e, in, [](size_t) {});
        bool uguale = true;
        for (size_t i = 0; i < in.size(); ++i) uguale = uguale && y[i] == in[i];
        verifica(uguale, "fx spento: il suono passa identico");
    }
    {  // BEAT ECHO: cambiando TEMPO (1/4 → 1/2 → 3/16) il tono delle ripetizioni non scivola e non ci sono scatti
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.scelta[kEcho] = 2;
        e.dryWet[kEcho] = 0.5f;
        std::vector<float> in(static_cast<size_t>(3 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.3f * static_cast<float>(std::sin(2.0 * 3.14159265358979 * 1000.0 * i / sr));
        const auto y = passaEffetto(e, in, [&](size_t i) {
            e.acceso[kEcho] = true;
            e.scelta[kEcho] = i < sr ? 2 : i < 2 * sr ? 3 : 1;
        });
        // un 1000 Hz resta un 1000 Hz: ogni campione è la somma pesata dei due precedenti (col tono che scivola no)
        const float k = static_cast<float>(2.0 * std::cos(2.0 * 3.14159265358979 * 1000.0 / sr));
        float storto = 0.0f;
        for (size_t t = static_cast<size_t>(0.9 * sr); t < y.size(); ++t)
            storto = std::max(storto, std::fabs(y[t] - k * y[t - 1] + y[t - 2]));
        char testo[100];
        std::snprintf(testo, sizeof testo, "beat echo: cambio di tempo morbido, il tono non scivola (%.4f)", storto);
        verifica(tuttiFiniti(y) && storto < 0.002f, testo);
    }
    {  // BEAT ECHO a 3/16 di battito (battito 0,5 s): eco a 93,75 ms dal colpo
        Effetto e;
        e.prepara(sr);
        e.scelta[kEcho] = 1;
        e.secondiBattito = 0.5f;
        e.dryWet[kEcho] = 1.0f;
        e.acceso[kEcho] = true;
        std::vector<float> in(static_cast<size_t>(sr), 0.0f);
        for (size_t i = 2400; i < 2400 + 96; ++i) in[i] = 0.8f * static_cast<float>(std::sin(2.0 * M_PI * 1000.0 * static_cast<double>(i) / sr));
        const auto y = passaEffetto(e, in, [](size_t) {});
        const float prima = piccoTra(y, 0.05 + 0.1875 * 0.5 - 0.004, 0.05 + 0.1875 * 0.5 + 0.006, sr);
        const float tra = piccoTra(y, 0.06, 0.05 + 0.1875 * 0.5 - 0.006, sr);
        verifica(prima > 0.3f && tra < 0.02f, "beat echo: 3/16 di battito");
    }
    {  // dry/wet Pioneer: a ore 12 traccia piena ed eco a metà, al massimo traccia ancora piena (= come prima all'85%)
        float secco[2], eco[2];
        int k = 0;
        for (const float dw : {0.5f, 1.0f}) {
            Effetto e;
            e.prepara(sr);
            e.scelta[kEcho] = 3;  // 1/2 di 0,5 s = 0,25 s
            e.secondiBattito = 0.5f;
            e.dryWet[kEcho] = dw;
            e.acceso[kEcho] = true;
            std::vector<float> in(static_cast<size_t>(sr), 0.0f);
            for (size_t i = static_cast<size_t>(0.05 * sr); i < static_cast<size_t>(0.2 * sr); ++i)
                in[i] = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * 1000.0 * static_cast<double>(i) / sr));
            const auto y = passaEffetto(e, in, [](size_t) {});
            secco[k] = piccoTra(y, 0.1, 0.15, sr);
            eco[k++] = piccoTra(y, 0.33, 0.43, sr);
        }
        char testo[120];
        std::snprintf(testo, sizeof testo, "dry/wet: ore 12 traccia %.2f ed eco %.2f (metà), massimo traccia %.3f ed eco %.2f", secco[0], eco[0], secco[1], eco[1]);
        verifica(secco[0] > 0.48f && eco[0] > 0.4f * eco[1] && eco[0] < 0.6f * eco[1] && secco[1] > 0.48f && eco[1] > 0.4f, testo);
    }
    {  // BEAT ECHO: il passa-banda nel giro lascia fuori i bassi (una cassa a 50 Hz quasi non si ripete)
        float eco[2];
        int k = 0;
        for (const double f : {50.0, 1000.0}) {
            Effetto e;
            e.prepara(sr);
            e.scelta[kEcho] = 3;  // 1/2
            e.secondiBattito = 0.5f;
            e.dryWet[kEcho] = 1.0f;
            e.acceso[kEcho] = true;
            std::vector<float> in(static_cast<size_t>(sr), 0.0f);
            for (size_t i = 0; i < static_cast<size_t>(0.1 * sr); ++i) in[i] = 0.8f * static_cast<float>(std::sin(2.0 * M_PI * f * static_cast<double>(i) / sr));
            const auto y = passaEffetto(e, in, [](size_t) {});
            eco[k++] = piccoTra(y, 0.27, 0.35, sr);
        }
        verifica(eco[0] < 0.1f * eco[1], "beat echo: i bassi non si ripetono");
    }
    {  // TAPE: knob 1 a metà = 100 ms (scala logaritmica 10…1000 ms)
        verifica(std::fabs(secondiTape(0.0f) - 0.010) < 1e-9 && std::fabs(secondiTape(0.5f) - 0.100) < 1e-9 &&
                     std::fabs(secondiTape(1.0f) - 1.0) < 1e-9, "tape: knob 1 → 10 ms · 100 ms · 1 s");
        Effetto e;
        e.prepara(sr);
        e.dryWet[kDub] = 0.8f;  // ore 3: ripetizioni a livello pieno
        e.param1[kDub] = 0.5f;
        e.param2[kDub] = 0.3f;
        e.acceso[kDub] = true;
        std::vector<float> in(static_cast<size_t>(sr), 0.0f);
        for (size_t i = 2400; i < 2400 + 96; ++i) in[i] = 0.8f * static_cast<float>(std::sin(2.0 * M_PI * 1000.0 * static_cast<double>(i) / sr));
        const auto y = passaEffetto(e, in, [](size_t) {});
        verifica(piccoTra(y, 0.146, 0.156, sr) > 0.2f && piccoTra(y, 0.06, 0.144, sr) < 0.02f, "tape: eco dopo 100 ms");
    }
    {  // TAPE: girando il knob 1 a scatti (come i 128 passi del MIDI) il tono scivola, senza click
        Effetto e;
        e.prepara(sr);
        e.param1[kDub] = 0.3f;
        e.param2[kDub] = 0.6f;
        e.acceso[kDub] = true;
        std::vector<float> in(static_cast<size_t>(4 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.4f * static_cast<float>(std::sin(2.0 * M_PI * 441.0 * static_cast<double>(i) / sr));
        Effetto fermo;  // lo stesso con il knob fermo: riferimento
        fermo.prepara(sr);
        fermo.param1[kDub] = 0.3f;
        fermo.param2[kDub] = 0.6f;
        fermo.acceso[kDub] = true;
        const auto y0 = passaEffetto(fermo, in, [](size_t) {});
        const auto y = passaEffetto(e, in, [&](size_t i) {
            const double t = static_cast<double>(i) / sr;
            const int passo = static_cast<int>(std::clamp((t - 1.0) / 1.5, 0.0, 1.0) * 60.0);  // 60 passi MIDI in 1,5 s
            e.param1[kDub] = 0.3f + static_cast<float>(passo) / 127.0f;
        });
        float salto = 0.0f, salto0 = 0.0f;
        for (size_t i = 1; i < y.size(); ++i) salto = std::max(salto, std::fabs(y[i] - y[i - 1]));
        for (size_t i = 1; i < y0.size(); ++i) salto0 = std::max(salto0, std::fabs(y0[i] - y0[i - 1]));
        // il tono che scivola (lettura fino a 1,8×, ripetizioni che si sommano) rende l'onda più ripida, ma un click
        // sarebbe un salto di decimi
        char testo[96];
        std::snprintf(testo, sizeof testo, "tape: knob 1 a scatti, niente click (%.3f, fermo %.3f)", salto, salto0);
        verifica(tuttiFiniti(y) && salto < 2.5f * salto0, testo);
    }
    {  // TAPE senza feedback: la ripetizione ha lo stesso livello con un segnale debole e con uno forte, niente
       // saturazione della traccia
        float rapporto[2];
        int k = 0;
        for (const float a : {0.25f, 1.2f}) {
            Effetto e;
            e.prepara(sr);
            e.dryWet[kDub] = 0.8f;  // ore 3: ripetizioni a livello pieno
            e.param1[kDub] = 0.5f;
            e.param2[kDub] = 0.0f;
            e.acceso[kDub] = true;
            std::vector<float> in(static_cast<size_t>(sr), 0.0f);
            for (size_t i = 2400; i < 2400 + 960; ++i) in[i] = a * static_cast<float>(std::sin(2.0 * M_PI * 1000.0 * static_cast<double>(i) / sr));
            const auto y = passaEffetto(e, in, [](size_t) {});
            rapporto[k++] = piccoTra(y, 0.15, 0.18, sr) / a;
        }
        char testo[96];
        std::snprintf(testo, sizeof testo, "tape: livello fisso, senza distorsione (%.3f · %.3f)", rapporto[0], rapporto[1]);
        // (L e R hanno ritardi un po' diversi: la media dei due canali è meno di 0,7)
        verifica(rapporto[0] > 0.3f && std::fabs(rapporto[1] - rapporto[0]) < 0.02f, testo);
    }
    {  // TAPE ECHO: le ripetizioni sono scure (un 8 kHz si ripete molto più basso di un 1 kHz)
        float eco[2];
        int k = 0;
        for (const double f : {1000.0, 8000.0}) {
            Effetto e;
            e.prepara(sr);
            e.param1[kDub] = 0.5f;  // 100 ms
            e.dryWet[kDub] = 0.8f;
            e.acceso[kDub] = true;
            std::vector<float> in(static_cast<size_t>(sr), 0.0f);
            for (size_t i = 0; i < static_cast<size_t>(0.05 * sr); ++i) in[i] = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * f * static_cast<double>(i) / sr));
            const auto y = passaEffetto(e, in, [](size_t) {});
            eco[k++] = piccoTra(y, 0.12, 0.14, sr);
        }
        char testo[96];
        std::snprintf(testo, sizeof testo, "tape echo: ripetizioni scure (8 kHz %.1f dB sotto 1 kHz)", 20.0 * std::log10(eco[0] / eco[1]));
        verifica(eco[1] < 0.25f * eco[0], testo);
    }
    {  // TAPE: quantità a zero = niente ripetizioni, al massimo piene
        float eco[2];
        int k = 0;
        for (const float q : {0.0f, 1.0f}) {
            Effetto e;
            e.prepara(sr);
            e.param1[kDub] = 0.5f;
            e.dryWet[kDub] = q;
            e.param2[kDub] = q;
            e.acceso[kDub] = true;
            std::vector<float> in(static_cast<size_t>(sr), 0.0f);
            for (size_t i = 2400; i < 2400 + 960; ++i) in[i] = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * 1000.0 * static_cast<double>(i) / sr));
            const auto y = passaEffetto(e, in, [](size_t) {});
            eco[k++] = piccoTra(y, 0.15, 0.18, sr);
        }
        verifica(eco[0] < 1e-4f && eco[1] > 0.1f, "tape: quantità 0 = niente eco, al massimo eco piena");
    }
    {  // TAPE al massimo del knob 2 (feedback 95%): coda lunghissima ma limitata dalla saturazione
        Effetto e;
        e.prepara(sr);
        e.param1[kDub] = 1.0f;
        e.param2[kDub] = 1.0f;
        e.acceso[kDub] = true;
        std::vector<float> in(static_cast<size_t>(10 * sr), 0.0f);
        for (size_t i = 0; i < 9600; ++i) in[i] = 0.9f * static_cast<float>(std::sin(2.0 * M_PI * 3000.0 * static_cast<double>(i) / sr));
        const auto y = passaEffetto(e, in, [](size_t) {});
        verifica(tuttiFiniti(y) && piccoTra(y, 0.0, 10.0, sr) < 1.6f, "tape: feedback al massimo limitato");
        verifica(piccoTra(y, 8.9, 9.3, sr) > 0.01f, "tape: con feedback alto la coda dura");
    }
    {  // REVERB: dopo un colpo c'è una coda che poi si spegne
        Effetto e;
        e.prepara(sr);
        e.param1[kReverb] = 0.5f;
        e.dryWet[kReverb] = 1.0f;
        e.acceso[kReverb] = true;
        const auto y = passaEffetto(e, click, [](size_t) {});
        const float a = piccoTra(y, 0.15, 0.35, sr), b = piccoTra(y, 2.5, 3.0, sr);
        verifica(tuttiFiniti(y) && a > 1e-3f && b < a * 0.1f, "reverb: coda che si spegne");
    }
    {  // REVERB al massimo (DRY/WET pieno, stanza piccola · media · grande) su basso + cassa: mai più forte della traccia
        std::vector<float> in(static_cast<size_t>(6 * sr), 0.0f);
        uint32_t x = 1;
        for (size_t i = 0; i < static_cast<size_t>(4 * sr); ++i) {
            const double t = static_cast<double>(i) / sr, b = std::fmod(t, 0.5);
            x = x * 1664525u + 1013904223u;
            in[i] = static_cast<float>(0.35 * std::sin(2 * M_PI * 55 * t) + 0.5 * std::exp(-b * 25) * std::sin(2 * M_PI * 60 * b) +
                                       0.05 * (static_cast<float>(x >> 8) / 8388608.0f - 1.0f));
        }
        for (int coda = 0; coda < 3; ++coda) {
            Effetto e;
            e.prepara(sr);
            e.param2[kReverb] = 0.0f;
            e.param1[kReverb] = 0.5f * static_cast<float>(coda);  // stanza piccola · media · grande
            e.dryWet[kReverb] = 0.7f;  // traccia piena, effetto al massimo
            e.acceso[kReverb] = true;
            const auto y = passaEffetto(e, in, [](size_t) {});
            std::vector<float> coda_(y.size());
            for (size_t i = 0; i < y.size(); ++i) coda_[i] = y[i] - in[i];
            double ec = 0, et = 0;
            for (size_t i = static_cast<size_t>(1 * sr); i < static_cast<size_t>(4 * sr); ++i) {
                ec += coda_[i] * coda_[i];
                et += in[i] * in[i];
            }
            verifica(tuttiFiniti(y) && piccoTra(coda_, 0.0, 4.0, sr) <= piccoTra(in, 0.0, 4.0, sr) &&
                         std::sqrt(ec / et) < 0.7, "reverb: la coda non supera mai la traccia");
            verifica(piccoTra(coda_, 4.1, 4.4, sr) > 1e-3f, "reverb: finita la traccia la coda continua");
        }
    }
    // note tenute: senza tetto la coda di un riverbero può arrivare a più volte la traccia
    for (double f : {300.0, 440.0, 3000.0})
        for (int coda = 0; coda < 3; ++coda) {
            std::vector<float> in(static_cast<size_t>(4 * sr));
            for (size_t i = 0; i < in.size(); ++i) in[i] = 0.5f * static_cast<float>(std::sin(2 * M_PI * f * static_cast<double>(i) / sr));
            Effetto e;
            e.prepara(sr);
            e.param1[kReverb] = 0.5f * static_cast<float>(coda);
            e.dryWet[kReverb] = 0.7f;  // traccia piena, effetto al massimo
            e.acceso[kReverb] = true;
            const auto y = passaEffetto(e, in, [](size_t) {});
            std::vector<float> c(y.size());
            for (size_t i = 0; i < y.size(); ++i) c[i] = y[i] - in[i];
            verifica(piccoTra(c, 0.5, 4.0, sr) <= 0.75f * 0.5f, "reverb: nota tenuta, la coda resta sotto la traccia");
        }
    {  // REVERB: coda più lunga con la STANZA piccola → media → grande, e stereo largo (sinistra e destra poco somiglianti)
        double energia[3];
        for (int coda = 0; coda < 3; ++coda) {
            Effetto e;
            e.prepara(sr);
            e.param1[kReverb] = 0.5f * static_cast<float>(coda);
            e.dryWet[kReverb] = 1.0f;
            e.acceso[kReverb] = true;
            std::vector<float> l(static_cast<size_t>(4 * sr), 0.0f), r(l.size(), 0.0f);
            for (size_t i = 2400; i < 2400 + 480; ++i) l[i] = r[i] = 0.5f * static_cast<float>(std::sin(0.13 * static_cast<double>(i)));
            for (size_t i = 0; i < l.size(); i += 256) e.render(l.data() + i, r.data() + i, static_cast<int>(std::min<size_t>(256, l.size() - i)));
            double lr = 0, ll = 0, rr = 0, dopo = 0, prima = 0;
            for (size_t i = static_cast<size_t>(0.2 * sr); i < l.size(); ++i) {
                lr += l[i] * r[i]; ll += l[i] * l[i]; rr += r[i] * r[i];
                (i < static_cast<size_t>(0.6 * sr) ? prima : dopo) += l[i] * l[i] + r[i] * r[i];
            }
            energia[coda] = dopo / prima;
            verifica(std::fabs(lr) / std::sqrt(ll * rr) < 0.3, "reverb: stereo largo");
            if (std::fabs(lr) / std::sqrt(ll * rr) >= 0.3) std::printf("     correlazione %.3f\n", lr / std::sqrt(ll * rr));
        }
        verifica(energia[0] < 0.5 * energia[1] && energia[0] < 0.5 * energia[2], "reverb: coda corta con la stanza, lunga da metà corsa in su");
    }
    {  // REVERB: girando la Y a traccia ferma la coda passa subito all'altro motore, senza cali né scalini di volume
        std::vector<float> in(static_cast<size_t>(10 * sr), 0.0f);
        uint32_t x = 7;
        for (size_t i = 0; i < in.size(); ++i) {
            const double t = static_cast<double>(i) / sr, b = std::fmod(t, 0.5);
            x = x * 1664525u + 1013904223u;
            in[i] = static_cast<float>(0.2 * std::exp(-b * 20) * (static_cast<float>(x >> 8) / 8388608.0f - 1.0f) +
                                       0.08 * (std::sin(2 * M_PI * 440 * t) + std::sin(2 * M_PI * 1320 * t)));
        }
        for (size_t i = static_cast<size_t>(6 * sr); i < in.size(); ++i) in[i] = 0.0f;  // la traccia si ferma, poi si gira
        auto coda = [&](float prima, float dopo) {
            Effetto e;
            e.prepara(sr);
            e.param1[kReverb] = prima;
            e.param2[kReverb] = 0.5f;
            e.dryWet[kReverb] = 0.6f;
            e.acceso[kReverb] = true;
            auto y = passaEffetto(e, in, [&](size_t i) { if (i >= static_cast<size_t>(6 * sr)) e.param1[kReverb] = dopo; });
            for (size_t i = 0; i < y.size(); ++i) y[i] -= in[i];
            return y;
        };
        auto db = [&](const std::vector<float>& v, double a, double b) {
            double s = 0;
            for (size_t i = static_cast<size_t>(a * sr); i < static_cast<size_t>(b * sr); ++i) s += double(v[i]) * v[i];
            return 10 * std::log10(s + 1e-20);
        };
        const auto stanza = coda(0, 0), ampia = coda(1, 1), giro = coda(0, 1);
        const double diff = db(stanza, 3, 6) - db(ampia, 3, 6);
        char testo[96];
        std::snprintf(testo, sizeof testo, "reverb: stanza e ampia con volume vicino (%.1f dB)", diff);
        verifica(std::fabs(diff) < 5.0, testo);
        verifica(std::fabs(db(giro, 6.4, 7.0) - db(ampia, 6.4, 7.0)) < 1.0, "reverb: girata la Y la coda cambia subito");
        // pad lasciato sulla stanza, Y girata sull'ampia 1,5 s dopo: la coda lunga c'è ancora
        Effetto e;
        e.prepara(sr);
        e.param1[kReverb] = 0.0f;
        e.dryWet[kReverb] = 0.6f;
        e.acceso[kReverb] = true;
        const auto y = passaEffetto(e, in, [&](size_t i) {
            if (i >= static_cast<size_t>(6 * sr)) e.acceso[kReverb] = false;
            if (i >= static_cast<size_t>(7.5 * sr)) e.param1[kReverb] = 1.0f;
        });
        verifica(piccoTra(y, 7.7, 8.2, sr) > 1e-4f, "reverb: girata la Y dopo il rilascio, la coda ampia suona ancora");
    }
    {  // REVERB: la coda non ha bassi (100 Hz almeno 30 dB sotto i 2 kHz), così non impasta il mix
        auto coda = [&](double hz) {
            Effetto e;
            e.prepara(sr);
            e.dryWet[kReverb] = 1.0f;
            e.acceso[kReverb] = true;
            std::vector<float> l(static_cast<size_t>(2 * sr), 0.0f), r(l.size(), 0.0f);
            for (size_t i = 0; i < static_cast<size_t>(sr); ++i) l[i] = r[i] = 0.3f * static_cast<float>(std::sin(2.0 * M_PI * hz * i / sr));
            for (size_t i = 0; i < l.size(); i += 256) e.render(l.data() + i, r.data() + i, static_cast<int>(std::min<size_t>(256, l.size() - i)));
            double s = 0.0;
            // solo dopo la nota: col riverbero tutto bagnato resta un filo di traccia (0,2)
            for (size_t i = static_cast<size_t>(1.05 * sr); i < l.size(); ++i) s += l[i] * l[i] + r[i] * r[i];
            return 10.0 * std::log10(s + 1e-20);
        };
        const double bassi = coda(100.0), medi = coda(2000.0);
        char testo[96];
        std::snprintf(testo, sizeof testo, "reverb: coda senza bassi (100 Hz %.1f dB sotto i 2 kHz)", medi - bassi);
        verifica(medi - bassi > 30.0, testo);
    }
    // rumore deterministico: ogni pezzo è diverso, così si vede da dove viene il suono
    auto rumore = [&](double secondi, uint32_t x) {
        std::vector<float> v(static_cast<size_t>(secondi * sr));
        for (auto& c : v) {
            x = x * 1664525u + 1013904223u;
            c = 0.4f * (static_cast<float>(x >> 8) / 8388608.0f - 1.0f);
        }
        return v;
    };
    verifica(semitoniRoll(0.5f) == 0.0f && semitoniRoll(0.52f) == 0.0f && semitoniRoll(1.0f) == 12.0f &&
                 semitoniRoll(0.0f) == -12.0f, "roll: knob 2 → tono (centro fermo, ±12 semitoni)");
    {  // DUB ROLL: si ripete a tempo il quarto di battito appena prima, ogni giro più basso; lasciato, la coda
       // continua sopra la traccia e poi finisce
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.scelta[kRoll] = 3;  // 1/4 → 0,125 s
        e.dryWet[kRoll] = 1.0f;
        const auto in = rumore(10.0, 7);
        const size_t inizio = static_cast<size_t>(sr), fine = static_cast<size_t>(2 * sr);
        const size_t lung = static_cast<size_t>(0.125 * sr);
        const auto y = passaEffetto(e, in, [&](size_t i) { e.acceso[kRoll] = i >= inizio && i < fine; });
        Somiglia errore;
        for (size_t t = inizio + lung; t < inizio + 3 * lung; ++t) {
            const size_t dentro = (t - inizio) % lung;
            if (dentro < 600 || dentro > lung - 600) continue;  // dissolvenza al giro
            errore.add(y[t], in[inizio - lung + dentro]);
        }
        verifica(tuttiFiniti(y) && errore.r() > 0.99, "slip roll: si ripete a tempo il pezzo appena prima");
        auto rmsGiro = [&](size_t da) {
            double q = 0;
            for (size_t t = da + 600; t < da + lung; ++t) q += double(y[t]) * y[t];
            return q;
        };
        const double r6 = rmsGiro(inizio + 6 * lung) / rmsGiro(inizio + 2 * lung);
        verifica(r6 > 0.95 && r6 < 1.05, "slip roll tenuto: si ripete continuo, senza calare");
        // lasciato: il loop sfuma appena (40 ms), poi solo il deck, dove il brano è arrivato nel frattempo
        float prima = 0.0f, dopo = 0.0f;
        for (size_t t = fine - lung; t < fine; ++t) prima = std::max(prima, std::fabs(y[t] - in[t]));
        float meta = 0.0f;  // a 10-20 ms il loop si sente ancora (non è tagliato di netto)
        for (size_t t = fine + static_cast<size_t>(0.01 * sr); t < fine + static_cast<size_t>(0.02 * sr); ++t) meta = std::max(meta, std::fabs(y[t] - in[t]));
        verifica(meta > 0.3f * prima, "slip roll lasciato: il loop sfuma morbido");
        for (size_t t = fine + static_cast<size_t>(0.06 * sr); t < fine + static_cast<size_t>(2 * sr); ++t) dopo = std::max(dopo, std::fabs(y[t] - in[t]));
        char testo[100];
        std::snprintf(testo, sizeof testo, "slip roll lasciato: poi il brano dov'è arrivato (%.4f, tenuto %.2f)", dopo, prima);
        verifica(prima > 0.1f && dopo < 1e-3f, testo);
    }
    // tono normale, poco su (circa +3 semitoni) e al contrario
    for (const auto& [tono, contrario] : {std::pair{0.5f, 0.0f}, std::pair{0.66f, 0.0f}, std::pair{0.5f, 1.0f}}) {  // ai giri non si sente il colpo che viene dopo la fine del pezzo (faceva click a ogni ripetizione)
        std::vector<float> in(static_cast<size_t>(2 * sr));
        const size_t inizio = 48000;
        for (size_t i = 0; i < in.size(); ++i)
            in[i] = static_cast<float>((i < inizio ? 0.1 : 0.9) * std::sin(2.0 * M_PI * 440.0 * static_cast<double>(i) / sr));
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.scelta[kRoll] = 3;
        e.dryWet[kRoll] = 1.0f;
        e.param1[kRoll] = tono;
        e.param2[kRoll] = contrario;
        const auto y = passaEffetto(e, in, [&](size_t i) { e.acceso[kRoll] = i >= inizio; });
        float picco = 0.0f;
        for (size_t t = inizio + 960; t < y.size(); ++t) picco = std::max(picco, std::fabs(y[t]));
        verifica(picco < 0.16f, "slip roll: ai giri niente pezzo di colpo seguente");
    }
    {  // SLIP ROLL sulla griglia: tocco in ritardo o in anticipo = stesso suono del tocco preciso
        const auto in = rumore(4.0, 7);
        const size_t lung = static_cast<size_t>(0.125 * sr);  // 1/4 di battito a 120 BPM; suddivisione a 2 s
        const size_t punto = static_cast<size_t>(2 * sr), fine = static_cast<size_t>(3 * sr);
        auto suona = [&](size_t tocco) {
            Effetto e;
            e.prepara(sr);
            e.secondiBattito = 0.5f;
            e.scelta[kRoll] = 3;
            e.dryWet[kRoll] = 1.0f;
            return passaEffetto(e, in, [&](size_t i) {
                e.battutaQui = i / (0.5 * sr);
                e.acceso[kRoll] = i >= tocco && i < fine;
            });
        };
        const auto preciso = suona(punto);
        for (const double sfasato : {0.04, -0.04}) {
            const auto y = suona(punto + static_cast<size_t>(static_cast<long>(sfasato * sr)));
            Somiglia s;
            for (size_t t = punto + 2 * lung; t < punto + 6 * lung; ++t) s.add(y[t], preciso[t]);
            char testo[100];
            std::snprintf(testo, sizeof testo, "slip roll: tocco sfasato di %+.0f ms, agganciato alla griglia (%.3f)", sfasato * 1000, s.r());
            verifica(tuttiFiniti(y) && s.r() > 0.99, testo);
        }
        for (const bool rilascia : {false, true}) {  // loop che non arriva mai alla suddivisione; tocco e via
            Effetto e;
            e.prepara(sr);
            e.secondiBattito = 0.5f;
            e.scelta[kRoll] = 5;  // un battito
            e.dryWet[kRoll] = 1.0f;
            const size_t giu = static_cast<size_t>(sr), su = rilascia ? giu + 2000 : in.size();
            const auto y = passaEffetto(e, in, [&](size_t i) {
                e.battutaQui = 3.5 + std::fmod(i / (0.5 * sr), 0.25);
                e.acceso[kRoll] = i >= giu && i < su;
            });
            float diverso = 0.0f;
            for (size_t t = giu + static_cast<size_t>(0.5 * sr); t < in.size(); ++t) diverso = std::max(diverso, std::fabs(y[t] - in[t]));
            verifica(rilascia ? diverso < 1e-4f : diverso > 0.1f,
                     rilascia ? "slip roll: lasciato prima del punto, non parte" : "slip roll in un loop più corto: parte lo stesso");
        }
        Somiglia s;  // il pezzo è quello che finisce sulla suddivisione
        for (size_t t = punto + lung + 600; t < punto + 2 * lung - 600; ++t) s.add(preciso[t], in[t - 2 * lung]);
        verifica(s.r() > 0.99, "slip roll: ripete il pezzo che finisce sulla griglia");
    }
    {  // ROLL: manopola a 0 = traccia; a ore 12 traccia piena + loop a metà; al massimo solo loop
        std::vector<float> y[3];
        const float dw[3] = {0.0f, 0.5f, 1.0f};
        const auto in = rumore(3.0, 11);
        for (int k = 0; k < 3; ++k) {
            Effetto e;
            e.prepara(sr);
            e.secondiBattito = 0.5f;
            e.dryWet[kRoll] = dw[k];
            y[k] = passaEffetto(e, in, [&](size_t i) { e.acceso[kRoll] = i >= static_cast<size_t>(sr); });
        }
        float diversoDaTraccia = 0.0f, scarto = 0.0f, pieno = 0.0f;
        for (size_t t = static_cast<size_t>(1.1 * sr); t < static_cast<size_t>(2.9 * sr); ++t) {
            diversoDaTraccia = std::max(diversoDaTraccia, std::fabs(y[0][t] - in[t]));
            scarto = std::max(scarto, std::fabs(y[1][t] - in[t] - 0.5f * y[2][t]));
            pieno = std::max(pieno, std::fabs(y[2][t]));
        }
        verifica(diversoDaTraccia < 1e-5f && pieno > 0.3f && scarto < 0.01f * pieno,
                 "roll: manopola a 0 = traccia; a ore 12 traccia piena + loop a metà; al massimo solo il loop");
    }
    {  // tabella: ore 9 / 12 / 3 (tutti gli effetti); lasciato il roll la traccia torna in pochi ms
        verifica(std::fabs(bagnatoDi(0.2f) - 0.2f) < 1e-6f && std::fabs(bagnatoDi(0.8f) - 1.0f) < 1e-6f && seccoDi(0.5f) == 1.0f &&
                     seccoDi(0.9f) == 1.0f && std::fabs(seccoDi(0.95f) - 0.5f) < 1e-5f && seccoDi(1.0f) == 0.0f,
                 "dry/wet: punti delle tabelle (ore 9, 12, 3; traccia piena fino al 90%)");
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.dryWet[kRoll] = 1.0f;
        std::vector<float> in(static_cast<size_t>(2 * sr), 0.5f);  // traccia costante: si vede quanto ne passa
        const size_t lascia = static_cast<size_t>(1.0 * sr);
        e.dryWet[kRoll] = 1.0f;
        std::vector<float> l(in), r(in);
        for (size_t i = 0; i < l.size(); i += 64) {
            e.acceso[kRoll] = i >= static_cast<size_t>(0.5 * sr) && i < lascia;
            e.render(l.data() + i, r.data() + i, 64, true, false);
        }
        // il roll di una traccia costante è costante: lasciato, il volume non cala né raddoppia
        verifica(l[lascia + static_cast<size_t>(0.02 * sr)] > 0.45f, "roll lasciato: nessun buco (incrocio tra loop e traccia)");
    }
    {  // DUB ROLL tenuto a lungo (25 s, oltre la memoria di 10 s): resta lo stesso pezzo; poi si riparte
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.scelta[kRoll] = 2;
        e.dryWet[kRoll] = 1.0f;
        const auto in = rumore(40.0, 13);
        const size_t inizio = static_cast<size_t>(sr), fine = static_cast<size_t>(26 * sr), lung = static_cast<size_t>(0.125 * sr);
        const size_t secondo = static_cast<size_t>(30 * sr);
        e.scelta[kRoll] = 3;
        const auto y = passaEffetto(e, in, [&](size_t i) { e.acceso[kRoll] = (i >= inizio && i < fine) || i >= secondo; });
        Somiglia uguale;
        for (size_t t = static_cast<size_t>(24 * sr); t < static_cast<size_t>(25 * sr); ++t) {
            const size_t dentro = (t - inizio) % lung;
            if (dentro < 600 || dentro > lung - 600) continue;
            uguale.add(y[t], in[inizio - lung + dentro]);
        }
        verifica(tuttiFiniti(y) && uguale.r() > 0.99 && piccoTra(y, 24.0, 25.0, sr) > 0.3f * piccoTra(y, 1.2, 2.2, sr),
                 "slip roll tenuto 25 s: ancora lo stesso pezzo, continuo");
        Somiglia nuovo;
        for (size_t t = secondo + lung; t < secondo + 3 * lung; ++t) {
            const size_t dentro = (t - secondo) % lung;
            if (dentro < 600 || dentro > lung - 600) continue;
            nuovo.add(y[t], in[secondo - lung + dentro]);
        }
        verifica(nuovo.r() > 0.99, "slip roll riacceso dopo: ripete il pezzo nuovo");
    }
    {  // ROLL al contrario (parametro 2, da MIDI)
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.scelta[kRoll] = 3;
        e.param2[kRoll] = 1.0f;
        e.dryWet[kRoll] = 1.0f;
        const auto in = rumore(2.0, 11);
        const size_t inizio = static_cast<size_t>(sr), lung = static_cast<size_t>(0.125 * sr);
        const auto y = passaEffetto(e, in, [&](size_t i) { e.acceso[kRoll] = i >= inizio; });
        Somiglia errore;
        for (size_t t = inizio + lung; t < inizio + 3 * lung; ++t) {
            const size_t dentro = (t - inizio) % lung;
            if (dentro < 600 || dentro > lung - 600) continue;
            errore.add(y[t], in[inizio - 1 - dentro]);
        }
        verifica(tuttiFiniti(y) && errore.r() > 0.99, "roll al contrario: il pezzo prima, letto all'indietro");
    }
    // Tono del roll su un La: un'ottava su = 880 Hz, un'ottava giù = 220 Hz, e il ritmo resta quello
    for (const float y1 : {1.0f, 0.0f}) {
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.scelta[kRoll] = 5;  // 1 battito: pezzo lungo, si misura bene il tono
        e.param1[kRoll] = y1;
        e.dryWet[kRoll] = 1.0f;
        std::vector<float> in(static_cast<size_t>(4 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.4f * static_cast<float>(std::sin(2.0 * M_PI * 440.0 * i / sr));
        const auto y = passaEffetto(e, in, [&](size_t i) { e.acceso[kRoll] = i >= static_cast<size_t>(sr); });
        std::vector<float> stereo;
        for (size_t i = static_cast<size_t>(2.05 * sr); i < static_cast<size_t>(2.45 * sr); ++i) {
            stereo.push_back(y[i]);
            stereo.push_back(y[i]);
        }
        const double atteso = y1 > 0.5f ? 880.0 : 220.0;
        char testo[96];
        std::snprintf(testo, sizeof testo, "roll: tono %s di un'ottava (%.0f Hz)", y1 > 0.5f ? "su" : "giù", frequenza(stereo, sr));
        verifica(tuttiFiniti(y) && std::fabs(frequenza(stereo, sr) - atteso) < atteso * 0.03, testo);
    }
    {  // Roll al massimo (1/16, tono +12, poi giù, poi 1/32): nessun click, nessun buco, anche cambiando tono e lunghezza mentre gira
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.47f;
        e.dryWet[kRoll] = 1.0f;
        std::vector<float> in(static_cast<size_t>(5 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.4f * static_cast<float>(std::sin(2.0 * M_PI * 441.0 * i / sr));
        const auto y = passaEffetto(e, in, [&](size_t i) {
            const double t = static_cast<double>(i) / sr;
            e.acceso[kRoll] = t >= 0.5 && t < 4.5;
            e.scelta[kRoll] = t < 2.0 ? 1 : t < 3.0 ? 5 : 0;  // 1/16, 1/1, 1/32
            e.param1[kRoll] = static_cast<float>(std::clamp(1.0 - (t - 0.5) / 4.0, 0.0, 1.0));  // da +12 a −12
        });
        float salto = 0.0f;
        for (size_t i = 1; i < y.size(); ++i) salto = std::max(salto, std::fabs(y[i] - y[i - 1]));
        // un 441 Hz a 0,4 cambia al massimo di 0,023 per campione; a +12 il doppio
        char testo[96];
        std::snprintf(testo, sizeof testo, "roll: niente click (corto, tono che cambia, lunghezza che cambia: %.3f)", salto);
        verifica(tuttiFiniti(y) && salto < 0.08f, testo);
    }
    {  // SLIP ROLL ripremuto durante la sfumata e riacceso a freddo (coda finita): mai un click (seno lentissimo: ogni salto si vede)
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.dryWet[kRoll] = 0.5f;
        std::vector<float> in(static_cast<size_t>(13 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * 1.7 * i / sr));
        const auto y = passaEffetto(e, in, [&](size_t i) {
            const double t = static_cast<double>(i) / sr;
            e.acceso[kRoll] = (t >= 1.0 && t < 1.5) || (t >= 2.0 && t < 2.5) || (t >= 12.0 && t < 12.5);
        });
        float salto = 0.0f;
        for (size_t i = 1; i < y.size(); ++i) salto = std::max(salto, std::fabs(y[i] - y[i - 1]));
        char testo[96];
        std::snprintf(testo, sizeof testo, "slip roll: ripreso nella sfumata e riacceso a freddo, niente click (%.4f)", salto);
        verifica(tuttiFiniti(y) && salto < 0.01f, testo);
    }
    {  // ROLL spento e riacceso subito (tocco del tasto): il pezzo nuovo non ha giunte, niente click a ogni giro
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.scelta[kRoll] = 5;  // 1/1
        std::vector<float> in(static_cast<size_t>(4 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.4f * static_cast<float>(std::sin(2.0 * M_PI * 441.0 * i / sr));
        const auto y = passaEffetto(e, in, [&](size_t i) {
            const double t = static_cast<double>(i) / sr;
            e.acceso[kRoll] = (t >= 1.0 && t < 1.5) || (t >= 1.75 && t < 3.6);
        });
        float salto = 0.0f;
        for (size_t i = 1; i < y.size(); ++i) salto = std::max(salto, std::fabs(y[i] - y[i - 1]));
        verifica(tuttiFiniti(y) && salto < 0.06f, "roll riacceso subito: niente click ai giri");
    }
    {  // ROLL: cambiando lunghezza mentre suona si resta a tempo (1/4 → 1/8 dopo 0,3 battiti: giri a 1 + k/8 battito)
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.scelta[kRoll] = 3;
        e.dryWet[kRoll] = 1.0f;  // solo effetto
        const auto in = rumore(3.0, 21);
        const size_t inizio = static_cast<size_t>(sr), cambio = static_cast<size_t>(1.15 * sr), lung = static_cast<size_t>(0.0625 * sr);
        const auto y = passaEffetto(e, in, [&](size_t i) {
            e.acceso[kRoll] = i >= inizio;
            e.scelta[kRoll] = i < cambio ? 3 : 2;
        });
        Somiglia errore;
        for (size_t t = cambio + lung; t < cambio + 3 * lung; ++t) {
            const size_t dentro = (t - inizio) % lung;
            if (dentro < 600 || dentro > lung - 600) continue;
            errore.add(y[t], in[inizio - lung + dentro]);
        }
        char testo[96];
        std::snprintf(testo, sizeof testo, "roll: lunghezza cambiata mentre suona, resta a tempo (%.3f)", errore.r());
        verifica(tuttiFiniti(y) && errore.r() > 0.95, testo);
    }
    {  // Sul rumore (suono "vero", non un tono puro) le dissolvenze a potenza costante non fanno buchi di volume
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.47f;
        e.dryWet[kRoll] = 1.0f;
        e.scelta[kRoll] = 1;
        const auto in = rumore(3.0, 5);
        const auto y = passaEffetto(e, in, [&](size_t i) { e.acceso[kRoll] = i >= static_cast<size_t>(0.5 * sr); });
        auto rms = [&](const std::vector<float>& v, double da, double a) {
            double q = 0.0;
            const auto i0 = static_cast<size_t>(da * sr), i1 = static_cast<size_t>(a * sr);
            for (size_t i = i0; i < i1; ++i) q += v[i] * v[i];
            return std::sqrt(q / static_cast<double>(i1 - i0));
        };
        // si confronta ogni pezzetto da 4 ms col volume medio dei 30 ms attorno
        double minimo = 1.0;
        for (double t = 0.55; t < 0.85; t += 0.004) minimo = std::min(minimo, rms(y, t, t + 0.004) / rms(y, t - 0.013, t + 0.017));
        char testo[80];
        std::snprintf(testo, sizeof testo, "roll: niente buchi di volume ai giri (minimo %.0f%%)", 100.0 * minimo);
        verifica(tuttiFiniti(y) && minimo > 0.5, testo);
    }
    {  // Più effetti insieme, ognuno col suo interruttore: roll + echo, poi l'echo continua da solo
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.dryWet[kRoll] = 1.0f;
        e.dryWet[kEcho] = 1.0f;
        e.acceso[kEcho] = true;
        std::vector<float> in(static_cast<size_t>(3 * sr), 0.0f);
        for (size_t i = 0; i < static_cast<size_t>(1.2 * sr); ++i) in[i] = 0.4f * static_cast<float>(std::sin(2.0 * M_PI * 300.0 * i / sr));
        const auto y = passaEffetto(e, in, [&](size_t i) { e.acceso[kRoll] = i >= static_cast<size_t>(0.5 * sr) && i < static_cast<size_t>(1.5 * sr); });
        // il deck tace da 1,2 s: il roll (fino a 1,5 s) suona ancora, poi resta l'eco
        verifica(tuttiFiniti(y) && piccoTra(y, 1.3, 1.45, sr) > 0.2f, "effetti insieme: il roll ripete anche col deck muto");
        verifica(piccoTra(y, 1.6, 2.0, sr) > 0.05f, "effetti insieme: spento il roll, l'echo continua per conto suo");
    }
}

// --- DVS ---------------------------------------------------------------------------------------------------------

// Segnale timecode sintetico come su un vinile: `vel(t)` = velocità, si parte dal ciclo `inizio`.
// Il bit del ciclo k (il bit più alto del codice k) alza o abbassa l'ampiezza del primario dove viene letto.
template <class V>
static void timecodeSintetico(const FormatoTimecode& f, double sr, double secondi, double inizio, V vel,
                              std::vector<float>& l, std::vector<float>& r, double giri = 1.0, float ampiezza = 0.3f,
                              float squilibrio = 1.0f, bool comeLaPuntina = false) {
    const auto n = static_cast<size_t>(secondi * sr);
    l.assign(n, 0.0f);
    r.assign(n, 0.0f);
    // codici fino a dove si arriva (avanti e indietro restano dentro inizio ± 30 s)
    const int primo = std::max(0, static_cast<int>(inizio) - 30 * f.risoluzione - 64);
    const int ultimo = static_cast<int>(inizio) + 30 * f.risoluzione + 64;
    std::vector<uint8_t> bit(static_cast<size_t>(ultimo + 1));
    const bool mk2 = f.bit > 32;
    uint32_t c = f.seme;
    Codice128 c2 = semeMk2(f);
    for (int k = 1; k <= ultimo; ++k) {
        if (mk2) {
            c2 = codiceSuccessivo(c2, f);
            bit[static_cast<size_t>(k)] = static_cast<uint8_t>((c2 >> (f.bit - 1)) & 1);
        } else {
            c = codiceSuccessivo(c, f);
            bit[static_cast<size_t>(k)] = static_cast<uint8_t>((c >> (f.bit - 1)) & 1u);
        }
    }
    double fase = inizio;  // in cicli
    for (size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / sr;
        fase += vel(t) * f.risoluzione * giri / sr;
        // il bit si legge col primario al massimo (o al minimo se la polarità è invertita)
        const long k = f.polaritaInvertita ? static_cast<long>(std::floor(fase)) : std::lround(fase);
        const bool uno = k >= primo && k <= ultimo && bit[static_cast<size_t>(k)];
        // la puntina vera dà un segnale che cresce con la velocità del disco
        const float amp = comeLaPuntina ? ampiezza * static_cast<float>(std::min(2.0, std::fabs(vel(t)))) : ampiezza;
        const float a = amp * (uno ? 1.0f : 0.75f);
        float p = a * static_cast<float>(std::cos(2.0 * M_PI * fase));
        float s = amp * squilibrio * static_cast<float>(std::sin(2.0 * M_PI * fase));
        if (mk2) {
            // MK2 (modello per il test): il livello del secondario cambia col bit del ciclo, dove passa per lo zero
            const long k2 = static_cast<long>(std::floor(fase));
            const bool uno2 = k2 >= primo && k2 <= ultimo && bit[static_cast<size_t>(k2)];
            p = amp * static_cast<float>(std::cos(2.0 * M_PI * fase));
            s *= uno2 ? 1.0f : 0.3f;
        }
        if (f.faseInvertita) s = -s;  // stesso verso fisico, angolo che gira al contrario
        (f.primarioDestro ? r : l)[i] = p;
        (f.primarioDestro ? l : r)[i] = s;
    }
}

struct LetturaTc {
    std::vector<float> vel;
    std::vector<double> pos;  // < 0 = non valida (una per blocco)
};

static LetturaTc leggiTc(Timecode& tc, const std::vector<float>& l, const std::vector<float>& r, int blocco = 256) {
    LetturaTc o;
    o.vel.resize(l.size());
    for (size_t i = 0; i < l.size(); i += static_cast<size_t>(blocco)) {
        const int n = static_cast<int>(std::min<size_t>(static_cast<size_t>(blocco), l.size() - i));
        tc.processa(l.data() + i, r.data() + i, n, o.vel.data() + i);
        o.pos.push_back(tc.posizioneValida() ? tc.posizioneSecondi() : -1.0);
    }
    return o;
}

static float mediaTra(const std::vector<float>& v, double da, double a, double sr) {
    double s = 0.0;
    size_t c = 0;
    for (size_t i = static_cast<size_t>(da * sr); i < std::min(v.size(), static_cast<size_t>(a * sr)); ++i, ++c) s += v[i];
    return c ? static_cast<float>(s / c) : 0.0f;
}

static float scartoMassimo(const std::vector<float>& v, double da, double a, double sr, float atteso) {
    float m = 0.0f;
    for (size_t i = static_cast<size_t>(da * sr); i < std::min(v.size(), static_cast<size_t>(a * sr)); ++i)
        m = std::max(m, std::fabs(v[i] - atteso));
    return m;
}

static void testTimecode() {
    const double sr = 48000.0;
    // i parametri dei formati danno codici tutti diversi lungo il disco (altrimenti la posizione sarebbe ambigua)
    {  // Traktor MK2: anche i riassunti a 64 bit dei codici da 110 sono tutti diversi
        const FormatoTimecode& f = formatoTimecode(kTraktorMk2);
        std::vector<uint64_t> chiavi;
        chiavi.reserve(static_cast<size_t>(f.lunghezza));
        Codice128 c = semeMk2(f);
        for (int i = 0; i < f.lunghezza; ++i, c = codiceSuccessivo(c, f))
            chiavi.push_back(chiave(c));
        std::sort(chiavi.begin(), chiavi.end());
        verifica(std::adjacent_find(chiavi.begin(), chiavi.end()) == chiavi.end(), "timecode Traktor MK2: codici tutti diversi");
    }
    for (int t : {0, 1, 2, 4}) {
        const FormatoTimecode& f = formatoTimecode(t);
        std::vector<uint32_t> codici;
        codici.reserve(static_cast<size_t>(f.lunghezza));
        uint32_t c = f.seme;
        for (int i = 0; i < f.lunghezza; ++i) {
            codici.push_back(c);
            c = codiceSuccessivo(c, f);
        }
        std::sort(codici.begin(), codici.end());
        const bool unici = std::adjacent_find(codici.begin(), codici.end()) == codici.end();
        verifica(unici, (std::string("timecode ") + f.nome + ": codici tutti diversi lungo il disco").c_str());
    }

    for (int t = 0; t < kTipiTimecode; ++t) {
        const FormatoTimecode& f = formatoTimecode(t);
        const std::string nome = f.nome;
        Timecode tc;
        tc.impostaTipo(t);
        tc.prepara(sr);
        std::vector<float> l, r;
        const double inizio = 60.0 * f.risoluzione;  // al minuto 1 del disco
        timecodeSintetico(f, sr, 2.0, inizio, [](double) { return 1.0; }, l, r);
        auto o = leggiTc(tc, l, r);
        verifica(std::fabs(mediaTra(o.vel, 0.5, 2.0, sr) - 1.0f) < 0.005f && scartoMassimo(o.vel, 0.5, 2.0, sr, 1.0f) < 0.05f,
                 (nome + ": velocità normale letta = 1").c_str());
        const double fine = o.pos.back();
        verifica(std::fabs(fine - 62.0) < 0.01, (nome + ": posizione assoluta letta (minuto 1 + 2 s)").c_str());
        if (std::fabs(fine - 62.0) >= 0.01) std::printf("     posizione letta %.4f\n", fine);
    }

    {  // cavi sinistro/destro invertiti: dopo ~1,5 s di lettura a −1 senza posizione i canali si scambiano da soli
        const FormatoTimecode& f = formatoTimecode(kSerato);
        Timecode tc;
        tc.prepara(sr);
        std::vector<float> l, r;
        timecodeSintetico(f, sr, 4.0, 60000.0, [](double) { return 1.0; }, l, r);
        auto o = leggiTc(tc, r, l);  // canali scambiati
        verifica(std::fabs(mediaTra(o.vel, 3.0, 4.0, sr) - 1.0f) < 0.01f && tc.canaliInvertiti() &&
                     std::fabs(o.pos.back() - 64.0) < 0.01,
                 "dvs: cavi invertiti riconosciuti da soli (velocità +1 e posizione)");
    }
    // scelto "Serato": l'altra variante dello stesso disco si riconosce da sola suonando in avanti, anche
    // coi cavi invertiti (prima lo scambio, poi la variante). shortcut: un disco fatto girare all'indietro > 1,5 s senza
    // posizione scambia i canali; si rimettono da soli appena si suona in avanti.
    for (auto [disco, scelto, cavi] : {std::tuple{kSeratoB, kSerato, false}, std::tuple{kSerato, kSeratoB, false},
                                       std::tuple{kSeratoB, kSerato, true}, std::tuple{kSerato, kSeratoB, true}}) {
        const FormatoTimecode& f = formatoTimecode(disco);
        Timecode tc;
        tc.impostaTipo(scelto);
        tc.prepara(sr);
        std::vector<float> l, r;
        timecodeSintetico(f, sr, 6.0, 60.0 * f.risoluzione, [](double) { return 1.0; }, l, r);
        auto o = cavi ? leggiTc(tc, r, l) : leggiTc(tc, l, r);
        const double vel = 1.0;
        const bool ok = tc.tipo() == disco && tc.canaliInvertiti() == cavi && std::fabs(o.pos.back() - (60.0 + 6.0 * vel)) < 0.01;
        verifica(ok, (std::string("dvs: ") + f.nome + (cavi ? " coi cavi invertiti" : "") + " riconosciuto da solo").c_str());
        if (!ok) std::printf("     tipo %d, invertiti %d, posizione %.3f\n", tc.tipo(), tc.canaliInvertiti(), o.pos.back());
        tc.impostaTipo(scelto);  // riscegliere la stessa famiglia non torna indietro
        verifica(tc.tipo() == disco, "dvs: riscegliendo la famiglia resta la variante trovata");
    }
    {  // Traktor MK2: indietro e scratch (velocità)
        const FormatoTimecode& f = formatoTimecode(kTraktorMk2);
        Timecode tc;
        tc.impostaTipo(kTraktorMk2);
        tc.prepara(sr);
        std::vector<float> l, r;
        timecodeSintetico(f, sr, 1.0, 250000.0, [](double) { return -1.0; }, l, r);
        auto o = leggiTc(tc, l, r);
        verifica(std::fabs(mediaTra(o.vel, 0.5, 1.0, sr) + 1.0f) < 0.01f && std::fabs(o.pos.back() - 99.0) < 0.01,
                 "Traktor MK2: all'indietro velocità = −1 e posizione che scende");
        timecodeSintetico(f, sr, 1.0, 250000.0, [](double) { return 0.5; }, l, r);
        o = leggiTc(tc, l, r);
        verifica(std::fabs(mediaTra(o.vel, 0.5, 1.0, sr) - 0.5f) < 0.01f, "Traktor MK2: metà velocità = 0,5");
        // partenza lenta dopo una sosta, segnale come la puntina: 0,2× non va preso per disco fermo
        Timecode tc2;
        tc2.impostaTipo(kTraktorMk2);
        tc2.prepara(sr);
        timecodeSintetico(f, sr, 3.0, 250000.0, [](double t) { return t < 1.0 ? 1.0 : t < 1.5 ? 0.0 : 0.2; }, l, r, 1.0,
                          0.3f, 1.0f, true);
        o = leggiTc(tc2, l, r);
        verifica(std::fabs(mediaTra(o.vel, 2.2, 3.0, sr) - 0.2f) < 0.02f, "Traktor MK2: lento (0,2×) dopo una sosta");
    }
    {  // punto 0: il disco comincia al secondo 20 → letto 20 s prima
        Timecode tc;
        tc.prepara(sr);
        tc.inizio = 20.0;
        std::vector<float> l, r;
        timecodeSintetico(formatoTimecode(kSerato), sr, 2.0, 60000.0, [](double) { return 1.0; }, l, r);
        auto o = leggiTc(tc, l, r);
        verifica(std::fabs(o.pos.back() - 42.0) < 0.01, "dvs: punto 0 al secondo 20 del disco, il minuto 1 + 2 s si legge 42 s");
    }
    const FormatoTimecode& serato = formatoTimecode(kSerato);
    {  // indietro, metà velocità, 45 giri, silenzio
        Timecode tc;
        tc.prepara(sr);
        std::vector<float> l, r;
        timecodeSintetico(serato, sr, 2.0, 100000.0, [](double) { return -1.0; }, l, r);
        auto o = leggiTc(tc, l, r);
        verifica(std::fabs(mediaTra(o.vel, 0.5, 2.0, sr) + 1.0f) < 0.005f, "dvs: all'indietro velocità = −1");
        verifica(std::fabs(o.pos.back() - 98.0) < 0.01, "dvs: all'indietro la posizione scende (100 s − 2 s)");

        timecodeSintetico(serato, sr, 1.0, 100000.0, [](double) { return 0.5; }, l, r);
        o = leggiTc(tc, l, r);
        verifica(std::fabs(mediaTra(o.vel, 0.5, 1.0, sr) - 0.5f) < 0.005f, "dvs: metà velocità = 0,5");

        tc.giri45 = true;
        timecodeSintetico(serato, sr, 1.0, 100000.0, [](double) { return 1.0; }, l, r, 1.35);
        o = leggiTc(tc, l, r);
        verifica(std::fabs(mediaTra(o.vel, 0.5, 1.0, sr) - 1.0f) < 0.005f, "dvs: disco a 45 giri letto come velocità 1");
        tc.giri45 = false;

        std::vector<float> zero(static_cast<size_t>(sr), 0.0f);
        o = leggiTc(tc, zero, zero);
        verifica(scartoMassimo(o.vel, 0.2, 1.0, sr, 0.0f) < 1e-6f && tc.qualita() < 0.1f, "dvs: senza segnale fermo e qualità bassa");
        // rumore leggero (giradischi fermo): resta fermo
        std::vector<float> rl(zero.size()), rr(zero.size());
        uint32_t x = 1;
        for (size_t i = 0; i < rl.size(); ++i) {
            x = x * 1664525u + 1013904223u;
            rl[i] = 0.002f * (static_cast<float>(x >> 8) / 8388608.0f - 1.0f);
            x = x * 1664525u + 1013904223u;
            rr[i] = 0.002f * (static_cast<float>(x >> 8) / 8388608.0f - 1.0f);
        }
        o = leggiTc(tc, rl, rr);
        verifica(scartoMassimo(o.vel, 0.2, 1.0, sr, 0.0f) < 0.05f, "dvs: col rumore del giradischi fermo il disco non si muove");
    }
    {  // scratch: avanti e indietro a 2 Hz fino a ±2
        Timecode tc;
        tc.prepara(sr);
        std::vector<float> l, r;
        auto vel = [](double t) { return 2.0 * std::sin(2.0 * M_PI * 2.0 * t); };
        timecodeSintetico(serato, sr, 2.0, 200000.0, vel, l, r);
        auto o = leggiTc(tc, l, r);
        // si confronta con la velocità vera di ~3 ms prima (il filtro della velocità ha quel ritardo)
        int giusti = 0, contati = 0;
        float errore = 0.0f;
        for (size_t i = static_cast<size_t>(0.2 * sr); i < o.vel.size(); ++i) {
            const double vero = vel(static_cast<double>(i) / sr - 0.003);
            if (std::fabs(vero) < 0.3) continue;
            ++contati;
            if ((o.vel[i] > 0) == (vero > 0)) ++giusti;
            errore = std::max(errore, static_cast<float>(std::fabs(o.vel[i] - vero)));
        }
        verifica(giusti == contati && errore < 0.15f, "dvs: scratch avanti/indietro seguito (verso sempre giusto, errore < 0,15)");
        if (errore >= 0.15f) std::printf("     errore massimo %.3f\n", errore);
    }
    {  // disco lento (0,1×) coi canali sbilanciati: velocità ferma (il tremolio si sentiva "metallico")
        Timecode tc;
        tc.prepara(sr);
        std::vector<float> l, r;
        timecodeSintetico(serato, sr, 2.0, 100000.0, [](double) { return 0.1; }, l, r, 1.0, 0.3f, 1.15f);
        const auto o = leggiTc(tc, l, r);
        const float s = scartoMassimo(o.vel, 0.8, 2.0, sr, 0.1f);
        verifica(s < 0.003f, "dvs: a 0,1× la velocità trema meno del 3%");
        if (s >= 0.003f) std::printf("     scarto %.4f\n", s);
    }
    {  // solo sbilanciati (canali al posto giusto): Calibra non deve peggiorare la qualità
        Timecode tc;
        tc.prepara(sr);
        std::vector<float> l, r;
        timecodeSintetico(serato, sr, 2.0, 100000.0, [](double) { return 1.0; }, l, r, 1.0, 0.3f, 0.6f);
        tc.chiediCalibra = true;
        leggiTc(tc, l, r);
        leggiTc(tc, l, r);
        verifica(tc.calibrato() && !tc.canaliInvertiti() && tc.qualita() >= 0.75f, "dvs: calibra sui canali giusti, qualità buona");
        if (tc.qualita() < 0.75f) std::printf("     qualità %.2f\n", tc.qualita());
    }
    {  // canali scambiati e sbilanciati: Calibra (col disco in play) li sistema
        Timecode tc;
        tc.prepara(sr);
        std::vector<float> l, r;
        timecodeSintetico(serato, sr, 2.0, 100000.0, [](double) { return 1.0; }, l, r, 1.0, 0.3f, 0.6f);
        std::swap(l, r);
        tc.chiediCalibra = true;
        auto o = leggiTc(tc, l, r);
        verifica(tc.calibrato() && tc.canaliInvertiti(), "dvs: calibra trova i canali scambiati");
        timecodeSintetico(serato, sr, 1.0, 100000.0, [](double) { return 1.0; }, l, r, 1.0, 0.3f, 0.6f);
        std::swap(l, r);
        o = leggiTc(tc, l, r);
        verifica(std::fabs(mediaTra(o.vel, 0.3, 1.0, sr) - 1.0f) < 0.005f && scartoMassimo(o.vel, 0.3, 1.0, sr, 1.0f) < 0.05f,
                 "dvs: dopo calibra velocità giusta anche con canali sbilanciati");
        verifica(tc.qualita() >= 0.75f, "dvs: dopo calibra coi canali scambiati la qualità resta buona (anello verde)");
        if (tc.qualita() < 0.75f) std::printf("     qualità %.2f\n", tc.qualita());
        tc.chiediAzzera = true;
        o = leggiTc(tc, l, r);
        verifica(!tc.calibrato() && mediaTra(o.vel, 0.3, 1.0, sr) < 0.0f, "dvs: azzera toglie la calibrazione");
    }
    {  // DVS, brano finito col vinile che gira: torna a 0:00 e resta fermo; puntina alzata e rimessa giù → riparte
        Motore m;
        m.prepara(sr);
        m.deck[0].carica(sinusoide(440.0, 3.0, 44100.0));
        m.deck[0].dvs = true;
        std::vector<float> l, r, inter, out(512);
        auto spingi = [&](double secondi, double inizio, double v) {
            timecodeSintetico(serato, sr, secondi, inizio, [v](double) { return v; }, l, r);
            if (v == 0.0) std::fill(l.begin(), l.end(), 0.0f), std::fill(r.begin(), r.end(), 0.0f);
            for (size_t i = 0; i < l.size(); i += 256) {
                const int k = static_cast<int>(std::min<size_t>(256, l.size() - i));
                inter.resize(static_cast<size_t>(k) * 2);
                for (int j = 0; j < k; ++j) {
                    inter[static_cast<size_t>(2 * j)] = l[i + j];
                    inter[static_cast<size_t>(2 * j + 1)] = r[i + j];
                }
                m.ingresso[0].scrivi(inter.data(), k, 2, 0);
                m.render(out.data(), k);
            }
        };
        spingi(4.0, 30000.0, 1.0);
        const double fine = m.deck[0].posizioneSecondi();
        spingi(0.5, 34000.0, -1.0);  // anche tornando indietro col vinile resta lì
        verifica(vicino(fine, 0.0, 0.01) && vicino(m.deck[0].posizioneSecondi(), 0.0, 0.01),
                 "dvs: brano finito, il deck torna a 0:00 e resta fermo col vinile che gira");
        spingi(0.5, 0.0, 0.0);       // puntina alzata
        spingi(1.0, 50000.0, 1.0);   // rimessa giù altrove
        verifica(vicino(m.deck[0].posizioneSecondi(), 1.0, 0.1),
                 "dvs: puntina rimessa giù dopo la fine, si riparte dal punto di inizio");
        // brano finito e poi cambiato col vinile che gira ancora: quello nuovo suona subito
        spingi(3.0, 60000.0, 1.0);
        m.deck[0].carica(sinusoide(440.0, 30.0, 44100.0));
        spingi(1.0, 63000.0, 1.0);
        verifica(vicino(m.deck[0].posizioneSecondi(), 1.0, 0.1), "dvs: brano nuovo dopo la fine del vecchio, segue subito il vinile");
    }
    {  // deck che segue il vinile: velocità relativa, poi posizione assoluta alla "puntina appoggiata"
        Motore m;
        m.prepara(sr);
        m.deck[0].carica(sinusoide(440.0, 300.0, 44100.0));
        m.deck[0].dvs = true;
        std::vector<float> l, r, inter;
        timecodeSintetico(serato, sr, 2.0, 30000.0, [](double) { return 1.0; }, l, r);
        auto spingi = [&](double secondi) {
            std::vector<float> out(512);
            const auto n = static_cast<size_t>(secondi * sr);
            for (size_t i = 0; i < n; i += 256) {
                const int k = static_cast<int>(std::min<size_t>(256, n - i));
                inter.resize(static_cast<size_t>(k) * 2);
                for (int j = 0; j < k; ++j) {
                    inter[static_cast<size_t>(2 * j)] = i + j < l.size() ? l[i + j] : 0.0f;
                    inter[static_cast<size_t>(2 * j + 1)] = i + j < r.size() ? r[i + j] : 0.0f;
                }
                m.ingresso[0].scrivi(inter.data(), k, 2, 0);
                m.render(out.data(), k);
            }
        };
        spingi(2.0);
        verifica(vicino(m.deck[0].posizioneSecondi(), 2.0, 0.02), "dvs relativa: il deck avanza come il vinile");
        verifica(!m.deck[1].inPlay() && m.deck[1].posizioneSecondi() == 0.0, "dvs: il deck senza DVS non si muove");
        // assoluta: puntina appoggiata al secondo 30 del disco → il deck va lì
        m.dvsAssoluta = true;
        std::vector<float> zero(static_cast<size_t>(0.5 * sr), 0.0f);
        l = zero;
        r = zero;
        spingi(0.5);
        const double fermo = m.deck[0].posizioneSecondi();
        verifica(vicino(fermo, 2.0, 0.06), "dvs: puntina alzata, il deck si ferma");
        timecodeSintetico(serato, sr, 1.0, 30000.0, [](double) { return 1.0; }, l, r);
        spingi(1.0);
        verifica(vicino(m.deck[0].posizioneSecondi(), 31.0, 0.03), "dvs assoluta: il deck va dove è la puntina");
        if (!vicino(m.deck[0].posizioneSecondi(), 31.0, 0.03)) std::printf("     posizione deck %.3f\n", m.deck[0].posizioneSecondi());
    }
    {  // scratch vero: segnale che segue la velocità, colpi lenti avanti e veloci indietro, ingresso a pacchetti da 1 ms
        // e uscita a blocchi di 192: dopo 10 s il deck è ancora dove il vinile (relativa e assoluta)
        for (bool assoluta : {false, true}) {
            Motore m;
            m.prepara(sr);
            m.deck[0].carica(sinusoide(440.0, 300.0, 44100.0));
            m.deck[0].dvs = true;
            m.dvsAssoluta = assoluta;
            // 1 s fermo a velocità 1, poi scratch: avanti piano (0,4 s) e indietro in fretta (0,15 s), con pause
            auto v = [](double t) {
                if (t < 1.0) return 1.0;
                const double c = std::fmod(t - 1.0, 0.7);
                if (c < 0.4) return 0.6 * std::sin(M_PI * c / 0.4);
                if (c < 0.55) return -1.6 * std::sin(M_PI * (c - 0.4) / 0.15);
                return 0.0;
            };
            std::vector<float> l, r, inter;
            timecodeSintetico(serato, sr, 11.45, 100000.0, v, l, r, 1.0, 0.3f, 1.0f, true);  // finisce in una pausa
            double vinile = 100.0;
            for (size_t i = 0; i < l.size(); ++i) vinile += v(static_cast<double>(i) / sr) / sr;
            std::vector<float> out(2 * 512);
            size_t scritti = 0;
            int blocchi = 0, validi = 0;
            uint32_t x = 7;
            while (scritti < l.size() || m.ingresso[0].disponibili() > 0) {
                // la scheda manda pacchetti da 48 campioni, a volte in ritardo: l'uscita chiede blocchi da 192
                x = x * 1664525u + 1013904223u;
                const size_t pacchetti = 2 + (x >> 24) % 5;  // 2…6 pacchetti prima di questo blocco (in media 4 = 192)
                for (size_t p = 0; p < pacchetti && scritti < l.size(); ++p) {
                    const int k = static_cast<int>(std::min<size_t>(48, l.size() - scritti));
                    inter.resize(static_cast<size_t>(2 * k));
                    for (int j = 0; j < k; ++j) {
                        inter[static_cast<size_t>(2 * j)] = l[scritti + static_cast<size_t>(j)];
                        inter[static_cast<size_t>(2 * j + 1)] = r[scritti + static_cast<size_t>(j)];
                    }
                    m.ingresso[0].scrivi(inter.data(), k, 2, 0);
                    scritti += static_cast<size_t>(k);
                }
                m.render(out.data(), 192);
                ++blocchi;
                if (m.timecode[0].posizioneValida()) ++validi;
            }
            verifica(validi > blocchi * 8 / 10, "dvs: nello scratch (segnale che segue la velocità) la posizione si legge (> 80%)");
            // assoluta: il deck va sul vinile; relativa: parte da 0 e fa la stessa strada
            const double scarto = m.deck[0].posizioneSecondi() - (assoluta ? vinile : vinile - 100.0);
            // relativa: lo scarto si fissa al primo aggancio (velocità letta ~3 ms in ritardo); assoluta: l'aggancio è
            // lisciato (~0,25 s, per non far vibrare il tono coi pacchetti) e il colpo finisce 0,15 s prima. Prima: 120 ms
            if (std::fabs(scarto) >= 0.007) std::printf("     scarto %.4f s\n", scarto);
            verifica(std::fabs(scarto) < 0.007, assoluta ? "dvs assoluta: dopo 10 s di scratch il deck è ancora sul vinile (< 7 ms)"
                                                         : "dvs relativa: dopo 10 s di scratch il deck ha fatto la strada del vinile (< 7 ms)");
        }
    }
    {  // vinile a velocità costante con l'ingresso a pacchetti grandi (Oboe condiviso: 960) o diversi dall'uscita:
        // il deck non deve vibrare (keylock e tono), al massimo l'1%
        const int casi[][2] = {{960, 96}, {480, 192}, {48, 192}};
        for (const auto& caso : casi) {
            Motore m;
            m.prepara(sr);
            m.deck[0].carica(sinusoide(440.0, 300.0, 44100.0));
            m.deck[0].dvs = true;
            std::vector<float> l, r, inter, out(2 * 512);
            timecodeSintetico(serato, sr, 4.0, 100000.0, [](double) { return 1.0; }, l, r);
            size_t scritti = 0, suonati = 0;
            float peggiore = 0.0f;
            while (scritti + static_cast<size_t>(caso[0]) <= l.size()) {
                while (scritti <= suonati && scritti + static_cast<size_t>(caso[0]) <= l.size()) {  // i pacchetti arrivano quando l'uscita li raggiunge
                    inter.resize(static_cast<size_t>(2 * caso[0]));
                    for (int j = 0; j < caso[0]; ++j) {
                        inter[static_cast<size_t>(2 * j)] = l[scritti + static_cast<size_t>(j)];
                        inter[static_cast<size_t>(2 * j + 1)] = r[scritti + static_cast<size_t>(j)];
                    }
                    m.ingresso[0].scrivi(inter.data(), caso[0], 2, 0);
                    scritti += static_cast<size_t>(caso[0]);
                }
                m.render(out.data(), caso[1]);
                suonati += static_cast<size_t>(caso[1]);
                if (suonati > static_cast<size_t>(1.5 * sr)) peggiore = std::max(peggiore, std::fabs(m.deck[0].velocita() - 1.0f));
            }
            char testo[160];
            std::snprintf(testo, sizeof testo, "dvs: ingresso a pacchetti da %d, uscita a %d: velocità ferma (scarto %.4f)", caso[0], caso[1], peggiore);
            verifica(peggiore < 0.01f, testo);
        }
    }
    {  // disco che si ferma: dopo un po' il rumore di fondo (fino al 2%) non lo muove
        Timecode tc;
        tc.prepara(sr);
        std::vector<float> l, r;
        timecodeSintetico(serato, sr, 2.0, 100000.0, [](double) { return 1.0; }, l, r);
        leggiTc(tc, l, r);
        std::vector<float> rl(static_cast<size_t>(1.5 * sr)), rr(rl.size());
        uint32_t x = 3;
        for (size_t i = 0; i < rl.size(); ++i) {
            x = x * 1664525u + 1013904223u;
            rl[i] = 0.006f * (static_cast<float>(x >> 8) / 8388608.0f - 1.0f);
            x = x * 1664525u + 1013904223u;
            rr[i] = 0.006f * (static_cast<float>(x >> 8) / 8388608.0f - 1.0f);
        }
        const auto o = leggiTc(tc, rl, rr);
        verifica(scartoMassimo(o.vel, 0.4, 1.5, sr, 0.0f) < 0.01f, "dvs: disco fermo col rumore di fondo (2%): il deck non si muove");
    }
    {  // due giradischi: ingressi 1-2 → deck A, 3-4 → deck B, ognuno alla sua velocità e posizione
        for (bool due : {false, true}) {
            Motore m;
            m.prepara(sr);
            m.dueGiradischi = due;
            m.deck[0].carica(sinusoide(440.0, 300.0, 44100.0));
            m.deck[1].carica(sinusoide(440.0, 300.0, 44100.0));
            m.deck[0].dvs = true;
            m.deck[1].dvs = true;
            std::vector<float> l1, r1, l2, r2, inter(4 * 256), out(512);
            timecodeSintetico(serato, sr, 2.0, 30000.0, [](double) { return 1.0; }, l1, r1);
            timecodeSintetico(serato, sr, 2.0, 60000.0, [](double) { return 0.5; }, l2, r2);
            const size_t n = l1.size();
            for (size_t i = 0; i < n; i += 256) {
                const int k = static_cast<int>(std::min<size_t>(256, n - i));
                for (int j = 0; j < k; ++j) {
                    const size_t q = i + static_cast<size_t>(j);
                    inter[static_cast<size_t>(4 * j)] = l1[q];
                    inter[static_cast<size_t>(4 * j + 1)] = r1[q];
                    inter[static_cast<size_t>(4 * j + 2)] = q < l2.size() ? l2[q] : 0.0f;
                    inter[static_cast<size_t>(4 * j + 3)] = q < r2.size() ? r2[q] : 0.0f;
                }
                // come IngressoDvs: un flusso a 4 canali, 1-2 sempre nell'anello 0, 3-4 nell'1 solo con due giradischi
                m.ingresso[0].scrivi(inter.data(), k, 4, 0);
                if (due) m.ingresso[1].scrivi(inter.data(), k, 4, 2);
                m.render(out.data(), k);
            }
            const double a = m.deck[0].posizioneSecondi(), b = m.deck[1].posizioneSecondi();
            if (due) {
                verifica(vicino(a, 2.0, 0.02) && vicino(b, 1.0, 0.02), "dvs due giradischi: A segue l'1 (2 s), B il 2 (1 s)");
                verifica(m.timecode[1].qualita() > 0.7f, "dvs due giradischi: segnale buono sul secondo");
            } else {
                verifica(vicino(a, 2.0, 0.02) && vicino(b, 2.0, 0.02), "dvs un giradischi: A e B seguono lo stesso vinile");
            }
            if (!vicino(a, 2.0, 0.02) || !vicino(b, due ? 1.0 : 2.0, 0.02)) std::printf("     A %.3f B %.3f\n", a, b);
        }
        // assoluta con due giradischi: ognuno salta alla posizione del suo vinile
        Motore m;
        m.prepara(sr);
        m.dueGiradischi = true;
        m.dvsAssoluta = true;
        m.timecode[1].impostaTipo(kTraktor);  // giradischi 2 con un disco di un altro tipo
        for (auto& d : m.deck) {
            d.carica(sinusoide(440.0, 300.0, 44100.0));
            d.dvs = true;
        }
        std::vector<float> l1, r1, l2, r2, inter(4 * 256), out(512);
        timecodeSintetico(serato, sr, 1.0, 30000.0, [](double) { return 1.0; }, l1, r1);
        timecodeSintetico(formatoTimecode(kTraktor), sr, 1.0, 120000.0,  // Traktor 2 kHz: 120000 cicli = 60 s
                           [](double) { return 1.0; }, l2, r2);
        const size_t z = static_cast<size_t>(0.5 * sr);  // prima mezzo secondo di silenzio: puntine appoggiate dopo
        for (size_t i = 0; i < z + l1.size(); i += 256) {
            const int k = static_cast<int>(std::min<size_t>(256, z + l1.size() - i));
            for (int j = 0; j < k; ++j) {
                const size_t q = i + static_cast<size_t>(j);
                const bool s = q >= z && q - z < l1.size();
                inter[static_cast<size_t>(4 * j)] = s ? l1[q - z] : 0.0f;
                inter[static_cast<size_t>(4 * j + 1)] = s ? r1[q - z] : 0.0f;
                inter[static_cast<size_t>(4 * j + 2)] = s && q - z < l2.size() ? l2[q - z] : 0.0f;
                inter[static_cast<size_t>(4 * j + 3)] = s && q - z < r2.size() ? r2[q - z] : 0.0f;
            }
            m.ingresso[0].scrivi(inter.data(), k, 4, 0);
            m.ingresso[1].scrivi(inter.data(), k, 4, 2);
            m.render(out.data(), k);
        }
        const double a = m.deck[0].posizioneSecondi(), b = m.deck[1].posizioneSecondi();
        verifica(vicino(a, 31.0, 0.03) && vicino(b, 61.0, 0.03), "dvs due giradischi assoluta (Serato + Traktor): A al 31 s, B al 61 s");
        if (!vicino(a, 31.0, 0.03) || !vicino(b, 61.0, 0.03)) std::printf("     A %.3f B %.3f\n", a, b);
    }
}

// AUTOGAIN: brani a volumi diversi finiscono allo stesso volume medio; i silenzi non contano
static void testAutogain() {
    auto rumoroso = [](float ampiezza, double silenzio) {
        auto* t = sinusoide(440.0, 20.0, 48000.0, ampiezza);
        if (silenzio > 0) {
            std::vector<int16_t> zeri(static_cast<size_t>(silenzio * 48000.0) * 2, 0);
            t->aggiungi(zeri.data(), static_cast<int64_t>(zeri.size() / 2), 2);
        }
        return t;
    };
    const struct { float a; double zitto; } casi[] = {{0.8f, 0}, {0.2f, 0}, {0.2f, 20}};
    for (const auto& k : casi) {
        auto* t = rumoroso(k.a, k.zitto);
        const double dopo = 20.0 * std::log10(guadagnoAutomatico(*t) * k.a / std::sqrt(2.0));
        char testo[100];
        std::snprintf(testo, sizeof testo, "autogain: ampiezza %.1f, silenzio %.0f s → %.1f dB", k.a, k.zitto, dopo);
        verifica(std::fabs(dopo + 9.0) < 0.3, testo);
        Traccia::rilascia(t);
    }
    auto* picchi = rumoroso(0.2f, 0);  // volume medio basso ma un colpo a fondo scala: non si alza
    const std::vector<int16_t> colpo(2, 32767);
    picchi->aggiungi(colpo.data(), 1, 2);
    verifica(guadagnoAutomatico(*picchi) <= 1.001f, "autogain: mai oltre il fondo scala");
    Traccia::rilascia(picchi);
    auto* muto = rumoroso(0.0f, 0);
    verifica(guadagnoAutomatico(*muto) == 1.0f, "autogain: brano muto invariato");
    Traccia::rilascia(muto);
    Motore m;
    m.prepara(48000.0);
    m.deck[0].carica(sinusoide(440.0, 30.0));
    m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    gira(m, 1.0);  // passato l'avvio
    const float pieno = gira(m, 0.5).picco;
    m.volumeAuto[0] = 0.5f;
    gira(m, 7.0);
    const float meta = gira(m, 0.5).picco;
    verifica(vicino(meta / pieno, 0.5, 0.02), "autogain: il motore scala il deck");
}

// DVS con Tempo = vinile: il tempo del deck (per SYNC, BPM, FX) è quello del vinile, e resta durante una sosta
static void testTempoDelVinile() {
    Deck d;
    d.prepara(48000.0);
    d.carica(sinusoide(440.0, 30.0, 48000.0));
    d.pitch = -0.02f;
    d.dvs = true;
    d.tempoVinile = true;  // opzione Tempo = vinile (di base lo dà l'app)
    std::vector<float> l(256), r(256), tc(256, 1.06f);
    for (int i = 0; i < 400; ++i) d.render(l.data(), r.data(), 256, tc.data());
    verifica(vicino(d.rapportoBase(), 1.06, 1e-3), "dvs: il tempo del deck è quello del vinile (+6%)");
    verifica(d.aTempo() && !d.costante(), "dvs a tempo del vinile: lo slip roll si aggancia comunque alla griglia");
    std::fill(tc.begin(), tc.end(), 0.0f);
    for (int i = 0; i < 100; ++i) d.render(l.data(), r.data(), 256, tc.data());
    verifica(vicino(d.pitchEffettivo(), 0.06, 1e-3), "dvs: vinile fermo, il tempo resta l'ultimo");
    d.dvs = false;
    d.render(l.data(), r.data(), 256, nullptr);
    d.render(l.data(), r.data(), 256, nullptr);
    verifica(vicino(d.rapportoBase(), 0.98, 1e-6), "dvs spento: torna il pitch del deck");
}

// --- SLIP e keylock in DVS ----------------------------------------------------------------------------------------

static void testSlipEKeylockDvs() {
    const double sr = 48000.0;
    auto nuovo = [&](Motore& m, bool slip) {
        m.prepara(sr);
        Deck& d = m.deck[0];
        d.avvioSecondi = 0.0f;
        d.frizione = 1.0f;
        d.carica(sinusoide(440.0, 60.0, sr));
        d.slip = slip;
        d.invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 1.0);
    };
    // scratch: il dito ferma il disco per 1 s; con SLIP, lasciato, il brano è dove sarebbe arrivato
    for (bool slip : {false, true}) {
        Motore m;
        nuovo(m, slip);
        Deck& d = m.deck[0];
        d.invia(cmd(ComandoDeck::ToccoInizio));
        gira(m, 1.0);
        // la linea verde (ombra) c'è solo con SLIP, dove sarebbe il brano (~2 s)
        verifica(slip ? vicino(d.ombraSecondi(), 2.0, 0.05) : d.ombraSecondi() < 0.0, "slip: ombra per la linea verde solo durante lo slip");
        d.invia(cmd(ComandoDeck::ToccoFine));
        gira(m, 0.5);
        verifica(d.ombraSecondi() < 0.0, "slip: rientrati, la linea verde sparisce");
        const double atteso = slip ? 2.5 : 1.5;
        char testo[96];
        std::snprintf(testo, sizeof testo, "slip %s: dopo lo scratch il brano è a %.2f s (atteso ~%.1f)", slip ? "acceso" : "spento",
                      d.posizioneSecondi(), atteso);
        verifica(vicino(d.posizioneSecondi(), atteso, 0.05), testo);
    }
    // loop di mezzo secondo tenuto 2 s: spento il loop si continua da lì, con o senza SLIP (come un loop normale)
    for (bool slip : {false, true}) {
        Motore m;
        nuovo(m, slip);
        Deck& d = m.deck[0];
        d.invia(cmd(ComandoDeck::Loop, 1.0, 1.5));
        gira(m, 2.0);
        verifica(d.posizioneSecondi() >= 0.99 && d.posizioneSecondi() <= 1.51, "slip: durante il loop si resta nel loop");
        d.invia(cmd(ComandoDeck::Loop, 0.0, 0.0));
        gira(m, 0.1);
        char testo[96];
        std::snprintf(testo, sizeof testo, "slip %s: spento il loop il brano è a %.2f s", slip ? "acceso" : "spento", d.posizioneSecondi());
        verifica(d.posizioneSecondi() < 1.7, testo);
    }
    // scratch dentro il loop acceso: con SLIP, lasciato il disco si è dove il loop sarebbe arrivato
    for (bool slip : {false, true}) {
        Motore m;
        nuovo(m, slip);
        Deck& d = m.deck[0];
        d.invia(cmd(ComandoDeck::Loop, 1.0, 2.0));
        gira(m, 0.2);
        d.invia(cmd(ComandoDeck::ToccoInizio));
        gira(m, 1.3);  // l'ombra arriva a 2,5 s → nel loop 1,5 s
        d.invia(cmd(ComandoDeck::ToccoFine));
        gira(m, 0.05);
        char testo[96];
        std::snprintf(testo, sizeof testo, "slip %s: scratch nel loop, lasciato il disco il brano è a %.2f s", slip ? "acceso" : "spento",
                      d.posizioneSecondi());
        verifica(slip ? vicino(d.posizioneSecondi(), 1.55, 0.02) : d.posizioneSecondi() < 1.35, testo);
    }
    // SLIP nel loop: loop spento col dito giù (l'ombra corre libera) e loop accorciato durante lo scratch (l'ombra rientra)
    for (bool accorcia : {false, true}) {
        Motore m;
        nuovo(m, true);
        Deck& d = m.deck[0];
        d.invia(cmd(ComandoDeck::Loop, 1.0, 2.0));
        gira(m, 0.2);
        d.invia(cmd(ComandoDeck::ToccoInizio));
        gira(m, 0.5);  // ombra a 1,7 s
        d.invia(accorcia ? cmd(ComandoDeck::Loop, 1.0, 1.5) : cmd(ComandoDeck::Loop, 0.0, 0.0));
        gira(m, 0.2);  // accorciato: 1,7 → 1,2 → 1,4 s; spento: 1,9 s
        d.invia(cmd(ComandoDeck::ToccoFine));
        gira(m, 0.01);
        const double atteso = accorcia ? 1.41 : 1.91;
        char testo[96];
        std::snprintf(testo, sizeof testo, "slip, loop %s durante lo scratch: il brano è a %.2f s (atteso %.2f)",
                      accorcia ? "accorciato" : "spento", d.posizioneSecondi(), atteso);
        verifica(vicino(d.posizioneSecondi(), atteso, 0.02), testo);
    }
    // SLIP spento durante lo scratch: si resta dove si è lasciato il disco
    {
        Motore m;
        nuovo(m, true);
        Deck& d = m.deck[0];
        d.invia(cmd(ComandoDeck::ToccoInizio));
        gira(m, 0.5);
        d.slip = false;
        gira(m, 0.01);
        d.invia(cmd(ComandoDeck::ToccoFine));
        gira(m, 0.1);
        verifica(d.posizioneSecondi() < 1.2, "slip spento a metà scratch: niente salto");
    }
    // a deck fermo il dito cerca il punto di partenza: con SLIP acceso il disco resta dove lo si lascia
    {
        Motore m;
        nuovo(m, true);
        Deck& d = m.deck[0];
        d.invia(cmd(ComandoDeck::Play, 0.0));
        gira(m, 0.5);
        const double da = d.posizioneSecondi();
        d.invia(cmd(ComandoDeck::ToccoInizio));
        for (int i = 1; i <= 50; ++i) {
            d.invia(cmd(ComandoDeck::ToccoSposta, 0.08 * i));
            gira(m, 0.01);
        }
        gira(m, 0.3);
        d.invia(cmd(ComandoDeck::ToccoFine));
        gira(m, 0.3);
        verifica(vicino(d.posizioneSecondi(), da + 4.0, 0.1), "slip a deck fermo: il disco resta dove lo si lascia");
    }
    // QUANTIZE in play (Vai con b = 1): si arriva sulla battuta dell'hot cue con lo scarto che si ha adesso
    {
        Motore m;
        nuovo(m, false);
        Deck& d = m.deck[0];
        auto* g = new Griglia();
        g->periodo = 0.5;
        g->primo = 0.0;
        d.impostaGriglia(g);
        gira(m, 0.03);  // il deck è a ~1,03 s: 0,06 battute dopo la battuta
        const double prima = d.posizioneSecondi();
        d.invia(cmd(ComandoDeck::Vai, 10.1, 1.0));  // hot cue un po' fuori griglia: conta la sua battuta (10,0)
        gira(m, 0.004);  // un blocco: il salto avviene all'inizio, poi si suonano 4 ms
        const double scarto = prima - 0.5 * std::round(prima / 0.5) + 0.004;
        char testo[112];
        std::snprintf(testo, sizeof testo, "quantize in play: dopo il salto a %.4f s (atteso %.4f)", d.posizioneSecondi(), 10.0 + scarto);
        verifica(vicino(d.posizioneSecondi(), 10.0 + scarto, 0.003), testo);
        const double ora = d.posizioneSecondi();
        d.invia(cmd(ComandoDeck::Vai, 10.23, 1.0));  // hot cue a metà tra due colpi: 10,25
        gira(m, 0.004);
        const double mezzo = ora - 0.25 * std::round(ora / 0.25) + 0.004;
        verifica(vicino(d.posizioneSecondi(), 10.25 + mezzo, 0.003), "quantize in play: hot cue a metà colpo, si arriva lì");
    }

    // keylock col DVS: vinile a +8% → il tono resta quello originale (senza keylock sale)
    const FormatoTimecode& serato = formatoTimecode(0);
    for (bool key : {false, true}) {
        Motore m;
        m.prepara(sr);
        Deck& d = m.deck[0];
        d.carica(sinusoide(1000.0, 60.0, sr, 0.5f));
        d.dvs = true;
        d.keylock = key;
        m.mixer.crossfader = 0.0f;
        m.mixer.canale[0].volume = 1.0f;
        m.mixer.master = 1.0f;
        std::vector<float> l, r, inter, out, uscita;
        timecodeSintetico(serato, sr, 3.0, 30000.0, [](double) { return 1.08; }, l, r);
        for (size_t i = 0; i < l.size(); i += 256) {
            const int k = static_cast<int>(std::min<size_t>(256, l.size() - i));
            inter.resize(static_cast<size_t>(k) * 2);
            for (int j = 0; j < k; ++j) {
                inter[static_cast<size_t>(2 * j)] = l[i + static_cast<size_t>(j)];
                inter[static_cast<size_t>(2 * j + 1)] = r[i + static_cast<size_t>(j)];
            }
            m.ingresso[0].scrivi(inter.data(), k, 2, 0);
            out.resize(static_cast<size_t>(k) * 2);
            m.render(out.data(), k);
            if (i >= static_cast<size_t>(2.0 * sr)) uscita.insert(uscita.end(), out.begin(), out.end());
        }
        const double f = frequenza(uscita, sr);
        char testo[96];
        std::snprintf(testo, sizeof testo, "dvs a +8%% %s keylock: %.0f Hz (atteso %s)", key ? "con" : "senza", f, key ? "1000" : "1080");
        verifica(key ? vicino(f, 1000.0, 12.0) && d.keylockInUso() : vicino(f, 1080.0, 12.0), testo);
    }
}

// DVS: il tempo lo dà l'app (pitch del deck) o il vinile (opzione); SLIP anche con lo scratch sul vinile
static void testDvsTempoESlip() {
    const double sr = 48000.0;
    const FormatoTimecode& serato = formatoTimecode(0);
    auto suona = [&](Motore& m, double secondi, double (*vel)(double), double inizio = 30000.0) {
        std::vector<float> l, r, inter, out;
        timecodeSintetico(serato, sr, secondi, inizio, vel, l, r);
        for (size_t i = 0; i < l.size(); i += 256) {
            const int k = static_cast<int>(std::min<size_t>(256, l.size() - i));
            inter.resize(static_cast<size_t>(k) * 2);
            for (int j = 0; j < k; ++j) {
                inter[static_cast<size_t>(2 * j)] = l[i + static_cast<size_t>(j)];
                inter[static_cast<size_t>(2 * j + 1)] = r[i + static_cast<size_t>(j)];
            }
            m.ingresso[0].scrivi(inter.data(), k, 2, 0);
            out.resize(static_cast<size_t>(k) * 2);
            m.render(out.data(), k);
        }
    };
    // pitch del deck +6%, vinile a 0%: al tempo dell'app il brano va a 1,06, al tempo del vinile a 1,00
    for (bool vinile : {false, true}) {
        Motore m;
        m.prepara(sr);
        Deck& d = m.deck[0];
        d.carica(sinusoide(440.0, 60.0, sr));
        d.dvs = true;
        d.tempoVinile = vinile;
        d.pitch = 0.06f;
        suona(m, 1.0, [](double) { return 1.0; });
        const double da = d.posizioneSecondi();
        suona(m, 2.0, [](double) { return 1.0; }, 31000.0);
        const double v = (d.posizioneSecondi() - da) / 2.0;
        char testo[112];
        std::snprintf(testo, sizeof testo, "dvs, tempo %s, pitch +6%%: il brano va a %.3f (atteso %s), pitch effettivo %+.3f",
                      vinile ? "del vinile" : "dell'app", v, vinile ? "1,000" : "1,060", d.pitchEffettivo());
        verifica(vicino(v, vinile ? 1.0 : 1.06, 0.004) && vicino(d.pitchEffettivo(), vinile ? 0.0 : 0.06, 0.005), testo);
    }
    // scratch sul vinile (indietro 0,3 s, avanti di corsa 0,6 s): con SLIP il brano torna dove sarebbe arrivato
    for (bool slip : {false, true}) {
        Motore m;
        m.prepara(sr);
        Deck& d = m.deck[0];
        d.carica(sinusoide(440.0, 60.0, sr));
        d.dvs = true;
        d.slip = slip;
        suona(m, 3.0, [](double t) { return t < 1.0 ? 1.0 : t < 1.3 ? -1.0 : t < 1.6 ? 2.0 : 1.0; });
        const double atteso = slip ? 3.0 : 2.7;
        char testo[112];
        std::snprintf(testo, sizeof testo, "dvs, slip %s: dopo lo scratch sul vinile il brano è a %.3f s (atteso ~%.1f)",
                      slip ? "acceso" : "spento", d.posizioneSecondi(), atteso);
        verifica(vicino(d.posizioneSecondi(), atteso, 0.03), testo);
    }
    // SLIP: il rientro è quasi immediato (scratch finito a 1,6 s: a 1,65 s il brano è già dove sarebbe arrivato)
    {
        Motore m;
        m.prepara(sr);
        Deck& d = m.deck[0];
        d.carica(sinusoide(440.0, 60.0, sr));
        d.dvs = true;
        d.slip = true;
        suona(m, 1.65, [](double t) { return t < 1.0 ? 1.0 : t < 1.3 ? -1.0 : t < 1.6 ? 2.0 : 1.0; });
        char testo[112];
        std::snprintf(testo, sizeof testo, "dvs, slip: 50 ms dopo lo scratch il brano è già a %.3f s (atteso ~1,65)", d.posizioneSecondi());
        verifica(vicino(d.posizioneSecondi(), 1.65, 0.02), testo);
    }
    // SLIP, poi il vinile resta regolare a un'altra velocità (es. 45 giri): l'ombra si chiude, niente salto
    {
        Motore m;
        m.prepara(sr);
        Deck& d = m.deck[0];
        d.carica(sinusoide(440.0, 60.0, sr));
        d.dvs = true;
        d.slip = true;
        suona(m, 4.0, [](double t) { return t < 1.0 ? 1.0 : 1.35; });
        // 1 s a 1,0 + 3 s a 1,35 = 5,05 s (con l'ombra rimasta aperta sarebbe ~4 s al ritorno)
        char testo[112];
        std::snprintf(testo, sizeof testo, "dvs, slip: vinile regolare a un'altra velocità, il brano segue (%.2f s, atteso 5,05)",
                      d.posizioneSecondi());
        verifica(vicino(d.posizioneSecondi(), 5.05, 0.05), testo);
    }
    // assoluta al tempo dell'app: la puntina appoggiata porta al punto del vinile, poi si va al tempo del deck
    {
        Motore m;
        m.prepara(sr);
        m.dvsAssoluta = true;
        Deck& d = m.deck[0];
        d.carica(sinusoide(440.0, 60.0, sr));
        d.dvs = true;
        d.pitch = 0.06f;
        suona(m, 0.2, [](double) { return 1.0; });
        const double da = d.posizioneSecondi();
        suona(m, 2.0, [](double) { return 1.0; }, 30200.0);
        const double v = (d.posizioneSecondi() - da) / 2.0;
        char testo[112];
        std::snprintf(testo, sizeof testo, "dvs assoluta, tempo dell'app: parte a %.2f s (atteso ~30,2), poi va a %.3f (atteso 1,06)", da, v);
        verifica(vicino(da, 30.2, 0.05) && vicino(v, 1.06, 0.005), testo);
    }
}

// --- Pre-ascolto e campionatore -----------------------------------------------------------------------------------

static void testPreascolto() {
    const double sr = 48000.0;
    Motore m;
    m.prepara(sr);
    m.deck[0].carica(sinusoide(440.0, 5.0, sr, 0.5f));
    m.deck[1].carica(sinusoide(1000.0, 5.0, sr, 0.5f));
    m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    m.deck[1].invia(cmd(ComandoDeck::Play, 1.0));
    m.mixer.crossfader = 0.0f;           // si sente solo A
    m.mixer.canale[1].volume = 0.0f;     // B abbassato: lo si prepara in cuffia
    m.mixer.canale[1].cuffia = true;
    m.mixer.mixCuffie = 0.0f;            // in cuffia solo il pre-ascolto
    m.mixer.volumeCuffie = 1.0f;
    std::vector<float> out(48000 * 4);
    m.render(out.data(), 24000, 4);      // si lascia partire e sfumare tutto
    m.render(out.data(), 12000, 4);
    std::vector<float> master, cuffie;
    float piccoAltri = 0.0f;
    for (int i = 0; i < 12000; ++i) {
        master.push_back(out[static_cast<size_t>(i) * 4]);
        master.push_back(out[static_cast<size_t>(i) * 4 + 1]);
        cuffie.push_back(out[static_cast<size_t>(i) * 4 + 2]);
        cuffie.push_back(out[static_cast<size_t>(i) * 4 + 3]);
    }
    std::vector<float> sei(12000 * 6);
    m.render(sei.data(), 12000, 6);
    for (int i = 0; i < 12000; ++i) piccoAltri = std::max({piccoAltri, std::fabs(sei[static_cast<size_t>(i) * 6 + 4]), std::fabs(sei[static_cast<size_t>(i) * 6 + 5])});
    verifica(std::fabs(frequenza(master, sr) - 440.0) < 5.0, "pre-ascolto: sulle uscite 1-2 il master (deck A)");
    verifica(std::fabs(frequenza(cuffie, sr) - 1000.0) < 5.0, "pre-ascolto: sulle uscite 3-4 il deck B col fader abbassato");
    verifica(piccoAltri == 0.0f, "pre-ascolto: le uscite oltre la 4 restano mute");
    m.mixer.mixCuffie = 1.0f;  // in cuffia solo il master
    m.render(out.data(), 24000, 4);
    std::vector<float> soloMaster;
    for (int i = 12000; i < 24000; ++i) {
        soloMaster.push_back(out[static_cast<size_t>(i) * 4 + 2]);
        soloMaster.push_back(out[static_cast<size_t>(i) * 4 + 3]);
    }
    verifica(std::fabs(frequenza(soloMaster, sr) - 440.0) < 5.0, "pre-ascolto: CUE/MASTER tutto a destra = master in cuffia");
    // stereo come prima: le cuffie non cambiano niente
    std::vector<float> stereo(24000);
    m.render(stereo.data(), 12000);
    verifica(tuttiFiniti(stereo), "pre-ascolto: uscita stereo normale");
}

// Mixer esterno: deck A sulle uscite 1-2, deck B sulle 3-4, così come sono (gain, volumi, EQ, filtri, crossfader no)
static void testMixerEsterno() {
    const double sr = 48000.0;
    Motore m;
    m.prepara(sr);
    m.deck[0].carica(sinusoide(440.0, 5.0, sr, 0.5f));
    m.deck[1].carica(sinusoide(1000.0, 5.0, sr, 0.5f));
    m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    m.deck[1].invia(cmd(ComandoDeck::Play, 1.0));
    m.mixer.crossfader = 0.0f;  // tutto A
    m.mixer.canale[1].volume = 0.0f;
    m.mixer.master = 0.0f;
    m.mixer.canale[0].alti = m.mixer.canale[0].medi = m.mixer.canale[0].bassi = 0.0f;  // kill
    m.mixer.canale[0].filtro = 1.0f;
    m.mixer.esterno = true;
    std::vector<float> out(24000 * 4);
    auto uscite = [&](int da) {
        std::vector<float> v;
        float picco = 0.0f;
        for (int i = 6000; i < 24000; ++i) {
            v.push_back(out[static_cast<size_t>(i) * 4 + da]);
            v.push_back(out[static_cast<size_t>(i) * 4 + da + 1]);
            picco = std::max(picco, std::fabs(v.back()));
        }
        return std::make_pair(v, picco);
    };
    m.render(out.data(), 24000, 4);
    m.render(out.data(), 24000, 4);
    auto [a, piccoA] = uscite(0);
    auto [b, piccoB] = uscite(2);
    char testo[128];
    std::snprintf(testo, sizeof testo, "mixer esterno: uscite 1-2 = deck A (%.0f Hz, picco %.2f), 3-4 = deck B (%.0f Hz, picco %.2f)",
                  frequenza(a, sr), piccoA, frequenza(b, sr), piccoB);
    verifica(std::fabs(frequenza(a, sr) - 440.0) < 5.0 && std::fabs(frequenza(b, sr) - 1000.0) < 5.0 &&
                 vicino(piccoA, 0.5, 0.02) && vicino(piccoB, 0.5, 0.02), testo);
    verifica(m.mixer.canale[0].livello.load() > 0.4f && m.mixer.livelloL.load() == 0.0f, "mixer esterno: meter dei canali vivi, master a zero");
    m.mixer.canale[0].gain = 0.0f;  // −12 dB nell'app: col mixer esterno non conta (il gain è sul mixer)
    m.render(out.data(), 24000, 4);
    std::snprintf(testo, sizeof testo, "mixer esterno: il GAIN dell'app non conta (picco A %.3f, atteso 0,5)", uscite(0).second);
    verifica(vicino(uscite(0).second, 0.5, 0.02), testo);
    // solo 2 uscite aperte (scheda staccata): si torna al mixer interno, qui col master a zero = silenzio
    std::vector<float> stereo(24000 * 2);
    m.render(stereo.data(), 24000);
    float picco = 0.0f;
    for (size_t i = 12000; i < stereo.size(); ++i) picco = std::max(picco, std::fabs(stereo[i]));
    verifica(picco < 0.01f, "mixer esterno con 2 uscite: si usa il mixer interno");
}

static Traccia* clic(double sr, double secondi) {
    auto* t = new Traccia();
    t->sampleRate = sr;
    std::vector<int16_t> buf(static_cast<size_t>(secondi * sr) * 2, 0);
    for (size_t i = 0; i < 200; ++i) buf[i * 2] = buf[i * 2 + 1] = 20000;  // colpo all'inizio
    t->aggiungi(buf.data(), static_cast<int64_t>(buf.size() / 2), 2);
    return t;
}

static void testCampionatore() {
    const double sr = 48000.0;
    Campionatore c;
    c.prepara(sr);
    c.carica(0, sinusoide(500.0, 0.25, sr, 0.5f));  // suono corto
    c.carica(1, clic(sr, 0.5));                   // loop di mezzo secondo con un colpo all'inizio
    c.carica(2, sinusoide(300.0, 2.0, sr, 0.5f));
    c.modo[1] = kLoopPad;
    c.modo[2] = kTieni;
    auto gira = [&](int frame) {
        std::vector<float> l(static_cast<size_t>(frame), 0.0f), r(static_cast<size_t>(frame), 0.0f);
        for (int i = 0; i < frame; i += 256) c.render(l.data() + i, r.data() + i, std::min(256, frame - i));
        return l;
    };
    auto premi = [&](int pad, ComandoCampionatore::Tipo t = ComandoCampionatore::Premi) {
        ComandoCampionatore k;
        k.tipo = t;
        k.pad = pad;
        c.invia(k);
    };
    // UNA VOLTA: suona e finisce da solo
    premi(0);
    auto y = gira(24000);
    verifica(piccoTra(y, 0.05, 0.2, sr) > 0.3f && piccoTra(y, 0.3, 0.5, sr) == 0.0f, "campionatore: una volta suona e finisce");
    // LOOP: riparte da solo finché non si ritocca
    premi(1);
    y = gira(96000);
    int colpi = 0;
    for (size_t i = 1; i < y.size(); ++i)
        if (y[i] > 0.3f && y[i - 1] <= 0.3f) ++colpi;
    verifica(colpi == 4 && c.suona(1), "campionatore: loop di 0,5 s in 2 s = 4 giri");
    premi(1);
    y = gira(24000);
    verifica(!c.suona(1) && piccoTra(y, 0.15, 0.5, sr) == 0.0f, "campionatore: ritoccato il loop si spegne (sfumando)");
    // TIENI: suona finché il pad è premuto, poi sfuma in pochi ms
    premi(2);
    y = gira(12000);
    verifica(c.suona(2) && piccoTra(y, 0.1, 0.25, sr) > 0.3f, "campionatore: tieni suona mentre è premuto");
    premi(2, ComandoCampionatore::Lascia);
    y = gira(9600);
    {
        float salto = 0.0f;
        for (size_t i = 1; i < y.size(); ++i) salto = std::max(salto, std::fabs(y[i] - y[i - 1]));
        const float a10 = piccoTra(y, 0.005, 0.015, sr), a40 = piccoTra(y, 0.035, 0.045, sr);
        verifica(!c.suona(2) && a10 > 0.2f && a40 > 0.03f && a40 < a10 && piccoTra(y, 0.12, 0.2, sr) == 0.0f && salto < 0.05f,
                 "campionatore: lasciato il pad sfuma in ~0,1 s (niente taglio netto)");
        if (!(a10 > 0.2f && a40 > 0.03f && a40 < a10)) std::printf("     10 ms %.3f, 40 ms %.3f\n", a10, a40);
    }
    // ripartenza senza click: il salto tra un campione e l'altro resta piccolo
    c.modo[2] = kUnaVolta;
    premi(2);
    gira(4800);
    premi(2);
    y = gira(4800);
    float salto = 0.0f;
    for (size_t i = 1; i < y.size(); ++i) salto = std::max(salto, std::fabs(y[i] - y[i - 1]));
    verifica(salto < 0.1f, "campionatore: ripartire non fa click");
    // One Deck: nel motore va sul canale B, col crossfader tutto su A non si sente
    Motore m;
    m.prepara(sr);
    m.mixer.campionatoreSuB = true;
    m.campionatore.carica(0, sinusoide(500.0, 1.0, sr, 0.5f));
    ComandoCampionatore k;
    k.pad = 0;
    m.campionatore.invia(k);
    m.mixer.crossfader = 0.0f;
    std::vector<float> out(24000 * 2);
    m.render(out.data(), 24000);
    float picco = 0.0f;  // dopo 50 ms: il crossfader ci mette 1 ms ad arrivare in posizione
    for (size_t i = 4800; i < out.size(); ++i) picco = std::max(picco, std::fabs(out[i]));
    m.campionatore.invia(k);
    m.mixer.crossfader = 1.0f;
    m.render(out.data(), 24000);
    float piccoB = 0.0f;
    for (size_t i = 4800; i < out.size(); ++i) piccoB = std::max(piccoB, std::fabs(out[i]));
    verifica(picco < 1e-4f && piccoB > 0.1f, "campionatore: suona sul canale B (taglio col crossfader)");
}

// Campionatore fuori da One Deck: mixer interno = dritto al master; mixer esterno = sul canale che si sente.
static void testCampionatoreSempre() {
    const double sr = 48000.0;
    {  // mixer interno: si sente col crossfader tutto su A e il deck B a zero; volume 0 = muto
        float picco[2];
        for (int k = 0; k < 2; ++k) {
            Motore m;
            m.prepara(sr);
            m.campionatore.carica(0, sinusoide(500.0, 1.0, sr, 0.5f));
            m.mixer.crossfader = 0.0f;
            m.mixer.canale[1].volume = 0.0f;
            m.mixer.volumeCampionatore = k == 0 ? 1.0f : 0.0f;
            ComandoCampionatore c;
            c.pad = 0;
            m.campionatore.invia(c);
            std::vector<float> out(24000 * 2);
            m.render(out.data(), 24000);
            picco[k] = 0.0f;  // dopo 0,1 s: il volume ci mette 10 ms a scendere
            for (size_t i = 9600; i < out.size(); ++i) picco[k] = std::max(picco[k], std::fabs(out[i]));
        }
        verifica(picco[0] > 0.2f && picco[1] < 1e-4f, "campionatore: col mixer interno va dritto al master (volume suo)");
    }
    {  // One Deck spento mentre un loop suona (canale B chiuso dal crossfader): l'app manda FERMA, la strada cambia
       // solo a campionatore muto, quindi niente colpo sul master
        Motore m;
        m.prepara(sr);
        m.mixer.campionatoreSuB = true;
        m.mixer.crossfader = 0.0f;
        m.campionatore.carica(0, sinusoide(500.0, 0.5, sr, 0.5f));
        m.campionatore.modo[0] = kLoopPad;
        ComandoCampionatore c;
        c.pad = 0;
        m.campionatore.invia(c);
        std::vector<float> out(4800 * 2);
        m.render(out.data(), 4800);
        c.tipo = ComandoCampionatore::Ferma;
        m.campionatore.invia(c);
        m.mixer.campionatoreSuB = false;
        float picco = 0.0f;
        for (int k = 0; k < 4; ++k) {
            m.render(out.data(), 4800);
            for (float x : out) picco = std::max(picco, std::fabs(x));
        }
        verifica(picco < 1e-3f, "campionatore: cambiando One Deck mentre suona, niente colpo sull'altra strada");
    }
    // mixer esterno: due motori uguali, uno col pad che suona; la differenza = dove esce il campionatore
    Motore m[2];
    for (int k = 0; k < 2; ++k) {
        m[k].prepara(sr);
        m[k].mixer.esterno = true;
        for (int d = 0; d < 2; ++d) {
            m[k].deck[d].avvioSecondi = 0.0f;
            m[k].deck[d].carica(sinusoide(d == 0 ? 200.0 : 300.0, 20.0, sr));
        }
        m[k].campionatore.carica(0, sinusoide(700.0, 20.0, sr, 0.3f));
    }
    ComandoCampionatore premi;
    premi.pad = 0;
    m[0].campionatore.invia(premi);
    // picco del campionatore sulle uscite 1-2 (A) e 3-4 (B) nell'ultimo mezzo secondo di `secondi`
    auto gira4 = [&](double secondi, auto ogniBlocco) {
        float p[2] = {0.0f, 0.0f};
        const int blocchi = static_cast<int>(secondi * sr / 256.0);
        std::vector<float> o[2] = {std::vector<float>(256 * 4), std::vector<float>(256 * 4)};
        for (int b = 0; b < blocchi; ++b) {
            ogniBlocco(b);
            for (int k = 0; k < 2; ++k) m[k].render(o[k].data(), 256, 4);
            if (b < blocchi - static_cast<int>(0.5 * sr / 256.0)) continue;
            for (int i = 0; i < 256 * 4; ++i) {
                const float diff = std::fabs(o[0][i] - o[1][i]);
                p[(i % 4) / 2] = std::max(p[(i % 4) / 2], diff);
            }
        }
        return std::pair<float, float>(p[0], p[1]);
    };
    auto niente = [](int) {};
    for (int k = 0; k < 2; ++k) m[k].deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    auto [a1, b1] = gira4(2.0, niente);
    for (int k = 0; k < 2; ++k) m[k].deck[1].invia(cmd(ComandoDeck::Play, 1.0));
    auto [a2, b2] = gira4(2.0, niente);
    // scratch sul deck B: il dito avanti e indietro
    for (int k = 0; k < 2; ++k) m[k].deck[1].invia(cmd(ComandoDeck::ToccoInizio));
    auto [a3, b3] = gira4(2.5, [&](int b) {
        for (int k = 0; k < 2; ++k) m[k].deck[1].invia(cmd(ComandoDeck::ToccoSposta, 0.15 * std::sin(b * 0.05)));
    });
    for (int k = 0; k < 2; ++k) m[k].deck[1].invia(cmd(ComandoDeck::ToccoFine));
    for (int k = 0; k < 2; ++k) m[k].deck[1].invia(cmd(ComandoDeck::Play, 1.0));
    gira4(1.5, niente);
    // scratch sul deck in onda (A) con B che fa da base: intanto su B
    for (int k = 0; k < 2; ++k) m[k].deck[0].invia(cmd(ComandoDeck::ToccoInizio));
    auto [a4, b4] = gira4(2.5, [&](int b) {
        for (int k = 0; k < 2; ++k) m[k].deck[0].invia(cmd(ComandoDeck::ToccoSposta, 0.15 * std::sin(b * 0.05)));
    });
    for (int k = 0; k < 2; ++k) m[k].deck[0].invia(cmd(ComandoDeck::ToccoFine));
    for (int k = 0; k < 2; ++k) m[k].deck[0].invia(cmd(ComandoDeck::Play, 1.0));
    auto [a5, b5] = gira4(3.0, niente);  // finito lo scratch (e ripreso il giro) torna su A
    for (int k = 0; k < 2; ++k) m[k].deck[0].invia(cmd(ComandoDeck::Play, 0.0));
    auto [a6, b6] = gira4(3.0, niente);  // A si ferma: passa a B
    char testo[240];
    std::snprintf(testo, sizeof testo,
                  "campionatore col mixer esterno, un canale solo: A (%.2f/%.2f), parte B → resta A (%.2f/%.2f), "
                  "scratch B → A (%.2f/%.2f), scratch A → B (%.2f/%.2f), poi A (%.2f/%.2f), A ferma → B (%.2f/%.2f)",
                  a1, b1, a2, b2, a3, b3, a4, b4, a5, b5, a6, b6);
    auto suA = [](float a, float b) { return a > 0.28f && b < 0.005f; };
    verifica(suA(a1, b1) && suA(a2, b2) && suA(a3, b3) && suA(b4, a4) && suA(a5, b5) && suA(b6, a6), testo);
}


static void testDescrittoriUsb() {
    // come una Flow 8 (USB Audio 1, piena velocità): uscita 4 canali 16 bit, ingresso 10 canali
    const std::vector<uint8_t> uac1 = {
        18, 1, 0x00, 0x02, 0, 0, 0, 64, 0, 0, 0, 0, 0, 0, 1, 2, 3, 1,  // dispositivo
        9, 2, 0, 0, 3, 1, 0, 0x80, 50,                                  // configurazione
        9, 4, 0, 0, 0, 1, 1, 0, 0,                                      // Audio Control
        9, 4, 1, 0, 0, 1, 2, 0, 0,                                      // uscita, alt 0
        9, 4, 1, 1, 1, 1, 2, 0, 0,                                      // uscita, alt 1
        7, 0x24, 1, 1, 1, 1, 0,                                         // AS_GENERAL, PCM
        11, 0x24, 2, 1, 4, 2, 16, 1, 0x80, 0xBB, 0x00,                  // tipo I, 4 canali, 2 byte, 48000
        9, 5, 0x01, 0x09, 0x80, 0x01, 1, 0, 0,                          // iso adattivo, 384 byte
        7, 0x25, 1, 1, 0, 0, 0,
        9, 4, 2, 0, 0, 1, 2, 0, 0,                                      // ingresso, alt 0
        9, 4, 2, 1, 1, 1, 2, 0, 0,
        7, 0x24, 1, 1, 1, 1, 0,
        11, 0x24, 2, 1, 10, 2, 16, 1, 0x80, 0xBB, 0x00,
        9, 5, 0x82, 0x05, 0xC0, 0x03, 1, 0, 0,                          // iso asincrono, 960 byte
        9, 4, 3, 0, 2, 1, 3, 0, 0,                                      // MIDI: ignorato
    };
    const SchedaUsb a = leggiDescrittoriUsb(uac1.data(), static_cast<int>(uac1.size()));
    verifica(a.versione == 1 && a.controllo == 0, "usb: USB Audio 1 e interfaccia di controllo");
    verifica(a.uscita.interfaccia == 1 && a.uscita.alt == 1 && a.uscita.endpoint == 0x01 && a.uscita.canali == 4 &&
                 a.uscita.byte == 2 && a.uscita.maxPacchetto == 384 && a.uscita.sincro == 2 &&
                 a.uscita.frequenze.size() == 1 && a.uscita.frequenze[0] == 48000,
             "usb: uscita della Flow 8");
    verifica(a.ingresso.interfaccia == 2 && a.ingresso.endpoint == 0x82 && a.ingresso.canali == 10 &&
                 a.ingresso.maxPacchetto == 960 && a.ingresso.sincro == 1,
             "usb: ingresso della Flow 8");
    // come una Focusrite (USB Audio 2): clock 41, uscita 4 canali 24 bit in 4 byte con feedback esplicito
    const std::vector<uint8_t> uac2 = {
        9, 4, 0, 0, 0, 1, 1, 0x20, 0,
        8, 0x24, 0x0A, 41, 3, 7, 0, 0,                                  // sorgente di clock
        9, 4, 1, 0, 0, 1, 2, 0x20, 0,
        9, 4, 1, 1, 2, 1, 2, 0x20, 0,
        16, 0x24, 1, 2, 0, 1, 1, 0, 0, 0, 4, 0, 0, 0, 0, 0,             // AS_GENERAL, PCM, 4 canali
        6, 0x24, 2, 1, 4, 24,                                           // tipo I, 4 byte, 24 bit
        7, 5, 0x01, 0x05, 0x28, 0x00, 1,                                // iso asincrono, 40 byte
        8, 0x25, 1, 0, 0, 0, 0, 0,
        7, 5, 0x81, 0x11, 4, 0, 4,                                      // feedback
    };
    const SchedaUsb b = leggiDescrittoriUsb(uac2.data(), static_cast<int>(uac2.size()));
    verifica(b.versione == 2 && b.orologi.size() == 1 && b.orologi[0] == 41, "usb: USB Audio 2 e clock");
    verifica(b.uscita.canali == 4 && b.uscita.byte == 4 && b.uscita.feedback == 0x81 && b.uscita.sincro == 1 &&
                 b.uscita.maxPacchetto == 40 && b.ingresso.interfaccia < 0,
             "usb: uscita USB Audio 2 con feedback, nessun ingresso");
    verifica(leggiDescrittoriUsb(uac2.data(), 5).uscita.interfaccia < 0, "usb: descrittori troncati");
    verifica(a.altre.size() == 1 && a.altre[0] == 3, "usb: il MIDI della scheda è tra le altre interfacce");
    // USB Audio 1 asincrona: il feedback (3 byte) arriva prima dei dati ed è indicato dal bSynchAddress
    const std::vector<uint8_t> sincro = {
        9, 4, 0, 0, 0, 1, 1, 0, 0,
        9, 4, 1, 1, 2, 1, 2, 0, 0,
        7, 0x24, 1, 1, 1, 1, 0,
        11, 0x24, 2, 1, 2, 3, 24, 1, 0x44, 0xAC, 0x00,                  // 2 canali, 3 byte, 44100
        9, 5, 0x83, 0x01, 3, 0, 1, 1, 0,                                // feedback (usage 0, come USB 1.1)
        9, 5, 0x03, 0x05, 0x26, 0x01, 1, 0, 0x83,                       // dati, bSynchAddress = 0x83
    };
    const SchedaUsb c = leggiDescrittoriUsb(sincro.data(), static_cast<int>(sincro.size()));
    verifica(c.uscita.endpoint == 0x03 && c.uscita.feedback == 0x83 && c.uscita.maxFeedback == 3 &&
                 c.uscita.byte == 3 && c.ingresso.interfaccia < 0,
             "usb: feedback USB Audio 1 dal bSynchAddress, non preso per un ingresso");
}

static void testFxDopoFader() {
    // ECHO, TAPE, REVERB dopo fader e crossfader: abbassandoli la traccia sparisce ma la coda continua ("echo out");
    // col fader già giù l'effetto non riceve niente
    const double sr = 48000.0;
    auto prova = [&](int fx, bool acceso, int come) {  // come: 0 = fader giù dopo, 1 = crossfader tutto su B, 2 = fader giù prima
        Motore m;
        m.prepara(sr);
        m.deck[0].carica(sinusoide(440.0, 5.0, sr, 0.5f));
        m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
        m.mixer.canale[1].volume = 0.0f;
        if (come == 2) m.mixer.canale[0].volume = 0.0f;
        m.effetto[0].secondiBattito = 0.25f;
        m.effetto[0].scelta[kEcho] = 4;
        m.effetto[0].acceso[fx] = acceso;
        gira(m, 1.0);
        if (come == 0) m.mixer.canale[0].volume = 0.0f;
        if (come == 1) m.mixer.crossfader = 1.0f;
        gira(m, 0.1);  // fader e crossfader scendono in ~10 ms (esponenziale)
        return gira(m, 0.2).picco;
    };
    const float senza = prova(kEcho, false, 0), eco = prova(kEcho, true, 0), xf = prova(kEcho, true, 1);
    verifica(senza < 1e-3f && eco > 0.02f, "fx: abbassando il fader la coda dell'eco continua (echo out)");
    verifica(xf > 0.02f, "fx: anche spostando il crossfader la coda dell'eco continua");
    verifica(prova(kReverb, true, 0) > 0.005f && prova(kDub, true, 0) > 0.005f, "fx: anche reverb e tape continuano");
    verifica(prova(kEcho, true, 2) < 1e-3f, "fx: col fader già giù l'eco non riceve niente");
    verifica(prova(kRoll, true, 0) < 1e-3f, "fx: il ROLL resta legato al fader");
    if (senza >= 1e-3f || eco <= 0.02f || xf <= 0.02f) std::printf("     senza %.4f eco %.4f xf %.4f\n", senza, eco, xf);
}

// A TEMPO: il pad parte sulla prossima battuta del deck che suona, alla sua velocità
static void testCampionatoreATempo() {
    const double sr = 48000.0;
    auto primoSuono = [](const std::vector<float>& y) {
        for (size_t i = 0; i < y.size(); ++i)
            if (std::fabs(y[i]) > 1e-6f) return static_cast<int>(i);
        return -1;
    };
    {
        Campionatore c;
        c.prepara(sr);
        c.carica(0, sinusoide(440.0, 1.0, sr, 0.5f));
        c.aTempo[0] = true;
        c.bpm[0] = 60.0f;  // il deck a 120: il suono va al doppio
        ComandoCampionatore k;
        k.pad = 0;
        c.invia(k);
        std::vector<float> l(48000, 0.0f), r(48000, 0.0f);
        for (int i = 0; i < 48000; i += 256) {
            // battuta del deck a 0,1 s dall'inizio
            c.tempo(2.0, std::max(0.0, 4800.0 - i));
            c.render(l.data() + i, r.data() + i, std::min(256, 48000 - i));
        }
        verifica(std::abs(primoSuono(l) - 4800) <= 1, "campionatore A TEMPO: parte sulla battuta");
        verifica(piccoTra(l, 0.15, 0.55, sr) > 0.3f && piccoTra(l, 0.65, 1.0, sr) == 0.0f,
                 "campionatore A TEMPO: ai BPM del deck (1 s di suono a 60 BPM dura 0,5 s a 120)");
    }
    {   // deck che si ferma mentre il tocco aspetta: parte subito; LOOP ripremuto prima della battuta: non parte
        Campionatore c;
        c.prepara(sr);
        c.carica(0, sinusoide(440.0, 1.0, sr, 0.5f));
        c.carica(1, sinusoide(440.0, 1.0, sr, 0.5f));
        c.modo[1] = kLoopPad;
        for (int p = 0; p < 2; ++p) {
            c.aTempo[p] = true;
            c.bpm[p] = 120.0f;
        }
        ComandoCampionatore k;
        k.pad = 0;
        c.invia(k);
        k.pad = 1;
        c.invia(k);
        c.invia(k);
        std::vector<float> l(4800, 0.0f), r(4800, 0.0f);
        c.tempo(2.0, 20000.0);
        c.render(l.data(), r.data(), 256);
        verifica(primoSuono(l) < 0, "campionatore A TEMPO: in attesa della battuta non suona");
        c.tempo(0.0, 0.0);  // il deck si è fermato
        c.render(l.data() + 256, r.data() + 256, 256);
        verifica(std::abs(primoSuono(l) - 256) <= 1, "campionatore A TEMPO: deck fermo, il tocco parte subito");
        c.render(l.data() + 512, r.data() + 512, 256);
        verifica(c.suona(0) && !c.suona(1), "campionatore A TEMPO: LOOP ripremuto prima della battuta non parte");
    }
    {   // dal motore: deck A a 120 BPM alla puntina 0,3 s → prossima battuta a 0,5 s
        Motore m;
        m.prepara(sr);
        Deck& d = m.deck[0];
        d.avvioSecondi = 0.0f;
        d.carica(sinusoide(100.0, 30.0, sr, 0.5f));
        auto* g = new Griglia();
        g->periodo = 0.5;
        g->primo = 0.0;
        d.impostaGriglia(g);
        m.mixer.canale[0].volume = 0.0f;  // si sente solo il campionatore
        m.mixer.master = 1.0f;
        m.campionatore.carica(0, sinusoide(440.0, 1.0, sr, 0.5f));
        m.campionatore.aTempo[0] = true;
        m.campionatore.bpm[0] = 120.0f;
        d.invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 0.3);
        ComandoCampionatore k;
        k.pad = 0;
        m.campionatore.invia(k);
        std::vector<float> out(2 * 24000);
        m.render(out.data(), 24000);
        std::vector<float> sx(24000);
        for (int i = 0; i < 24000; ++i) sx[static_cast<size_t>(i)] = out[static_cast<size_t>(2 * i)];
        const int p = primoSuono(sx);
        verifica(std::abs(p - 9600) <= 300, "campionatore A TEMPO: dal motore, sulla battuta del deck");
        if (std::abs(p - 9600) > 300) std::printf("     primo suono a %d (atteso 9600)\n", p);
    }
}

static void testCampionatoreEdit() {
    // EDIT: il pad suona solo tra inizio e fine; la fine e il giro del loop sfumano (niente click)
    const double sr = 48000.0;
    Campionatore c;
    c.prepara(sr);
    c.carica(0, sinusoide(440.0, 3.0, sr, 0.5f));
    c.inizio[0] = 0.5f;
    c.fine[0] = 1.0f;
    auto gira = [&](int frame) {
        std::vector<float> l(static_cast<size_t>(frame), 0.0f), r(static_cast<size_t>(frame), 0.0f);
        for (int i = 0; i < frame; i += 256) c.render(l.data() + i, r.data() + i, std::min(256, frame - i));
        return l;
    };
    auto premi = [&](ComandoCampionatore::Tipo t) {
        ComandoCampionatore k;
        k.tipo = t;
        k.pad = 0;
        c.invia(k);
    };
    auto salto = [](const std::vector<float>& y) {
        float m = 0.0f;
        for (size_t i = 1; i < y.size(); ++i) m = std::max(m, std::fabs(y[i] - y[i - 1]));
        return m;
    };
    const float pendenza = 0.5f * 2.0f * static_cast<float>(M_PI) * 440.0f / 48000.0f;  // salto massimo della sinusoide
    premi(ComandoCampionatore::Premi);
    auto y = gira(48000);
    verifica(piccoTra(y, 0.05, 0.45, sr) > 0.4f && piccoTra(y, 0.52, 1.0, sr) == 0.0f, "campionatore EDIT: suona solo il pezzo tagliato");
    verifica(salto(y) < 1.3f * pendenza, "campionatore EDIT: la fine tagliata sfuma (niente click)");
    c.modo[0] = kLoopPad;
    c.fine[0] = 0.51477f;  // loop di 6,5 cicli: senza dissolvenza al giro la sinusoide salterebbe di ~1
    premi(ComandoCampionatore::Premi);
    y = gira(48000);
    verifica(piccoTra(y, 0.9, 1.0, sr) > 0.3f, "campionatore EDIT: il loop tagliato continua");
    verifica(salto(y) < 3.0f * pendenza, "campionatore EDIT: il giro del loop tagliato non fa click");
    verifica(c.avanzamento(0) >= 0.0f && c.avanzamento(0) <= 1.0f, "campionatore EDIT: avanzamento dentro il pezzo");
    // loop lungo 0,5…1,0006 s spento a pochi ms dalla fine: sfuma (non si taglia a metà dissolvenza)
    premi(ComandoCampionatore::Premi);
    gira(4800);
    c.fine[0] = 1.0006f;
    premi(ComandoCampionatore::Premi);
    gira(static_cast<int>(0.497 * sr));
    premi(ComandoCampionatore::Premi);
    y = gira(4800);
    verifica(salto(y) < 3.0f * pendenza, "campionatore EDIT: loop spento vicino alla fine sfuma");
    // solo l'inizio tagliato: il giro dalla fine del file al punto scelto non fa click
    gira(4800);
    c.inizio[0] = 2.5013f;
    c.fine[0] = 0.0f;
    premi(ComandoCampionatore::Premi);
    y = gira(48000 * 2);
    verifica(piccoTra(y, 1.5, 2.0, sr) > 0.3f && salto(y) < 3.0f * pendenza, "campionatore EDIT: loop con solo l'inizio tagliato senza click");
    premi(ComandoCampionatore::Premi);
    gira(4800);
    c.fine[0] = 0.0f;  // ripristina: tutto il suono
    c.inizio[0] = 0.0f;
    c.modo[0] = kUnaVolta;
    premi(ComandoCampionatore::Premi);
    y = gira(48000 * 3 + 4800);
    verifica(piccoTra(y, 2.8, 2.95, sr) > 0.4f, "campionatore EDIT: ripristinato suona tutto");
    // sostituire o togliere un pad che suona: il suono vecchio sfuma (niente click)
    c.modo[0] = kLoopPad;
    premi(ComandoCampionatore::Premi);
    gira(4800);
    c.carica(0, sinusoide(880.0, 1.0, sr, 0.5f));
    y = gira(4800);
    verifica(salto(y) < 1.3f * pendenza && piccoTra(y, 0.05, 0.1, sr) == 0.0f, "campionatore: sostituire un pad che suona sfuma");
    c.raccogliTracceVecchie();
    premi(ComandoCampionatore::Premi);
    gira(4800);
    premi(ComandoCampionatore::Togli);
    y = gira(4800);
    verifica(salto(y) < 2.6f * pendenza && piccoTra(y, 0.05, 0.1, sr) == 0.0f, "campionatore: togliere un pad che suona sfuma");
    verifica(c.inSilenzio(), "campionatore: dopo la coda è in silenzio");
    // sostituito e subito ripremuto: la coda del vecchio continua a sfumare, il nuovo entra (niente click)
    c.carica(0, sinusoide(440.0, 1.0, sr, 0.5f));
    gira(256);
    premi(ComandoCampionatore::Premi);
    gira(4800);
    c.carica(0, sinusoide(880.0, 1.0, sr, 0.5f));
    premi(ComandoCampionatore::Premi);
    y = gira(4800);
    verifica(salto(y) < 2.0f * 2.0f * pendenza && piccoTra(y, 0.05, 0.1, sr) > 0.4f, "campionatore: sostituito e ripremuto senza click");
    c.raccogliTracceVecchie();
}

// Dito lento che non trema; timecode lento, col rumore e col ronzio; spin veloce del Traktor MK2
static void testMovimentiLentiEVeloci() {
    const double sr = 48000.0;
    {  // dito a 0,1× con un tocco ogni 8,3 ms: la velocità resta ferma (prima ±3%, cali del 37% coi tocchi irregolari)
        Motore m;
        m.prepara(sr);
        m.deck[0].carica(sinusoide(1000.0, 10.0, sr));
        std::vector<float> out(96);
        m.deck[0].invia(cmd(ComandoDeck::ToccoInizio));
        double t = 0.0, prossimo = 0.0, mn = 1e9, mx = -1e9;
        while (t < 2.0) {
            if (t >= prossimo) {
                m.deck[0].invia(cmd(ComandoDeck::ToccoSposta, 0.1 * t));
                prossimo += 1.0 / 120.0;
            }
            m.render(out.data(), 48);
            t += 0.001;
            if (t > 0.5) {
                mn = std::min(mn, static_cast<double>(m.deck[0].velocita()));
                mx = std::max(mx, static_cast<double>(m.deck[0].velocita()));
            }
        }
        verifica(mn > 0.098 && mx < 0.102, "dito lento a tocchi regolari: la velocità non trema");
        if (!(mn > 0.098 && mx < 0.102)) std::printf("     %.4f…%.4f\n", mn, mx);
    }
    {  // dito a 0,1× come lo dà lo schermo: a scatti di un pixel (522 px per secondo di brano) col rumore del touch,
       // tocchi irregolari e mandati solo quando il pixel cambia: prima la velocità andava da −0,04 a 0,23
        Motore m;
        m.prepara(sr);
        m.deck[0].carica(sinusoide(1000.0, 10.0, sr));
        std::vector<float> out(96);
        m.deck[0].invia(cmd(ComandoDeck::ToccoInizio));
        uint32_t x = 7;
        const auto caso = [&x] { x = x * 1664525u + 1013904223u; return static_cast<double>(x >> 8) / 16777216.0 - 0.5; };
        double t = 0.0, prossimo = 0.0, ultimo = 0.0, mn = 1e9, mx = -1e9;
        while (t < 3.0) {
            if (t >= prossimo) {
                const double px = std::round(0.1 * t * 522.0 + 0.6 * caso());
                if (px != ultimo) m.deck[0].invia(cmd(ComandoDeck::ToccoSposta, px / 522.0));
                ultimo = px;
                prossimo += 1.0 / 120.0 + 0.004 * caso();
            }
            m.render(out.data(), 48);
            t += 0.001;
            if (t > 1.0) {
                mn = std::min(mn, static_cast<double>(m.deck[0].velocita()));
                mx = std::max(mx, static_cast<double>(m.deck[0].velocita()));
            }
        }
        verifica(mn > 0.075 && mx < 0.125, "dito lento a scatti di pixel: la velocità trema poco");
        if (!(mn > 0.075 && mx < 0.125)) std::printf("     %.4f…%.4f\n", mn, mx);
    }
    {  // scratch che parte da fermo a 3×: il filtro del dito lento non lo frena (ritardo e poi velocità oltre il dito)
        Motore m;
        m.prepara(sr);
        m.deck[0].carica(sinusoide(1000.0, 10.0, sr));
        std::vector<float> out(96);
        m.deck[0].invia(cmd(ComandoDeck::ToccoInizio));
        double t = 0.0, prossimo = 0.0, mx = 0.0;
        while (t < 0.8) {
            if (t >= prossimo) {
                const double s = std::max(0.0, t - 0.3);
                m.deck[0].invia(cmd(ComandoDeck::ToccoSposta, s < 0.08 ? 3.0 * s : 0.24));
                prossimo += 1.0 / 120.0;
            }
            m.render(out.data(), 48);
            t += 0.001;
            mx = std::max(mx, static_cast<double>(m.deck[0].velocita()));
        }
        verifica(mx < 3.25, "scratch da fermo: la velocità non va oltre quella del dito");
        if (mx >= 3.25) std::printf("     picco %.2f\n", mx);
    }
    {  // trascinato a 0,05×: un acuto (16 kHz) diventa 800 Hz e basta; l'Hermite lasciava un'"immagine" a 1405 Hz a −12 dB
        Motore m;
        m.prepara(sr);
        auto* t = new Traccia();
        t->sampleRate = 44100.0;
        std::vector<int16_t> b(44100 * 10 * 2);
        for (size_t i = 0; i < b.size() / 2; ++i)
            b[2 * i] = b[2 * i + 1] = static_cast<int16_t>(std::lround(16000.0 * std::sin(2.0 * M_PI * 16000.0 * i / 44100.0)));
        t->aggiungi(b.data(), static_cast<int64_t>(b.size() / 2), 2);
        m.deck[0].carica(t);
        std::vector<float> out(96), y;
        m.deck[0].invia(cmd(ComandoDeck::ToccoInizio));
        double tt = 0.0, prossimo = 0.0;
        while (tt < 2.5) {
            if (tt >= prossimo) {
                m.deck[0].invia(cmd(ComandoDeck::ToccoSposta, 0.05 * tt));
                prossimo += 1.0 / 120.0;
            }
            m.render(out.data(), 48);
            tt += 0.001;
            if (tt > 1.0) for (int i = 0; i < 48; ++i) y.push_back(out[static_cast<size_t>(2 * i)]);
        }
        const auto goertzel = [&y](double f) {
            const double c = 2.0 * std::cos(2.0 * M_PI * f / 48000.0);
            double s1 = 0.0, s2 = 0.0;
            for (float v : y) {
                const double x = v + c * s1 - s2;
                s2 = s1;
                s1 = x;
            }
            return std::sqrt(s1 * s1 + s2 * s2 - c * s1 * s2);
        };
        const double db = 20.0 * std::log10(goertzel(1405.0) / goertzel(800.0));
        verifica(db < -50.0, "dito lento: niente immagini metalliche degli acuti");
        if (db >= -50.0) std::printf("     immagine %.1f dB\n", db);
    }
    std::vector<float> l, r;
    auto rumore = [&](float quanto, float ronzio) {
        uint32_t x = 12345;
        for (size_t i = 0; i < l.size(); ++i) {
            const auto caso = [&x] { x = x * 1664525u + 1013904223u; return static_cast<float>(x >> 8) / 16777216.0f - 0.5f; };
            // ronzio sfasato di 90° tra i canali: gira come un disco lentissimo (la coerenza da sola non lo ferma)
            const double w = 2.0 * M_PI * 50.0 * static_cast<double>(i) / sr;
            l[i] += quanto * caso() + ronzio * static_cast<float>(std::sin(w));
            r[i] += quanto * caso() + ronzio * static_cast<float>(std::cos(w));
        }
    };
    {  // Serato: fermo 1 s, poi trascinato a 0,1× (segnale ∝ velocità, col rumore): si legge (prima il deck restava
       // fermo quasi 1 s); fermo col ronzio di rete e il rumore: niente movimento
        const FormatoTimecode& f = formatoTimecode(kSerato);
        timecodeSintetico(f, sr, 4.0, 5000.0, [](double t) { return t < 1.0 ? 1.0 : t < 2.0 ? 0.0 : 0.1; }, l, r, 1.0, 0.3f,
                          0.9f, true);
        rumore(0.01f, 0.01f);
        Timecode tc;
        tc.prepara(sr);
        tc.impostaTipo(kSerato);
        const LetturaTc o = leggiTc(tc, l, r, 96);
        const float fermo = scartoMassimo(o.vel, 1.3, 2.0, sr, 0.0f);  // (nei primi 0,25 s dopo un movimento vale la soglia bassa)
        const float lento = mediaTra(o.vel, 2.2, 4.0, sr);
        verifica(fermo < 0.001f, "dvs: disco fermo col ronzio e il rumore: non si muove");
        verifica(std::fabs(lento - 0.1f) < 0.01f, "dvs: trascinamento lento dopo una sosta: si legge");
        if (fermo >= 0.001f || std::fabs(lento - 0.1f) >= 0.01f) std::printf("     fermo %.4f lento %.4f\n", fermo, lento);
    }
    {  // Traktor MK2: backspin a −12× (oltre mezzo giro di fase per campione a 48 kHz): niente lettura al contrario
        const FormatoTimecode& f = formatoTimecode(kTraktorMk2);
        auto vel = [](double t) { return t < 1.0 ? 1.0 : t < 1.06 ? 1.0 - 13.0 * (t - 1.0) / 0.06 : -12.0 * (1.0 - (t - 1.06) / 1.2); };
        timecodeSintetico(f, sr, 2.0, f.risoluzione * 20.0, vel, l, r, 1.0, 0.05f, 0.95f, true);
        rumore(0.004f, 0.0f);
        Timecode tc;
        tc.prepara(sr);
        tc.impostaTipo(kTraktorMk2);
        const LetturaTc o = leggiTc(tc, l, r, 96);
        double errore = 0.0;
        for (size_t i = static_cast<size_t>(1.1 * sr); i < static_cast<size_t>(1.9 * sr); ++i)
            errore += std::fabs(o.vel[i] - vel(static_cast<double>(i) / sr));
        errore /= 0.8 * sr;
        verifica(errore < 0.3, "dvs Traktor MK2: backspin a −12× letto (scarto medio < 0,3)");
        if (errore >= 0.3) std::printf("     scarto medio %.2f\n", errore);
    }
}

// Filtro unico degli FX: > 0 solo da quella frequenza in su, < 0 solo in giù, 0 spento.
static void testFiltroFx() {
    const double sr = 48000.0;
    auto seno = [&](double hz, double secondi, float amp = 0.3f) {
        std::vector<float> v(static_cast<size_t>(secondi * sr));
        for (size_t i = 0; i < v.size(); ++i) v[i] = amp * static_cast<float>(std::sin(2.0 * 3.14159265358979 * hz * static_cast<double>(i) / sr));
        return v;
    };
    // quanto effetto si aggiunge alla traccia (dB sulla traccia) con un tono di `hz`
    auto effetto = [&](int t, double hz, float filtro) {
        Effetto e;
        e.prepara(sr);
        e.acceso[t] = true;
        e.filtro = filtro;
        const auto in = seno(hz, 3.0);
        const auto y = passaEffetto(e, in, [](size_t) {});
        double d = 0, x = 0;
        for (size_t i = static_cast<size_t>(1.5 * sr); i < in.size(); ++i) {
            d += std::pow(static_cast<double>(y[i]) - in[i], 2);
            x += static_cast<double>(in[i]) * in[i];
        }
        return 10.0 * std::log10(d / x + 1e-20);
    };
    bool ok = true;
    for (int t : {kEcho, kDub, kReverb}) {  // toni a due ottave dal taglio (24 dB/ottava); lo SLIP ROLL è qui sotto
        ok = ok && std::fabs(effetto(t, 4000, 1000) - effetto(t, 4000, 0)) < 1.5 && effetto(t, 250, 1000) - effetto(t, 250, 0) < -40.0;
        ok = ok && std::fabs(effetto(t, 250, -1000) - effetto(t, 250, 0)) < 1.5 && effetto(t, 4000, -1000) - effetto(t, 4000, 0) < -40.0;
    }
    verifica(ok, "filtro FX: echo, tape e reverb solo sopra (o solo sotto) la frequenza scelta");

    {  // SLIP ROLL al massimo (traccia tolta): col filtro in su la cassa della traccia continua, sotto si ripete solo il resto
        const auto basso = seno(60, 3.0), alto = seno(3000, 3.0, 0.2f);
        std::vector<float> in(basso.size());
        const auto meta = static_cast<size_t>(1.5 * sr);
        // l'alto tace da metà: nel roll (che ripete quello di prima) si continua a sentire
        for (size_t i = 0; i < in.size(); ++i) in[i] = basso[i] + (i < meta ? alto[i] : 0.0f);
        auto prova = [&](float filtro) {
            Effetto e;
            e.prepara(sr);
            e.dryWet[kRoll] = 1.0f;
            e.filtro = filtro;
            return passaEffetto(e, in, [&](size_t i) { e.acceso[kRoll] = i >= static_cast<size_t>(1.0 * sr); });
        };
        auto livello = [&](const std::vector<float>& y, double hz) {  // ampiezza del tono negli ultimi secondi
            double c = 0, s = 0;
            const auto da = static_cast<size_t>(2.0 * sr);
            for (size_t i = da; i < y.size(); ++i) {
                const double w = 2.0 * 3.14159265358979 * hz * static_cast<double>(i) / sr;
                c += y[i] * std::cos(w);
                s += y[i] * std::sin(w);
            }
            return 2.0 * std::sqrt(c * c + s * s) / static_cast<double>(y.size() - da);
        };
        const auto su = prova(400.0f), giu = prova(-400.0f);
        verifica(std::fabs(livello(su, 60) - 0.3) < 0.02 && livello(su, 3000) > 0.1, "filtro FX: sopra 400 Hz il roll ripete gli alti, la cassa della traccia resta");
        verifica(livello(giu, 3000) < 0.01 && livello(giu, 60) > 0.1, "filtro FX: sotto 400 Hz il roll ripete i bassi, gli alti sono quelli della traccia");
    }
    {  // ripetizione in fase con la traccia (cassa e basso agganciati alla griglia): attorno al taglio non si annullano
        float minimo = 9.0f;
        for (float dw : {0.5f, 0.8f, 0.93f, 1.0f})
            for (double hz : {300.0, 600.0, 1200.0})
                for (float f : {600.0f, -600.0f}) {
                    Effetto e;
                    e.prepara(sr);
                    e.dryWet[kRoll] = dw;
                    e.filtro = f;
                    const auto y = passaEffetto(e, seno(hz, 2.0), [&](size_t i) { e.acceso[kRoll] = i >= 48000; });
                    minimo = std::min(minimo, piccoTra(y, 1.6, 1.62, sr));
                }
        verifica(minimo > 0.27f, "filtro FX: vicino al taglio il roll non cancella la traccia");
    }
    {  // spento = identico a prima, anche dopo essere stato usato; roll spento col filtro acceso = traccia identica
        const auto in = seno(300, 4.0);
        Effetto a, b;
        a.prepara(sr);
        b.prepara(sr);
        for (auto* e : {&a, &b}) e->acceso[kEcho] = true;
        const auto x = passaEffetto(a, in, [](size_t) {});
        const auto y = passaEffetto(b, in, [&](size_t i) { b.filtro = i >= 48000 && i < 96000 ? 800.0f : 0.0f; });
        float scarto = 0.0f;
        for (size_t i = 0; i < in.size(); ++i)
            if (i < 48000 || i > 120000) scarto = std::max(scarto, std::fabs(x[i] - y[i]));
        verifica(scarto == 0.0f, "filtro FX: al centro il suono è identico");
        Effetto c;
        c.prepara(sr);
        c.filtro = 500.0f;
        verifica(passaEffetto(c, in, [](size_t) {}) == in, "filtro FX: senza effetti accesi la traccia non cambia");
    }
    {  // girare la barra di colpo da una parte all'altra (anche saltando il centro) non fa click
        for (int t : {kEcho, kReverb, kRoll}) {
            Effetto e;
            e.prepara(sr);
            e.dryWet[t] = 1.0f;
            const auto in = seno(200, 6.0);
            const auto y = passaEffetto(e, in, [&](size_t i) {
                e.acceso[t] = i >= 48000;
                const size_t k = i / 9600;
                e.filtro = i < 96000 ? 0.0f : k % 4 == 0 ? 900.0f : k % 4 == 1 ? -300.0f : k % 4 == 2 ? 0.0f : 3000.0f;
            });
            // un tono a 200 Hz ha differenze seconde minuscole: un click spicca
            float salto = 0.0f;
            for (size_t i = 96000; i < y.size(); ++i) salto = std::max(salto, std::fabs(y[i] - 2.0f * y[i - 1] + y[i - 2]));
            verifica(salto < 0.002f, "filtro FX: girandolo di colpo nessun click");
            verifica(tuttiFiniti(y), "filtro FX: nessun valore non valido");
        }
    }
}

// Casi trovati rileggendo tutto il motore (28/12)
static void testRevisioneGenerale() {
    const double sr = 48000.0;
    {  // KEY acceso, brano cambiato e fatto partire subito: niente pezzetto di quello vecchio
        Motore m;
        m.prepara(sr);
        Deck& d = m.deck[0];
        d.avvioSecondi = 0.0f;
        d.keylock = true;
        d.carica(sinusoide(440.0, 20.0, sr));
        m.mixer.crossfader = 0.0f;
        d.invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 2.0);
        d.carica(sinusoide(440.0, 20.0, sr, 0.0f));  // brano muto
        d.invia(cmd(ComandoDeck::Play, 1.0));
        gira(m, 0.03);
        const float resto = gira(m, 0.5).picco;
        char testo[96];
        std::snprintf(testo, sizeof testo, "keylock: cambiando brano non resta l'audio del vecchio (%.4f)", resto);
        verifica(resto < 0.002f, testo);
    }
    // SLIP ROLL tenuto a lungo, lasciato e ripremuto subito: ripete il brano di adesso, non quello di prima
    int peggiore = 0;
    for (double tenuto = 5.0; tenuto < 14.0; tenuto += 0.35) {
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.scelta[kRoll] = 5;  // 1/1
        e.dryWet[kRoll] = 1.0f;
        const double ripreso = 1.0 + tenuto + 0.1;
        std::vector<float> in(static_cast<size_t>((ripreso + 1.2) * sr));
        for (size_t i = 0; i < in.size(); ++i) {
            const double t = static_cast<double>(i) / sr;
            in[i] = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * (t < ripreso - 0.55 ? 200.0 : 1000.0) * t));
        }
        const auto y = passaEffetto(e, in, [&](size_t i) {
            const double t = static_cast<double>(i) / sr;
            e.acceso[kRoll] = t >= 1.0 && (t < 1.0 + tenuto || t >= ripreso);
        });
        int passaggi = 0;  // 1 s a 1000 Hz = 1000 salite per lo zero
        const auto da = static_cast<size_t>((ripreso + 0.1) * sr);
        for (size_t i = da; i < da + 48000; ++i) passaggi += y[i - 1] < 0.0f && y[i] >= 0.0f;
        peggiore = std::max(peggiore, std::abs(passaggi - 1000));
    }
    {
        char testo[120];
        std::snprintf(testo, sizeof testo, "slip roll: ripremuto dopo averlo tenuto a lungo prende il suono di adesso (errore %d Hz)", peggiore);
        verifica(peggiore < 30, testo);
    }
    {  // uscita riaperta (cuffie staccate…) col roll acceso e la griglia: l'ancora cadeva prima dell'inizio della memoria
        Effetto e;
        e.prepara(sr);
        e.secondiBattito = 0.5f;
        e.scelta[kRoll] = 5;
        e.acceso[kRoll] = true;
        std::vector<float> l(192), r(192);
        for (int i = 0; i < 2000; ++i) {
            for (int k = 0; k < 192; ++k) l[k] = r[k] = 0.5f * static_cast<float>(std::sin(0.05 * (i * 192 + k)));
            e.battutaQui = 0.4 + i * 192 / (0.5 * sr);
            e.render(l.data(), r.data(), 192);
        }
        verifica(tuttiFiniti(l), "slip roll: acceso appena riaperta l'uscita e tenuto 8 s, niente scritture fuori memoria");
    }
    {  // uscita che cambia frequenza: l'EQ resta quello di prima
        auto livello = [](double prima) {
            Motore m;
            m.prepara(prima);
            m.deck[0].avvioSecondi = 0.0f;
            m.deck[0].carica(sinusoide(110.0, 20.0));
            m.mixer.crossfader = 0.0f;
            m.mixer.canale[0].bassi = 0.25f;
            m.deck[0].invia(cmd(ComandoDeck::Play, 1.0));
            gira(m, 1.0);
            m.prepara(96000.0);
            gira(m, 0.5);
            return 20.0 * std::log10(gira(m, 0.5).picco);
        };
        const double a = livello(96000.0), b = livello(44100.0);
        char testo[110];
        std::snprintf(testo, sizeof testo, "EQ: cambiando frequenza d'uscita la curva resta (%.1f dB, attesi %.1f)", b, a);
        verifica(std::fabs(a - b) < 0.2, testo);
    }
    {  // REC: anche senza fermarla, dopo qualche secondo il file è un WAV valido (app chiusa di colpo)
        Registratore rec;
        const std::string percorso = fileTemporaneo("dvs_test_rec_viva.wav");
        rec.avviaSuFile(percorso.c_str(), 48000);
        const std::vector<float> secondo(2 * 48000, 0.25f);
        for (int i = 0; i < 6; ++i) {
            rec.scrivi(secondo.data(), 48000);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        unsigned char h[44] = {};
        if (FILE* f = std::fopen(percorso.c_str(), "rb")) {
            verifica(std::fread(h, 1, sizeof h, f) == sizeof h, "REC: intestazione letta mentre registra");
            std::fclose(f);
        }
        const uint32_t dati = h[40] | (h[41] << 8) | (h[42] << 16) | (uint32_t(h[43]) << 24);
        verifica(dati >= 5u * 48000 * 4, "REC: mentre registra il file è già un WAV con la sua durata");
        rec.ferma();
        std::remove(percorso.c_str());
    }
    {  // campionatore: acuti pieni (suono a 44,1 kHz su uscita a 48) e loop intero senza buco al giro
        Campionatore c;
        c.prepara(sr);
        c.carica(0, sinusoide(15000.0, 1.0, 44100.0, 0.5f));
        c.carica(1, sinusoide(440.0, 0.1, 44100.0, 0.5f));  // 44 giri esatti: il loop si chiude in fase
        c.modo[1] = kLoopPad;
        for (int pad = 0; pad < 2; ++pad) {
            ComandoCampionatore k;
            k.pad = pad;
            c.invia(k);
            std::vector<float> l(24000, 0.0f), r(24000, 0.0f);
            c.render(l.data(), r.data(), 24000);
            double e = 0.0;
            float salto = 0.0f;
            for (size_t i = 4800; i < l.size(); ++i) {
                e += l[i] * l[i];
                salto = std::max(salto, std::fabs(l[i] - l[i - 1]));
            }
            const double db = 20.0 * std::log10(std::sqrt(2.0 * e / (l.size() - 4800)) / 0.5);
            char testo[100];
            if (pad == 0) std::snprintf(testo, sizeof testo, "campionatore: 15 kHz a volume pieno (%.1f dB)", db);
            else std::snprintf(testo, sizeof testo, "campionatore: loop intero senza click al giro (salto %.3f)", salto);
            verifica(pad == 0 ? std::fabs(db) < 0.5 : salto < 0.06f, testo);
            k.tipo = ComandoCampionatore::Ferma;
            c.invia(k);
        }
    }
}

int main() {
    testFiltroFx();
    testRevisioneGenerale();
    testAnticipo();
    testDescrittoriUsb();
    testDeck();
    testCueLoop();
    testCueSenzaClick();
    testRevisione();
    testScratchRegolare();
    testAntiAliasing();
    testMixer();
    testWaveform();
    testCaricamentoProgressivo();
    testBpm();
    testSincro();
    testSincroStabile();
    testSincroGuidaMossa();
    testSincroScambiato();
    testSincroFaseLibera();
    testLoopAgganciato();
    testKeylock();
    testCacheWaveform();
    testRegistrazione();
    testEffetti();
    testTimecode();
    testMovimentiLentiEVeloci();
    testTempoDelVinile();
    testAutogain();
    testSlipEKeylockDvs();
    testDvsTempoESlip();
    testPreascolto();
    testMixerEsterno();
    testFxDopoFader();
    testCampionatore();
    testCampionatoreEdit();
    testCampionatoreATempo();
    testCampionatoreSempre();
    std::printf(errori ? "\n%d ERRORI\n" : "\ntutto ok\n", errori);
    return errori ? EXIT_FAILURE : EXIT_SUCCESS;
}
