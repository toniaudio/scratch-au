// DVS: legge il segnale di un vinile timecode (Serato CV02, Traktor MK1 e MK2, MixVibes) che arriva dalla scheda audio.
//
// Il segnale sono due sinusoidi in quadratura (un canale "primario" e uno "secondario"): dall'angolo tra i due
// si ricava a ogni campione quanto e in che verso gira il disco (velocità); l'ampiezza del primario, letta una
// volta per ciclo, porta un bit di una sequenza pseudo-casuale (LFSR) da cui si ricava la posizione sul disco.
// I parametri dei formati vengono da xwax (Mark Hills, GPL), il programma DVS libero di riferimento; quelli del
// Traktor MK2 e il modo di leggerlo dalla versione di xwax dentro Mixxx (GPL).
// Traktor MK2: portante a 2500 Hz con dei salti di livello che portano i bit (codice da 110 bit). La velocità si
// legge dalla derivata dei canali (i salti spariscono), il bit dai salti tra un picco del secondario e il precedente.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace djaaay {

enum TipoTimecode : int { kSerato = 0, kTraktor = 1, kMixVibes = 2, kTraktorMk2 = 3, kSeratoB = 4 };
constexpr int kTipiTimecode = 5;
using Codice128 = unsigned __int128;

struct FormatoTimecode {
    const char* nome;
    int risoluzione;          // cicli al secondo a 33⅓ giri e velocità normale (= frequenza in Hz)
    int bit;                  // lunghezza del codice
    uint32_t seme, prese;     // LFSR
    int lunghezza;            // cicli codificati sul lato del disco
    bool primarioDestro;      // il canale primario è il destro
    bool polaritaInvertita;   // il bit si legge col primario negativo
    bool faseInvertita;       // il verso "avanti" è l'opposto
    uint64_t semeMk2[2], preseMk2[2];  // solo Traktor MK2 (bit > 32): parte alta e bassa
};
const FormatoTimecode& formatoTimecode(int tipo);

// Il bit successivo di un codice (avanti nel disco).
uint32_t codiceSuccessivo(uint32_t codice, const FormatoTimecode& f);
Codice128 codiceSuccessivo(Codice128 codice, const FormatoTimecode& f);
Codice128 semeMk2(const FormatoTimecode& f);
uint64_t chiave(Codice128 codice);  // chiave della tabella del Traktor MK2 (riassunto a 64 bit)

class Timecode {
public:
    Timecode();
    ~Timecode();

    void prepara(double sampleRate);  // fuori dal thread audio
    // Fuori dal thread audio: costruisce (una volta) la tabella delle posizioni del formato e lo sceglie.
    void impostaTipo(int tipo);

    std::atomic<bool> giri45{false};
    std::atomic<float> sensibilita{0.45f};  // a disco fermo: più alta = si ferma prima
    std::atomic<float> guadagnoDb{0.0f};    // livello d'ingresso (−12…+24 dB)
    std::atomic<bool> chiediCalibra{false}; // il thread audio misura i canali per ~1 s
    std::atomic<bool> chiediAzzera{false};
    std::atomic<double> inizio{0.0};        // "punto 0": secondi del disco dove comincia il brano (inizio del vinile)

    // Thread audio: `n` campioni stereo; scrive in `velocita` (se non è nullptr) la velocità di ogni campione
    // (1 = normale, negativa = indietro, 0 = fermo).
    void processa(const float* l, const float* r, int n, float* velocita);

    // Dal thread audio, subito dopo processa():
    bool posizioneValida() const { return valida_; }
    double posizioneSecondi() const { return posizione_; }   // posizione sul disco (come brano)
    bool appenaRiacquisito() const { return riacquisito_; }  // la posizione si legge di nuovo
    bool dopoSilenzio() const { return dopoSilenzio_; }       // ...dopo almeno 0,2 s senza segnale (puntina appoggiata)

    // Letture per l'interfaccia (qualsiasi thread)
    float qualita() const { return qualitaLetta_.load(std::memory_order_relaxed); }      // 0…1
    float velocitaLetta() const { return velocitaLetta_.load(std::memory_order_relaxed); }
    static constexpr double kNonNota = -1e9;  // col Punto 0 le posizioni prima dell'inizio sono negative
    double posizioneLetta() const { return posizioneLetta_.load(std::memory_order_relaxed); }  // kNonNota = non nota
    float livello() const { return livello_.load(std::memory_order_relaxed); }           // picco d'ingresso
    bool calibrato() const { return calibratoLetto_.load(std::memory_order_relaxed); }
    bool canaliInvertiti() const { return invertiLetto_.load(std::memory_order_relaxed); }
    int tipo() const { return tipo_.load(std::memory_order_relaxed); }  // la variante in uso (anche quella trovata da sola)
    static constexpr int kPuntiScope = 256;
    // Ultimi punti (primario, secondario) normalizzati −1…1, per lo scope circolare.
    void copiaScope(float* xy) const;

private:
    struct Tabella;
    struct Incrocio {
        bool positivo = false, scambiato = false;
        void processa(float v, float soglia) {
            scambiato = false;
            if (positivo && v < -soglia) {
                positivo = false;
                scambiato = true;
            } else if (!positivo && v > soglia) {
                positivo = true;
                scambiato = true;
            }
        }
    };
    void azzeraStato();
    static int gemello(int tipo);  // l'altra variante dello stesso disco (Serato A ↔ B)

    double sr_ = 48000.0;
    std::atomic<int> tipo_{kSerato};
    // condivise dai giradischi (la tabella del Traktor MK2 pesa ~22 MB)
    static std::unique_ptr<Tabella> tabelle_[kTipiTimecode];
    static std::atomic<const Tabella*> pronte_[kTipiTimecode];
    static std::mutex tabelleMutex_;  // impostaTipo da interfaccia e da prepara (mai dal thread audio)

    // filtri d'ingresso
    float dcP_ = 0.0f, dcS_ = 0.0f, kDc_ = 0.0f;
    float picco_ = 0.0f;
    // calibrazione: secondario corretto = (s/g − p·sinE)/cosE
    float g_ = 1.0f, sinE_ = 0.0f, cosE_ = 1.0f;
    bool scambia_ = false;
    int64_t misura_ = 0;  // campioni ancora da misurare (calibrazione in corso)
    double sPP_ = 0.0, sSS_ = 0.0, sPS_ = 0.0, sVel_ = 0.0;
    // velocità
    float fasePrima_ = 0.0f;
    float omega1_ = 0.0f, omega2_ = 0.0f, kOmega_ = 0.0f;
    // media degli scatti d'angolo su un ciclo del segnale: il tremolio che si ripete a ogni ciclo (a bassa velocità
    // cade nell'udibile e fa il suono "metallico") si annulla
    static constexpr int kMedia = 2048;
    std::array<double, kMedia> somme_{};  // somme progressive degli scatti
    int64_t contati_ = 0;
    float ampRif_ = 0.02f;
    float ampMedia_ = 0.0f, ampQuad_ = 0.0f, kAmp_ = 0.0f;
    // coerenza dell'angolo (~5 ms): il disco che gira, anche piano, fa avanzare l'angolo sempre nello stesso verso;
    // il solo rumore lo fa saltare a caso
    float cohRe_ = 0.0f, cohIm_ = 0.0f, cohMag_ = 0.0f, pCoh_ = 0.0f, sCoh_ = 0.0f, kCoh_ = 0.0f;
    // forma (~10 ms): il disco gira in cerchio, il ronzio uguale sui due canali va avanti e indietro su una riga
    float z2Re_ = 0.0f, z2Im_ = 0.0f, z2Mag_ = 0.0f, kForma_ = 0.0f;
    float qualita_ = 0.0f;
    // bit e posizione
    Incrocio prim_, sec_;
    bool avanti_ = true;
    struct Lettore {
        float livello = 0.0f;  // media dei picchi: sopra = 1
        uint32_t codice = 0, flusso = 0;
        int validi = 0;
    };
    Lettore lettori_[2];
    float secPicco_ = 0.0f;
    // Traktor MK2: derivata lisciata (media esponenziale + Savitzky-Golay a 5 punti), secondario grezzo recente,
    // e due letture dei bit, una sui picchi e una sulle valli del secondario
    float pPrima_ = 0.0f, sPrima_ = 0.0f, eP_ = 0.0f, eS_ = 0.0f, kE_ = 0.0f;
    std::array<float, 5> storiaP_{}, storiaS_{};
    std::array<float, 3> grezzoS_{};
    float quadS_ = 0.0f, kQuad_ = 0.0f;
    struct FlussoMk2 {
        float r1 = 0.0f, r2 = 0.0f;
        bool bit = false, appena = false;
        Codice128 codice = 0, flusso = 0;
        int validi = 0;
    };
    FlussoMk2 flussi_[4];  // picco, valle; le stesse col bit all'indietro come avanti
    int tipoPrima_ = -1;
    bool saltaFase_ = false;
    int cambiVariante_ = 0;                          // dall'ultima partenza del disco (fermo > 0,5 s)
    std::atomic<bool> varianteTrovata_{false};       // una posizione letta: la variante non cambia più
    int64_t rovescio_ = 0;  // campioni di disco regolare senza posizione: canali scambiati o altra variante
    int64_t senzaBit_ = 0;
    int64_t silenzio_ = 0;      // campioni consecutivi a disco fermo (o puntina alzata)
    int64_t ultimoSilenzio_ = 0;
    bool valida_ = false, riacquisito_ = false, dopoSilenzio_ = false;
    double posizione_ = 0.0;

    std::atomic<float> qualitaLetta_{0.0f}, velocitaLetta_{0.0f}, livello_{0.0f};
    std::atomic<double> posizioneLetta_{kNonNota};
    std::atomic<bool> calibratoLetto_{false}, invertiLetto_{false};
    std::atomic<float> scope_[2 * kPuntiScope];
    std::atomic<int> scopeIndice_{0};
    int scopeConta_ = 0;
};

}  // namespace djaaay
