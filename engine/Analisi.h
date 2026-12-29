// Analisi di una traccia appena caricata (fuori dal thread audio): dati per disegnare la waveform.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "Filtri.h"
#include "Traccia.h"

namespace djaaay {

// Waveform a colori: per ogni "colonna" (kFramePerColonna frame della traccia) il picco di 5 fasce, dai bassi agli
// alti: cassa | basso | voce | attacchi | piatti (0…255, scala radice quadrata per vedere bene anche i suoni deboli). Più livelli di zoom: ogni livello ha
// colonne larghe il doppio del precedente.
struct Waveform {
    static constexpr int kFramePerColonna = 64;
    static constexpr int kFasce = 5;
    static constexpr float kTagli[kFasce - 1] = {150.0f, 600.0f, 2500.0f, 7000.0f};
    struct Livello {
        std::array<std::vector<uint8_t>, kFasce> fasce;
        int framePerColonna = kFramePerColonna;
        size_t colonne() const { return fasce[0].size(); }
    };
    std::vector<Livello> livelli;
};

Waveform analizzaWaveform(const Traccia& t);

// Tempo del brano: BPM e istante della prima battuta (in secondi). bpm = 0 se non si riesce a stimarlo
// (es. brano senza ritmo). Se il tempo è costante le battute cadono a primoBattito + k · 60 / bpm e `battiti` è
// vuoto; se il brano rallenta o accelera (batterista vero, dischi vecchi…) `battiti` ha l'istante di ogni battuta
// vera, dall'inizio alla fine (bpm = quello medio, primoBattito = battiti[0]).
struct Tempo {
    double bpm = 0.0;
    double primoBattito = 0.0;
    std::vector<double> battiti;
};

Tempo analizzaTempo(const Traccia& t);

// Inizio del colpo (kick o snare) vicino a `pos` (frame del brano, ±15 ms), in frame; -1 se lì non c'è un colpo chiaro
double attaccoKick(const Traccia& t, double pos);

// Griglia fissa (battiti vuoto) rimessa esattamente sugli attacchi dei kick di tutto il brano (la usa analizzaTempo)
void affinaSuiKick(Tempo& tempo, const Traccia& t);

// Analisi a pezzi, mentre il brano si decodifica: aggiorna() dopo ogni pezzo aggiunto alla traccia (dallo stesso
// thread che la riempie), finisci() alla fine. Il risultato è identico a quello calcolato in un colpo solo.
class AnalisiProgressiva {
public:
    explicit AnalisiProgressiva(double sampleRate);
    void aggiorna(const Traccia& t);
    void finisci(const Traccia& t);
    Waveform waveform() const;  // fin dove è arrivata la decodifica
    Tempo tempo(const Traccia& t) const;  // dopo finisci(), con la traccia completa (griglia sui kick)

private:
    void chiudiColonna();
    void chiudiFinestra();

    double sr_;
    int64_t fatti_ = 0;  // frame già analizzati
    // si analizza a metà frequenza (media di due frame): basta per waveform e attacchi, e costa la metà
    float meta_ = 0.0f;
    bool dispari_ = false;  // c'è un frame in attesa del suo compagno
    // waveform: colonna in corso
    void fasceOnda(float x);
    CrossoverLR4 tagli_[Waveform::kFasce - 1];
    Waveform::Livello base_;
    float picco_[Waveform::kFasce] = {};
    int inColonna_ = 0;
    // attacchi: finestra in corso
    Isolatore3 eqTempo_;
    int passo_;
    std::vector<float> attacchi_;  // curva grezza (una finestra ogni passo_ frame)
    double energia_[3] = {0.0, 0.0, 0.0};
    float prima_[3] = {0.0f, 0.0f, 0.0f};
    int inFinestra_ = 0;
};

// AUTOGAIN: il guadagno (lineare) che porta il brano al volume medio di riferimento (−9 dBFS RMS, circa un master dance di oggi:
// così il volume generale resta quello di prima; contando solo le
// parti che suonano), entro ±12 dB e senza mai portare il picco oltre il fondo scala.
float guadagnoAutomatico(const Traccia& t);

// Salvataggio dell'analisi: la seconda volta che si carica un brano la waveform è pronta subito.
// Si salva solo il livello di dettaglio massimo, gli altri si ricostruiscono al caricamento (è rapidissimo).
// Nel file c'è anche il tempo, così BPM e griglia non vanno ricalcolati.
bool salvaWaveform(const Waveform& w, const Tempo& tempo, const char* percorso);
bool caricaWaveform(const char* percorso, Waveform& w, Tempo& tempo);

}  // namespace djaaay
