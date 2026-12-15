#include "Campionatore.h"

#include <algorithm>
#include <cmath>

namespace djaaay {

Campionatore::Campionatore() {
    for (int i = 0; i < kPad; ++i) {
        modo[i].store(kUnaVolta);
        inizio[i].store(0.0f);
        fine[i].store(0.0f);
        aTempo[i].store(false);
        bpm[i].store(0.0f);
        suona_[i].store(false);
        avanzamento_[i].store(0.0f);
    }
}

Campionatore::~Campionatore() {
    for (auto& v : voci_) {
        Traccia::rilascia(v.traccia);
        Traccia::rilascia(v.tracciaCoda);
    }
    ComandoCampionatore c;
    while (comandi_.ricevi(c)) Traccia::rilascia(c.traccia);
    raccogliTracceVecchie();
}

void Campionatore::prepara(double sampleRateUscita) {
    srUscita_ = sampleRateUscita;
    passoEntrata_ = static_cast<float>(1.0 / (0.002 * sampleRateUscita));  // 2 ms
    passoUscita_ = static_cast<float>(1.0 / (0.008 * sampleRateUscita));   // 8 ms
    passoRilascio_ = static_cast<float>(1.0 / (0.06 * sampleRateUscita));  // 60 ms: coda leggera lasciando il tasto
}

void Campionatore::carica(int pad, Traccia* t) {
    ComandoCampionatore c;
    c.tipo = ComandoCampionatore::Carica;
    c.pad = pad;
    c.traccia = t;
    if (pad < 0 || pad >= kPad || !invia(c)) Traccia::rilascia(t);
}

void Campionatore::raccogliTracceVecchie() {
    Traccia* t = nullptr;
    while (daLiberare_.ricevi(t)) Traccia::rilascia(t);
}

void Campionatore::liberaCoda(Voce& v) {
    if (v.tracciaCoda && !daLiberare_.inviaSenzaLock(v.tracciaCoda)) {
        // coda piena: meglio perdere memoria che liberarla nel thread audio
    }
    v.tracciaCoda = nullptr;
}

void Campionatore::parti(Voce& v, double da) {
    if (v.traccia == nullptr) return;
    // il suono che stava andando sfuma mentre riparte dall'inizio (al posto di un'eventuale coda di un suono tolto;
    // a pad fermo quella coda continua)
    if (v.attiva && v.guadagno > 0.0f) {
        liberaCoda(v);
        v.posCoda = v.pos;
        v.guadagnoCoda = v.guadagno;
    }
    v.pos = da;
    v.guadagno = 0.0f;
    v.attiva = true;
    v.spegni = false;
    v.rilascio = false;
}

void Campionatore::taglio(int pad, const Traccia& t, double& a, double& b) const {
    const auto n = static_cast<double>(t.frame());
    const double sr = t.sampleRate;
    a = std::clamp(static_cast<double>(inizio[pad].load(std::memory_order_relaxed)) * sr, 0.0, n);
    b = static_cast<double>(fine[pad].load(std::memory_order_relaxed)) * sr;
    if (b <= a || b > n) b = n;
    if (b - a < 0.005 * sr) a = std::max(0.0, b - 0.005 * sr);  // almeno 5 ms
}

void Campionatore::applica(const ComandoCampionatore& c) {
    if (c.pad < 0 || c.pad >= kPad) {
        Traccia::rilascia(c.traccia);  // non succede: carica() controlla il pad
        return;
    }
    Voce& v = voci_[c.pad];
    const int m = modo[c.pad].load(std::memory_order_relaxed);
    double a = 0.0, b = 0.0;
    if (v.traccia != nullptr) taglio(c.pad, *v.traccia, a, b);
    switch (c.tipo) {
        case ComandoCampionatore::Carica:
        case ComandoCampionatore::Togli:
        {
            // il suono che stava andando sfuma come coda (niente click), poi si libera
            Voce nuova;
            nuova.traccia = c.tipo == ComandoCampionatore::Carica ? c.traccia : nullptr;
            if (v.traccia && v.attiva && v.guadagno > 0.0f) {
                liberaCoda(v);
                nuova.tracciaCoda = v.traccia;
                nuova.posCoda = v.pos;
                nuova.guadagnoCoda = v.guadagno;
            } else {
                liberaCoda(v);
                if (v.traccia && !daLiberare_.inviaSenzaLock(v.traccia)) {
                }
            }
            v = nuova;
            break;
        }
        case ComandoCampionatore::Premi:
            v.premuto = true;
            if (m == kLoopPad && v.inAttesa) {
                v.inAttesa = false;  // ripremuto prima della battuta: non parte
            } else if (m == kLoopPad && v.attiva && !v.spegni) {
                v.spegni = true;  // loop acceso: si spegne
                v.rilascio = true;
            } else if (aTempo[c.pad].load(std::memory_order_relaxed) && bpm[c.pad].load(std::memory_order_relaxed) > 0.0f &&
                       bps_ > 0.0) {
                v.inAttesa = true;  // parte sulla prossima battuta (render)
            } else {
                parti(v, a);
            }
            break;
        case ComandoCampionatore::Lascia:
            v.premuto = false;
            if (m == kTieni) {
                v.inAttesa = false;
                if (v.attiva && !v.spegni) {
                    v.spegni = true;
                    v.rilascio = true;
                }
            }
            break;
        case ComandoCampionatore::Ferma:
            for (auto& w : voci_) {
                w.inAttesa = false;
                if (w.attiva) w.spegni = true;
            }
            break;
    }
}

void Campionatore::render(float* l, float* r, int frame) {
    ComandoCampionatore c;
    while (comandi_.ricevi(c)) applica(c);

    for (int p = 0; p < kPad; ++p) {
        Voce& v = voci_[p];
        const Traccia* t = v.traccia;
        const Traccia* tc = v.tracciaCoda ? v.tracciaCoda : t;
        const bool pronto = t != nullptr && t->frame() > 0;
        if (v.guadagnoCoda <= 0.0f || tc == nullptr) {
            v.guadagnoCoda = 0.0f;
            liberaCoda(v);
        }
        if ((!pronto || (!v.attiva && !v.inAttesa)) && v.guadagnoCoda <= 0.0f) {
            suona_[p].store(false, std::memory_order_relaxed);
            continue;
        }
        const bool loop = modo[p].load(std::memory_order_relaxed) == kLoopPad;
        const float bpmPad = bpm[p].load(std::memory_order_relaxed);
        const bool aTempoQui = aTempo[p].load(std::memory_order_relaxed) && bpmPad > 0.0f && bps_ > 0.0;
        // A TEMPO: ai BPM del deck che suona (entro metà / doppio)
        if (aTempoQui) v.rapporto = std::clamp(bps_ * 60.0 / bpmPad, 0.5, 2.0);
        else if (!v.attiva) v.rapporto = 1.0;
        const double passo = pronto ? t->sampleRate / srUscita_ * v.rapporto : 1.0;
        // in attesa della battuta; se non c'è più un deck a tempo parte subito
        const int colpo = aTempoQui ? static_cast<int>(std::ceil(colpo_)) : 0;
        double a = 0.0, n = 1.0;
        if (pronto) taglio(p, *t, a, n);
        // taglio scelto in EDIT: i giri e le fini sfumano (dopo la fine c'è altro suono, il giro non è quello del file)
        const bool tagliato = pronto && (n < static_cast<double>(t->frame()) || a > 0.0);
        const auto fineK = static_cast<int64_t>(n);
        const double sfuma = passo / static_cast<double>(passoUscita_);  // frame della dissolvenza d'uscita
        for (int i = 0; i < frame; ++i) {
            if (v.inAttesa && pronto && i >= colpo) {
                v.inAttesa = false;
                parti(v, a);
            }
            if (pronto && v.attiva) {
                if (v.spegni) {
                    // rilascio: discesa a curva (quadrato della rampa), morbida alla fine
                    v.guadagno -= v.rilascio ? passoRilascio_ * std::max(0.25f, 2.0f * v.guadagno) : passoUscita_;
                    if (v.guadagno <= 0.0f) {
                        v.guadagno = 0.0f;
                        v.attiva = false;
                    }
                } else if (v.guadagno < 1.0f) {
                    v.guadagno = std::min(1.0f, v.guadagno + passoEntrata_);
                }
            }
            if (pronto && v.attiva) {
                // taglio di EDIT durante la sfumata lunga: sulla fine scelta si chiude in 8 ms (niente giro netto né suono oltre)
                if (tagliato && v.rilascio && v.pos + sfuma >= n) v.rilascio = false;
                if (tagliato && !v.spegni) {
                    if (loop && v.pos > a && v.pos + sfuma >= n) {
                        // giro su un taglio: il pezzo riparte un po' prima dell'inizio, così è all'inizio quando quello
                        // vecchio (che sfuma come coda) arriva alla fine: lunghezza giusta, niente click
                        parti(v, std::max(0.0, a - (n - v.pos)));
                    } else if (!loop && v.pos + sfuma >= n) {
                        v.spegni = true;  // finisce sfumando sulla fine scelta
                    }
                }
                const auto k = static_cast<int64_t>(v.pos);
                const float f = static_cast<float>(v.pos - static_cast<double>(k));
                // nel loop il campione dopo l'ultimo è il primo: il giro non fa click
                const int64_t k1 = (loop && !tagliato && k + 1 >= fineK) ? 0 : k + 1;
                l[i] += (t->campione(k, 0) * (1.0f - f) + t->campione(k1, 0) * f) * v.guadagno;
                r[i] += (t->campione(k, 1) * (1.0f - f) + t->campione(k1, 1) * f) * v.guadagno;
                v.pos += passo;
                if (v.pos >= n) {
                    if (loop && (!v.spegni || v.rilascio)) {  // durante la sfumata del rilascio il loop continua
                        v.pos -= n - a;
                    } else if (!(tagliato && v.spegni)) {  // in dissolvenza dopo un taglio si legge oltre la fine
                        v.attiva = false;  // finito il suono
                        v.guadagno = 0.0f;
                    }
                }
            }
            if (v.guadagnoCoda > 0.0f) {
                // riletta qui: un giro del loop (parti) può aver appena lasciato la coda del suono sostituito
                const Traccia* sc = v.tracciaCoda ? v.tracciaCoda : t;
                // la coda dello stesso suono va alla sua velocità (il giro del loop incrocia le due voci)
                const double passoCoda = sc->sampleRate / srUscita_ * (v.tracciaCoda ? 1.0 : v.rapporto);
                const auto k = static_cast<int64_t>(v.posCoda);
                l[i] += sc->campione(k, 0) * v.guadagnoCoda;
                r[i] += sc->campione(k, 1) * v.guadagnoCoda;
                v.posCoda += passoCoda;
                v.guadagnoCoda -= passoUscita_;
            }
        }
        if (v.guadagnoCoda <= 0.0f) liberaCoda(v);
        suona_[p].store(v.attiva && !v.spegni, std::memory_order_relaxed);
        avanzamento_[p].store(static_cast<float>(std::clamp((v.pos - a) / (n - a), 0.0, 1.0)), std::memory_order_relaxed);
    }
}

}  // namespace djaaay
