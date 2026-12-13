#include "Motore.h"

#include "Filtri.h"
#include "SenzaDenormali.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace djaaay {

void Motore::prepara(double sampleRate) {
    sr_ = sampleRate;
    for (auto& d : deck) d.prepara(sampleRate);
    for (auto& e : effetto) e.prepara(sampleRate);
    campionatore.prepara(sampleRate);
    mixer.prepara(sampleRate);
    for (auto& t : timecode) t.prepara(sampleRate);
    kVolC_ = coeffSmooth(0.01f, static_cast<float>(sampleRate));
    kInstrada_ = coeffSmooth(0.08f, static_cast<float>(sampleRate));  // passaggio da un canale all'altro in ~¼ s
}

// Mixer esterno (4 uscite, nessuna libera per il campionatore): il campionatore va sul canale che si sente, sempre
// su UNO solo (diviso su due il volume cambierebbe coi fader del mixer vero, che qui non si vedono). In onda = il deck
// che suona da più tempo (il brano nuovo parte in cuffia col fader giù); si passa all'altro quando smette di suonare.
// Se sul deck in onda si fa scratch (dito, o vinile DVS che non gira regolare) e l'altro suona regolare, intanto
// sull'altro (i tagli del crossfader dello scratch non lo toccano). Nessun deck che suona → tutti e due a −3 dB.
void Motore::instradaCampionatore(int n) {
    const int64_t tenuta = static_cast<int64_t>(sr_);  // 1 s: le pause dello scratch non contano
    const float* l[2] = {aL_, bL_};
    const float* r[2] = {aR_, bR_};
    const float aMedia = 1.0f - std::exp(-static_cast<float>(n) / (0.2f * static_cast<float>(sr_)));
    for (int d = 0; d < 2; ++d) {
        float p = 0.0f;
        for (int i = 0; i < n; ++i) p = std::max(p, std::max(std::fabs(l[d][i]), std::fabs(r[d][i])));
        attivo_[d] = p > 1e-3f ? tenuta : std::max<int64_t>(0, attivo_[d] - n);
        const float v = deck[d].velocita();
        const bool irregolare = deck[d].dvs.load(std::memory_order_relaxed)
                                    ? std::fabs(v - velMedia_[d]) > 0.05f || v < 0.5f
                                    : !deck[d].aMotore();
        velMedia_[d] += (v - velMedia_[d]) * aMedia;
        scratch_[d] = irregolare ? tenuta / 2 : std::max<int64_t>(0, scratch_[d] - n);
    }
    if (inOnda_ < 0 || attivo_[inOnda_] == 0) inOnda_ = attivo_[0] > 0 ? 0 : attivo_[1] > 0 ? 1 : -1;
    int qui = inOnda_;
    if (qui >= 0 && scratch_[qui] > 0 && attivo_[1 - qui] > 0 && scratch_[1 - qui] == 0) qui = 1 - qui;
    const float tA = qui < 0 ? 0.70710678f : qui == 0 ? 1.0f : 0.0f;
    const float tB = qui < 0 ? 0.70710678f : qui == 1 ? 1.0f : 0.0f;
    for (int i = 0; i < n; ++i) {
        gA_ = tA + (gA_ - tA) * kInstrada_;
        gB_ = tB + (gB_ - tB) * kInstrada_;
        aL_[i] += sL_[i] * gA_;
        aR_[i] += sR_[i] * gA_;
        bL_[i] += sL_[i] * gB_;
        bR_[i] += sR_[i] * gB_;
    }
}

// Campionatore A TEMPO: segue il deck che suona (con la griglia) da più tempo
void Motore::tempoPerCampionatore(int n) {
    int rif = -1;
    for (int d = 0; d < 2; ++d) {
        suonaDa_[d] = deck[d].suona() && deck[d].haGriglia() ? suonaDa_[d] + n : 0;
        if (suonaDa_[d] > 0 && (rif < 0 || suonaDa_[d] > suonaDa_[rif])) rif = d;
    }
    const double durata = rif >= 0 ? deck[rif].durataMediaQui() : 0.0;
    if (rif < 0 || durata <= 0.0) {
        campionatore.tempo(0.0, 0.0);
        return;
    }
    const double bps = deck[rif].rapportoBase() / durata;
    const double b = deck[rif].battutaQui();
    campionatore.tempo(bps, (std::ceil(b) - b) / bps * sr_);
}

void Motore::leggiTimecode(int t, int n) {
    // Di solito arriva tanto audio quanto se ne suona; se l'ingresso è indietro se ne legge di più (fino al
    // doppio) per recuperare, e la velocità si distribuisce sui campioni di uscita.
    const int disponibili = ingresso[t].disponibili();
    const int k = ingresso[t].leggi(inL_, inR_, std::min(disponibili, disponibili > 2 * n ? 2 * n : n));
    float* vel = velTc_[t];
    double fatto = 0.0;  // strada del vinile letta in questo blocco, meno quella data al deck
    if (k > 0) {
        timecode[t].processa(inL_, inR_, k, velIn_);
        for (int j = 0; j < k; ++j) fatto += velIn_[j];
        for (int i = 0; i < n; ++i) fatto -= vel[i] = velIn_[std::min(k - 1, i * k / n)];
        ultimaVel_[t] = velIn_[k - 1];
        senzaIngresso_[t] = 0;
    } else {
        // niente audio dalla scheda: per un attimo si tiene l'ultima velocità, poi il disco si ferma
        senzaIngresso_[t] += n;
        if (senzaIngresso_[t] > static_cast<int64_t>(0.05 * sr_)) ultimaVel_[t] = 0.0f;
        std::fill(vel, vel + n, ultimaVel_[t]);
        fatto = -static_cast<double>(ultimaVel_[t]) * n;
    }
    // Ingresso e uscita non arrivano sempre a blocchi uguali (pacchetti USB, recupero del ritardo): la velocità
    // stirata sul blocco d'uscita farebbe al deck più o meno strada del vinile. La differenza si restituisce in ~20 ms
    // (al massimo 0,1 di velocità), così nello scratch la strada torna sempre uguale.
    debitoTc_[t] = std::clamp(debitoTc_[t] + fatto, -0.1 * sr_, 0.1 * sr_);
    const double quota = std::clamp(debitoTc_[t] / std::max(static_cast<double>(n), 0.02 * sr_), -0.1, 0.1);
    double strada = 0.0;
    for (int i = 0; i < n; ++i) strada += vel[i] += static_cast<float>(quota);
    debitoTc_[t] -= quota * n;
    const Timecode& tc = timecode[t];
    if (k > 0 && tc.posizioneValida()) {
        // il deck deve arrivare dove il vinile è a fine blocco: lo si confronta col vinile meno la strada del blocco
        // e quella ancora da dare (il debito la restituisce da solo: l'aggancio non deve correggerla due volte)
        const double inizio = tc.posizioneSecondi() - (strada + debitoTc_[t]) / sr_;
        const bool due = dueGiradischi.load(std::memory_order_relaxed);
        for (int d = 0; d < 2; ++d) {
            if (due && d != t) continue;  // con due giradischi ognuno comanda solo il suo deck
            deck[d].dvsPosizione(inizio, dvsAssoluta.load(std::memory_order_relaxed), tc.appenaRiacquisito(),
                                 tc.dopoSilenzio(), dvsProtezione.load(std::memory_order_relaxed));
        }
    }
}

// SYNC, come sui programmi da DJ. Tempo: chi segue va al tempo della guida moltiplicato per il rapporto tra le due
// griglie (durata media delle battute, ±8: le imprecisioni delle singole battute non lo fanno ballare; con le griglie
// fisse è costante). Il pitch della guida passa subito, senza ritardo: se la si muove, chi segue si muove con lei e la
// fase non si perde; solo il rapporto tra le griglie (che cambia nei mix) si liscia in ~1 s.
// Fase: si allinea con un salto solo in momenti precisi — chi segue parte, salta, finisce uno scratch o viene
// agganciato; la guida salta o riparte (Play, fine scratch, fine loop corto), ma solo se chi segue non è in onda
// (fader o crossfader chiusi): un deck che si sente non salta mai per colpa dell'altro. Mai da solo mentre suona.
// Il resto lo fa una correzione dolce e continua (niente soglie a scatto): di solito impercettibile (max 0,4%), più
// decisa solo se si resta indietro di molto (un brano del mix che accelera). Se chi segue è in onda e la guida no
// (la si prepara in cuffia) si tiene solo il tempo: niente pitch che si piega sul master. Mentre si tocca il disco,
// col DVS o con un loop più corto di una battuta (la fase salta a ogni giro) si tiene solo il tempo.
void Motore::sincronizza(int n) {
    bool appenaLibero[2];  // il deck ha appena ripreso a suonare da solo (a motore, senza loop corto)
    for (int d = 0; d < 2; ++d) {
        // niente aRegime qui: con un pitch che cambia (fader MIDI a scatti) uscirebbe e rientrerebbe di continuo
        const bool libero = deck[d].suona() && deck[d].aMotore() && !deck[d].loopCorto();
        appenaLibero[d] = libero && !liberoPrima_[d];
        liberoPrima_[d] = libero;
    }
    for (int d = 0; d < 2; ++d) {
        Deck& segue = deck[d];
        Deck& guida = deck[1 - d];
        // se il SYNC fosse acceso su tutti e due (non dovrebbe), il deck B segue l'A e non viceversa
        const bool attivo = segue.sincro.load(std::memory_order_relaxed) &&
                            !(d == 0 && guida.sincro.load(std::memory_order_relaxed));
        if (!attivo || !segue.haGriglia() || !guida.haGriglia()) {
            segue.impostaSincro(0.0, 0.0);
            griglie_[d] = 0.0;
            continue;
        }
        const bool segueInOnda = mixer.inOnda(d), guidaInOnda = mixer.inOnda(1 - d);
        if (appenaLibero[d] || (!segueInOnda && (guida.salti() != saltiGuida_[d] || appenaLibero[1 - d])))
            segue.chiediAllineamento();
        saltiGuida_[d] = guida.salti();
        // rapporto tra le griglie: anche quando uno dei due brani cambia tempo (dentro un mix il DJ accelera verso il
        // brano dopo) chi segue resta sulle battute, senza mai saltare di un'ottava (metà o doppio tempo)
        double grezzo = segue.durataMediaQui() / guida.durataMediaQui();
        double& rapporto = griglie_[d];
        if (rapporto > 0.0) {
            while (grezzo > rapporto * 1.4142) grezzo *= 0.5;
            while (grezzo < rapporto * 0.7071) grezzo *= 2.0;
            rapporto = grezzo + (rapporto - grezzo) * std::exp(-static_cast<double>(n) / sr_);
        } else {
            rapporto = grezzo;
        }
        const double base = std::clamp(guida.rapportoBase() * rapporto, 0.25, 4.0);
        // battute al secondo della guida, al suo tempo "di base" (anche se è ferma: chi segue parte già a tempo)
        const double battuteAlSecondo = guida.rapportoBase() / guida.durataMediaQui();
        double correzione = 0.0;  // battute al secondo in più o in meno
        if (guida.suona() && guida.aMotore() && segue.aMotore() && !guida.loopCorto() && !segue.loopCorto() &&
            (guidaInOnda || !segueInOnda)) {
            double scarto = guida.battutaQui() - segue.battutaQui();
            scarto -= std::round(scarto);  // −0,5…+0,5 battute
            if (segue.chiedeAllineamento() && segue.aRegime() && guida.aRegime()) {
                if (std::fabs(scarto) / battuteAlSecondo > 0.002) segue.spostaDiBattute(scarto);
                segue.allineato();
                scarto = 0.0;
            }
            const double ms = std::fabs(scarto) / battuteAlSecondo * 1000.0;
            const double limite = (ms < 8.0 ? 0.004 : std::min(0.03, 0.004 + (ms - 8.0) * 0.001)) * battuteAlSecondo;
            correzione = std::clamp(scarto / 1.5, -limite, limite);
        } else if (segueInOnda) {
            segue.allineato();  // una richiesta rimasta in sospeso non deve far saltare più tardi un deck che si sente
        }
        segue.impostaSincro(base * (1.0 + correzione / battuteAlSecondo), base);
    }
}

void Motore::render(float* uscita, int frame, int canali) {
    SenzaDenormali senza;  // code di riverbero/eco che si spengono: niente calcoli lentissimi
    const bool scheda = canali >= 4;
    while (frame > 0) {
        const int n = std::min(frame, kBlocco);
        const bool dvsA = deck[0].dvs.load(std::memory_order_relaxed), dvsB = deck[1].dvs.load(std::memory_order_relaxed);
        const bool due = dueGiradischi.load(std::memory_order_relaxed);
        // il timecode si legge anche senza deck in DVS: serve alla taratura (scope, qualità) nelle opzioni
        if ((due ? dvsA : dvsA || dvsB) || ingresso[0].disponibili() > 0) leggiTimecode(0, n);
        if (due && (dvsB || ingresso[1].disponibili() > 0)) leggiTimecode(1, n);
        if (!due) ingresso[1].svuota();  // tornando a due giradischi niente segnale vecchio rimasto nell'anello
        sincronizza(n);
        tempoPerCampionatore(n);
        deck[0].render(aL_, aR_, n, dvsA ? velTc_[0] : nullptr);
        deck[1].render(bL_, bR_, n, dvsB ? velTc_[due ? 1 : 0] : nullptr);
        if (suB_ != mixer.campionatoreSuB.load(std::memory_order_relaxed) && campionatore.inSilenzio()) suB_ = !suB_;
        const bool suB = suB_;
        if (suB) campionatore.render(bL_, bR_, n);  // One Deck: si somma al deck B (che è fermo), con gli FX di B
        // mixer esterno: tutto l'FX sul deck (i fader sono fuori); interno: qui solo il ROLL, le mandate dopo i fader
        const bool esterno = scheda && mixer.esterno.load(std::memory_order_relaxed);
        effetto[0].render(aL_, aR_, n, true, esterno);
        effetto[1].render(bL_, bR_, n, true, esterno);
        if (!suB) {
            std::fill(sL_, sL_ + n, 0.0f);
            std::fill(sR_, sR_ + n, 0.0f);
            campionatore.render(sL_, sR_, n);
            const float v = std::clamp(mixer.volumeCampionatore.load(std::memory_order_relaxed), 0.0f, 1.0f);
            for (int i = 0; i < n; ++i) {
                volC_ = v * v + (volC_ - v * v) * kVolC_;
                sL_[i] *= volC_;
                sR_[i] *= volC_;
            }
        }
        const float* exL = suB ? nullptr : sL_;
        const float* exR = suB ? nullptr : sR_;
        if (!esterno) {
            // ECHO, TAPE, REVERB dopo fader e crossfader: abbassando il fader le code continuano ("echo out")
            mixer.canali(aL_, aR_, bL_, bR_, n);
            effetto[0].render(aL_, aR_, n, false, true);
            effetto[1].render(bL_, bR_, n, false, true);
        }
        if (esterno) {
            // mixer esterno: deck A sulle uscite 1-2, deck B sulle 3-4 (il mix lo fa il mixer vero, niente REC)
            if (!suB) instradaCampionatore(n);
            mixer.senzaMixer(aL_, aR_, bL_, bR_, n);
            for (int i = 0; i < n; ++i) {
                float* f = uscita + static_cast<ptrdiff_t>(i) * canali;
                f[0] = aL_[i];
                f[1] = aR_[i];
                f[2] = bL_[i];
                f[3] = bR_[i];
                for (int ch = 4; ch < canali; ++ch) f[ch] = 0.0f;
            }
        } else if (scheda) {
            mixer.somma(aL_, aR_, bL_, bR_, master_, n, cuffie_, exL, exR);
            for (int i = 0; i < n; ++i) {
                float* f = uscita + static_cast<ptrdiff_t>(i) * canali;
                f[0] = master_[2 * i];
                f[1] = master_[2 * i + 1];
                f[2] = cuffie_[2 * i];
                f[3] = cuffie_[2 * i + 1];
                for (int ch = 4; ch < canali; ++ch) f[ch] = 0.0f;
            }
            registratore.scrivi(master_, n);
        } else {
            mixer.somma(aL_, aR_, bL_, bR_, uscita, n, nullptr, exL, exR);
            registratore.scrivi(uscita, n);
        }
        uscita += static_cast<ptrdiff_t>(canali) * n;
        frame -= n;
    }
}

}  // namespace djaaay
