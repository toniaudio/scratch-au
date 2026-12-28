// Un deck: legge una Traccia a velocità variabile come un giradischi.
//
// Il movimento del disco può venire da:
//  - motore (Play/Stop, con tempi di avvio e frenata, pitch);
//  - dito sul disco o sulla waveform (scratch): il disco segue la posizione del dito;
//  - quando il dito si stacca, il disco torna alla velocità del motore con la "frizione" dello slipmat;
//  - il timecode (DVS): con `dvs` acceso il disco va alla velocità del vinile timecode.
// Tutto quello che sta in render() gira nel thread audio.
#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Coda.h"
#include "Filtri.h"
#include "Griglia.h"
#include "Keylock.h"
#include "Traccia.h"

namespace djaaay {

// Messaggi dall'interfaccia al deck (passano dalla coda, li applica il thread audio).
struct ComandoDeck {
    enum Tipo : uint8_t {
        Carica,        // traccia = nuova traccia (il deck ne prende un riferimento)
        Play,          // a = 1 acceso, 0 spento
        PlayPausa,
        CueGiu,        // tasto CUE premuto
        CueSu,         // tasto CUE rilasciato
        Vai,           // a = posizione in secondi; b = 1: tiene la fase (salta sulla battuta di a con lo scarto attuale)
        ToccoInizio,   // dito appoggiato sul disco
        ToccoSposta,   // a = spostamento in secondi dal punto in cui il dito si è appoggiato
        ToccoFine,
        ImpostaCue,    // a = secondi
        Loop,          // a = inizio, b = fine in secondi; b <= a spegne il loop; aggancia = sui colpi veri vicini
        Griglia,       // griglia = griglia delle battute del brano (il deck ne diventa proprietario), per il SYNC
        Allinea,       // SYNC: rimette in fase con la guida (una volta)
        HotCueGiu,     // a = secondi, b = numero: da fermo suona finché tenuto (come CUE), in play salta
        HotCueSu,      // b = numero: lasciato, se suonava tenuto torna al punto e si ferma
    };
    Tipo tipo = Play;
    double a = 0.0;
    double b = 0.0;
    bool aggancia = false;
    Traccia* traccia = nullptr;
    djaaay::Griglia* griglia = nullptr;
};

class Deck {
public:
    Deck();
    ~Deck();

    // Fuori dal thread audio, prima di render().
    void prepara(double sampleRateUscita);

    // Qualsiasi thread: comandi e regolazioni.
    bool invia(const ComandoDeck& c) { return comandi_.invia(c); }
    void carica(Traccia* t);           // passa la proprietà della traccia al deck
    void impostaGriglia(Griglia* g);   // passa la proprietà della griglia (nullptr = nessuna)
    void raccogliTracceVecchie();      // libera tracce e griglie sostituite (chiamare dal thread dell'interfaccia)

    std::atomic<float> pitch{0.0f};          // −0,5…+0,5 (es. 0,08 = +8%)
    std::atomic<float> spinta{0.0f};         // pitch bend / jog (es. 0,04 = +4%): vale anche col SYNC, chi segue non la imita
    std::atomic<float> frizione{0.35f};      // 0 = il disco scivola a lungo, 1 = riparte subito
    std::atomic<float> avvioSecondi{0.15f};
    std::atomic<float> frenataSecondi{0.40f};
    std::atomic<bool> keylock{false};        // KEY: cambiando il pitch il tono resta quello originale
    std::atomic<bool> dvs{false};            // segue il vinile timecode (velocità da render, posizione da dvsPosizione)
    std::atomic<bool> sincro{false};         // SYNC: tempo e battute seguono l'altro deck (lo fa il Motore)
    // SLIP: lo scratch non sposta il brano, che intanto scorre "sotto" (anche dentro il loop acceso); lasciato il
    // disco si riparte da dove sarebbe arrivato (col dito solo in play; col DVS quando il vinile torna regolare).
    std::atomic<bool> slip{false};
    // DVS: false = il tempo lo dà l'app (pitch del deck / SYNC, il vinile a 0% vale "1×"), true = lo dà il vinile
    std::atomic<bool> tempoVinile{false};

    // Letture per l'interfaccia (aggiornate a ogni blocco)
    double posizioneSecondi() const { return posizione_.load(std::memory_order_relaxed); }
    double durataSecondi() const { return durata_.load(std::memory_order_relaxed); }
    float velocita() const { return velocitaLetta_.load(std::memory_order_relaxed); }  // 1 = normale
    bool inPlay() const { return motoreLetto_.load(std::memory_order_relaxed); }
    double cueSecondi() const { return cueLetto_.load(std::memory_order_relaxed); }
    bool keylockInUso() const { return keylockInUso_.load(std::memory_order_relaxed); }  // false durante scratch
    float pitchEffettivo() const { return pitchEffettivo_.load(std::memory_order_relaxed); }  // col SYNC ≠ dal fader
    // Dove sta davvero il loop (agganciato ai colpi: può differire di qualche ms da quello chiesto); fine 0 = spento
    double loopInizioSecondi() const { return loopInizioLetto_.load(std::memory_order_relaxed); }
    double loopFineSecondi() const { return loopFineLetto_.load(std::memory_order_relaxed); }
    // SLIP in corso: dove sarebbe il brano (la linea verde sulla waveform); −1 = niente ombra
    double ombraSecondi() const { return ombraLetta_.load(std::memory_order_relaxed); }
    bool inAnteprima() const { return anteprimaLetta_.load(std::memory_order_relaxed); }  // suona col CUE/hot cue tenuto

    // --- SYNC: le usa il Motore nel thread audio, prima di render()
    bool haGriglia() const { return griglia_ != nullptr && traccia_ != nullptr; }
    double battutaQui() const;                 // battuta frazionaria della puntina
    double durataBattutaQui() const;           // secondi di brano della battuta in corso
    double durataMediaQui() const;             // secondi di brano per battuta, in media qui (tempo stabile)
    double rapportoMotore() const;             // secondi di brano al secondo, a motore (1 + pitch, o del SYNC)
    bool aMotore() const { return motore_ && !tocco_ && !scivola_ && !dvs.load(std::memory_order_relaxed); }
    bool suona() const { return motore_; }
    // suona a tempo costante: a motore, o col DVS a tempo dell'app e il vinile che gira regolare
    bool costante() const { return aMotore() || dvsCostante_; }
    // la puntina avanza regolare (anche col DVS a tempo del vinile): vale la griglia per lo SLIP ROLL
    bool aTempo() const { return aMotore() || dvsRegolare_; }
    // a velocità piena (finito l'avvio "da giradischi"): solo allora si allinea la fase
    bool aRegime() const {
        return dvsCostante_ || (aMotore() && std::fabs(vel_ - base_ * rapportoMotore()) < 0.002 * base_);
    }
    bool loopCorto() const;                    // loop acceso più corto di una battuta (la fase salta a ogni giro)
    // velocità imposta dal SYNC (0 = vale il pitch del fader) e quella "di base" (fader, chi è a sua volta guida);
    // con la fase a richiesta sono uguali
    void impostaSincro(double rapporto, double base) {
        rapportoSincro_ = rapporto;
        rapportoBase_ = base;
    }
    double rapportoBase() const;  // in DVS: il tempo del vinile
    void spostaDiBattute(double battute);      // salto di fase (con dissolvenza)
    bool chiedeAllineamento() const { return allinea_; }  // aggancio o tocco su SYNC: allineare appena si può
    void allineato() { allinea_ = false; }
    uint32_t salti() const { return salti_; }  // quante volte la puntina è saltata (hot cue, cue…; non i giri del loop)

    // Thread audio: scrive `frame` campioni stereo non interleaved in l, r. `velocitaTimecode` (se il DVS è
    // acceso) = velocità del vinile per ogni campione (1 = normale).
    void render(float* l, float* r, int frame, const float* velocitaTimecode = nullptr);
    // Thread audio, prima di render: posizione del vinile all'inizio del blocco (secondi). Il deck resta agganciato
    // al vinile (più uno scarto, che si rifà a ogni hot cue, loop o salto della puntina): niente deriva nello scratch.
    // In assoluta lo scarto è 0: si salta dove dice il vinile quando il DVS si accende, si carica un brano, la puntina
    // viene appoggiata (`dopoSilenzio`) o, senza protezione, quando la puntina salta.
    void dvsPosizione(double secondi, bool assoluta, bool riacquisito, bool dopoSilenzio, bool protezione);

private:
    static constexpr int kMaxBlocco = 256;
    void renderBlocco(float* l, float* r, int frame, const float* timecode);
    void applica(const ComandoDeck& c);
    // Sposta la puntina: breve dissolvenza dalla posizione vecchia (niente click) e il dito resta "agganciato".
    // `perKeylock`: il keylock, che legge in anticipo, deve ripartire (non serve per il giro del loop, che prevede).
    void salta(double nuovaPos, bool perKeylock = true);
    // Ferma il deck sul punto `dove` dopo una breve sfumata (niente click a lasciare CUE / hot cue)
    void fermaSfumando(double dove);
    void completaFerma(bool zittisci = true);
    bool muto() const;  // fermo davvero: niente dito, niente frenata, niente DVS
    void tornaDallOmbra();  // SLIP: fine dello scratch, la puntina va dove sarebbe arrivato il brano
    // Il colpo vero (attacco) più vicino a `pos` (frame), entro ~20 ms; -1 se lì non ce n'è uno netto
    double attaccoVicino(double pos) const;
    bool loopToccaAnticipo() const;

    static constexpr int kSfuma = 96;  // ~2 ms di dissolvenza sui salti

    Coda<ComandoDeck, 256> comandi_;
    Coda<Traccia*, 16> daLiberare_;
    Coda<Griglia*, 16> grigliaDaLiberare_;

    // Stato del thread audio
    Traccia* traccia_ = nullptr;
    Griglia* griglia_ = nullptr;
    double rapportoSincro_ = 0.0;   // velocità imposta dal SYNC (0 = niente)
    double rapportoBase_ = 0.0;     // la stessa senza le correzioni di fase
    bool allinea_ = false;          // SYNC: allineare la fase (all'aggancio o a richiesta)
    uint32_t salti_ = 0;
    bool sincroPrima_ = false;
    double srUscita_ = 48000.0;
    double base_ = 1.0;        // velocità normale in frame della traccia per frame di uscita
    double pos_ = 0.0;         // frame della traccia
    double vel_ = 0.0;         // frame della traccia per frame di uscita
    bool motore_ = false;
    bool anteprimaCue_ = false;
    int anteprimaDa_ = -1;     // chi la tiene: −1 CUE, 0… hot cue
    double ritorno_ = 0.0;     // dove si torna lasciando
    bool cueToccato_ = false;  // CUE premuto dopo il caricamento: niente auto cue
    double cue_ = 0.0;
    bool scivola_ = false;     // dito appena staccato: si torna al motore con la frizione
    bool tocco_ = false;
    double toccoAncora_ = 0.0;
    double toccoBersaglio_ = 0.0;      // dove deve andare il disco (posizione del dito, prevista tra un tocco e l'altro)
    double toccoUltimo_ = 0.0;         // ultima posizione del dito ricevuta davvero
    double toccoVelBersaglio_ = 0.0;
    double toccoGrezzo_ = 0.0;         // ultima posizione del dito com'è arrivata
    double campioniDaGrezzo_ = 0.0;
    double toccoVelDito_ = 0.0;        // velocità del dito lisciata (~40 ms)
    double toccoPicco_ = 0.0, toccoIstPrima_ = 0.0;          // la più alta degli ultimi ~0,5 s
    double toccoLento1_ = 0.0, toccoLento2_ = 0.0;  // posizione del dito lisciata per il dito lento
    double campioniDaUltimoTocco_ = 0.0;
    double intervalloTocco_ = 0.0;
    bool loop_ = false;
    double loopInizio_ = 0.0, loopFine_ = 0.0;
    bool inOmbra_ = false;      // SLIP: scratch in corso, il brano "vero" scorre in ombra_
    double ombra_ = 0.0;
    bool finitoDvs_ = false;    // DVS: brano finito col vinile che gira, fermo alla fine fino alla puntina rimessa giù
    double anticipoKey_ = 0.0;  // di quanto si legge avanti per il keylock (frame del brano)
    static constexpr int kStoriaKey = 256;
    double velKey_[kStoriaKey] = {};  // velocità di lettura del keylock per ogni blocco recente
    int frameKey_[kStoriaKey] = {};
    int testaKey_ = 0;
    double rapportoDvs_ = 0.0;  // tempo del vinile (1 = normale), 0 = non in DVS
    double velDvs_ = 0.0;       // velocità del vinile lisciata (~50 ms): il keylock in DVS la usa come riferimento
    double coeffDvs_ = 0.0;
    double correzioneDvs_ = 0.0;  // aggancio al vinile: frame del brano per frame di uscita, solo per il prossimo render
    double scartoDvs_ = 0.0;      // posizione del deck − posizione del vinile (frame del brano)
    bool agganciatoDvs_ = false;
    double erroreDvs_ = 0.0;      // scarto dal vinile lisciato (frame del brano)
    double vinilePrima_ = 0.0;    // tempo dell'app: ultima posizione letta dal vinile e quella "scalata" al tempo del deck
    double vinileApp_ = 0.0;
    // SLIP col DVS: velocità del vinile lisciata, quella di quando girava regolare, da quanto gira regolare
    double tcLento_ = 0.0, rifSlip_ = 0.0;
    double regolareDvs_ = 0.0;
    bool ombraDvs_ = false;       // l'ombra l'ha aperta lo scratch sul vinile
    bool dvsCostante_ = false;
    bool dvsRegolare_ = false;
    bool senzaSlipDvs_ = false;   // assoluta senza protezione al tempo del vinile
    double altroDvs_ = 0.0;       // ombra aperta: da quanto il vinile gira regolare a un'altra velocità (o è fermo)
    bool tempoVinilePrima_ = false;
    uint32_t saltiDvs_ = 0;
    const Traccia* tracciaDvs_ = nullptr;
    double posVecchia_ = 0.0;   // durante la dissolvenza di un salto
    int sfumaRestanti_ = 0;
    int sfumaTot_ = kSfuma;     // lunghezza della dissolvenza in corso (più lunga al rientro dello SLIP)
    BloccaDC dcL_, dcR_;
    // inviluppo del suono: scende a 0 prima di fermarsi su CUE / hot cue e risale ripartendo (niente click)
    float inviluppo_ = 1.0f;
    int fermaRestanti_ = 0;
    double fermaDove_ = 0.0;

    // Keylock: legge il brano in anticipo del suo ritardo, così l'uscita resta allineata alla puntina
    Keylock keylock_;
    std::vector<float> kInL_, kInR_, kOutL_, kOutR_, kPeso_, inv_;
    bool keylockAcceso_ = false;
    double ritardoKey_ = 0.0;
    int64_t caldoKey_ = 0;       // campioni dati al keylock da quando è acceso
    int64_t attesaKey_ = 0;      // dopo un salto si usa il suono diretto finché il keylock non ha l'audio nuovo
    float pesoKey_ = 0.0f;       // 0 = suono diretto, 1 = keylock (dissolvenza tra i due)
    float coeffPesoKey_ = 0.0f;

    // Coefficienti (calcolati in prepara)
    double segui_ = 0.0;       // smoothing della velocità mentre si segue il dito
    double ritardoTocco_ = 0.0;

    std::atomic<double> posizione_{0.0};
    std::atomic<double> durata_{0.0};
    std::atomic<float> velocitaLetta_{0.0f};
    std::atomic<bool> motoreLetto_{false};
    std::atomic<double> cueLetto_{0.0};
    std::atomic<bool> keylockInUso_{false};
    std::atomic<float> pitchEffettivo_{0.0f};
    std::atomic<double> loopInizioLetto_{0.0}, loopFineLetto_{0.0};
    std::atomic<double> ombraLetta_{-1.0};
    std::atomic<bool> anteprimaLetta_{false};
};

}  // namespace djaaay
