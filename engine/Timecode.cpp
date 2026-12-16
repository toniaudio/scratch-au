#include "Timecode.h"

#include <algorithm>
#include <cmath>

namespace djaaay {

namespace {

constexpr float kDuePi = 6.28318530717959f;
constexpr int kBitValidi = 24;  // bit consecutivi giusti prima di fidarsi della posizione (come xwax)

// Parametri dei formati (da xwax): Serato CV02 lato A, Traktor Scratch lato A, MixVibes V2, Traktor MK2 lato A.
// Canale primario come xwax: il destro, il sinistro solo per il Traktor MK1 (SWITCH_PRIMARY).
const FormatoTimecode kFormati[kTipiTimecode] = {
    {"Serato CV02", 1000, 20, 0x59017, 0x361e4, 712000, true, false, false, {}, {}},
    {"Traktor", 2000, 23, 0x134503, 0x041040, 1500000, false, true, true, {}, {}},
    {"MixVibes", 1300, 20, 0x22c90, 0x00008, 950000, true, false, true, {}, {}},
    {"Traktor MK2", 2500, 110, 0, 0, 1845000, true, false, false,
     {0xc6007c63eULL, 0x3fc00c60f8c1f00ULL}, {0x400000000040ULL, 0x0000010800000001ULL}},
    // lato B del disco Serato (stesso segnale, altro codice): verificato sulla registrazione del disco dell'utente
    {"Serato CV02 lato B", 1000, 20, 0x8f3c6, 0x4f0d8, 922000, true, false, false, {}, {}},
};

inline Codice128 unisci(const uint64_t v[2]) { return (static_cast<Codice128>(v[0]) << 64) | v[1]; }

inline uint32_t parita(Codice128 x) {
    return static_cast<uint32_t>(__builtin_popcountll(static_cast<uint64_t>(x)) +
                                 __builtin_popcountll(static_cast<uint64_t>(x >> 64))) & 1u;
}

inline uint32_t parita(uint32_t x) {
    x ^= x >> 16;
    x ^= x >> 8;
    x ^= x >> 4;
    x ^= x >> 2;
    x ^= x >> 1;
    return x & 1u;
}

// Il codice "prima" di questo (disco che va indietro): il bit nuovo entra dal fondo.
inline uint32_t codicePrecedente(uint32_t c, const FormatoTimecode& f) {
    const uint32_t maschera = (1u << f.bit) - 1u;
    const uint32_t l = parita(c & ((f.prese >> 1) | (1u << (f.bit - 1))));
    return ((c << 1) & maschera) | l;
}

inline Codice128 codicePrecedente(Codice128 c, const FormatoTimecode& f) {
    const Codice128 maschera = (static_cast<Codice128>(1) << f.bit) - 1;
    const Codice128 l = parita(c & ((unisci(f.preseMk2) >> 1) | (static_cast<Codice128>(1) << (f.bit - 1))));
    return ((c << 1) & maschera) | l;
}

inline float avvolgi(float a) {
    while (a > kDuePi * 0.5f) a -= kDuePi;
    while (a < -kDuePi * 0.5f) a += kDuePi;
    return a;
}

}  // namespace

const FormatoTimecode& formatoTimecode(int tipo) { return kFormati[std::clamp(tipo, 0, kTipiTimecode - 1)]; }

Codice128 semeMk2(const FormatoTimecode& f) { return unisci(f.semeMk2); }

uint64_t chiave(Codice128 c) { return static_cast<uint64_t>(c) ^ (static_cast<uint64_t>(c >> 64) * 0x9E3779B97F4A7C15ULL); }

Codice128 codiceSuccessivo(Codice128 c, const FormatoTimecode& f) {
    const Codice128 l = parita(c & (unisci(f.preseMk2) | 1));
    return (c >> 1) | (l << (f.bit - 1));
}

uint32_t codiceSuccessivo(uint32_t c, const FormatoTimecode& f) {
    const uint32_t l = parita(c & (f.prese | 1u));
    return (c >> 1) | (l << (f.bit - 1));
}

// Tabella codice → numero di ciclo, ordinata per codice (ricerca binaria, nessuna allocazione nel thread audio)
struct Timecode::Tabella {
    std::vector<uint64_t> chiavi;  // ordinate
    std::vector<uint32_t> cicli;   // ciclo di ogni chiave
    explicit Tabella(const FormatoTimecode& f) {
        std::vector<std::pair<uint64_t, uint32_t>> voci;
        voci.reserve(static_cast<size_t>(f.lunghezza));
        if (f.bit > 32) {
            Codice128 c = semeMk2(f);
            for (int i = 0; i < f.lunghezza; ++i, c = codiceSuccessivo(c, f)) voci.emplace_back(chiave(c), i);
        } else {
            uint32_t c = f.seme;
            for (int i = 0; i < f.lunghezza; ++i, c = codiceSuccessivo(c, f)) voci.emplace_back(c, i);
        }
        std::sort(voci.begin(), voci.end());
        chiavi.reserve(voci.size());
        cicli.reserve(voci.size());
        for (const auto& v : voci) {
            chiavi.push_back(v.first);
            cicli.push_back(v.second);
        }
    }
    int cerca(uint64_t k) const {
        auto it = std::lower_bound(chiavi.begin(), chiavi.end(), k);
        if (it == chiavi.end() || *it != k) return -1;
        return static_cast<int>(cicli[static_cast<size_t>(it - chiavi.begin())]);
    }
};

std::unique_ptr<Timecode::Tabella> Timecode::tabelle_[kTipiTimecode];
std::atomic<const Timecode::Tabella*> Timecode::pronte_[kTipiTimecode];
std::mutex Timecode::tabelleMutex_;

Timecode::Timecode() {
    for (auto& v : scope_) v.store(0.0f);
}

Timecode::~Timecode() = default;

void Timecode::prepara(double sampleRate) {
    sr_ = sampleRate;
    const auto sr = static_cast<float>(sampleRate);
    kDc_ = std::exp(-kDuePi * 5.0f / sr);
    kOmega_ = 1.0f - std::exp(-1.0f / (0.0015f * sr));
    kAmp_ = 1.0f - std::exp(-1.0f / (0.03f * sr));
    kCoh_ = 1.0f - std::exp(-1.0f / (0.005f * sr));
    kForma_ = 1.0f - std::exp(-1.0f / (0.01f * sr));
    kE_ = 1.0f - std::exp(-1.0f / (sr * 0.05f / 2500.0f));  // come Mixxx: 1/20 del ciclo della portante MK2
    kQuad_ = 1.0f - std::exp(-1.0f / (0.02f * sr));
    impostaTipo(tipo_.load());
    azzeraStato();
}

int Timecode::gemello(int tipo) {
    switch (tipo) {
        case kSerato: return kSeratoB;
        case kSeratoB: return kSerato;
        default: return tipo;
    }
}

void Timecode::impostaTipo(int tipo) {
    tipo = std::clamp(tipo, 0, kTipiTimecode - 1);
    std::lock_guard<std::mutex> lock(tabelleMutex_);
    for (int t : {tipo, gemello(tipo)}) {  // anche l'altra variante: il riconoscimento automatico ci passa da solo
        if (!tabelle_[t]) {
            tabelle_[t] = std::make_unique<Tabella>(kFormati[t]);
            pronte_[t].store(tabelle_[t].get(), std::memory_order_release);
        }
    }
    // stessa famiglia (es. il riconoscimento è già passato al lato B): si resta sulla variante trovata
    const int ora = tipo_.load();
    if (ora != tipo && ora != gemello(tipo)) {
        varianteTrovata_.store(false);
        tipo_.store(tipo);
    }
}

void Timecode::azzeraStato() {
    dcP_ = dcS_ = 0.0f;
    fasePrima_ = 0.0f;
    omega1_ = omega2_ = 0.0f;
    somme_.fill(0.0);
    contati_ = 0;
    ampRif_ = 0.02f;
    ampMedia_ = ampQuad_ = 0.0f;
    cohRe_ = cohIm_ = cohMag_ = pCoh_ = sCoh_ = 0.0f;
    z2Re_ = z2Im_ = z2Mag_ = 0.0f;
    qualita_ = 0.0f;
    prim_ = sec_ = Incrocio{};
    for (Lettore& x : lettori_) x = Lettore{};
    secPicco_ = 0.0f;
    pPrima_ = sPrima_ = eP_ = eS_ = quadS_ = 0.0f;
    storiaP_.fill(0.0f);
    storiaS_.fill(0.0f);
    grezzoS_.fill(0.0f);
    for (FlussoMk2& x : flussi_) x = FlussoMk2{};
    rovescio_ = 0;
    valida_ = false;
    posizione_ = 0.0;
    senzaBit_ = 0;
    silenzio_ = ultimoSilenzio_ = static_cast<int64_t>(sr_);  // all'inizio la puntina "arriva"
}

void Timecode::copiaScope(float* xy) const {
    const int inizio = scopeIndice_.load(std::memory_order_relaxed);
    for (int i = 0; i < kPuntiScope; ++i) {
        const int k = (inizio + i) % kPuntiScope;
        xy[2 * i] = scope_[2 * k].load(std::memory_order_relaxed);
        xy[2 * i + 1] = scope_[2 * k + 1].load(std::memory_order_relaxed);
    }
}

void Timecode::processa(const float* l, const float* r, int n, float* velocita) {
    if (chiediAzzera.exchange(false)) {
        g_ = 1.0f;
        sinE_ = 0.0f;
        cosE_ = 1.0f;
        scambia_ = false;
        misura_ = 0;
        azzeraStato();
        calibratoLetto_.store(false);
        invertiLetto_.store(false);
    }
    if (chiediCalibra.exchange(false)) {
        misura_ = static_cast<int64_t>(sr_);
        sPP_ = sSS_ = sPS_ = sVel_ = 0.0;
    }
    int t = tipo_.load(std::memory_order_relaxed);
    if (t != tipoPrima_) {  // variante o tipo cambiato: lo stato dei canali (MK2: derivate) cambia significato
        tipoPrima_ = t;
        pPrima_ = sPrima_ = eP_ = eS_ = quadS_ = 0.0f;
        storiaP_.fill(0.0f);
        storiaS_.fill(0.0f);
        grezzoS_.fill(0.0f);
        saltaFase_ = true;
    }
    const FormatoTimecode& f = kFormati[t];
    const Tabella* tabella = pronte_[t].load(std::memory_order_acquire);
    const float guadagno = std::pow(10.0f, std::clamp(guadagnoDb.load(std::memory_order_relaxed), -12.0f, 24.0f) / 20.0f);
    const double giri = giri45.load(std::memory_order_relaxed) ? 1.35 : 1.0;
    const auto radPerVelocita = static_cast<float>(kDuePi * f.risoluzione * giri / sr_);  // radianti per campione a velocità 1
    const float sens = std::clamp(sensibilita.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const bool primarioDestro = f.primarioDestro != scambia_;
    const bool mk2 = f.bit > 32;
    const uint32_t maschera = mk2 ? 0u : (1u << f.bit) - 1u;
    const Codice128 maschera128 = (static_cast<Codice128>(1) << std::min(f.bit, 127)) - 1;
    // MK2: la derivata ha ampiezza ∝ frequenza; riportata a quella del segnale a velocità 1
    const auto scalaDerivata = static_cast<float>(sr_ / (kDuePi * f.risoluzione * giri));
    const float kRifSu = 1.0f - std::exp(-1.0f / (0.05f * static_cast<float>(sr_)));
    const float kRifGiu = 1.0f - std::exp(-1.0f / (3.0f * static_cast<float>(sr_)));
    const float kQualita = 1.0f - std::exp(-1.0f / (0.2f * static_cast<float>(sr_)));
    riacquisito_ = false;

    float picco = 0.0f;
    float vel = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float a = l[i] * guadagno, b = r[i] * guadagno;
        picco = std::max(picco, std::max(std::fabs(a), std::fabs(b)));
        float p = primarioDestro ? b : a;
        float s = primarioDestro ? a : b;
        // via la componente continua
        dcP_ = p + (dcP_ - p) * kDc_;
        dcS_ = s + (dcS_ - s) * kDc_;
        p -= dcP_;
        s -= dcS_;
        float sDecoder = 0.0f;  // MK2: derivata prima del Savitzky-Golay (senza i suoi 2 campioni di ritardo)
        if (mk2) {
            // via i salti: derivata, media esponenziale e Savitzky-Golay (5 punti, ordine 2-3)
            const float sLivelli = s;  // il secondario coi salti che portano i bit
            eP_ += kE_ * ((p - pPrima_) - eP_);
            eS_ += kE_ * ((s - sPrima_) - eS_);
            pPrima_ = p;
            sPrima_ = s;
            std::copy(storiaP_.begin() + 1, storiaP_.end(), storiaP_.begin());
            std::copy(storiaS_.begin() + 1, storiaS_.end(), storiaS_.begin());
            sDecoder = eS_ * scalaDerivata;
            storiaP_[4] = eP_;
            storiaS_[4] = eS_;
            auto sg = [](const std::array<float, 5>& x) {
                return (-3.0f * (x[0] + x[4]) + 12.0f * (x[1] + x[3]) + 17.0f * x[2]) / 35.0f;
            };
            p = sg(storiaP_) * scalaDerivata;
            s = sg(storiaS_) * scalaDerivata;
            grezzoS_ = {grezzoS_[1], grezzoS_[2], sLivelli};
            quadS_ += kQuad_ * (sLivelli * sLivelli - quadS_);
        }
        const float sGrezzo = s;
        s = (s / g_ - p * sinE_) / cosE_;  // calibrazione: canali di pari ampiezza e a 90°

        // --- velocità: di quanto è girato l'angolo del segnale da un campione all'altro
        const float amp = std::sqrt(p * p + s * s);
        const float fase = std::atan2(s, p);
        // Spin veloce (MK2 oltre ~7×: più di mezzo giro di fase per campione) il salto di fase è ambiguo: si sceglie
        // quello più vicino al passo previsto dalla velocità di adesso (le velocità cambiano poco da un campione all'altro)
        const float previsto = std::fabs(omega1_) > 1.0f ? omega1_ : 0.0f;
        float d = saltaFase_ ? 0.0f : previsto + avvolgi(fase - fasePrima_ - previsto);  // cambio di tipo: niente salto
        saltaFase_ = false;
        fasePrima_ = fase;
        // L'ampiezza segue la velocità (la puntina dà più segnale se il disco gira più in fretta): sotto la soglia
        // l'angolo è solo rumore e il disco si tiene fermo. Va bassa (≤ 6,5% del segnale normale): ogni movimento
        // lento buttato via (i cambi di verso dello scratch, i trascinamenti lenti) sposterebbe il brano dal vinile.
        // Il rumore sopra la soglia lo ferma la coerenza dell'angolo (~5 ms): il disco che gira, anche lentissimo, fa
        // avanzare l'angolo sempre nello stesso verso; il rumore lo fa saltare a caso (scatti di velocità, anche al
        // contrario: i crack ai cambi di verso). A disco lento un passo di oltre ¼ di giro è un salto (ronzio di rete
        // uguale sui due canali: l'angolo si ribalta a ogni passaggio per lo zero; e lo si riconosce anche
        // dalla forma: una riga, non un cerchio).
        const float sogliaAlta = ampRif_ * (0.03f + 0.3f * sens);
        // MK2: la derivata cresce col quadrato della velocità; riportata a "come la velocità" per le soglie
        const float ampV = mk2 ? std::sqrt(amp * ampRif_) : amp;
        cohRe_ += kCoh_ * ((p * pCoh_ + s * sCoh_) - cohRe_);
        cohIm_ += kCoh_ * ((s * pCoh_ - p * sCoh_) - cohIm_);
        cohMag_ += kCoh_ * (amp * std::sqrt(pCoh_ * pCoh_ + sCoh_ * sCoh_) - cohMag_);
        pCoh_ = p;
        sCoh_ = s;
        const bool coerente = std::sqrt(cohRe_ * cohRe_ + cohIm_ * cohIm_) > 0.85f * cohMag_;
        // passo medio dell'angolo dalla coerenza (non dalla velocità filtrata: se quella si perde, nessun blocco)
        const bool lento = std::fabs(std::atan2(cohIm_, cohRe_)) < 0.5f;
        const bool salto = lento && std::fabs(d) > 1.57f;
        z2Re_ += kForma_ * ((p * p - s * s) - z2Re_);
        z2Im_ += kForma_ * (2.0f * p * s - z2Im_);
        z2Mag_ += kForma_ * (p * p + s * s - z2Mag_);
        // (solo a disco lento: vicino a mezzo giro per campione, spin veloce MK2, anche il cerchio sembra una riga)
        const bool riga = lento && std::sqrt(z2Re_ * z2Re_ + z2Im_ * z2Im_) > 0.75f * z2Mag_;
        // Disco veloce: un buco del segnale (MK2 vicino al limite dei 48 kHz, puntina che saltella) non lo ferma: si
        // tiene la velocità di adesso finché il segnale torna pulito
        // Fermo da più di 0,25 s: soglia più alta (ronzio sfasato tra i canali, rumble: girano come un disco lentissimo e
        // la coerenza non li ferma), ma molto più bassa di prima per il Serato: un trascinamento lento dopo una sosta si
        // legge da ~0,07×. MK2: quella di sempre (l'ampiezza della derivata cresce col quadrato della velocità)
        const bool appenaMosso = silenzio_ < static_cast<int64_t>(0.25 * sr_);
        const float sogliaFerma = mk2 ? sogliaAlta : ampRif_ * (0.02f + 0.1f * sens);
        const bool fermo = ampV < (appenaMosso ? ampRif_ * (0.005f + 0.06f * sens) : sogliaFerma) ||
                           (lento && (!coerente || salto || riga));
        if (fermo && std::fabs(omega1_) > 1.0f) {
            // segnale sparito a disco veloce (puntina che saltella; MK2 oltre ~9×): si tiene la velocità calando piano
            // (~75 ms), così la lettura riparte dal verso giusto; puntina alzata: cala fino a fermarsi
            d = 0.98f * omega1_;
        } else if (fermo) {
            d = 0.0f;
        } else if (!coerente) {
            d = omega1_;
        }
        // puntina alzata o disco fermo (anche per il "dopo silenzio" della modalità assoluta): soglia alta
        if (ampV < sogliaAlta) {
            ++silenzio_;
        } else if (silenzio_ > 0) {
            ultimoSilenzio_ = silenzio_;
            silenzio_ = 0;
        }
        // finestra = un ciclo alla velocità attuale (min 16 campioni, max ~40 ms: sotto 1/20 di velocità), solo a
        // velocità ferma: nello scratch il ritardo della media si sentirebbe, lì si usa il minimo
        const double v2 = std::fabs(static_cast<double>(omega2_));
        const bool stabile = std::fabs(static_cast<double>(omega1_ - omega2_)) < 0.02 * v2;
        const double cicloCamp = stabile ? kDuePi / std::max(0.05 * static_cast<double>(radPerVelocita), v2) : 0.0;
        const int finestra = static_cast<int>(std::clamp(std::lround(cicloCamp), 16L, static_cast<long>(kMedia - 1)));
        const double prima = somme_[static_cast<size_t>(contati_ & (kMedia - 1))];
        ++contati_;
        somme_[static_cast<size_t>(contati_ & (kMedia - 1))] = prima + d;
        const int presi = static_cast<int>(std::min<int64_t>(finestra, contati_));
        const auto media = static_cast<float>((somme_[static_cast<size_t>(contati_ & (kMedia - 1))] -
                                               somme_[static_cast<size_t>((contati_ - presi) & (kMedia - 1))]) / presi);
        omega1_ += kOmega_ * (media - omega1_);
        omega2_ += kOmega_ * (omega1_ - omega2_);
        vel = omega2_ / radPerVelocita;
        if (f.faseInvertita) vel = -vel;
        if (velocita) velocita[i] = vel;

        // --- qualità: ampiezza stabile e vicina a quella di riferimento
        ampMedia_ += kAmp_ * (amp - ampMedia_);
        ampQuad_ += kAmp_ * (amp * amp - ampQuad_);
        const float varianza = std::max(0.0f, ampQuad_ - ampMedia_ * ampMedia_);
        const float instabile = ampMedia_ > 1e-6f ? std::sqrt(varianza) / ampMedia_ : 1.0f;
        const bool sembraTimecode = instabile < 0.3f && ampMedia_ > 1e-4f;
        // il riferimento segue il segnale vero (sale in fretta, scende piano), non il rumore a disco fermo
        // (solo col disco che suona: un ronzio fisso ha ampiezza stabile e tirava giù tutte le soglie)
        const float velAss = std::fabs(omega2_) / radPerVelocita;
        if (sembraTimecode && velAss > 0.5f && velAss < 2.0f) ampRif_ += (ampMedia_ - ampRif_) * (ampMedia_ > ampRif_ ? kRifSu : kRifGiu);
        ampRif_ = std::max(ampRif_, 0.001f);
        const float q = std::clamp(ampMedia_ / ampRif_, 0.0f, 1.0f) * std::clamp(1.0f - 2.0f * instabile, 0.0f, 1.0f);
        qualita_ += kQualita * ((fermo ? 0.0f : q) - qualita_);

        // --- calibrazione (disco in play): ampiezze e angolo tra i canali
        if (misura_ > 0 && !fermo) {
            sPP_ += static_cast<double>(p) * p;
            sSS_ += static_cast<double>(sGrezzo) * sGrezzo;
            sPS_ += static_cast<double>(p) * sGrezzo;
            sVel_ += vel;
            if (--misura_ == 0 && sPP_ > 0.0 && sSS_ > 0.0) {
                g_ = static_cast<float>(std::sqrt(sSS_ / sPP_));
                sinE_ = static_cast<float>(std::clamp(sPS_ / (g_ * sPP_), -0.7, 0.7));
                cosE_ = std::sqrt(1.0f - sinE_ * sinE_);
                // il disco gira in avanti ma si legge all'indietro: canali scambiati
                if (sVel_ < 0.0) {
                    scambia_ = !scambia_;
                    g_ = 1.0f / g_;  // misurato col secondario di prima: ora è il primario (l'angolo resta uguale)
                }
                calibratoLetto_.store(true);
                invertiLetto_.store(scambia_);
            }
        }

        // --- bit della posizione: un bit per ciclo, letto dal primario quando il secondario passa per lo zero
        const float soglia = ampRif_ * 0.1f;
        if (!mk2) prim_.processa(p, soglia);
        sec_.processa(mk2 ? sDecoder : s, soglia);
        int ciclo = -1;
        bool letto = false, tuttiPersi = true;
        if (prim_.scambiato) secPicco_ = std::fabs(s);  // il primario passa per lo zero: il secondario è al massimo
        if (mk2) {
            // verso dalla velocità (gli incroci dei canali grezzi sono disturbati dai salti)
            const bool avanti = vel > 0.0f ? true : vel < 0.0f ? false : avanti_;
            if (avanti != avanti_) {
                avanti_ = avanti;
                for (FlussoMk2& x : flussi_) x.validi = 0;
            }
        } else if (prim_.scambiato || sec_.scambiato) {
            bool avanti = prim_.scambiato ? (prim_.positivo != sec_.positivo) : (prim_.positivo == sec_.positivo);
            if (f.faseInvertita) avanti = !avanti;
            if (avanti != avanti_) {
                avanti_ = avanti;
                for (Lettore& x : lettori_) x.validi = 0;
            }
        }
        ++senzaBit_;
        if (mk2 && sec_.scambiato) {
            // il secondario è a un picco (derivata che scende) o a una valle: il livello di 2 campioni fa (ritardo della
            // derivata). Un salto in su o in giù rispetto ai due livelli prima dello stesso lato cambia il bit.
            // All'indietro non si sa se il salto vale col verso opposto (variante 0) o uguale ad avanti (variante 1,
            // quella del modello del test): si leggono tutte e due, vale quella che trova il codice. Avanti sono uguali.
            const bool picco = !sec_.positivo;
            const float r = grezzoS_[0];
            const float soglia2 = std::sqrt(quadS_) / (avanti_ ? 1.5f : 1.75f);
            for (int variante = 0; variante < 2; ++variante) {
                FlussoMk2& x = flussi_[(picco ? 0 : 1) + 2 * variante];
                const bool uno = variante == 0 ? picco == avanti_ : picco;
                if (!x.appena) {
                    if (x.bit != uno && r - x.r1 > soglia2 && r - x.r2 > soglia2) {
                        x.bit = uno;
                        x.appena = true;
                    } else if (x.bit == uno && r - x.r1 < -soglia2 && r - x.r2 < -soglia2) {
                        x.bit = !uno;
                        x.appena = true;
                    }
                } else {
                    x.appena = false;
                }
                x.r2 = x.r1;
                x.r1 = r;
                const Codice128 b = x.bit ? 1 : 0;
                if (avanti_) {
                    x.codice = codiceSuccessivo(x.codice, f);
                    x.flusso = (x.flusso >> 1) | (b << (f.bit - 1));
                } else {
                    x.codice = codicePrecedente(x.codice, f);
                    x.flusso = ((x.flusso << 1) & maschera128) | b;
                }
                if (x.codice == x.flusso) {
                    ++x.validi;
                } else {
                    x.codice = x.flusso;
                    x.validi = 0;
                }
            }
            const FlussoMk2* migliore = &flussi_[0];
            for (const FlussoMk2& x : flussi_) if (x.validi > migliore->validi) migliore = &x;
            tuttiPersi = migliore->validi == 0;
            if (migliore->validi > kBitValidi && tabella != nullptr) ciclo = tabella->cerca(chiave(migliore->flusso));
            letto = true;
        }
        // come xwax: la polarità invertita vale solo in avanti
        if (!mk2 && sec_.scambiato && prim_.positivo == !(f.polaritaInvertita && avanti_)) {
            // Il bit è nell'ampiezza del primario (alta = 1). Due letture: com'è (xwax: confronto con la media dei
            // picchi) e rispetto al secondario appena passato, che non porta bit. Nello scratch il segnale cresce e
            // cala con la velocità e la media resta indietro: lì la seconda continua a leggere la posizione.
            const float m = std::fabs(p);
            const float valori[2] = {m, secPicco_ > 1e-6f ? m / secPicco_ : 0.0f};
            for (int j = 0; j < 2; ++j) {
                Lettore& x = lettori_[j];
                const uint32_t bit = valori[j] > x.livello ? 1u : 0u;
                if (avanti_) {
                    x.codice = codiceSuccessivo(x.codice, f);
                    x.flusso = (x.flusso >> 1) | (bit << (f.bit - 1));
                } else {
                    x.codice = codicePrecedente(x.codice, f);
                    x.flusso = ((x.flusso << 1) & maschera) | bit;
                }
                if (x.codice == x.flusso) {
                    ++x.validi;
                } else {
                    x.codice = x.flusso;
                    x.validi = 0;
                }
                x.livello += (valori[j] - x.livello) / 48.0f;
                if (x.validi > 0) tuttiPersi = false;
                if (ciclo < 0 && x.validi > kBitValidi && tabella != nullptr) ciclo = tabella->cerca(x.flusso);
            }
            letto = true;
        }
        if (letto) {
            senzaBit_ = 0;
            if (ciclo >= 0) {
                if (!valida_) {
                    riacquisito_ = true;
                    dopoSilenzio_ = ultimoSilenzio_ > static_cast<int64_t>(0.2 * sr_);
                    ultimoSilenzio_ = 0;
                }
                valida_ = true;
                if (!varianteTrovata_.load(std::memory_order_relaxed)) varianteTrovata_.store(true);
                // all'indietro il bit nuovo entra dal fondo: il codice letto finisce (bit − 1) cicli più avanti
                posizione_ = (avanti_ ? ciclo : ciclo - (f.bit - 1)) / (f.risoluzione * giri) -
                             inizio.load(std::memory_order_relaxed);
            } else if (tuttiPersi) {
                valida_ = false;
            }
        }
        // tra un bit e l'altro la posizione avanza con la velocità; senza bit per un secondo non è più sicura
        if (valida_) posizione_ += vel / sr_;
        if (senzaBit_ > static_cast<int64_t>(sr_)) valida_ = false;
        // Disco che gira regolare (0,5…2×, avanti o indietro) per 1,5 s senza mai leggere la posizione: col disco
        // giusto la posizione si leggerebbe. All'indietro (non MK2) = cavi sinistro/destro invertiti: si scambiano;
        // altrimenti è l'altra variante dello stesso disco (Serato lato A ↔ B, Traktor MK1 ↔ MK2): si passa a quella.
        // Insieme convergono: es. MK2 coi cavi invertiti → MK1 → scambio → MK2. La variante cambia al massimo due volte
        // per partenza (andata e ritorno: col disco giusto ma i bit illeggibili il Traktor non salta di continuo tra
        // 2000 e 2500 Hz) e mai più dopo una posizione letta (fino alla scelta di un'altra famiglia).
        if (silenzio_ > static_cast<int64_t>(0.5 * sr_)) cambiVariante_ = 0;  // disco fermo o puntina alzata
        rovescio_ = !valida_ && std::fabs(vel) > 0.5f && std::fabs(vel) < 2.0f ? rovescio_ + 1 : 0;
        if (misura_ > 0) rovescio_ = 0;  // né durante Calibra
        if (rovescio_ > static_cast<int64_t>(1.5 * sr_)) {
            rovescio_ = 0;
            if (vel < 0.0f && !mk2) {
                scambia_ = !scambia_;
                g_ = 1.0f / g_;
                invertiLetto_.store(scambia_);
            } else if (gemello(t) != t && cambiVariante_ < 2 && !varianteTrovata_.load(std::memory_order_relaxed)) {
                // vale dal prossimo blocco (la tabella c'è già: impostaTipo le fa tutte e due); se intanto l'utente
                // ha scelto un altro tipo vince la sua scelta
                int atteso = t;
                if (tipo_.compare_exchange_strong(atteso, gemello(t))) {
                    ++cambiVariante_;
                    for (Lettore& x : lettori_) x.validi = 0;
                    for (FlussoMk2& x : flussi_) x.validi = 0;
                }
            }
        }

        // --- scope (un punto ogni 5 campioni: con 4 i punti cadevano sempre negli stessi 12 punti del ciclo Serato
        // a 48 kHz e l'anello sembrava tratteggiato)
        if (++scopeConta_ >= 5) {
            scopeConta_ = 0;
            const int k = scopeIndice_.load(std::memory_order_relaxed);
            const float scala = 1.0f / (ampRif_ * 1.6f);
            scope_[2 * k].store(std::clamp(p * scala, -1.0f, 1.0f), std::memory_order_relaxed);
            scope_[2 * k + 1].store(std::clamp(s * scala, -1.0f, 1.0f), std::memory_order_relaxed);
            scopeIndice_.store((k + 1) % kPuntiScope, std::memory_order_relaxed);
        }
    }
    qualitaLetta_.store(qualita_, std::memory_order_relaxed);
    velocitaLetta_.store(vel, std::memory_order_relaxed);
    posizioneLetta_.store(valida_ ? posizione_ : kNonNota, std::memory_order_relaxed);
    livello_.store(std::max(picco, livello_.load(std::memory_order_relaxed) * 0.9f), std::memory_order_relaxed);
}

}  // namespace djaaay
