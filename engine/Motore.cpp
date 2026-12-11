#include "Motore.h"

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
    timecode.prepara(sampleRate);
}

void Motore::leggiTimecode(int n) {
    // Di solito arriva tanto audio quanto se ne suona; se l'ingresso è indietro se ne legge di più (fino al
    // doppio) per recuperare, e la velocità si distribuisce sui campioni di uscita.
    const int disponibili = ingresso.disponibili();
    const int k = ingresso.leggi(inL_, inR_, std::min(disponibili, disponibili > 2 * n ? 2 * n : n));
    if (k > 0) {
        timecode.processa(inL_, inR_, k, velIn_);
        for (int i = 0; i < n; ++i) velTc_[i] = velIn_[std::min(k - 1, i * k / n)];
        ultimaVel_ = velIn_[k - 1];
        senzaIngresso_ = 0;
    } else {
        // niente audio dalla scheda: per un attimo si tiene l'ultima velocità, poi il disco si ferma
        senzaIngresso_ += n;
        if (senzaIngresso_ > static_cast<int64_t>(0.05 * sr_)) ultimaVel_ = 0.0f;
        std::fill(velTc_, velTc_ + n, ultimaVel_);
    }
    if (k > 0 && dvsAssoluta.load(std::memory_order_relaxed) && timecode.posizioneValida()) {
        for (auto& d : deck)
            d.dvsPosizione(timecode.posizioneSecondi(), timecode.appenaRiacquisito(), timecode.dopoSilenzio(),
                           dvsProtezione.load(std::memory_order_relaxed));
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
        const bool dvs = deck[0].dvs.load(std::memory_order_relaxed) || deck[1].dvs.load(std::memory_order_relaxed);
        // il timecode si legge anche senza deck in DVS: serve alla taratura (scope, qualità) nelle opzioni
        if (dvs || ingresso.disponibili() > 0) leggiTimecode(n);
        sincronizza(n);
        deck[0].render(aL_, aR_, n, dvs ? velTc_ : nullptr);
        deck[1].render(bL_, bR_, n, dvs ? velTc_ : nullptr);
        campionatore.render(bL_, bR_, n);  // si somma al deck B (in One Deck il deck B è fermo)
        effetto[0].render(aL_, aR_, n);
        effetto[1].render(bL_, bR_, n);
        if (scheda && mixer.esterno.load(std::memory_order_relaxed)) {
            // mixer esterno: deck A sulle uscite 1-2, deck B sulle 3-4 (il mix lo fa il mixer vero, niente REC)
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
            mixer.render(aL_, aR_, bL_, bR_, master_, n, cuffie_);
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
            mixer.render(aL_, aR_, bL_, bR_, uscita, n);
            registratore.scrivi(uscita, n);
        }
        uscita += static_cast<ptrdiff_t>(canali) * n;
        frame -= n;
    }
}

}  // namespace djaaay
