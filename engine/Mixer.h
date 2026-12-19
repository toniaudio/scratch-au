// Mixer a due canali: GAIN → EQ (alti/medi/bassi con kill) → FILTRO → volume → crossfader → master.
// Pre-ascolto: i canali con la cuffia accesa vanno in cuffia prima del fader (come sui mixer DJ), mescolati al
// master con CUE/MASTER e con il loro volume.
// Le regolazioni sono atomiche (si possono muovere da qualsiasi thread); render() gira nel thread audio.
#pragma once

#include <atomic>

#include "Filtri.h"

namespace djaaay {

enum CurvaCrossfader : int {
    kCurvaTaglio = 0,   // da scratch: muto solo all'estremo opposto, appena ci si sposta è a volume pieno
    kCurvaLineare = 1,
    kCurvaMorbida = 2,  // potenza costante
};

// Crossfader "taglio": il canale è muto solo con il crossfader proprio in fondo dalla parte opposta (meno di un passo
// MIDI, 1/127, dal fondo); appena si sposta suona pieno. Il passaggio dura ~1 ms (smoothing del mixer): niente click.
constexpr float kFondoTaglio = 0.002f;

struct Guadagni {
    float a;
    float b;
};

// Guadagni dei due canali per una posizione del crossfader (0 = tutto A, 1 = tutto B).
Guadagni guadagniCrossfader(float x, int curva, bool inverti);

// Manopola EQ (0…1, centro 0,5 = neutro): EQ classico −26…+6 dB (dbEQ) e, nell'ultimo tratto a sinistra, la banda
// che sfuma fino al silenzio (killEQ: 1 = intera, 0 = kill).
constexpr float kZonaKill = 0.10f;  // ultimo 10% della corsa (scelta dell'utente)
float dbEQ(float manopola);
float killEQ(float manopola);

struct Canale {
    std::atomic<float> gain{0.5f};     // 0…1 → −12…+12 dB
    std::atomic<float> alti{0.5f};
    std::atomic<float> medi{0.5f};
    std::atomic<float> bassi{0.5f};
    std::atomic<float> filtro{0.0f};   // −1 passa-basso … 0 spento … +1 passa-alto
    std::atomic<float> volume{0.8f};   // fader 0…1
    std::atomic<bool> cuffia{false};   // pre-ascolto di questo canale
    std::atomic<float> livello{0.0f};  // picco dopo il fader (per il meter)
};

class Mixer {
public:
    void prepara(double sampleRate);

    Canale canale[2];
    std::atomic<float> crossfader{0.5f};
    std::atomic<int> curva{kCurvaTaglio};
    std::atomic<bool> inverti{false};
    std::atomic<float> master{0.8f};
    std::atomic<float> livelloL{0.0f}, livelloR{0.0f};
    std::atomic<float> limita{1.0f};  // guadagno minimo del limitatore nel blocco (1 = non lavora)
    std::atomic<float> mixCuffie{0.0f};     // 0 = solo pre-ascolto … 1 = solo master
    std::atomic<float> volumeCuffie{0.8f};
    std::atomic<bool> esterno{false};  // mixer esterno: il Motore usa senzaMixer al posto di render (con 4 uscite)
    // Campionatore: in One Deck sul canale B (true); altrimenti dritto al master col suo volume (mixer esterno: sul
    // canale che si sente, vedi Motore::instradaCampionatore)
    std::atomic<bool> campionatoreSuB{false};
    std::atomic<float> volumeCampionatore{1.0f};  // 0…1, curva al quadrato come il master

    static constexpr int kMaxCuffie = 512;  // blocchi più lunghi: niente pre-ascolto (il motore usa blocchi da 256)

    // Ingressi: due deck stereo non interleaved (modificati sul posto). Uscita interleaved stereo; `cuffie` (se non
    // è nullptr) riceve il pre-ascolto, interleaved stereo. `extraL/R` (se non nullptr) entra nel master dopo il
    // crossfader (il campionatore fuori da One Deck).
    void render(float* aL, float* aR, float* bL, float* bR, float* uscita, int frame, float* cuffie = nullptr,
                const float* extraL = nullptr, const float* extraR = nullptr);
    // render() in due tempi, per gli FX dopo fader e crossfader: canali() = gain, EQ, filtro, volume e crossfader sul
    // posto; somma() = somma, extra, master, limitatore e cuffie (i canali arrivano già col crossfader).
    void canali(float* aL, float* aR, float* bL, float* bR, int frame);
    void somma(const float* aL, const float* aR, const float* bL, const float* bR, float* uscita, int frame,
               float* cuffie = nullptr, const float* extraL = nullptr, const float* extraR = nullptr);
    // Mixer esterno: i deck passano così come sono (sul posto, limitati a ±1); gain, EQ, filtri, volumi e crossfader
    // li fa il mixer vero. I meter dei canali restano vivi, quello del master va a zero.
    void senzaMixer(float* aL, float* aR, float* bL, float* bR, int frame);
    // Il canale `n` (0 = A, 1 = B) arriva al master (fader e crossfader aperti)? Col mixer esterno non si sa: sì.
    bool inOnda(int n) const {
        if (esterno.load(std::memory_order_relaxed)) return true;
        const Guadagni g = guadagniCrossfader(crossfader.load(std::memory_order_relaxed), curva.load(std::memory_order_relaxed),
                                              inverti.load(std::memory_order_relaxed));
        return canale[n].volume.load(std::memory_order_relaxed) > 0.02f && (n == 0 ? g.a : g.b) > 0.01f;
    }

private:
    struct Stato {
        Isolatore3 eq[2];         // solo per il kill in fondo alla corsa
        BandaEQ classico[2][3];   // bassi (mensola 70 Hz), medi (campana 1 kHz), alti (mensola 13 kHz)
        float dbB = 0.0f, dbM = 0.0f, dbA = 0.0f;
        bool eqImpostato = false;
        FiltroSVF filtro[2];
        float gain = 1.0f, alti = 1.0f, medi = 1.0f, bassi = 1.0f, volume = 0.64f, xf = 1.0f;
        float filtroMix = 0.0f;  // 0 = filtro escluso, 1 = attivo
        float cuffia = 0.0f;     // quanto il canale entra in cuffia (sfuma, niente click)
        bool passaAlto = false;  // tipo di filtro che sta suonando
        float fc = 20000.0f, q = 0.8f;
        float compenso = 1.0f;   // volume in più per quello che il filtro toglie (HP fino a +2 dB, LP +1 dB)
    };
    void canaleRender(int n, float* l, float* r, int frame);

    Stato st_[2];
    float sr_ = 48000.0f;
    float smooth_ = 0.0f;   // smoothing del crossfader (per campione)
    float master_ = 0.64f;
    float riduzione_ = 1.0f;  // limitatore
    float rilascio_ = 0.0f;
    float mixCuffie_ = 0.0f, volumeCuffie_ = 0.64f;
    float preL_[2][kMaxCuffie] = {}, preR_[2][kMaxCuffie] = {};  // canali prima del fader, per le cuffie
};

}  // namespace djaaay
