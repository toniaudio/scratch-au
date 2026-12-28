#include "Effetti.h"

#include <algorithm>
#include <cmath>

namespace djaaay {

namespace {

constexpr double kMaxRitardo = 4.4;   // secondi (4 battiti fino a ~55 BPM)
constexpr double kLinea = 4.7;        // la linea è un po' più lunga: c'è la modulazione del dub
constexpr double kCattura = 10.0;     // secondi di deck tenuti per il ROLL (il pezzo più lungo è 1 battito)
constexpr int kVitaSecondi = 30;      // dopo lo spegnimento le code si elaborano al massimo per tanto

// Piastra di Dattorro: lunghezze in campioni a 29761 Hz
constexpr double kFsPiastra = 29761.0;
constexpr int kDiffusori[4] = {142, 107, 379, 277};
constexpr float kGDiffusori[4] = {0.75f, 0.75f, 0.625f, 0.625f};
constexpr int kAp1[2] = {672, 908}, kD1[2] = {4453, 4217}, kAp2[2] = {1800, 2656}, kD2[2] = {3720, 3163};
constexpr int kEscursione = 16;          // modulazione dei primi passa-tutto dell'anello
constexpr double kGiroAnello = 21589.0;  // somma delle lunghezze dell'anello: il RT60 viene da qui
constexpr float kLargo = 1.08f;  // lato rispetto al centro (14/12 più aperto, richiesta dell'utente); più largo suonerebbe in controfase

// Saturazione morbida (approssimazione di tanh): il dub può andare in auto-oscillazione senza esplodere
inline float satura(float x) {
    x = std::clamp(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

inline float verso(float attuale, float bersaglio, float k) { return bersaglio + (attuale - bersaglio) * k; }

}  // namespace

bool Effetto::FiltroFx::attivo(float hz, float sr) {
    if (alti > 0.0f || bassi > 0.0f) return true;
    if (hz == 0.0f) return false;
    logFc = std::log(std::fabs(hz));  // si accende: parte già dal taglio giusto, entra sfumando
    for (auto& c : x) {
        c.azzera();
        c.imposta(std::fabs(hz), sr);
    }
    return true;
}

void Effetto::FiltroFx::avanza(float hz, float k, float sr) {
    alti = verso(alti, hz > 0.0f ? 1.0f : 0.0f, k);
    bassi = verso(bassi, hz < 0.0f ? 1.0f : 0.0f, k);
    if (hz == 0.0f) {
        if (alti < 1e-5f) alti = 0.0f;
        if (bassi < 1e-5f) bassi = 0.0f;
        return;
    }
    const float bersaglio = std::log(std::fabs(hz));
    if (std::fabs(bersaglio - logFc) < 1e-3f) return;  // 0,1%: più fine il float non ci arriva mai e si ricalcolerebbe per sempre
    logFc = verso(logFc, bersaglio, k);
    x[0].imposta(std::exp(logFc), sr);
    for (int c = 1; c < 4; ++c) x[c].copiaCoefficienti(x[0]);
}

void Effetto::Piastra::prepara(double sr, double grandezza, float rt60s, float preS, float hpHz, float lpHz, float damp,
                               float diffusione, float modulazione, float primeRiflessioni, float uscita) {
    scala = static_cast<float>(sr / kFsPiastra * grandezza);
    auto lung = [&](int n) { return std::max(1, static_cast<int>(std::lround(n * scala))); };
    for (int k = 0; k < 4; ++k) {
        diffusori[k].n = lung(kDiffusori[k]);
        diffusori[k].r.prepara(diffusori[k].n);
    }
    for (int h = 0; h < 2; ++h) {
        ap1[h].n = lung(kAp1[h]);
        ap1[h].r.prepara(ap1[h].n + lung(kEscursione) + 2);
        ap2[h].n = lung(kAp2[h]);
        ap2[h].r.prepara(ap2[h].n);
        d1[h].prepara(lung(kD1[h]));
        d2[h].prepara(lung(kD2[h]));
    }
    preRitardo = std::max(1.0f, static_cast<float>(preS * sr));
    pre.prepara(static_cast<int>(preRitardo) + 2);
    riflessioni.prepara(static_cast<int>(0.04 * sr) + 2);
    rt60 = rt60s;
    // il suono fa il giro dell'anello in `giro` secondi: il decadimento per giro dà il RT60
    const float giro = static_cast<float>(kGiroAnello * grandezza / kFsPiastra);
    decad = std::pow(10.0f, -3.0f * giro / (4.0f * rt60s));
    dampHz = damp;
    escursione = static_cast<float>(kEscursione) * scala * modulazione;
    diff = diffusione;
    prime = primeRiflessioni;
    guadagno = uscita;
    const auto f = static_cast<float>(sr);
    hp1.imposta(hpHz, 0.7071f, f);
    hp2.imposta(hpHz, 0.7071f, f);
    lpEntrata.imposta(lpHz, 0.7071f, f);
    impostaDamp(1.0f, sr);
    azzera();
}

void Effetto::Piastra::impostaDamp(float scalaDamp, double sr) {
    const auto f = static_cast<float>(sr);
    smorza = std::exp(-2.0f * kPi * std::min(dampHz * scalaDamp, 0.45f * f) / f);
}

void Effetto::Piastra::azzera() {
    pre.azzera();
    riflessioni.azzera();
    for (auto& d : diffusori) d.r.azzera();
    for (int h = 0; h < 2; ++h) {
        ap1[h].r.azzera();
        ap2[h].r.azzera();
        d1[h].azzera();
        d2[h].azzera();
        lp[h] = 0.0f;
    }
    hp1.azzera();
    hp2.azzera();
    lpEntrata.azzera();
}

void Effetto::Piastra::passa(float x, const float mod[2], double sr, float& yl, float& yr) {
    // entrata: passa-alto a 24 dB/ottava (niente bassi che impastano) e passa-basso (niente alti metallici)
    float a, h1, h2, e, scarto;
    hp1.processa(x, a, h1);
    hp2.processa(h1, a, h2);
    lpEntrata.processa(h2, e, scarto);
    pre.scrivi(e);
    riflessioni.scrivi(e);
    float d = pre.leggi(static_cast<int>(preRitardo));
    for (int k = 0; k < 4; ++k) d = diffusori[k].passa(d, diffusori[k].r.leggi(diffusori[k].n), kGDiffusori[k] * diff);
    const auto fine = [](const Ritardo& r) { return static_cast<int>(r.b.size()) - 2; };  // = la sua lunghezza
    const float diff2 = std::clamp(decad + 0.15f, 0.25f, 0.5f);
    // ogni metà riceve l'entrata più la fine dell'altra metà
    const float entra[2] = {d + decad * d2[1].leggi(fine(d2[1])), d + decad * d2[0].leggi(fine(d2[0]))};
    for (int h = 0; h < 2; ++h) {
        const float v = ap1[h].passa(entra[h], ap1[h].r.leggiF(static_cast<float>(ap1[h].n) + escursione * mod[h]), -0.7f * diff);
        const float dl = d1[h].leggi(fine(d1[h]));
        d1[h].scrivi(v);
        lp[h] = dl + (lp[h] - dl) * smorza;
        d2[h].scrivi(ap2[h].passa(lp[h] * decad, ap2[h].r.leggi(ap2[h].n), diff2));
    }
    const auto T = [&](const Ritardo& r, int k) { return r.leggi(std::max(1, static_cast<int>(k * scala))); };
    yl = T(d1[1], 266) + T(d1[1], 2974) - T(ap2[1].r, 1913) + T(d2[1], 1996) - T(d1[0], 1990) - T(ap2[0].r, 187) -
         T(d2[0], 1066);
    yr = T(d1[0], 353) + T(d1[0], 3627) - T(ap2[0].r, 1228) + T(d2[0], 2673) - T(d1[1], 2111) - T(ap2[1].r, 335) -
         T(d2[1], 121);
    if (prime > 0.0f) {  // prime riflessioni (sinistra / destra diverse: lo spazio resta largo)
        constexpr float kL[5] = {0.0043f, 0.0097f, 0.0151f, 0.0213f, 0.0297f};
        constexpr float kR[5] = {0.0061f, 0.0119f, 0.0173f, 0.0247f, 0.0331f};
        constexpr float kG[5] = {0.8f, 0.6f, 0.5f, 0.4f, 0.3f};
        for (int k = 0; k < 5; ++k) {
            yl += prime * kG[k] * riflessioni.leggi(static_cast<int>(kL[k] * sr));
            yr += prime * kG[k] * riflessioni.leggi(static_cast<int>(kR[k] * sr));
        }
    }
    yl *= guadagno;
    yr *= guadagno;
}

float Effetto::Linea::leggi(const std::vector<float>& b, double ritardo) const {
    const int n = static_cast<int>(b.size());
    double p = static_cast<double>(scrivi) - ritardo;
    while (p < 0.0) p += n;
    const int i0 = static_cast<int>(p) % n;
    const int i1 = i0 + 1 >= n ? 0 : i0 + 1;
    const float f = static_cast<float>(p - std::floor(p));
    return b[static_cast<size_t>(i0)] + (b[static_cast<size_t>(i1)] - b[static_cast<size_t>(i0)]) * f;
}

Effetto::Effetto() {
    // come StatoFx nell'app (che li manda comunque all'avvio)
    const float dw[4] = {0.5f, 0.5f, 0.5f, 0.5f};  // tutti a ore 12 (scelta dell'utente)
    const float p1[4] = {0.0f, 0.5f, 0.7f, 0.5f};   // TAPE 100 ms · stanza · ROLL tono normale
    const float p2[4] = {0.0f, 0.5f, 0.5f, 0.0f};  // TAPE: feedback = quantità (ore 12)
    const int sc[4] = {2, 0, 0, 4};  // ECHO 1/4 · – · – · DUB ROLL 1/2
    for (int t = 0; t < 4; ++t) {
        acceso[t].store(false);
        dryWet[t].store(dw[t]);
        param1[t].store(p1[t]);
        param2[t].store(p2[t]);
        scelta[t].store(sc[t]);
    }
}

void Effetto::prepara(double sampleRate) {
    sr_ = sampleRate;
    const float sr = static_cast<float>(sampleRate);
    kRampa_ = coeffSmooth(0.015f, sr);
    kRampaRoll_ = coeffSmooth(0.003f, sr);  // traccia sotto il roll: segue presto la manopola e torna subito lasciandolo
    kTempo_ = coeffSmooth(0.08f, sr);
    incrocioMin_ = std::max(8, static_cast<int>(0.001 * sampleRate));
    incrocioMax_ = std::max(incrocioMin_, static_cast<int>(0.010 * sampleRate));
    kNastro_ = coeffSmooth(0.25f, sr);
    for (int ch = 0; ch < 2; ++ch) {
        ecoHp_[ch].imposta(200.0f, 0.7f, sr);
        ecoLp_[ch].imposta(7000.0f, 0.7f, sr);
    }
    kAttaccoTetto_ = coeffSmooth(0.003f, sr);
    kRilascioTetto_ = coeffSmooth(0.3f, sr);

    const int linea = static_cast<int>(kLinea * sampleRate) + 8;
    eco_.prepara(linea);
    dub_.prepara(linea);
    // stanza piccola: corta, vicina, prime riflessioni; ampia: bassi tolti da 1 kHz, larga, coda lunga (scelte dell'utente 15/12)
    stanza_.prepara(sampleRate, 0.6, 0.5f, 0.003f, 300.0f, 11000.0f, 7000.0f, 0.9f, 0.5f, 0.6f, 0.9f);
    ampia_.prepara(sampleRate, 1.4, 2.2f, 0.025f, 1000.0f, 14000.0f, 12000.0f, 1.0f, 1.0f, 0.0f, 1.8f);
    const auto cattura = static_cast<size_t>(kCattura * sampleRate);
    catturaL_.assign(cattura, 0.0f);
    catturaR_.assign(cattura, 0.0f);
    catturati_ = static_cast<int64_t>(cattura);  // come se avesse già registrato silenzio: l'ancora del roll non va mai sotto zero
    filtroRoll_ = filtroMandate_ = {};
    for (int e = 0; e < 3; ++e) {
        svuota(e);
        mandata_[e] = 0.0f;
        vita_[e] = 0;
    }
    rollVivo_ = false;
    consumo_ = 1.0f;
    seccoRoll_ = 1.0f;
    wet_[kRoll] = 0.0f;
    rollPremuto_ = false;
    attesa_ = 0;
    entrata_ = 0;
    for (auto& u : uscenti_) u.resto = 0;
}

float Effetto::Linea::leggiHermite(const std::vector<float>& b, double ritardo) const {
    const int n = static_cast<int>(b.size());
    double p = static_cast<double>(scrivi) - ritardo;
    while (p < 0.0) p += n;
    const int i0 = static_cast<int>(p) % n;
    const float f = static_cast<float>(p - std::floor(p));
    const float xm = b[static_cast<size_t>((i0 + n - 1) % n)], x0 = b[static_cast<size_t>(i0)];
    const float x1 = b[static_cast<size_t>((i0 + 1) % n)], x2 = b[static_cast<size_t>((i0 + 2) % n)];
    const float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}

// Un campione del pezzo che si ripete (interpolazione lineare; la voce avanza di un campione alla volta).
float semitoniRoll(float param1) {
    const float d = std::clamp(param1, 0.0f, 1.0f) - 0.5f;
    constexpr float kMorta = 0.04f;  // al centro il tono resta quello vero anche se il dito non è preciso
    if (std::fabs(d) <= kMorta) return 0.0f;
    return std::copysign((std::fabs(d) - kMorta) / (0.5f - kMorta) * 12.0f, d);
}

float Effetto::leggiRoll(const VoceRoll& v, double passo, bool indietro, bool sinistro) const {
    const double pos = v.pos, lunghezza = v.lunghezza;
    const auto cap = static_cast<int64_t>(catturaL_.size());
    const std::vector<float>& b = sinistro ? catturaL_ : catturaR_;
    const double nuovo = static_cast<double>(catturati_ - 2);
    const int n = passo > 1.0 ? std::min(4, static_cast<int>(std::ceil(passo))) : 1;
    float somma = 0.0f;
    for (int j = 0; j < n; ++j) {
        double o = n == 1 ? pos : pos + passo * ((j + 0.5) / n - 0.5);
        // mai dopo la fine del pezzo (il colpo seguente): si torna indietro a specchio, senza gradini
        if (indietro ? o < 0.0 : o > lunghezza) o = indietro ? -o : 2.0 * lunghezza - o;
        double p = indietro ? static_cast<double>(v.ancora) - 1.0 - o : static_cast<double>(v.ancora) - lunghezza + o;
        p = std::clamp(p, 0.0, nuovo);  // il pezzo che si ripete non viene mai sovrascritto (render)
        const auto k = static_cast<int64_t>(p);
        const float f = static_cast<float>(p - static_cast<double>(k));
        const float a = b[static_cast<size_t>(k % cap)], c = b[static_cast<size_t>((k + 1) % cap)];
        somma += a + (c - a) * f;
    }
    return somma / static_cast<float>(n);
}

void Effetto::svuota(int e) {
    if (e == kEcho) {
        eco_.azzera();
        ritardoEco_ = 0.0;
        passaEco_ = 0.0f;
        for (auto& f : ecoHp_) f.azzera();
        for (auto& f : ecoLp_) f.azzera();
    } else if (e == kDub) {
        dub_.azzera();
        ritardoDub_ = 0.0;
        macroDub_ = 0.0f;
        faseWow_ = 0.0;
        for (auto& f : dubLp_) f.azzera();
        for (auto& f : dubHp_) f.azzera();
    } else {
        stanza_.azzera();
        ampia_.azzera();
        yRev_ = -1.0f;
        modS_ = 0.0;
        modC_ = 1.0;
        invTraccia_ = invCoda_ = 0.0f;
        tettoRev_ = 1.0f;
        envDuck_ = envMedio_ = 0.0f;
        duck_ = 1.0f;
    }
}

void Effetto::render(float* l, float* r, int frame, bool insert, bool mandate) {
    if (catturaL_.empty()) return;  // non preparato
    for (int fatti = 0; fatti < frame; fatti += kPezzo)
        pezzo(l + fatti, r + fatti, std::min(kPezzo, frame - fatti), insert, mandate, fatti);
}

// SLIP ROLL: livello del pezzo dalla sfumata di rilascio (1 → 0 in 10 ms), a coseno rialzato: niente spigoli
static float livelloRoll(float c) { return 0.5f - 0.5f * std::cos(kPi * c); }

void Effetto::pezzo(float* l, float* r, int n, bool insert, bool mandate, int fatti) {
    bool on[4];
    for (int k = 0; k < 4; ++k) on[k] = acceso[k].load(std::memory_order_relaxed);
    float p1[4], p2[4], w[4];
    for (int k = 0; k < 4; ++k) {
        p1[k] = std::clamp(param1[k].load(std::memory_order_relaxed), 0.0f, 1.0f);
        p2[k] = std::clamp(param2[k].load(std::memory_order_relaxed), 0.0f, 1.0f);
        w[k] = std::clamp(dryWet[k].load(std::memory_order_relaxed), 0.0f, 1.0f);
    }
    const float hzFiltro = filtro.load(std::memory_order_relaxed);
    const float battito = std::clamp(secondiBattito.load(std::memory_order_relaxed), 0.05f, 4.0f);
    auto ritardoDi = [&](int e) {
        const int bi = std::clamp(scelta[e].load(std::memory_order_relaxed), 0, kNumBattute - 1);
        return std::clamp(static_cast<double>(kBattute[bi] * battito), 0.005, kMaxRitardo) * sr_;
    };

    if (insert) {  // cattura e ROLL: prima del fader (il roll resta legato al fader)
        // Il deck viene registrato negli ultimi secondi: il ROLL ripete il pezzo appena prima di quando lo si accende.
        // Mentre il roll suona si continua a registrare (riaccendendolo subito dopo il pezzo è quello di adesso), ma il
        // pezzo più lungo che si può ripetere (0,3 della memoria, più un margine) non si sovrascrive: arrivati lì si
        // salta subito dopo, dove intanto si è copiato l'ultimo tratto (così prima del punto attuale c'è sempre un pezzo intero).
        const auto cap = static_cast<int64_t>(catturaL_.size());
        const auto pezzo = static_cast<int64_t>(0.3 * static_cast<double>(cap));
        const int64_t limite = cap - pezzo - incrocioMax_ - static_cast<int64_t>(0.1 * sr_);
        for (int i = 0; i < n; ++i, ++catturati_) {
            if (rollVivo_) {
                int64_t avanti = (catturati_ - rollAncora_) % cap;  // strada fatta dopo la fine del pezzo
                if (avanti == limite) {
                    catturati_ += cap - limite + pezzo;
                    avanti = pezzo;
                }
                if (avanti >= limite - pezzo) {
                    const auto k = static_cast<size_t>((rollAncora_ + avanti - (limite - pezzo)) % cap);
                    catturaL_[k] = l[i];
                    catturaR_[k] = r[i];
                }
            }
            const auto k = static_cast<size_t>(catturati_ % cap);
            catturaL_[k] = l[i];
            catturaR_[k] = r[i];
        }

        // --- ROLL (prima degli altri effetti: l'eco ripete il roll). Si ripete il pezzo appena prima di quando lo si
        // accende (INDIETRO: al contrario), ripartendo a tempo ogni `lunghezza`. Il tono cambia la velocità di lettura
        // ma non il ritmo: in su il pezzo si ripete più volte dentro il giro, in giù se ne sente l'inizio, più lento.
        // Ogni salto (ripartenza, giro del pezzo, cambio di lunghezza) è una dissolvenza a potenza costante tra due voci.
        auto lunghezzaRoll = [&](float b) {
            const int li = std::clamp(scelta[kRoll].load(std::memory_order_relaxed), 0, kNumRoll - 1);
            const double l = std::clamp(static_cast<double>(kBattitiRoll[li] * b) * sr_, 4.0 * incrocioMin_, static_cast<double>(cap) * 0.3);
            return l;
        };
        // SLIP ROLL (19/12, prima DUB ROLL): mentre è tenuto il pezzo si ripete; sotto il deck continua a scorrere,
        // quindi lasciato si torna (in ~10 ms) dove il brano sarebbe arrivato. Ripremuto durante la sfumata cattura un
        // pezzo nuovo.
        // Aggancio fisso alla griglia (27/12): il pezzo finisce sulla suddivisione (lunga quanto il roll) più vicina al
        // tocco. Tocco in ritardo: si entra già dentro il giro; in anticipo: si aspetta che il brano ci arrivi.
        double scarto = 0.0;  // campioni passati dalla suddivisione (< 0: deve ancora arrivare)
        if (battutaQui > kSenzaGriglia) {
            const double passo = lunghezzaRoll(battito) / (static_cast<double>(battito) * sr_);  // in battute
            const double x = battutaQui + fatti / (static_cast<double>(battito) * sr_);
            scarto = (x - std::round(x / passo) * passo) * battito * sr_;
        }
        // l'attesa vera è al massimo mezzo giro: oltre (loop più corto del roll, che non arriva mai lì) si parte
        attesa_ = on[kRoll] && !rollPremuto_ ? attesa_ + n : 0;
        const bool tenuto = on[kRoll] && (rollPremuto_ || scarto >= 0.0 || attesa_ > 0.6 * lunghezzaRoll(battito));
        bool daCoda = false;
        if (tenuto && !rollPremuto_ && rollVivo_) {
            // ripresa durante la coda: la voce che suonava (e quelle che già sfumavano) sfumano al livello che avevano,
            // perché da qui il consumo torna a 1
            for (auto& u : uscenti_) u.g0 *= livelloRoll(consumo_);
            Uscente* posto = &uscenti_[0];
            for (auto& u : uscenti_) if (u.resto <= 0) { posto = &u; break; }
            posto->v = voce_;
            posto->resto = posto->durata = incrocioMax_;
            posto->g0 = livelloRoll(consumo_) * (entrata_ > 0 ? std::sin(0.5f * kPi * (1.0f - static_cast<float>(entrata_) / static_cast<float>(lungEntrata_))) : 1.0f);
            rollVivo_ = false;
            daCoda = true;
        }
        if (tenuto && !rollVivo_) {
            rollVivo_ = true;
            consumo_ = 1.0f;
            const double dentro = std::max(0.0, scarto);
            rollAncora_ = catturati_ - n - std::llround(dentro);  // il pezzo finisce sulla griglia
            voce_.ancora = rollAncora_;
            voce_.lunghezza = lunghezzaRoll(battito);
            periodo_ = std::fmod(dentro, voce_.lunghezza);
            trascorsiRoll_ = dentro;
            entrata_ = lungEntrata_ = incrocioMax_;  // sempre in dissolvenza: niente click all'accensione
            if (!daCoda) for (auto& u : uscenti_) u.resto = 0;
            rapporto_ = std::pow(2.0, semitoniRoll(p1[kRoll]) / 12.0);
            voce_.pos = std::fmod(periodo_ * rapporto_, voce_.lunghezza);
        }
        rollPremuto_ = tenuto;
        const bool filtra = filtroRoll_.attivo(hzFiltro, static_cast<float>(sr_));
        if (filtra) {  // con il roll spento il filtro resta "caldo": accendendolo parte senza buchi
            std::fill(wL_, wL_ + n, 0.0f);
            std::fill(wR_, wR_ + n, 0.0f);
            std::fill(secco_, secco_ + n, 1.0f);
        }
        if (rollVivo_) {
            const double lunghezza = lunghezzaRoll(battito);
            const bool indietro = p2[kRoll] >= 0.5f;
            const double bersaglioRapporto = std::pow(2.0, semitoniRoll(p1[kRoll]) / 12.0);
            // tenuto il pezzo si ripete uguale; lasciato sfuma in 40 ms a coseno rialzato (28/12, prima 10 ms: fade
            // appena percettibile, solo per togliere i click)
            const float calo = tenuto ? 0.0f : 1.0f / (0.04f * static_cast<float>(sr_));
            // tenuto: traccia sotto come gli altri effetti (piena fino a ore 12, poi sfuma); lasciato, quella che mancava
            // rientra mentre il loop sfuma (incrocio, niente gradino di volume)
            const float secco = seccoDi(w[kRoll]);
            for (int i = 0; i < n; ++i) {
                rapporto_ = bersaglioRapporto + (rapporto_ - bersaglioRapporto) * kRampa_;
                // dissolvenze a potenza costante (seno in entrata, coseno in uscita)
                auto guadagnoEntrata = [&] {
                    return entrata_ > 0 ? std::sin(0.5f * kPi * (1.0f - static_cast<float>(entrata_) / static_cast<float>(lungEntrata_))) : 1.0f;
                };
                const float gv = guadagnoEntrata();
                float sl = leggiRoll(voce_, rapporto_, indietro, true) * gv;
                float sr = leggiRoll(voce_, rapporto_, indietro, false) * gv;
                if (entrata_ > 0) --entrata_;
                for (auto& u : uscenti_) {
                    if (u.resto <= 0) continue;
                    const float g = u.g0 * std::cos(0.5f * kPi * (1.0f - static_cast<float>(u.resto) / static_cast<float>(u.durata)));
                    sl += leggiRoll(u.v, rapporto_, indietro, true) * g;
                    sr += leggiRoll(u.v, rapporto_, indietro, false) * g;
                    u.v.pos += rapporto_;
                    --u.resto;
                }
                voce_.pos += rapporto_;
                periodo_ += 1.0;
                trascorsiRoll_ += 1.0;
                // cambio di lunghezza (knob 1, o BPM che cambia di colpo): si riparte col pezzo nuovo; un BPM che cambia
                // piano (pitch del deck) invece si segue senza ripartire
                const bool cambiata = std::fabs(voce_.lunghezza - lunghezza) > 0.02 * lunghezza;
                if (!cambiata) voce_.lunghezza = lunghezza;
                // giro del pezzo (tono in su): se la ripartenza è vicina si aspetta lei, così due salti non si
                // accavallano. Ogni giunta comincia PRIMA della fine: la voce nuova parte da poco prima del pezzo
                // (posizione negativa) e la vecchia finisce di sfumare sul bordo, senza leggere il colpo seguente
                // (28/12: faceva click a ogni ripetizione)
                const double spazio = std::min(lunghezza, lunghezza / rapporto_);
                const int incrocio = std::clamp(static_cast<int>(0.3 * spazio), incrocioMin_, incrocioMax_);
                const bool riparti = periodo_ >= lunghezza - incrocio || cambiata;
                const bool giro = voce_.pos >= lunghezza - incrocio * rapporto_ && lunghezza - periodo_ >= 2.0 * incrocio;
                if (riparti || giro) {
                    // la voce che suonava sfuma (in un posto libero, o al posto di quella più bassa)
                    Uscente* posto = &uscenti_[0];
                    for (auto& u : uscenti_) {
                        if (u.resto <= 0) {
                            posto = &u;
                            break;
                        }
                        if (u.g0 * static_cast<float>(u.resto) / static_cast<float>(u.durata) <
                            posto->g0 * static_cast<float>(posto->resto) / static_cast<float>(posto->durata))
                            posto = &u;
                    }
                    posto->v = voce_;
                    posto->resto = posto->durata = incrocio;
                    posto->g0 = guadagnoEntrata();
                    entrata_ = lungEntrata_ = incrocio;
                    if (riparti) {
                        // cambio di lunghezza: si resta a tempo (posizione nella griglia del pezzo nuovo dall'accensione)
                        periodo_ = cambiata ? std::fmod(trascorsiRoll_, lunghezza) : periodo_ - lunghezza;
                        voce_.pos = cambiata ? std::fmod(periodo_ * rapporto_, lunghezza) : periodo_ * rapporto_;
                        voce_.lunghezza = lunghezza;
                    } else {
                        voce_.pos -= lunghezza;
                    }
                }
                consumo_ = std::max(0.0f, consumo_ - calo);
                const float g = livelloRoll(consumo_);
                const float xl = sl * g, xr = sr * g;
                wet_[kRoll] = verso(wet_[kRoll], w[kRoll], kRampa_);
                seccoRoll_ = tenuto ? verso(seccoRoll_, secco, kRampaRoll_) : std::max(seccoRoll_, 1.0f - (1.0f - secco) * g);
                const float bagnato = bagnatoDi(wet_[kRoll]);
                if (filtra) {
                    wL_[i] = xl * bagnato;
                    wR_[i] = xr * bagnato;
                    secco_[i] = seccoRoll_;
                } else {
                    l[i] = l[i] * seccoRoll_ + xl * bagnato;
                    r[i] = r[i] * seccoRoll_ + xr * bagnato;
                }
            }
            if (!tenuto && consumo_ <= 0.0f && seccoRoll_ > 0.999f) {  // coda finita, traccia tornata
                rollVivo_ = false;
                seccoRoll_ = 1.0f;
                for (auto& u : uscenti_) u.resto = 0;
            }
        }
        if (filtra) {
            // fuori dalla zona del filtro la traccia resta piena anche con la manopola in fondo (es. la cassa sotto il roll)
            for (int i = 0; i < n; ++i) {
                filtroRoll_.avanza(hzFiltro, kRampa_, static_cast<float>(sr_));
                filtroRoll_.giro = verso(filtroRoll_.giro, rollVivo_ ? 1.0f : 0.0f, kRampa_);
                l[i] = filtroRoll_.traccia(0, l[i], secco_[i]) + filtroRoll_.dentro(0, wL_[i]);
                r[i] = filtroRoll_.traccia(1, r[i], secco_[i]) + filtroRoll_.dentro(1, wR_[i]);
            }
        }
    }
    if (!mandate) return;

    std::fill(wL_, wL_ + n, 0.0f);
    std::fill(wR_, wR_ + n, 0.0f);

    // --- ECHO, DUB, REVERB: si elaborano finché sono accesi o hanno ancora una coda
    for (int e = 0; e < 3; ++e) {
        const float bersaglio = on[e] ? 1.0f : 0.0f;
        Linea* linea = e == kEcho ? &eco_ : e == kDub ? &dub_ : nullptr;
        if (bersaglio > 0.0f) {
            vita_[e] = kVitaSecondi * static_cast<int>(sr_);
            if (linea) linea->pulisci(linea->daPulire);  // riacceso prima della fine della pulizia: il resto subito
        } else if (vita_[e] <= 0) {
            if (linea) linea->pulisci(4096);
            continue;
        }
        float picco = 0.0f;
        float m = mandata_[e];
        float& wet = wet_[e];
        switch (e) {
            case kEcho: {  // BEAT ECHO: tempo a scatti in battiti, feedback fisso, ripetizioni nel passa-banda
                const double ritardo = ritardoDi(kEcho);
                if (ritardoEco_ <= 0.0) ritardoEco_ = ritardo;
                constexpr float fb = 0.65f;  // circa 6 ripetizioni udibili, come gli echo dei mixer
                const float passoEco = 1.0f / (0.15f * static_cast<float>(sr_));  // passaggio in 150 ms
                for (int i = 0; i < n; ++i) {
                    m = verso(m, bersaglio, kRampa_);
                    wet = verso(wet, w[kEcho], kRampa_);
                    // un salto di tempo non fa scivolare il ritardo (si sentirebbe il tono che va su o giù): si sfuma
                    // a potenza costante tra le due distanze. I piccoli cambi (pitch del deck) si seguono piano.
                    if (passaEco_ <= 0.0f) {
                        if (std::fabs(ritardo - ritardoEco_) > 0.02 * ritardoEco_) {
                            ritardoEcoNuovo_ = ritardo;
                            passaEco_ = passoEco;
                        } else {
                            ritardoEco_ = ritardo + (ritardoEco_ - ritardo) * kTempo_;
                        }
                    }
                    float dl = eco_.leggi(eco_.l, ritardoEco_);
                    float dr = eco_.leggi(eco_.r, ritardoEco_);
                    if (passaEco_ > 0.0f) {
                        const float vecchio = std::cos(0.5f * kPi * passaEco_), nuovo = std::sin(0.5f * kPi * passaEco_);
                        dl = dl * vecchio + eco_.leggi(eco_.l, ritardoEcoNuovo_) * nuovo;
                        dr = dr * vecchio + eco_.leggi(eco_.r, ritardoEcoNuovo_) * nuovo;
                        passaEco_ += passoEco;
                        if (passaEco_ >= 1.0f) {
                            ritardoEco_ = ritardoEcoNuovo_;
                            passaEco_ = 0.0f;
                        }
                    }
                    // nella linea entra il suono passato dal passa-banda 200 Hz…7 kHz: ogni ripetizione un po' più sottile
                    float lp, hp, bl, br, scarto;
                    ecoHp_[0].processa(l[i] * m + fb * dl, lp, hp);
                    ecoLp_[0].processa(hp, bl, scarto);
                    ecoHp_[1].processa(r[i] * m + fb * dr, lp, hp);
                    ecoLp_[1].processa(hp, br, scarto);
                    eco_.avanza(bl, br);
                    wL_[i] += dl * bagnatoDi(wet);
                    wR_[i] += dr * bagnatoDi(wet);
                    picco = std::max(picco, std::fabs(dl) + std::fabs(dr));
                }
                break;
            }
            case kDub: {  // TAPE ECHO (19/12): eco a nastro, tempo libero 10…1000 ms che scivola come un nastro; ogni
                // ripetizione più scura e saturata, con wow e flutter; la quantità alza livello e feedback insieme
                const double bersaglioR = secondiTape(p1[kDub]) * sr_;
                if (ritardoDub_ <= 0.0) {
                    ritardoDub_ = bersaglioR;
                    macroDub_ = p2[kDub];
                }
                const float sr = static_cast<float>(sr_);
                for (int ch = 0; ch < 2; ++ch) {
                    dubHp_[ch].imposta(120.0f, 0.7f, sr);   // le testine non riproducono i bassi profondi
                    dubLp_[ch].imposta(3500.0f, 0.7f, sr);  // nastro: ogni giro perde gli acuti (ripetizioni scure)
                }
                constexpr float kLivello = 0.7f;  // pieno del TAPE: ripetizioni a −3 dB (quantità da ore 3 in su)
                for (int i = 0; i < n; ++i) {
                    m = verso(m, bersaglio, kRampa_);
                    wet = verso(wet, w[kDub], kRampa_);
                    const float livello = kLivello * bagnatoDi(wet);
                    macroDub_ = verso(macroDub_, p2[kDub], kRampa_);
                    // il tempo segue il knob piano (~0,25 s) e mai più veloce di 0,8 campioni per campione (lettura
                    // a velocità 0,2…1,8: il tono scivola fino a ~−2,3 / +0,85 ottave), senza scatti anche coi 128 passi
                    ritardoDub_ += std::clamp((bersaglioR - ritardoDub_) * (1.0 - static_cast<double>(kNastro_)), -0.8, 0.8);
                    faseWow_ += 0.5 / sr_;
                    if (faseWow_ >= 1.0) faseWow_ -= 1.0;
                    // wow (0,5 Hz) e flutter (6,5 Hz) del motore: velocità ±0,3% / ±0,05% qualunque sia il tempo, cioè
                    // scarto del ritardo ±0,95 ms / ±12 µs (ampiezza = velocità / 2πf)
                    const double wow = sr_ * (0.00095 * std::sin(2.0 * 3.14159265358979 * faseWow_) +
                                              0.0000122 * std::sin(2.0 * 3.14159265358979 * 13.0 * faseWow_));
                    const float dl = dub_.leggiHermite(dub_.l, ritardoDub_ + wow);
                    const float dr = dub_.leggiHermite(dub_.r, ritardoDub_ * 1.007 + wow);
                    const float fb = 0.95f * macroDub_;
                    float lp, hp, fl, fr, scarto;
                    // saturazione morbida solo sul giro (col feedback alto niente esplosioni; la traccia resta pulita)
                    dubHp_[0].processa(l[i] * m + std::tanh(fb * dl), lp, hp);
                    dubLp_[0].processa(hp, fl, scarto);
                    dubHp_[1].processa(r[i] * m + std::tanh(fb * dr), lp, hp);
                    dubLp_[1].processa(hp, fr, scarto);
                    dub_.avanza(fl, fr);
                    wL_[i] += dl * livello;
                    wR_[i] += dr * livello;
                    picco = std::max(picco, std::fabs(dl) + std::fabs(dr));
                }
                break;
            }
            default: {  // REVERB: due piastre fisse sempre alimentate, knob 2 (Y) sfuma l'USCITA da "stanza piccola" ad "ampia"
                // (a potenza costante): girando cambia subito anche la coda che sta già suonando. DAMP (solo MIDI generico) sposta lo smorzamento di ±1 ottava
                const float sr = static_cast<float>(sr_);
                if (yRev_ < 0.0f) yRev_ = p1[kReverb];
                const float scalaDamp = std::pow(2.0f, -2.0f * (p2[kReverb] - 0.5f));
                stanza_.impostaDamp(scalaDamp, sr_);
                ampia_.impostaDamp(scalaDamp, sr_);
                const double passoMod = 2.0 * 3.14159265358979 * 0.9 / sr_;
                const double cw = std::cos(passoMod), sw = std::sin(passoMod);
                // ducking: inviluppo veloce della traccia (attacco 3 ms, rilascio 150 ms) rispetto alla sua media di ~1 s:
                // sui colpi (sopra la media) la coda scende, tra un colpo e l'altro torna piena; un suono tenuto non la abbassa
                const float attDuck = 1.0f - std::exp(-1.0f / (0.003f * sr)), rilDuck = 1.0f - std::exp(-1.0f / (0.15f * sr));
                const float kMedio = 1.0f - std::exp(-1.0f / (1.0f * sr));
                const float lisciaDuck = 1.0f - std::exp(-1.0f / (0.01f * sr));
                const float kLisciaY = 1.0f - std::exp(-1.0f / (0.05f * sr));
                constexpr float kTetto = 0.7f;  // la coda resta almeno 3 dB sotto la traccia
                // il tetto cala come la coda più lunga (quella ampia può suonare ancora dopo aver girato la Y verso la stanza)
                const float cala = std::exp(-6.9078f / (std::max(ampia_.rt60, stanza_.rt60) * sr));
                for (int i = 0; i < n; ++i) {
                    yRev_ += kLisciaY * (p1[kReverb] - yRev_);
                    const float y = std::clamp(yRev_, 0.0f, 1.0f);
                    const float gStanza = std::cos(0.5f * kPi * y), gAmpia = std::sin(0.5f * kPi * y);
                    m = verso(m, bersaglio, kRampa_);
                    wet = verso(wet, w[kReverb], kRampa_);
                    const float x = 0.5f * (l[i] + r[i]) * m;
                    // oscillatore in quadratura: le due metà dell'anello modulate in modo diverso
                    const double s2 = modS_ * cw + modC_ * sw, c2 = modC_ * cw - modS_ * sw;
                    modS_ = s2;
                    modC_ = c2;
                    const float mod[2] = {static_cast<float>(modS_), static_cast<float>(modC_)};
                    float sl, sr2, al, ar;
                    stanza_.passa(x, mod, sr_, sl, sr2);
                    ampia_.passa(x, mod, sr_, al, ar);
                    const float yl = gStanza * sl + gAmpia * al, yr = gStanza * sr2 + gAmpia * ar;
                    const float centro = 0.44f * (yl + yr), lato = 0.5f * kLargo * (yl - yr);
                    const float cl = (centro + lato) * bagnatoDi(wet), cr = (centro - lato) * bagnatoDi(wet);
                    // tetto: la traccia è il deck mentre il reverb è acceso; lasciato il pad il riferimento cala solo
                    // come la coda (un break dopo non la schiaccia a scatti)
                    invTraccia_ = bersaglio > 0.0f ? std::max(std::max(std::fabs(l[i]), std::fabs(r[i])), invTraccia_ * cala)
                                                   : invTraccia_ * cala;
                    invCoda_ = std::max(std::max(std::fabs(cl), std::fabs(cr)), invCoda_ * cala);
                    const float tetto = invCoda_ > kTetto * invTraccia_ ? kTetto * invTraccia_ / invCoda_ : 1.0f;
                    tettoRev_ = verso(tettoRev_, tetto, tetto < tettoRev_ ? kAttaccoTetto_ : kRilascioTetto_);
                    const float traccia = std::max(std::fabs(l[i]), std::fabs(r[i]));
                    envDuck_ += (traccia > envDuck_ ? attDuck : rilDuck) * (traccia - envDuck_);
                    envMedio_ += kMedio * (envDuck_ - envMedio_);
                    const float quota = envMedio_ > 1e-5f ? std::clamp(envDuck_ / envMedio_ - 1.0f, 0.0f, 1.0f) : 0.0f;
                    // più si va verso il wet meno si abbassa (scelte dell'utente 15/12): da ore 3 (0,8) in poi niente pump
                    duck_ += lisciaDuck * ((1.0f - 0.5f * std::clamp(1.0f - wet / 0.8f, 0.0f, 1.0f) * quota) - duck_);
                    wL_[i] += cl * tettoRev_ * duck_;
                    wR_[i] += cr * tettoRev_ * duck_;
                    picco = std::max(picco, std::fabs(sl) + std::fabs(sr2) + std::fabs(al) + std::fabs(ar));  // anche la piastra ora muta suona ancora
                }
                // l'oscillatore resta sul cerchio (gli arrotondamenti lo farebbero crescere o calare piano piano)
                const double raggio = std::sqrt(modS_ * modS_ + modC_ * modC_);
                modS_ /= raggio;
                modC_ /= raggio;
                break;
            }
        }
        mandata_[e] = m;
        if (bersaglio == 0.0f) {
            vita_[e] -= n;
            // coda finita (o troppo lunga): si svuota la memoria, così riaccendendo non torna l'eco vecchia
            if ((m < 1e-5f && picco < 1e-6f) || vita_[e] <= 0) {
                vita_[e] = 0;
                mandata_[e] = 0.0f;
                svuota(e);
            }
        }
    }

    if (filtroMandate_.attivo(hzFiltro, static_cast<float>(sr_))) {
        for (int i = 0; i < n; ++i) {
            filtroMandate_.avanza(hzFiltro, kRampa_, static_cast<float>(sr_));
            wL_[i] = filtroMandate_.dentro(0, wL_[i]);
            wR_[i] = filtroMandate_.dentro(1, wR_[i]);
        }
    }
    // la traccia passa sempre piena sotto echo / tape / reverb: in fondo alla manopola suona come prima all'85% (effetto
    // pieno + traccia piena, 19/12); la tabella dell'effetto (bagnatoDi) resta quella di prima
    for (int i = 0; i < n; ++i) {
        l[i] += wL_[i];
        r[i] += wR_[i];
    }
}

}  // namespace djaaay
