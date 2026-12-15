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
// Grandezza della piastra rispetto all'originale (15/12: 0,9, a metà tra la stanza piccola 0,6 e l'arioso 1,2 delle
// prove ascoltate dall'utente; le lunghezze non possono cambiare con la manopola senza far scivolare il tono)
constexpr double kGrandezza = 0.9;
constexpr float kSeccoMinRev = 0.2f;  // REVERB tutto bagnato: resta un filo di traccia (−14 dB, richiesta dell'utente)
constexpr float kLargo = 1.08f;  // lato rispetto al centro (14/12 più aperto, richiesta dell'utente); più largo suonerebbe in controfase

// Saturazione morbida (approssimazione di tanh): il dub può andare in auto-oscillazione senza esplodere
inline float satura(float x) {
    x = std::clamp(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

inline float verso(float attuale, float bersaglio, float k) { return bersaglio + (attuale - bersaglio) * k; }

}  // namespace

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
    scalaRev_ = static_cast<float>(sampleRate / kFsPiastra * kGrandezza);
    auto lung = [&](int n) { return std::max(1, static_cast<int>(std::lround(n * scalaRev_))); };
    preRev_.prepara(static_cast<int>(0.08 * sampleRate) + 2);
    erRev_.prepara(static_cast<int>(0.04 * sampleRate) + 2);
    for (int k = 0; k < 4; ++k) {
        diffusori_[k].n = lung(kDiffusori[k]);
        diffusori_[k].r.prepara(diffusori_[k].n);
    }
    for (int h = 0; h < 2; ++h) {
        anelloAp1_[h].n = lung(kAp1[h]);
        anelloAp1_[h].r.prepara(anelloAp1_[h].n + lung(kEscursione) + 2);
        anelloAp2_[h].n = lung(kAp2[h]);
        anelloAp2_[h].r.prepara(anelloAp2_[h].n);
        anelloD1_[h].prepara(lung(kD1[h]));
        anelloD2_[h].prepara(lung(kD2[h]));
    }
    const auto cattura = static_cast<size_t>(kCattura * sampleRate);
    catturaL_.assign(cattura, 0.0f);
    catturaR_.assign(cattura, 0.0f);
    catturati_ = 0;
    for (int e = 0; e < 3; ++e) {
        svuota(e);
        mandata_[e] = 0.0f;
        vita_[e] = 0;
    }
    rollVivo_ = false;
    consumo_ = 1.0f;
    quanto_ = 0.0f;
    seccoRoll_ = seccoFx_ = 1.0f;
    wet_[kRoll] = 0.0f;
    rollPremuto_ = false;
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
    const double vecchio = static_cast<double>(std::max<int64_t>(0, catturati_ - cap + 2));
    const double nuovo = static_cast<double>(catturati_ - 2);
    const int n = passo > 1.0 ? std::min(4, static_cast<int>(std::ceil(passo))) : 1;
    float somma = 0.0f;
    for (int j = 0; j < n; ++j) {
        const double o = n == 1 ? pos : pos + passo * ((j + 0.5) / n - 0.5);
        double p = indietro ? static_cast<double>(v.ancora) - 1.0 - o : static_cast<double>(v.ancora) - lunghezza + o;
        p = std::clamp(p, vecchio, nuovo);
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
        preRev_.azzera();
        erRev_.azzera();
        yRev_ = -1.0f;
        for (auto& d : diffusori_) d.r.azzera();
        for (int h = 0; h < 2; ++h) {
            anelloAp1_[h].r.azzera();
            anelloAp2_[h].r.azzera();
            anelloD1_[h].azzera();
            anelloD2_[h].azzera();
            anelloLp_[h] = 0.0f;
        }
        preRitardo_ = -1.0f;
        decad_ = -1.0f;
        modS_ = 0.0;
        modC_ = 1.0;
        revHp_.azzera();
        revHp2_.azzera();
        revLp_.azzera();
        invTraccia_ = invCoda_ = 0.0f;
        tettoRev_ = 1.0f;
        envDuck_ = envMedio_ = 0.0f;
        duck_ = 1.0f;
    }
}

void Effetto::render(float* l, float* r, int frame, bool insert, bool mandate) {
    if (catturaL_.empty()) return;  // non preparato
    for (int fatti = 0; fatti < frame; fatti += kPezzo)
        pezzo(l + fatti, r + fatti, std::min(kPezzo, frame - fatti), insert, mandate);
}

void Effetto::pezzo(float* l, float* r, int n, bool insert, bool mandate) {
    bool on[4];
    for (int k = 0; k < 4; ++k) on[k] = acceso[k].load(std::memory_order_relaxed);
    float p1[4], p2[4], w[4];
    for (int k = 0; k < 4; ++k) {
        p1[k] = std::clamp(param1[k].load(std::memory_order_relaxed), 0.0f, 1.0f);
        p2[k] = std::clamp(param2[k].load(std::memory_order_relaxed), 0.0f, 1.0f);
        w[k] = std::clamp(dryWet[k].load(std::memory_order_relaxed), 0.0f, 1.0f);
    }
    const float battito = std::clamp(secondiBattito.load(std::memory_order_relaxed), 0.05f, 4.0f);
    auto ritardoDi = [&](int e) {
        const int bi = std::clamp(scelta[e].load(std::memory_order_relaxed), 0, kNumBattute - 1);
        return std::clamp(static_cast<double>(kBattute[bi] * battito), 0.005, kMaxRitardo) * sr_;
    };

    if (insert) {  // cattura e ROLL: prima del fader (il roll resta legato al fader)
        // Il deck viene registrato negli ultimi secondi: il ROLL ripete il pezzo appena prima di quando lo si accende.
        // Mentre il roll suona si continua a registrare (riaccendendolo subito dopo il pezzo è senza giunte) ma ci si
        // ferma prima di sovrascrivere il pezzo più lungo che si può ripetere (0,3 della memoria, più un margine).
        const auto cap = static_cast<int64_t>(catturaL_.size());
        const auto margine = static_cast<int64_t>(0.3 * static_cast<double>(cap)) + incrocioMax_ + static_cast<int64_t>(0.1 * sr_);
        if (!rollVivo_ || catturati_ + n <= rollAncora_ + cap - margine) {
            for (int i = 0; i < n; ++i) {
                const auto k = static_cast<size_t>((catturati_ + i) % cap);
                catturaL_[k] = l[i];
                catturaR_[k] = r[i];
            }
            catturati_ += n;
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
        // DUB ROLL: come il roll, ma a ogni giro il pezzo si consuma (più basso, più scuro, più sottile) e lasciato il
        // tasto la coda continua finché svanisce. Ripremuto (anche durante la coda) cattura un pezzo nuovo.
        bool daCoda = false;
        if (on[kRoll] && !rollPremuto_ && rollVivo_) {
            // ripresa durante la coda: la voce che suonava (e quelle che già sfumavano) sfumano al livello che avevano,
            // perché da qui il consumo torna a 1
            for (auto& u : uscenti_) u.g0 *= consumo_;
            Uscente* posto = &uscenti_[0];
            for (auto& u : uscenti_) if (u.resto <= 0) { posto = &u; break; }
            posto->v = voce_;
            posto->resto = posto->durata = incrocioMax_;
            posto->g0 = consumo_ * (entrata_ > 0 ? std::sin(0.5f * kPi * (1.0f - static_cast<float>(entrata_) / static_cast<float>(lungEntrata_))) : 1.0f);
            rollVivo_ = false;
            daCoda = true;
        }
        if (on[kRoll] && !rollVivo_) {
            rollVivo_ = true;
            consumo_ = 1.0f;
            rollAncora_ = catturati_ - n;  // il pezzo finisce dove inizia questo blocco
            voce_.ancora = rollAncora_;
            voce_.pos = 0.0;
            voce_.lunghezza = lunghezzaRoll(battito);
            periodo_ = 0.0;
            trascorsiRoll_ = 0.0;
            entrata_ = lungEntrata_ = incrocioMax_;  // sempre in dissolvenza: niente click all'accensione
            if (!daCoda) {
                for (auto& u : uscenti_) u.resto = 0;
                for (auto& f : rollLp_) f.azzera();
                for (auto& f : rollHp_) f.azzera();
                quanto_ = 0.0f;
            }
            rapporto_ = std::pow(2.0, semitoniRoll(p1[kRoll]) / 12.0);
        }
        rollPremuto_ = on[kRoll];
        if (rollVivo_) {
            const double lunghezza = lunghezzaRoll(battito);
            const bool indietro = p2[kRoll] >= 0.5f;
            const double bersaglioRapporto = std::pow(2.0, semitoniRoll(p1[kRoll]) / 12.0);
            // tenuto il pezzo si ripete uguale (richiesta dell'utente); lasciato si consuma −2 dB a giro (la coda svanisce)
            const float calo = on[kRoll] ? 1.0f : static_cast<float>(std::pow(0.8, 1.0 / std::max(1.0, lunghezza)));
            // più si consuma, più è scuro e sottile: passa-basso 12 kHz → 500 Hz, passa-alto 40 Hz → 1 kHz
            const float fr = static_cast<float>(sr_);
            for (auto& f : rollLp_) f.imposta(500.0f * std::pow(24.0f, consumo_), 0.7f, fr);
            for (auto& f : rollHp_) f.imposta(40.0f * std::pow(25.0f, 1.0f - consumo_), 0.7f, fr);
            // tenuto: traccia sotto come gli altri effetti (piena fino a ore 12, poi sfuma); lasciato, torna subito
            // e la coda sfuma sopra
            const float seccoBersaglio = on[kRoll] ? seccoDi(w[kRoll]) : 1.0f;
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
                const bool riparti = periodo_ >= lunghezza || cambiata;
                // giro del pezzo (tono in su): se la ripartenza è vicina si aspetta lei, così due salti non si
                // accavallano (la voce legge un attimo oltre la fine: c'è suono anche lì)
                const double spazio = std::min(lunghezza, lunghezza / rapporto_);
                const int incrocio = std::clamp(static_cast<int>(0.3 * spazio), incrocioMin_, incrocioMax_);
                const bool giro = voce_.pos >= lunghezza && lunghezza - periodo_ >= 2.0 * incrocio;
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
                        periodo_ = std::fmod(cambiata ? trascorsiRoll_ : periodo_, lunghezza);
                        voce_.pos = cambiata ? std::fmod(periodo_ * rapporto_, lunghezza) : 0.0;
                        voce_.lunghezza = lunghezza;
                    } else {
                        voce_.pos = std::fmod(voce_.pos, lunghezza);
                    }
                }
                consumo_ *= calo;
                // il consumo prima dei filtri: alla ripresa (consumo di nuovo 1) i filtri non vedono un salto di livello
                sl *= consumo_;
                sr *= consumo_;
                float hp, scarto, xl, xr;
                rollHp_[0].processa(sl, scarto, hp);
                rollLp_[0].processa(hp, xl, scarto);
                rollHp_[1].processa(sr, scarto, hp);
                rollLp_[1].processa(hp, xr, scarto);
                // appena acceso il pezzo è intatto, poi il filtro entra man mano che si consuma
                quanto_ = verso(quanto_, 1.0f - consumo_, kRampa_);  // lisciato: alla ripresa il timbro torna senza scatto
                xl = sl + (xl - sl) * quanto_;
                xr = sr + (xr - sr) * quanto_;
                wet_[kRoll] = verso(wet_[kRoll], w[kRoll], kRampa_);
                seccoRoll_ = verso(seccoRoll_, seccoBersaglio, kRampaRoll_);
                const float bagnato = bagnatoDi(wet_[kRoll]);
                l[i] = l[i] * seccoRoll_ + xl * bagnato;
                r[i] = r[i] * seccoRoll_ + xr * bagnato;
            }
            if (!on[kRoll] && consumo_ < 1e-3f && seccoRoll_ > 0.999f) {  // coda finita, traccia tornata
                rollVivo_ = false;
                seccoRoll_ = 1.0f;
                for (auto& u : uscenti_) u.resto = 0;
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
                for (int i = 0; i < n; ++i) {
                    m = verso(m, bersaglio, kRampa_);
                    wet = verso(wet, w[kEcho], kRampa_);
                    ritardoEco_ = ritardo + (ritardoEco_ - ritardo) * kTempo_;
                    const float dl = eco_.leggi(eco_.l, ritardoEco_);
                    const float dr = eco_.leggi(eco_.r, ritardoEco_);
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
            case kDub: {  // TAPE: tempo libero 10…1000 ms che scivola come un nastro; knob 2 = feedback + passa-alto
                const double bersaglioR = secondiTape(p1[kDub]) * sr_;
                if (ritardoDub_ <= 0.0) {
                    ritardoDub_ = bersaglioR;
                    macroDub_ = p2[kDub];
                }
                const float sr = static_cast<float>(sr_);
                for (int ch = 0; ch < 2; ++ch) {
                    dubHp_[ch].imposta(30.0f * std::pow(2.0f, 5.5f * macroDub_), 0.7f, sr);  // 30 Hz … 1,4 kHz
                    dubLp_[ch].imposta(7000.0f, 0.7f, sr);  // il nastro non ha gli alti più acuti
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
                    const double wow = 1.0 + 0.0015 * std::sin(2.0 * 3.14159265358979 * faseWow_);
                    const float dl = dub_.leggiHermite(dub_.l, ritardoDub_ * wow);
                    const float dr = dub_.leggiHermite(dub_.r, ritardoDub_ * wow * 1.007);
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
            default: {  // REVERB (piastra): knob 2 (Y) va dalla stanza piccola all'arioso (15/12, scelta dell'utente
                // dopo le prove audio "5 stanza piccola" e "6 solo alti arioso"): tutti i valori sfumano con la manopola
                const float sr = static_cast<float>(sr_);
                if (yRev_ < 0.0f) yRev_ = p1[kReverb];
                const float escursioneMax = static_cast<float>(kEscursione) * scalaRev_;
                const double passoMod = 2.0 * 3.14159265358979 * 0.9 / sr_;
                const double cw = std::cos(passoMod), sw = std::sin(passoMod);
                // ducking: inviluppo veloce della traccia (attacco 3 ms, rilascio 150 ms) rispetto alla sua media di ~1 s:
                // sui colpi (sopra la media) la coda scende, tra un colpo e l'altro torna piena; un suono tenuto non la abbassa
                const float attDuck = 1.0f - std::exp(-1.0f / (0.003f * sr)), rilDuck = 1.0f - std::exp(-1.0f / (0.15f * sr));
                const float kMedio = 1.0f - std::exp(-1.0f / (1.0f * sr));
                const float lisciaDuck = 1.0f - std::exp(-1.0f / (0.01f * sr));
                const float kLisciaY = 1.0f - std::exp(-1.0f / (0.05f * sr));
                constexpr float kTetto = 0.7f;  // la coda resta almeno 3 dB sotto la traccia
                const auto fine = [](const Ritardo& r) { return static_cast<int>(r.b.size()) - 2; };  // = la sua lunghezza
                const auto T = [&](const Ritardo& r, int k) { return r.leggi(std::max(1, static_cast<int>(k * scalaRev_))); };
                // prime riflessioni della stanza piccola (sinistra / destra diverse: lo spazio resta largo)
                constexpr float kErL[5] = {0.0043f, 0.0097f, 0.0151f, 0.0213f, 0.0297f};
                constexpr float kErR[5] = {0.0061f, 0.0119f, 0.0173f, 0.0247f, 0.0331f};
                constexpr float kErG[5] = {0.8f, 0.6f, 0.5f, 0.4f, 0.3f};
                const auto misto = [](float a, float b, float y) { return a + (b - a) * y; };
                const auto mistoLog = [](float a, float b, float y) { return a * std::pow(b / a, y); };
                // valori del pezzo (ricalcolati ogni 16 campioni dalla Y lisciata)
                float decad = 0.0f, smorza = 0.0f, preBersaglio = 0.0f, escursione = 0.0f, diff = 1.0f, er = 0.0f;
                float guadagno = 1.0f, cala = 1.0f;
                for (int i = 0; i < n; ++i) {
                    yRev_ += kLisciaY * (p1[kReverb] - yRev_);
                    if (i % 16 == 0) {
                        const float y = std::clamp(yRev_, 0.0f, 1.0f);
                        const float rt60 = mistoLog(0.5f, 2.0f, y);  // stanza piccola 0,5 s → arioso 2 s
                        const float giro = static_cast<float>(kGiroAnello * kGrandezza / kFsPiastra);
                        decad = std::pow(10.0f, -3.0f * giro / (4.0f * rt60));
                        cala = std::exp(-6.9078f / (rt60 * sr));  // il tetto cala come la coda
                        // DAMP (solo MIDI generico, a metà = come la stanza) sposta lo smorzamento di ±1 ottava
                        const float damp = mistoLog(7000.0f, 14000.0f, y) * std::pow(2.0f, -2.0f * (p2[kReverb] - 0.5f));
                        smorza = std::exp(-2.0f * kPi * std::min(damp, 0.45f * sr) / sr);
                        preBersaglio = misto(0.003f, 0.025f, y) * sr;
                        escursione = escursioneMax * misto(0.5f, 1.0f, y);
                        diff = misto(0.9f, 1.0f, y);
                        er = 0.6f * std::clamp(1.0f - 1.6f * y, 0.0f, 1.0f);  // le prime riflessioni spariscono verso l'arioso
                        // entrata: bassi tolti da 300 Hz (stanza) a 1,5 kHz (arioso), alti fino a 11 → 15 kHz
                        const float hp = mistoLog(300.0f, 1500.0f, y);
                        revHp_.imposta(hp, 0.7071f, sr);
                        revHp2_.imposta(hp, 0.7071f, sr);
                        revLp_.imposta(mistoLog(11000.0f, 15000.0f, y), 0.7071f, sr);
                        // livello: alla manopola ore 12 la coda ~10 dB sotto la traccia per tutta la corsa (misurato sui
                        // brani dell'utente; l'arioso ha meno energia perché senza medi)
                        guadagno = mistoLog(1.18f, 1.10f, y);
                    }
                    if (decad_ < 0.0f) decad_ = decad;
                    if (preRitardo_ < 0.0f) preRitardo_ = preBersaglio;
                    m = verso(m, bersaglio, kRampa_);
                    wet = verso(wet, w[kReverb], kRampa_);
                    // il pre-ritardo cambia piano (max 2% di velocità): muovendo la manopola il tono non scivola
                    preRitardo_ += std::clamp(preBersaglio - preRitardo_, -0.02f, 0.02f);
                    // il decadimento è un guadagno nell'anello: lisciato, niente scatti
                    decad_ = verso(decad_, decad, kRampa_);
                    const float dec = decad_, diff2 = std::clamp(dec + 0.15f, 0.25f, 0.5f);
                    float lp, hp, hp2, x, scarto;
                    revHp_.processa(0.5f * (l[i] + r[i]), lp, hp);
                    revHp2_.processa(hp, lp, hp2);
                    revLp_.processa(hp2, x, scarto);
                    preRev_.scrivi(x * m);
                    erRev_.scrivi(x * m);
                    float d = preRev_.leggiF(preRitardo_);
                    for (int k = 0; k < 4; ++k) d = diffusori_[k].passa(d, diffusori_[k].r.leggi(diffusori_[k].n), kGDiffusori[k] * diff);
                    // oscillatore in quadratura: le due metà modulate in modo diverso
                    const double s2 = modS_ * cw + modC_ * sw, c2 = modC_ * cw - modS_ * sw;
                    modS_ = s2;
                    modC_ = c2;
                    const float mod[2] = {static_cast<float>(modS_), static_cast<float>(modC_)};
                    // ogni metà riceve l'entrata più la fine dell'altra metà
                    const float entra[2] = {d + dec * anelloD2_[1].leggi(fine(anelloD2_[1])),
                                            d + dec * anelloD2_[0].leggi(fine(anelloD2_[0]))};
                    for (int h = 0; h < 2; ++h) {
                        auto& ap1 = anelloAp1_[h];
                        const float a = ap1.passa(entra[h], ap1.r.leggiF(static_cast<float>(ap1.n) + escursione * mod[h]), -0.7f * diff);
                        const float dl = anelloD1_[h].leggi(fine(anelloD1_[h]));
                        anelloD1_[h].scrivi(a);
                        anelloLp_[h] = dl + (anelloLp_[h] - dl) * smorza;
                        auto& ap2 = anelloAp2_[h];
                        anelloD2_[h].scrivi(ap2.passa(anelloLp_[h] * dec, ap2.r.leggi(ap2.n), diff2));
                    }
                    float yl = guadagno * (T(anelloD1_[1], 266) + T(anelloD1_[1], 2974) - T(anelloAp2_[1].r, 1913) +
                                                T(anelloD2_[1], 1996) - T(anelloD1_[0], 1990) - T(anelloAp2_[0].r, 187) -
                                                T(anelloD2_[0], 1066));
                    float yr = guadagno * (T(anelloD1_[0], 353) + T(anelloD1_[0], 3627) - T(anelloAp2_[0].r, 1228) +
                                                T(anelloD2_[0], 2673) - T(anelloD1_[1], 2111) - T(anelloAp2_[1].r, 335) -
                                                T(anelloD2_[1], 121));
                    if (er > 0.0f)
                        for (int k = 0; k < 5; ++k) {
                            yl += guadagno * er * kErG[k] * erRev_.leggi(static_cast<int>(kErL[k] * sr));
                            yr += guadagno * er * kErG[k] * erRev_.leggi(static_cast<int>(kErR[k] * sr));
                        }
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
                    picco = std::max(picco, std::fabs(yl) + std::fabs(yr));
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

    // oltre ore 12 la traccia sfuma (al massimo resta solo l'effetto); vale l'effetto acceso con la manopola più alta
    float seccoBers = 1.0f;
    for (int e = 0; e < 3; ++e)
        if (on[e]) seccoBers = std::min(seccoBers, e == kReverb ? std::max(kSeccoMinRev, seccoDi(w[e])) : seccoDi(w[e]));
    for (int i = 0; i < n; ++i) {
        seccoFx_ = verso(seccoFx_, seccoBers, kRampa_);
        l[i] = l[i] * seccoFx_ + wL_[i];
        r[i] = r[i] * seccoFx_ + wR_[i];
    }
}

}  // namespace djaaay
