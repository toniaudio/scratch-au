#include "Deck.h"

#include "Analisi.h"

#include <algorithm>
#include <cmath>

namespace djaaay {

namespace {

// Interpolazione di Hermite a 4 punti: suono pulito anche a velocità molto diverse da 1.
inline float hermite(float ym1, float y0, float y1, float y2, float t) {
    const float c1 = 0.5f * (y1 - ym1);
    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * t + c2) * t + c1) * t + y0;
}

inline void leggi(const Traccia& t, double pos, float& l, float& r) {
    const double p = std::floor(pos);
    const int64_t k = static_cast<int64_t>(p);
    const float fr = static_cast<float>(pos - p);
    l = hermite(t.campione(k - 1, 0), t.campione(k, 0), t.campione(k + 1, 0), t.campione(k + 2, 0), fr);
    r = hermite(t.campione(k - 1, 1), t.campione(k, 1), t.campione(k + 1, 1), t.campione(k + 2, 1), fr);
}

// Lettura a banda limitata (sinc a 32 punti, finestra di Kaiser), fino a 1,13× (niente cambi di filtro attorno a 1×
// col SYNC): a velocità lenta
// l'Hermite lasciava le "immagini" degli acuti sopra il suono (charleston a 16 kHz trascinato a 0,05×: ronzio metallico
// a −12 dB, misurato); così rallentando resta solo il suono che scende, scuro e pulito come un vinile vero.
// Taglio a 0,44 della frequenza del brano (~19 kHz a 44,1 kHz: −1 dB a 18 kHz, −4 a 19), immagini sotto ~−60 dB.
constexpr int kPuntiSinc = 32, kFasiSinc = 256;
struct TabellaSinc {
    float h[kFasiSinc + 1][kPuntiSinc];
    TabellaSinc() {
        const auto i0 = [](double x) {  // Bessel modificata di ordine 0 (serie)
            double somma = 1.0, termine = 1.0;
            for (int k = 1; k < 40; ++k) {
                termine *= (x / (2.0 * k)) * (x / (2.0 * k));
                somma += termine;
            }
            return somma;
        };
        const double fc = 0.44, beta = 6.5, meta = kPuntiSinc / 2;
        for (int f = 0; f <= kFasiSinc; ++f) {
            double somma = 0.0;
            double v[kPuntiSinc];
            for (int j = 0; j < kPuntiSinc; ++j) {
                const double x = j - (meta - 1) - static_cast<double>(f) / kFasiSinc;
                const double sinc = x == 0.0 ? 1.0 : std::sin(2.0 * M_PI * fc * x) / (2.0 * M_PI * fc * x);
                const double w = std::fabs(x) >= meta ? 0.0 : i0(beta * std::sqrt(1.0 - (x / meta) * (x / meta))) / i0(beta);
                v[j] = sinc * w;
                somma += v[j];
            }
            for (int j = 0; j < kPuntiSinc; ++j) h[f][j] = static_cast<float>(v[j] / somma);  // guadagno 1
        }
    }
};
const TabellaSinc kSinc;  // costruita all'avvio, mai nel thread audio

inline void leggiSinc(const Traccia& t, double pos, float& l, float& r) {
    const double p = std::floor(pos);
    const float fase = static_cast<float>(pos - p) * kFasiSinc;
    const int f = std::min(static_cast<int>(fase), kFasiSinc - 1);
    const float a = fase - static_cast<float>(f);
    const float* h0 = kSinc.h[f];
    const float* h1 = kSinc.h[f + 1];
    const int64_t inizio = static_cast<int64_t>(p) - (kPuntiSinc / 2 - 1);
    int64_t quanti = 0;
    const int16_t* q = t.pezzo(inizio, quanti);
    float sl = 0.0f, sr = 0.0f;
    if (q != nullptr && quanti >= kPuntiSinc) {
        for (int j = 0; j < kPuntiSinc; ++j) {
            const float c = h0[j] + a * (h1[j] - h0[j]);
            sl += c * static_cast<float>(q[2 * j]);
            sr += c * static_cast<float>(q[2 * j + 1]);
        }
        l = sl * (1.0f / 32768.0f);
        r = sr * (1.0f / 32768.0f);
        return;
    }
    for (int j = 0; j < kPuntiSinc; ++j) {  // inizio/fine del brano o a cavallo di due blocchi
        const float c = h0[j] + a * (h1[j] - h0[j]);
        sl += c * t.campione(inizio + j, 0);
        sr += c * t.campione(inizio + j, 1);
    }
    l = sl;
    r = sr;
}

// Lettura con anti-aliasing: oltre la velocità normale ogni campione di uscita "scavalca" più campioni del brano,
// e gli acuti si ripiegherebbero in fruscii metallici. Si fa la media dei punti scavalcati (filtro a finestra
// larga quanto il passo), fino a 8 punti. Fino a 1,13×: lettura a banda limitata (sopra).
constexpr int kMaxPunti = 8;
inline void leggiFiltrato(const Traccia& t, double pos, double passo, float& l, float& r) {
    const double ampiezza = std::fabs(passo);
    if (ampiezza <= 1.13) {  // il taglio del sinc (0,44 del brano) resta sotto metà dell'uscita fino a 1,136
        leggiSinc(t, pos, l, r);
        return;
    }
    const int n = std::min(kMaxPunti, static_cast<int>(std::ceil(ampiezza)));
    float sl = 0.0f, sr = 0.0f;
    for (int j = 0; j < n; ++j) {
        float pl, pr;
        leggi(t, pos + passo * ((j + 0.5) / n - 0.5), pl, pr);
        sl += pl;
        sr += pr;
    }
    l = sl / static_cast<float>(n);
    r = sr / static_cast<float>(n);
}

}  // namespace

Deck::Deck() = default;

Deck::~Deck() {
    Traccia::rilascia(traccia_);
    delete griglia_;
    ComandoDeck c;
    while (comandi_.ricevi(c)) {
        Traccia::rilascia(c.traccia);
        delete c.griglia;
    }
    raccogliTracceVecchie();
}

void Deck::prepara(double sampleRateUscita) {
    srUscita_ = sampleRateUscita;
    base_ = traccia_ ? traccia_->sampleRate / srUscita_ : 1.0;
    segui_ = std::exp(-1.0 / (0.002 * srUscita_));
    ritardoTocco_ = 0.006 * srUscita_;
    keylock_.prepara(srUscita_);
    ritardoKey_ = keylock_.ritardo();
    for (auto* v : {&kInL_, &kInR_, &kOutL_, &kOutR_, &kPeso_, &inv_}) v->assign(kMaxBlocco, 0.0f);
    coeffPesoKey_ = static_cast<float>(std::exp(-1.0 / (0.01 * srUscita_)));
    coeffDvs_ = std::exp(-1.0 / (0.05 * srUscita_));
    keylockAcceso_ = false;
    pesoKey_ = 0.0f;
}

void Deck::carica(Traccia* t) {
    ComandoDeck c;
    c.tipo = ComandoDeck::Carica;
    c.traccia = t;
    if (!invia(c)) Traccia::rilascia(t);
}

void Deck::impostaGriglia(Griglia* g) {
    ComandoDeck c;
    c.tipo = ComandoDeck::Griglia;
    c.griglia = g;
    if (!invia(c)) delete g;
}

void Deck::raccogliTracceVecchie() {
    Traccia* t = nullptr;
    while (daLiberare_.ricevi(t)) Traccia::rilascia(t);
    Griglia* g = nullptr;
    while (grigliaDaLiberare_.ricevi(g)) delete g;
}

// ---------------------------------------------------------------------------------------------------------------
// SYNC (thread audio)

double Deck::battutaQui() const { return griglia_->battutaA(pos_ / traccia_->sampleRate); }

double Deck::durataBattutaQui() const { return griglia_->durataA(pos_ / traccia_->sampleRate); }

double Deck::durataMediaQui() const { return griglia_->durataMediaA(pos_ / traccia_->sampleRate); }

double Deck::rapportoBase() const {
    if (rapportoDvs_ > 0.0 && tempoVinile.load(std::memory_order_relaxed)) return rapportoDvs_;
    return rapportoBase_ > 0.0 ? rapportoBase_ : 1.0 + static_cast<double>(pitch.load(std::memory_order_relaxed));
}

double Deck::rapportoMotore() const {
    return rapportoSincro_ > 0.0 ? rapportoSincro_ : 1.0 + static_cast<double>(pitch.load(std::memory_order_relaxed));
}

bool Deck::loopCorto() const {
    if (!loop_ || griglia_ == nullptr || traccia_ == nullptr) return false;
    const double sr = traccia_->sampleRate;
    return griglia_->battutaA(loopFine_ / sr) - griglia_->battutaA(loopInizio_ / sr) < 0.95;
}

void Deck::spostaDiBattute(double battute) {
    const double sr = traccia_->sampleRate;
    const double qui = griglia_->battutaA(pos_ / sr);
    salta(griglia_->tempoDi(qui + battute) * sr);
}

// Colpo vero vicino (vedi attaccoKick, Analisi.cpp): il loop riparte con tutto il colpo
double Deck::attaccoVicino(double pos) const { return traccia_ ? attaccoKick(*traccia_, pos) : -1.0; }

// La lettura anticipata del keylock (da qui a qui + ritardo) passa la fine del loop: è quella che fa il giro
bool Deck::loopToccaAnticipo() const {
    if (!loop_ || !keylockAcceso_ || vel_ <= 0.0) return false;
    return pos_ < loopFine_ && pos_ + ritardoKey_ * vel_ >= loopFine_;
}

void Deck::salta(double nuovaPos, bool perKeylock) {
    if (perKeylock) finitoDvs_ = false;  // hot cue, CUE, caricamento…: si riparte da lì
    if (nuovaPos == pos_) return;
    if (perKeylock) {
        attesaKey_ = keylock_.riscaldamento();
        ++salti_;
    }
    const double delta = nuovaPos - pos_;
    posVecchia_ = pos_;
    sfumaRestanti_ = sfumaTot_ = kSfuma;
    pos_ = nuovaPos;
    // se il dito è sul disco, il suo riferimento si sposta insieme alla puntina
    toccoAncora_ += delta;
    toccoBersaglio_ += delta;
    toccoUltimo_ += delta;
    toccoGrezzo_ += delta;
    toccoLento1_ += delta;
    toccoLento2_ += delta;
}

void Deck::fermaSfumando(double dove) {
    fermaDove_ = dove;
    fermaRestanti_ = std::max(1, static_cast<int>(0.008 * srUscita_));  // 8 ms
}

void Deck::completaFerma(bool zittisci) {
    fermaRestanti_ = 0;
    motore_ = scivola_ = false;
    vel_ = 0.0;
    salta(fermaDove_);
    if (zittisci) inviluppo_ = 0.0f;  // ripartendo risale in 1 ms
}

bool Deck::muto() const {
    return std::fabs(vel_) < 0.03 * base_ && !tocco_ && !scivola_ && !dvs.load(std::memory_order_relaxed);
}

void Deck::tornaDallOmbra() {
    inOmbra_ = ombraDvs_ = false;
    const double fine = traccia_ ? static_cast<double>(traccia_->lunghezza()) : ombra_;
    salta(std::min(ombra_, fine));
    sfumaRestanti_ = sfumaTot_ = static_cast<int>(0.025 * srUscita_);  // rientro dello SLIP: incrocio di 25 ms, non uno stacco
    scivola_ = false;
    vel_ = motore_ ? base_ * rapportoMotore() : 0.0;
}

void Deck::applica(const ComandoDeck& c) {
    // un comando durante la sfumata: prima ci si ferma davvero; Play subito dopo = si riparte dal punto con la
    // dissolvenza del salto (senza azzerare il volume); tasti lasciati, griglia, cue, SYNC: la sfumata continua
    if (fermaRestanti_ > 0 && c.tipo != ComandoDeck::CueSu && c.tipo != ComandoDeck::HotCueSu &&
        c.tipo != ComandoDeck::Griglia && c.tipo != ComandoDeck::Allinea && c.tipo != ComandoDeck::ImpostaCue)
        completaFerma(c.tipo != ComandoDeck::Play && c.tipo != ComandoDeck::PlayPausa);
    const double sr = traccia_ ? traccia_->sampleRate : srUscita_;
    switch (c.tipo) {
        case ComandoDeck::Carica:
            if (traccia_ && !daLiberare_.inviaSenzaLock(traccia_)) {
                // coda piena: meglio perdere memoria che liberarla nel thread audio
            }
            traccia_ = c.traccia;
            agganciatoDvs_ = false;  // in assoluta il brano nuovo va dove dice il vinile
            base_ = traccia_ ? traccia_->sampleRate / srUscita_ : 1.0;
            // la griglia era del brano vecchio: arriva quella nuova
            if (griglia_ && !grigliaDaLiberare_.inviaSenzaLock(griglia_)) {
            }
            griglia_ = nullptr;
            pos_ = 0.0;
            vel_ = 0.0;
            motore_ = anteprimaCue_ = scivola_ = tocco_ = loop_ = inOmbra_ = false;
            cue_ = 0.0;
            cueToccato_ = false;
            sfumaRestanti_ = 0;
            break;
        case ComandoDeck::Play:
            anteprimaCue_ = false;
            motore_ = c.a > 0.5;
            break;
        case ComandoDeck::PlayPausa:
            if (anteprimaCue_) {
                // Play mentre si tiene CUE: si continua a suonare anche dopo aver lasciato CUE
                anteprimaCue_ = false;
                motore_ = true;
            } else {
                motore_ = !motore_;
            }
            break;
        case ComandoDeck::CueGiu:
            inOmbra_ = false;
            cueToccato_ = true;
            if (motore_ && !anteprimaCue_) {
                // in play: torna al cue e si ferma
                fermaSfumando(cue_);
            } else if (!motore_) {
                // da fermo: qui c'è il nuovo cue (con QUANTIZE sul mezzo colpo più vicino); tenendo premuto si ascolta
                if (c.a > 0.5 && griglia_ != nullptr && traccia_ != nullptr)
                    salta(std::clamp(griglia_->tempoDi(0.5 * std::round(2.0 * griglia_->battutaA(pos_ / sr))) * sr, 0.0,
                                     static_cast<double>(traccia_->lunghezza())));
                cue_ = ritorno_ = pos_;
                anteprimaCue_ = true;
                anteprimaDa_ = -1;
                if (muto()) inviluppo_ = 0.0f;  // parte dal silenzio: sale in 1 ms
                motore_ = true;
                scivola_ = false;
                vel_ = base_ * rapportoMotore();
            }
            break;
        case ComandoDeck::CueSu:
        case ComandoDeck::HotCueSu:
            // lasciato il tasto che tiene l'ascolto (CUE = −1, o l'hot cue `b`): si torna al punto e ci si ferma
            if (anteprimaCue_ && anteprimaDa_ == (c.tipo == ComandoDeck::CueSu ? -1 : static_cast<int>(c.b))) {
                anteprimaCue_ = false;
                if (dvs.load(std::memory_order_relaxed)) break;  // DVS acceso intanto: comanda il vinile, niente salto
                fermaSfumando(ritorno_);
            }
            break;
        case ComandoDeck::HotCueGiu:
            inOmbra_ = false;
            salta(c.a * sr);
            if (!motore_ || anteprimaCue_) {
                // da fermo (o mentre si tiene un altro cue): suona finché è tenuto; Play intanto = continua
                ritorno_ = pos_;
                if (!motore_ && muto()) inviluppo_ = 0.0f;  // parte dal silenzio: sale in 1 ms
                anteprimaCue_ = true;
                anteprimaDa_ = static_cast<int>(c.b);
                motore_ = true;
                scivola_ = false;
                vel_ = base_ * rapportoMotore();
            }
            break;
        case ComandoDeck::Vai:
            inOmbra_ = false;
            if (c.b > 0.5 && griglia_ != nullptr) {
                // QUANTIZE in play: si arriva sul punto di griglia di `a` (mezzo colpo) con lo stesso scarto che ha la
                // puntina adesso (calcolato qui, nel blocco del salto). Cue su un colpo intero: scarto contato dai colpi,
                // il ritmo non si sposta mai; cue a metà colpo: contato dai mezzi colpi.
                const double x = griglia_->battutaA(pos_ / sr);
                const double arrivo = 0.5 * std::round(2.0 * griglia_->battutaA(c.a));
                const double passo = arrivo == std::floor(arrivo) ? 1.0 : 0.5;
                salta(griglia_->tempoDi(arrivo + x - passo * std::round(x / passo)) * sr);
            } else {
                salta(c.a * sr);
            }
            break;
        case ComandoDeck::ToccoInizio:
            // solo in play: a deck fermo il dito serve a cercare il punto di partenza e lì deve restare
            if (slip.load(std::memory_order_relaxed) && !dvs.load(std::memory_order_relaxed) && !inOmbra_ && motore_ &&
                !anteprimaCue_) {
                inOmbra_ = true;
                ombraDvs_ = false;
                ombra_ = pos_;
            }
            tocco_ = true;
            scivola_ = false;
            toccoAncora_ = toccoBersaglio_ = toccoUltimo_ = toccoGrezzo_ = toccoLento1_ = toccoLento2_ = pos_;
            toccoVelBersaglio_ = toccoVelDito_ = toccoPicco_ = toccoIstPrima_ = 0.0;
            campioniDaGrezzo_ = 0.0;
            campioniDaUltimoTocco_ = 0.0;
            intervalloTocco_ = 0.0;
            break;
        case ComandoDeck::ToccoSposta:
            if (tocco_) {
                // Il bersaglio va dall'ultima posizione raggiunta a quella nuova del dito nel tempo tipico tra due
                // tocchi: movimento fluido, e quando il dito si ferma il disco si ferma lì (niente "sbandate").
                const double nuovo = toccoAncora_ + c.a * sr;
                {
                    // velocità del dito su ~40 ms, contando anche i fotogrammi senza movimento (a dito lento lo schermo
                    // dà un pixel ogni tanto): decide quanto lisciare
                    const double dt = std::clamp(campioniDaGrezzo_, 1.0, 0.15 * srUscita_);
                    const double a = 1.0 - std::exp(-dt / (0.04 * srUscita_));
                    toccoVelDito_ += a * ((nuovo - toccoGrezzo_) / dt - toccoVelDito_);
                    // il valore più alto degli ultimi ~0,5 s: nei cambi di verso dello scratch niente lisciatura
                    // ...e sale subito con la velocità del tocco (dopo una sosta divisa per l'intervallo tipico, non per
                    // la pausa): uno scratch che parte da fermo non passa dal filtro lento (ritardo e velocità oltre il dito)
                    const double ist = std::fabs(nuovo - toccoGrezzo_) / std::min(dt, std::max(intervalloTocco_, 0.004 * srUscita_));
                    // due tocchi veloci di fila (oltre 0,6×: il rumore di un pixel arriva a ~0,5×)
                    const double veloce = std::min(ist, toccoIstPrima_) > 0.6 * base_ ? std::min(ist, toccoIstPrima_) : 0.0;
                    toccoPicco_ = std::max({std::fabs(toccoVelDito_), veloce, toccoPicco_ * std::exp(-dt / (0.5 * srUscita_))});
                    toccoIstPrima_ = ist;
                    toccoGrezzo_ = nuovo;
                    campioniDaGrezzo_ = 0.0;
                }
                const double tra = std::min(campioniDaUltimoTocco_, 0.03 * srUscita_);  // pause lunghe non contano
                if (tra > 0.0) intervalloTocco_ = intervalloTocco_ > 0.0 ? 0.7 * intervalloTocco_ + 0.3 * tra : tra;
                // 1,6 × l'intervallo: il bersaglio non arriva prima del tocco dopo (fermarsi e ripartire a ogni
                // tocco faceva tremare il suono, misurato ±7%); ~4 ms di ritardo in più
                const double durata = 1.6 * (intervalloTocco_ > 0.0 ? intervalloTocco_ : 0.008 * srUscita_);
                toccoUltimo_ = nuovo;
                toccoVelBersaglio_ = std::clamp((nuovo - toccoBersaglio_) / durata, -40.0 * base_, 40.0 * base_);
                campioniDaUltimoTocco_ = 0.0;
            }
            break;
        case ComandoDeck::ToccoFine:
            if (tocco_) {
                tocco_ = false;
                scivola_ = true;
                if (inOmbra_) tornaDallOmbra();  // col loop acceso l'ombra ha girato nel loop: si resta nel loop
            }
            break;
        case ComandoDeck::ImpostaCue:
            cue_ = c.a * sr;
            break;
        case ComandoDeck::Loop: {
            // il keylock legge in anticipo: riparte solo se la lettura anticipata ha già passato la fine del loop
            // vecchio (girando nel loop) o di quello nuovo; altrimenti niente cambia per lui (niente buco)
            const bool attraversa = loopToccaAnticipo();
            loop_ = c.b > c.a;
            loopInizio_ = c.a * sr;
            loopFine_ = c.b * sr;
            if (loop_ && c.aggancia) {
                // l'inizio va sul colpo vero vicino alla griglia (il loop riparte col colpo intero) e la fine si
                // sposta esattamente come l'inizio: la lunghezza resta quella giusta in battute, a ogni giro il ritmo
                // non scivola. Se lì non c'è un colpo netto si resta sulla griglia.
                const double a = attaccoVicino(loopInizio_);
                if (a >= 0.0) {
                    loopFine_ += a - loopInizio_;
                    loopInizio_ = a;
                }
            }
            loopInizioLetto_.store(loop_ ? loopInizio_ / sr : 0.0, std::memory_order_relaxed);
            loopFineLetto_.store(loop_ ? loopFine_ / sr : 0.0, std::memory_order_relaxed);
            // loop accorciato (frecce) mentre si è già oltre la nuova fine: si rientra nel loop allo stesso punto della battuta
            if (loop_ && pos_ >= loopFine_ && pos_ >= loopInizio_) {
                const double lunghezza = loopFine_ - loopInizio_;
                salta(loopInizio_ + std::fmod(pos_ - loopInizio_, lunghezza));
            }
            if (loop_ && inOmbra_ && ombra_ >= loopFine_ && ombra_ >= loopInizio_)
                ombra_ = loopInizio_ + std::fmod(ombra_ - loopInizio_, loopFine_ - loopInizio_);
            if (attraversa || loopToccaAnticipo()) attesaKey_ = keylock_.riscaldamento();
            break;
        }
        case ComandoDeck::Allinea:
            allinea_ = true;  // SYNC: kick sopra quelli della guida (tocco su SYNC già acceso)
            break;
        case ComandoDeck::Griglia:
            if (griglia_ && !grigliaDaLiberare_.inviaSenzaLock(griglia_)) {
                // coda piena: meglio perdere memoria che liberarla nel thread audio
            }
            // auto cue: la prima griglia del brano appena caricato, deck fermo e mai mosso → cue sulla prima battuta
            if (griglia_ == nullptr && c.griglia != nullptr && traccia_ != nullptr && !motore_ && !tocco_ && !cueToccato_ &&
                !dvs.load(std::memory_order_relaxed) &&
                pos_ == 0.0 && cue_ == 0.0) {
                const double t = c.griglia->tempoDi(std::ceil(c.griglia->battutaA(0.0) - 1e-9)) * sr;
                if (t > 0.0 && t < static_cast<double>(traccia_->lunghezza())) {
                    cue_ = t;
                    salta(t);
                }
            }
            griglia_ = c.griglia;
            if (sincroPrima_) allinea_ = true;  // brano nuovo con SYNC acceso: è un aggancio (si allinea al Play)
            break;
    }
}

void Deck::render(float* l, float* r, int frame, const float* velocitaTimecode) {
    ComandoDeck c;
    while (comandi_.ricevi(c)) applica(c);
    const float* tc = dvs.load(std::memory_order_relaxed) ? velocitaTimecode : nullptr;
    for (int fatti = 0; fatti < frame; fatti += kMaxBlocco)
        renderBlocco(l + fatti, r + fatti, std::min(kMaxBlocco, frame - fatti), tc ? tc + fatti : nullptr);
    correzioneDvs_ = 0.0;  // vale solo per il blocco dopo la lettura della posizione
    if (!tc) agganciatoDvs_ = finitoDvs_ = false;
}

void Deck::dvsPosizione(double secondi, bool assoluta, bool riacquisito, bool dopoSilenzio, bool protezione) {
    if (traccia_ == nullptr || !dvs.load(std::memory_order_relaxed)) {
        agganciatoDvs_ = false;
        return;
    }
    const double sr = traccia_->sampleRate;
    const bool app = !tempoVinile.load(std::memory_order_relaxed);
    const double vinileVero = secondi * sr;
    const double diff = std::fabs(vinileVero - pos_);
    const bool nuovo = !agganciatoDvs_ || tracciaDvs_ != traccia_;
    // tempo dell'app: il deck segue gli spostamenti del vinile moltiplicati per il tempo del deck (pitch o SYNC)
    vinileApp_ = nuovo ? vinileVero : vinileApp_ + (vinileVero - vinilePrima_) * (app ? rapportoMotore() : 1.0);
    vinilePrima_ = vinileVero;
    const double vinile = app ? vinileApp_ : vinileVero;
    if (riacquisito && dopoSilenzio && ombraDvs_) inOmbra_ = ombraDvs_ = false;  // puntina alzata: niente SLIP
    // assoluta senza protezione col tempo del vinile: il brano va sempre dove dice il vinile, lo SLIP non ha senso
    senzaSlipDvs_ = assoluta && !protezione && !app;
    // puntina appoggiata (o DVS appena acceso, brano appena caricato): si va dove dice il vinile; con la protezione i
    // salti della puntina mentre suona si ignorano
    // brano finito: la puntina alzata e rimessa giù lo fa ripartire (in relativa da 0:00)
    if (finitoDvs_ && riacquisito && dopoSilenzio) {
        if (!assoluta) salta(0.0);
        finitoDvs_ = false;
    }
    // (al tempo dell'app il deck si stacca piano dal vinile: in assoluta conta solo dove si appoggia la puntina)
    // (brano finito: solo la puntina rimessa giù, già gestita sopra, lo sblocca)
    if (assoluta && !finitoDvs_ &&
        (nuovo || (riacquisito && (dopoSilenzio || !protezione)) || (!protezione && !app && diff > 0.25 * sr))) {
        if (diff > 0.02 * sr && (pos_ < static_cast<double>(traccia_->lunghezza()) || vinileVero < pos_)) salta(vinileVero);
        scartoDvs_ = vinileVero - vinile;  // si segue il vinile vero (anche se il salto non c'è stato)
    } else if (nuovo || (riacquisito && dopoSilenzio) || loop_ || salti_ != saltiDvs_ ||
               std::fabs(vinile + scartoDvs_ - pos_) > 0.25 * sr) {
        scartoDvs_ = pos_ - vinile;  // hot cue, loop, salto della puntina: si continua a seguire da qui
    }
    if (nuovo || salti_ != saltiDvs_) erroreDvs_ = 0.0;
    agganciatoDvs_ = true;
    tracciaDvs_ = traccia_;
    saltiDvs_ = salti_;
    // L'ingresso arriva a pacchetti (fino a 20 ms): lo scarto misurato blocco per blocco balla di quel tanto anche
    // col vinile fermo a velocità 1. Lo si liscia su ~0,1 s e si recupera in ~0,15 s, al massimo il 3% di velocità:
    // la deriva vera (scratch) sparisce, il tono non vibra. A fine brano niente da correggere.
    const double errore = vinile + scartoDvs_ - pos_;
    erroreDvs_ += (errore - erroreDvs_) * std::min(1.0, kMaxBlocco / (0.1 * srUscita_));
    const double limite = 0.03 * base_;
    const bool allaFine = pos_ >= static_cast<double>(traccia_->lunghezza()) && errore > 0.0;
    correzioneDvs_ = loop_ || allaFine ? 0.0 : std::clamp(erroreDvs_ / (0.15 * srUscita_), -limite, limite);
}

void Deck::renderBlocco(float* l, float* r, int frame, const float* timecode) {
    if (traccia_ == nullptr) {
        std::fill(l, l + frame, 0.0f);
        std::fill(r, r + frame, 0.0f);
        velocitaLetta_.store(0.0f, std::memory_order_relaxed);
        anteprimaLetta_.store(false, std::memory_order_relaxed);
        return;
    }

    const Traccia& t = *traccia_;
    const double fine = static_cast<double>(t.lunghezza());
    // SYNC appena acceso: si allinea subito la fase
    const bool sincroOra = sincro.load(std::memory_order_relaxed);
    if (sincroOra && !sincroPrima_) allinea_ = true;
    sincroPrima_ = sincroOra;
    if (!sincroOra) rapportoSincro_ = rapportoBase_ = 0.0;
    const double velNormale = base_ * rapportoMotore();
    pitchEffettivo_.store(static_cast<float>(rapportoBase() - 1.0), std::memory_order_relaxed);

    // Frizione 0 → costante di tempo 0,6 s (scivola), 1 → 20 ms (riparte subito)
    const double f = std::clamp(static_cast<double>(frizione.load(std::memory_order_relaxed)), 0.0, 1.0);
    const double tauFrizione = 0.6 * std::pow(0.02 / 0.6, f);
    const double coeffFrizione = std::exp(-1.0 / (tauFrizione * srUscita_));
    const double coeffPitch = std::exp(-1.0 / (0.03 * srUscita_));
    const double avvio = avvioSecondi.load(std::memory_order_relaxed);
    const double frenata = frenataSecondi.load(std::memory_order_relaxed);
    const double passoAvvio = avvio > 0.0 ? base_ / (avvio * srUscita_) : 1e9;
    const double passoFrenata = frenata > 0.0 ? base_ / (frenata * srUscita_) : 1e9;
    const double soglia = 0.03 * base_;  // sotto questa velocità il suono sfuma (disco quasi fermo)

    const bool slipOra = slip.load(std::memory_order_relaxed);
    if (inOmbra_ && (!slipOra || (ombraDvs_ != (timecode != nullptr)))) inOmbra_ = ombraDvs_ = false;  // SLIP spento: si resta qui
    // DVS: al tempo dell'app il vinile a 0% vale la velocità del deck (pitch / SYNC)
    const bool tempoVinileOra = tempoVinile.load(std::memory_order_relaxed);
    if (tempoVinileOra != tempoVinilePrima_) agganciatoDvs_ = false;  // opzione cambiata: si riaggancia da capo
    tempoVinilePrima_ = tempoVinileOra;
    const double velVinile = base_ * (tempoVinileOra ? 1.0 : rapportoMotore());
    const double soglieSlip = 0.2 * srUscita_;

    const bool vuoleKey = keylock.load(std::memory_order_relaxed);
    if (vuoleKey != keylockAcceso_) {
        keylockAcceso_ = vuoleKey;
        if (vuoleKey) {
            keylock_.azzera();
            caldoKey_ = 0;
            anticipoKey_ = ritardoKey_ * vel_;
            std::fill(std::begin(frameKey_), std::end(frameKey_), 0);
        }
    }

    double sommaVelKey = 0.0;
    for (int i = 0; i < frame; ++i) {
        // --- velocità del disco (il motore può spegnersi a metà blocco, a fine brano)
        const double velMotore = motore_ ? velNormale : 0.0;
        if (timecode) {
            // DVS: il disco va come il vinile (il pitch del deck non conta: lo dà il giradischi)
            // a brano finito il deck resta fermo alla fine anche se il vinile gira
            const double v = timecode[i];
            vel_ = finitoDvs_ ? 0.0 : v * velVinile + correzioneDvs_;
            velDvs_ = vel_ + (velDvs_ - vel_) * coeffDvs_;
            // SLIP: il vinile che gira regolare da 0,2 s e poi cambia velocità di colpo (mano sul disco) apre l'ombra,
            // che scorre alla velocità di prima; tornato alla velocità di prima per 20 ms si rientra (incrocio 25 ms)
            tcLento_ = v + (tcLento_ - v) * coeffDvs_;
            const bool regolare = tcLento_ > 0.5 && std::fabs(v - tcLento_) < 0.05 * tcLento_;
            if (inOmbra_) {
                // rientro appena il disco torna alla velocità di prima (20 ms, senza aspettare la media lenta)
                const bool comePrima = std::fabs(v - rifSlip_) < 0.05 * rifSlip_;
                regolareDvs_ = comePrima ? regolareDvs_ + 1.0 : 0.0;
                // regolare a un'altra velocità (45 giri, pitch del giradischi) o fermo per 1,5 s: l'ombra si chiude
                // e si resta qui (niente salto molto più tardi)
                altroDvs_ = !comePrima && (regolare || std::fabs(tcLento_) < 0.05) ? altroDvs_ + 1.0 : 0.0;
                if (regolareDvs_ > 0.02 * srUscita_) {
                    const double v0 = vel_;  // il salto parte alla velocità del vinile (anche a deck non in Play)
                    tornaDallOmbra();
                    vel_ = v0;
                    regolareDvs_ = soglieSlip;  // la velocità di riferimento resta: si può riprendere a scratchare subito
                } else if (altroDvs_ > 1.5 * srUscita_) {
                    inOmbra_ = ombraDvs_ = false;
                    regolareDvs_ = 0.0;
                }
            } else {
                if (regolareDvs_ >= soglieSlip && std::fabs(v - rifSlip_) > 0.15 * rifSlip_) {
                    if (slipOra && !finitoDvs_ && !senzaSlipDvs_) {
                        inOmbra_ = ombraDvs_ = true;
                        altroDvs_ = 0.0;
                        ombra_ = pos_;
                    }
                    regolareDvs_ = 0.0;
                } else if (regolare) {
                    regolareDvs_ += 1.0;
                    if (regolareDvs_ < soglieSlip) rifSlip_ = tcLento_;
                    else rifSlip_ += (tcLento_ - rifSlip_) * (1.0 - coeffDvs_) * 0.1;  // il giradischi può cambiare pitch
                } else if (regolareDvs_ < soglieSlip) {
                    regolareDvs_ = 0.0;
                }
            }
        } else if (tocco_) {
            campioniDaUltimoTocco_ += 1.0;
            campioniDaGrezzo_ += 1.0;
            if (toccoVelBersaglio_ != 0.0) {
                toccoBersaglio_ += toccoVelBersaglio_;
                // arrivato alla posizione del dito: si ferma lì
                if ((toccoVelBersaglio_ > 0.0) == (toccoBersaglio_ >= toccoUltimo_)) {
                    toccoBersaglio_ = toccoUltimo_;
                    toccoVelBersaglio_ = 0.0;
                }
            }
            // Dito lento: lo schermo dà la posizione a scatti di pixel col suo rumore (a 0,1× circa mezzo pixel per
            // fotogramma) e il suono tremava del 15–50% (simulato). Sotto ~1,2× il bersaglio passa per due filtri che
            // lisciano tanto più quanto il dito è lento (taglio 2 Hz da fermo, ~20 Hz a 1×, oltre 1,2× niente):
            // tremolio ~7%; scratch veloci invariati; avanti-indietro lento (0,3×) ~40 ms di ritardo in più
            const double lento = toccoPicco_ / base_;
            if (lento > 1.2) {
                toccoLento1_ = toccoLento2_ = toccoBersaglio_;
            } else {
                const double kLento = 1.0 - std::exp(-2.0 * M_PI * (2.0 + 15.0 * lento) / (1.0 - lento / 1.2) / srUscita_);
                toccoLento1_ += kLento * (toccoBersaglio_ - toccoLento1_);
                toccoLento2_ += kLento * (toccoLento1_ - toccoLento2_);
            }
            const double bersaglio = toccoLento2_;
            const double desiderata =
                std::clamp((bersaglio - pos_) / ritardoTocco_, -40.0 * base_, 40.0 * base_);
            vel_ = desiderata + (vel_ - desiderata) * segui_;
        } else if (scivola_) {
            vel_ = velMotore + (vel_ - velMotore) * coeffFrizione;
            if (std::fabs(vel_ - velMotore) < 1e-3 * base_) {
                vel_ = velMotore;
                scivola_ = false;
            }
        } else if (vel_ != velMotore) {
            const double diff = velMotore - vel_;
            if (motore_ && vel_ > 0.0 && std::fabs(diff) < 0.1 * base_) {
                vel_ = velMotore + (vel_ - velMotore) * coeffPitch;  // ritocco del pitch
                if (std::fabs(vel_ - velMotore) < 1e-6 * base_) vel_ = velMotore;
            } else {
                const double passo = motore_ ? passoAvvio : passoFrenata;
                vel_ += std::clamp(diff, -passo, passo);
            }
        }

        // --- lettura con interpolazione (e dissolvenza se la puntina è appena saltata)
        // vel_ = frame del brano per frame di uscita: oltre 1 gli acuti del brano superano la metà della frequenza di uscita
        const double passo = vel_;
        float sl, sr;
        leggiFiltrato(t, pos_, passo, sl, sr);
        if (sfumaRestanti_ > 0) {
            float vl, vr;
            leggiFiltrato(t, posVecchia_, passo, vl, vr);
            const float w = static_cast<float>(sfumaRestanti_) / static_cast<float>(sfumaTot_);
            if (sfumaTot_ > kSfuma) {  // incrocio lungo tra punti diversi del brano: a potenza costante (niente buco)
                const float a = std::sqrt(w), b = std::sqrt(1.0f - w);
                sl = sl * b + vl * a;
                sr = sr * b + vr * a;
            } else {
                sl += (vl - sl) * w;
                sr += (vr - sr) * w;
            }
            posVecchia_ += vel_;
            --sfumaRestanti_;
        }
        const double av = std::fabs(vel_);
        if (av < soglia) {
            const float g = static_cast<float>(av / soglia);
            sl *= g * g;
            sr *= g * g;
        }
        l[i] = sl;
        r[i] = sr;
        if (fermaRestanti_ > 0) {
            inviluppo_ = std::min(inviluppo_, static_cast<float>(fermaRestanti_) / (0.008f * static_cast<float>(srUscita_)));
        } else if (inviluppo_ < 1.0f && (motore_ || tocco_ || scivola_ || timecode)) {
            inviluppo_ = std::min(1.0f, inviluppo_ + 1.0f / (0.001f * static_cast<float>(srUscita_)));
        }
        inv_[i] = inviluppo_;

        if (keylockAcceso_) {
            // dove sarà la puntina tra "ritardo" campioni (anche facendo il giro del loop); col DVS dalla velocità
            // lisciata del vinile, altrimenti il tremolio del timecode farebbe ballare la lettura anticipata
            const double velLettura = timecode ? velDvs_ : vel_;
            // l'anticipo segue la velocità piano (max 2%): se saltasse col pitch, il keylock leggerebbe di colpo più
            // in fretta e il tono sbanderebbe. Quando il keylock non si sente segue subito (dopo scratch, avvii…)
            const double primaAnticipo = anticipoKey_;
            const double maxd = 0.02 * base_;
            const double bersaglio = ritardoKey_ * velLettura;
            anticipoKey_ = pesoKey_ < 0.01f ? bersaglio : anticipoKey_ + std::clamp(bersaglio - anticipoKey_, -maxd, maxd);
            sommaVelKey += velLettura + std::clamp(anticipoKey_ - primaAnticipo, -maxd, maxd);  // a cui legge davvero
            double avanti = pos_ + anticipoKey_;
            if (loop_ && vel_ > 0.0 && pos_ < loopFine_ && avanti >= loopFine_)
                avanti = loopInizio_ + std::fmod(avanti - loopInizio_, loopFine_ - loopInizio_);
            leggiFiltrato(t, avanti, passo, kInL_[i], kInR_[i]);
            // keylock solo a velocità di motore (col DVS: vinile che gira regolare, in avanti): durante scratch,
            // frenate e avvii si sente il disco "vero". Col DVS un po' di tolleranza in più una volta agganciato.
            const bool regolare =
                timecode ? velDvs_ > 0.3 * base_ && std::fabs(vel_ - velDvs_) < (pesoKey_ > 0.5f ? 0.05 : 0.02) * base_
                         // pitch che si sposta (anche dal SYNC): resta col keylock, il tono segue la velocità vera
                         : motore_ && !tocco_ && !scivola_ && vel_ > 0.0 && std::fabs(vel_ - velMotore) < 0.1 * base_;
            const bool usa = caldoKey_ + i >= keylock_.riscaldamento() && attesaKey_ <= 0 && regolare;
            pesoKey_ = (usa ? 1.0f : 0.0f) + (pesoKey_ - (usa ? 1.0f : 0.0f)) * coeffPesoKey_;
            kPeso_[i] = pesoKey_;
            if (attesaKey_ > 0) --attesaKey_;
        }

        // --- avanzamento; il loop vale nei due sensi, solo per chi ci sta dentro
        const double prima = pos_;
        const double primaOmbra = ombra_;
        pos_ += vel_;
        if (inOmbra_) ombra_ += timecode ? rifSlip_ * velVinile : velMotore;
        if (loop_) {
            const double lunghezza = loopFine_ - loopInizio_;
            // SLIP: anche il brano "sotto" gira nel loop (la velocità di motore non è mai all'indietro)
            if (inOmbra_ && primaOmbra >= loopInizio_ && primaOmbra < loopFine_ && ombra_ >= loopFine_) ombra_ -= lunghezza;
            if (vel_ > 0.0 && prima < loopFine_ && pos_ >= loopFine_ && prima >= loopInizio_) {
                salta(pos_ - lunghezza, false);  // anche scratchando il dito resta agganciato
            } else if (vel_ < 0.0 && prima >= loopInizio_ && pos_ < loopInizio_ && prima <= loopFine_) {
                salta(pos_ + lunghezza, false);
            }
        }
        if (pos_ >= fine) {
            pos_ = fine;
            if (timecode && vel_ > 0.0 && !tocco_) {
                // DVS: torna a 0:00 e resta fermo col vinile che gira finché la puntina non viene rimessa giù (16/12)
                inOmbra_ = ombraDvs_ = false;
                salta(0.0);
                finitoDvs_ = true;
            }
            if (!tocco_ && !timecode) {
                // brano finito suonando: torna all'inizio del brano (0:00) e resta fermo lì (scelta dell'utente 15/12)
                const bool suonava = motore_ || vel_ > 0.0;
                motore_ = anteprimaCue_ = scivola_ = false;
                vel_ = 0.0;
                if (suonava) {
                    inOmbra_ = false;
                    fermaRestanti_ = 0;
                    salta(0.0);
                }
            }
        } else if (pos_ < -60.0 * t.sampleRate) {
            pos_ = -60.0 * t.sampleRate;
        }
        if (fermaRestanti_ > 0 && --fermaRestanti_ == 0) completaFerma();
    }

    if (keylockAcceso_) {
        // il tono si corregge con la velocità a cui è stato letto il pezzo che esce ora (letto `ritardo` campioni fa):
        // con quella di adesso, a ogni cambio di pitch il tono sbanderebbe per un attimo
        velKey_[testaKey_] = sommaVelKey / frame;
        frameKey_[testaKey_] = frame;
        // media pesata sui blocchi letti tra `da` e `a` campioni fa (misurato: il tono più fermo ai cambi di pitch)
        const int da = static_cast<int>(0.3 * ritardoKey_), a = static_cast<int>(0.8 * ritardoKey_);
        double somma = 0.0, peso = 0.0;
        for (int k = 0, fatti = 0; k < kStoriaKey && fatti < a; ++k) {
            const int j = (testaKey_ - k + kStoriaKey) % kStoriaKey;
            if (frameKey_[j] == 0) break;
            const int fine = fatti + frameKey_[j];
            const int dentro = std::min(fine, a) - std::max(fatti, da);
            if (dentro > 0) {
                somma += velKey_[j] * dentro;
                peso += dentro;
            }
            fatti = fine;
        }
        double velRif = peso > 0.0 ? somma / peso : velKey_[testaKey_];
        testaKey_ = (testaKey_ + 1) % kStoriaKey;
        if (velRif <= 0.0) velRif = vel_ > 0.0 ? vel_ : velNormale;
        const float trasposizione = static_cast<float>(base_ / std::max(velRif, 0.05 * base_));
        keylock_.processa(kInL_.data(), kInR_.data(), kOutL_.data(), kOutR_.data(), frame, trasposizione);
        caldoKey_ += frame;
        for (int i = 0; i < frame; ++i) {
            l[i] += (kOutL_[i] - l[i]) * kPeso_[i];
            r[i] += (kOutR_[i] - r[i]) * kPeso_[i];
        }
    } else {
        pesoKey_ = 0.0f;
    }
    for (int i = 0; i < frame; ++i) {
        l[i] = dcL_.processa(l[i] * inv_[i]);
        r[i] = dcR_.processa(r[i] * inv_[i]);
    }
    keylockInUso_.store(keylockAcceso_ && pesoKey_ > 0.5f, std::memory_order_relaxed);
    dvsRegolare_ = timecode && !inOmbra_ && !finitoDvs_ && regolareDvs_ >= soglieSlip;
    dvsCostante_ = dvsRegolare_ && !tempoVinile.load(std::memory_order_relaxed);
    if (!timecode) regolareDvs_ = 0.0;
    // DVS: il tempo del vinile (lisciato ~0,5 s, tenuto durante scratch e soste) per SYNC, BPM e tempo degli FX
    if (!timecode) {
        rapportoDvs_ = 0.0;
    } else if (velDvs_ > 0.3 * base_ && std::fabs(vel_ - velDvs_) < 0.02 * base_) {
        const double v = velDvs_ / base_;
        rapportoDvs_ = rapportoDvs_ > 0.0 ? v + (rapportoDvs_ - v) * std::exp(-frame / (0.5 * srUscita_)) : v;
    }

    posizione_.store(pos_ / t.sampleRate, std::memory_order_relaxed);
    ombraLetta_.store(inOmbra_ ? ombra_ / t.sampleRate : -1.0, std::memory_order_relaxed);
    anteprimaLetta_.store(anteprimaCue_, std::memory_order_relaxed);
    durata_.store(t.secondi(), std::memory_order_relaxed);
    velocitaLetta_.store(static_cast<float>(vel_ / base_), std::memory_order_relaxed);
    motoreLetto_.store(motore_, std::memory_order_relaxed);
    cueLetto_.store(cue_ / t.sampleRate, std::memory_order_relaxed);
}

}  // namespace djaaay
