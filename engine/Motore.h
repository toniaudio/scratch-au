// Il motore audio completo: due deck (o deck A + campionatore) + mixer. È l'unico oggetto che vede il thread audio.
#pragma once

#include <vector>

#include "Anello.h"
#include "Campionatore.h"
#include "Deck.h"
#include "Effetti.h"
#include "Mixer.h"
#include "Registratore.h"
#include "Timecode.h"

namespace djaaay {

class Motore {
public:
    static constexpr int kBlocco = 256;  // si lavora a pezzi di massimo 256 frame

    // Fuori dal thread audio (all'apertura del flusso o quando cambia il dispositivo).
    void prepara(double sampleRate);
    double sampleRate() const { return sr_; }

    Deck deck[2];
    std::atomic<float> volumeAuto[2] = {1.0f, 1.0f};  // AUTOGAIN per deck (lineare, 1 = spento), prima di FX e mixer
    Campionatore campionatore;  // One Deck: sul canale B; altrimenti al master (o, mixer esterno, sul canale che si sente)
    Effetto effetto[2];  // FX di ogni deck, prima del mixer
    Mixer mixer;
    Registratore registratore;  // REC: riceve l'uscita del master
    // ≥ 0: il REC riceve invece il segnale timecode grezzo di quel giradischi (per studiare un disco vero)
    std::atomic<int> registraTimecode{-1};

    // DVS: l'ingresso della scheda audio arriva negli anelli (dal thread d'ingresso), i timecode lo decodificano
    // e i deck con DVS acceso li seguono. Un giradischi (anello e timecode 0): lo seguono tutti i deck in DVS.
    // Due giradischi (`dueGiradischi`: ingressi 1-2 nello 0, 3-4 nell'1): il deck A segue lo 0, il B l'1.
    AnelloStereo ingresso[2] = {AnelloStereo{16384}, AnelloStereo{16384}};
    Timecode timecode[2];
    std::atomic<bool> dueGiradischi{false};
    std::atomic<bool> dvsAssoluta{false};
    std::atomic<bool> dvsProtezione{true};

    // Thread audio: `frame` campioni interleaved con `canali` canali. Con 4 o più canali (scheda audio) il master
    // va sui canali 1-2 e il pre-ascolto in cuffia sui 3-4 (col mixer esterno: deck A su 1-2, deck B su 3-4);
    // gli altri restano muti.
    void render(float* uscita, int frame, int canali = 2);

private:
    double sr_ = 48000.0;
    void leggiTimecode(int t, int n);
    void sincronizza(int n);
    void instradaCampionatore(int n);
    void tempoPerCampionatore(int n);
    int64_t suonaDa_[2] = {0, 0};  // frame da cui ogni deck suona (con la griglia)
    float aL_[kBlocco], aR_[kBlocco], bL_[kBlocco], bR_[kBlocco];
    float inL_[2 * kBlocco], inR_[2 * kBlocco], velIn_[2 * kBlocco], velTc_[2][kBlocco];
    float auto_[2] = {1.0f, 1.0f}, kAuto_ = 0.0f;  // AUTOGAIN lisciato (~0,3 s: se arriva a brano in play non salta)
    float tcRec_[4 * kBlocco];  // segnale timecode da registrare, sinistro e destro alternati
    float master_[2 * kBlocco], cuffie_[2 * kBlocco];
    float sL_[kBlocco], sR_[kBlocco];  // campionatore fuori da One Deck
    float volC_ = 1.0f, kVolC_ = 0.0f;
    bool suB_ = false;  // strada del campionatore in uso: cambia solo a campionatore muto (niente click)
    // mixer esterno: guadagni del campionatore sui canali A e B (lisciati), campioni di "suona" e di "scratch" rimasti
    float gA_ = 0.70710678f, gB_ = 0.70710678f, kInstrada_ = 0.0f;
    int64_t attivo_[2] = {0, 0}, scratch_[2] = {0, 0};
    int inOnda_ = -1;  // deck che suona da più tempo (-1 = nessuno)
    float velMedia_[2] = {0.0f, 0.0f};
    float ultimaVel_[2] = {0.0f, 0.0f};
    int64_t senzaIngresso_[2] = {0, 0};  // campioni di uscita senza audio dalla scheda
    // SYNC, per ogni deck che segue: rapporto tra le griglie lisciato (0 = appena agganciato)
    double griglie_[2] = {0.0, 0.0};
};

}  // namespace djaaay
