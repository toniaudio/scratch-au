// Campionatore (modalità One Deck): 8 pad con suoni o loop presi dalla libreria, sul canale B del mixer.
// Ogni pad ha un modo: UNA VOLTA (suona tutto, ritoccato riparte), LOOP (acceso/spento a ogni tocco),
// TIENI (suona finché il pad è premuto). Le partenze e gli stop hanno una dissolvenza di pochi ms (niente click).
// I comandi passano da una coda (qualsiasi thread); render() gira nel thread audio e non alloca.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>

#include "Coda.h"
#include "Traccia.h"

namespace djaaay {

enum ModoPad : int { kUnaVolta = 0, kLoopPad = 1, kTieni = 2 };

struct ComandoCampionatore {
    enum Tipo : uint8_t {
        Carica,  // traccia = nuovo suono del pad (il campionatore ne diventa proprietario)
        Togli,
        Premi,
        Lascia,
        Ferma,   // ferma tutti i pad
    };
    Tipo tipo = Premi;
    int pad = 0;
    Traccia* traccia = nullptr;
};

class Campionatore {
public:
    static constexpr int kPad = 8;

    Campionatore();
    ~Campionatore();

    void prepara(double sampleRateUscita);  // fuori dal thread audio

    // Qualsiasi thread
    bool invia(const ComandoCampionatore& c) { return comandi_.invia(c); }
    void carica(int pad, Traccia* t);    // passa la proprietà della traccia
    void raccogliTracceVecchie();        // libera i suoni sostituiti (thread dell'interfaccia)
    std::atomic<int> modo[kPad];
    // EDIT: il pad suona solo da `inizio` a `fine` (secondi del suono; fine <= inizio = fino alla fine)
    std::atomic<float> inizio[kPad], fine[kPad];
    // A TEMPO: il pad parte sulla prossima battuta del deck che suona e va ai suoi BPM (velocità adattata, il tono
    // cambia come col pitch). bpm = BPM del suono (0 = sconosciuti: suona libero)
    std::atomic<bool> aTempo[kPad];
    std::atomic<float> bpm[kPad];

    // Thread audio (Motore, prima di render): tempo del deck che suona. battitiAlSecondo 0 = nessun deck a tempo;
    // frameAlColpo = frame da qui alla sua prossima battuta
    void tempo(double battitiAlSecondo, double frameAlColpo) {
        bps_ = battitiAlSecondo;
        colpo_ = std::min(frameAlColpo, 1e9);  // deck quasi fermo (DVS): niente numeri fuori dagli int
    }

    // Letture per l'interfaccia
    bool suona(int pad) const { return suona_[pad].load(std::memory_order_relaxed); }
    float avanzamento(int pad) const { return avanzamento_[pad].load(std::memory_order_relaxed); }  // 0…1 del pezzo tagliato

    // Thread audio: SOMMA i pad che suonano a l, r (stereo non interleaved).
    void render(float* l, float* r, int frame);
    // Thread audio: nessun pad suona, neanche in dissolvenza.
    bool inSilenzio() const {
        for (const Voce& v : voci_)
            if ((v.traccia != nullptr && (v.attiva || v.inAttesa)) || v.guadagnoCoda > 0.0f) return false;
        return true;
    }

private:
    struct Voce {
        Traccia* traccia = nullptr;
        double pos = 0.0;
        bool attiva = false;
        bool premuto = false;
        float guadagno = 0.0f;  // dissolvenza in entrata/uscita
        bool spegni = false;
        bool rilascio = false;  // spento lasciando il tasto (TIENI) o ripremendo (LOOP): sfuma più piano
        bool inAttesa = false;  // A TEMPO: premuto, parte alla prossima battuta
        double rapporto = 1.0;  // A TEMPO: velocità rispetto all'originale (tenuta se il deck si ferma mentre suona)
        // coda del suono interrotto da una ripartenza (sfuma mentre il nuovo parte)
        double posCoda = 0.0;
        float guadagnoCoda = 0.0f;
        Traccia* tracciaCoda = nullptr;  // suono sostituito o tolto che sfuma (nullptr = la coda è di `traccia`)
    };
    void liberaCoda(Voce& v);
    void applica(const ComandoCampionatore& c);
    void taglio(int pad, const Traccia& t, double& a, double& b) const;  // in frame del suono
    void parti(Voce& v, double da);

    Coda<ComandoCampionatore, 128> comandi_;
    Coda<Traccia*, 32> daLiberare_;
    Voce voci_[kPad];
    double srUscita_ = 48000.0;
    float passoEntrata_ = 0.0f, passoUscita_ = 0.0f, passoRilascio_ = 0.0f;
    double bps_ = 0.0, colpo_ = 0.0;
    std::atomic<bool> suona_[kPad];
    std::atomic<float> avanzamento_[kPad];
};

}  // namespace djaaay
