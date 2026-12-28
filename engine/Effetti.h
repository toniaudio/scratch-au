// Effetti per deck (uno per deck, prima del mixer): BEAT ECHO, TAPE, REVERB, ROLL.
// I quattro effetti sono indipendenti e possono suonare insieme (ognuno ha il suo interruttore): prima il ROLL, poi
// BEAT ECHO, TAPE e REVERB in parallelo sul suono che ne esce. Echo e roll seguono il BPM del brano (secondiBattito).
// Le code di eco e riverbero continuano anche dopo averli spenti, come sugli effetti dei mixer veri.
// Le regolazioni sono atomiche; render() gira nel thread audio e non alloca.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Filtri.h"

namespace djaaay {

enum TipoEffetto : int { kEcho = 0, kDub = 1, kReverb = 2, kRoll = 3 };  // kDub = TAPE

// BEAT ECHO: tempo in battiti (knob 2 a scatti: 1/8 · 3/16 · 1/4 · 1/2 · 1/1)
constexpr int kNumBattute = 5;
constexpr float kBattute[kNumBattute] = {0.125f, 0.1875f, 0.25f, 0.5f, 1.0f};
// ROLL: lunghezza in battiti (knob 1 a scatti: 1/32 … 1/1)
// Dry/wet "come i mixer Pioneer" (tabelle dell'utente, 13/12). Manopola: ore 9 = 0,2, ore 12 = 0,5, ore 3 = 0,8.
// Volumi (ampiezza) tra i punti in linea retta.
inline float traPunti(float w, const float (&x)[5], const float (&y)[5]) {
    w = std::min(1.0f, std::max(0.0f, w));
    for (int i = 1; i < 5; ++i)
        if (w <= x[i]) return y[i - 1] + (y[i] - y[i - 1]) * (w - x[i - 1]) / (x[i] - x[i - 1]);
    return y[4];
}
constexpr float kOre[5] = {0.0f, 0.2f, 0.5f, 0.8f, 1.0f};
// ECHO, TAPE, REVERB: effetto 0 · 20 · 50 · 100 · 100%. Traccia piena fino al 90% della corsa, poi giù fino a 0 in
// fondo (14/12, l'utente la perdeva girando troppo; prima 75% a ore 3).
inline float bagnatoDi(float w) { return traPunti(w, kOre, {0.0f, 0.2f, 0.5f, 1.0f, 1.0f}); }
inline float seccoDi(float w) { return std::min(1.0f, std::max(0.0f, (1.0f - w) / 0.1f)); }
// ROLL: stessa tabella (13/12, l'utente vuole la traccia sotto il dub roll)
float semitoniRoll(float param1);  // 0…1 → −12…+12 (con una zona morta al centro)
constexpr int kNumRoll = 6;
constexpr float kBattitiRoll[kNumRoll] = {0.03125f, 0.0625f, 0.125f, 0.25f, 0.5f, 1.0f};
// TAPE: tempo libero dal BPM, 10…1000 ms (knob 1, scala logaritmica)
inline double secondiTape(float knob1) { return 0.010 * std::pow(100.0, static_cast<double>(std::clamp(knob1, 0.0f, 1.0f))); }

class Effetto {
public:
    Effetto();

    // Fuori dal thread audio: alloca linee di ritardo e memoria del roll.
    void prepara(double sampleRate);

    // Per tipo (indice TipoEffetto):
    std::atomic<bool> acceso[4];
    std::atomic<float> dryWet[4];  // bagnatoDi/seccoDi (anche il ROLL); TAPE: + feedback
    std::atomic<float> param1[4];  // TAPE: tempo (secondiTape) · REVERB: stanza (anche la coda) · ROLL: tono (semitoniRoll)
    std::atomic<float> param2[4];  // TAPE ECHO: feedback · REVERB: damp
    std::atomic<int> scelta[4];    // ECHO indice in kBattute, ROLL indice in kBattitiRoll
    std::atomic<float> secondiBattito{0.5f};  // durata di un battito (dal BPM e dal pitch del deck)

    // Filtro unico di tutti gli effetti (28/12): > 0 = l'effetto si applica solo da quella frequenza (Hz) in su, < 0 = solo
    // da lì in giù, 0 = spento (suono identico). La traccia fuori dalla zona resta com'è (anche sotto lo SLIP ROLL).
    std::atomic<float> filtro{0.0f};

    // Thread audio: elabora sul posto un blocco stereo non interleaved. `insert` = ROLL (e la registrazione che
    // usa), `mandate` = ECHO, TAPE, REVERB. Il motore col mixer interno li chiama separati: il ROLL prima del
    // mixer, le mandate dopo fader e crossfader (le code continuano abbassando il fader: "echo out").
    // Battuta frazionaria della griglia all'inizio del prossimo render (thread audio): lo SLIP ROLL parte agganciato lì.
    static constexpr double kSenzaGriglia = -1e12;  // deck fermo, col dito o senza griglia: il roll parte subito
    double battutaQui = kSenzaGriglia;
    void render(float* l, float* r, int frame, bool insert = true, bool mandate = true);

private:
    static constexpr int kPezzo = 256;
    void pezzo(float* l, float* r, int n, bool insert, bool mandate, int fatti);
    void svuota(int e);

    // Linea di ritardo stereo con lettura frazionaria
    struct Linea {
        std::vector<float> l, r;
        int scrivi = 0;
        void prepara(int campioni) {
            l.assign(static_cast<size_t>(campioni), 0.0f);
            r.assign(static_cast<size_t>(campioni), 0.0f);
            scrivi = 0;
            daPulire = 0;
        }
        int daPulire = 0;  // campioni ancora da azzerare: ~1 MB tutto in un blocco audio sarebbe troppo
        void azzera() { daPulire = static_cast<int>(l.size()); }
        void pulisci(int quanti) {
            const int k = std::min(daPulire, quanti);
            const auto da = static_cast<std::ptrdiff_t>(l.size()) - daPulire;
            std::fill(l.begin() + da, l.begin() + da + k, 0.0f);
            std::fill(r.begin() + da, r.begin() + da + k, 0.0f);
            daPulire -= k;
        }
        float leggi(const std::vector<float>& b, double ritardo) const;
        float leggiHermite(const std::vector<float>& b, double ritardo) const;  // cubica: per i ritardi che si muovono
        void avanza(float vl, float vr) {
            l[static_cast<size_t>(scrivi)] = vl;
            r[static_cast<size_t>(scrivi)] = vr;
            if (++scrivi >= static_cast<int>(l.size())) scrivi = 0;
        }
    };

    // Riverbero "a piastra" (struttura pubblicata da J. Dattorro, 1997): pre-ritardo, 4 diffusori, poi un anello di due
    // metà con passa-tutto modulati (la coda non suona metallica), smorzamento, e l'uscita presa in 7 punti per lato
    // (stereo largo e denso).
    struct Ritardo {
        std::vector<float> b;
        int w = 0;
        void prepara(int massimo) {
            b.assign(static_cast<size_t>(std::max(1, massimo)) + 2, 0.0f);
            w = 0;
        }
        void azzera() {
            std::fill(b.begin(), b.end(), 0.0f);
            w = 0;
        }
        // il campione scritto k campioni fa (1 = l'ultimo)
        float leggi(int k) const {
            int i = w - k;
            if (i < 0) i += static_cast<int>(b.size());
            return b[static_cast<size_t>(i)];
        }
        float leggiF(float k) const {
            const int i = static_cast<int>(k);
            const float f = k - static_cast<float>(i);
            const float a = leggi(i);
            return a + (leggi(i + 1) - a) * f;
        }
        void scrivi(float x) {
            b[static_cast<size_t>(w)] = x;
            if (++w >= static_cast<int>(b.size())) w = 0;
        }
    };
    struct Diffusore {  // passa-tutto di Schroeder: `d` è l'uscita della sua linea (ritardo n, o modulato)
        Ritardo r;
        int n = 1;
        float passa(float x, float d, float g) {
            const float v = x + g * d;
            r.scrivi(v);
            return d - g * v;
        }
    };

    // Filtro degli effetti: separatore a 24 dB/ottava, si sceglie quale lato passa. Tra spento, "in su" e "in giù" si
    // sfuma, e il taglio scivola: girando la barra niente click.
    struct FiltroFx {
        float alti = 0.0f, bassi = 0.0f;  // quanto è "in su" / "in giù" (tutti e due 0 = spento)
        float logFc = 0.0f, giro = 0.0f;
        CrossoverLR4 x[4];                // effetto sinistra/destra, traccia sinistra/destra
        bool attivo(float hz, float sr);        // all'inizio di ogni pezzo; false = il suono non passa di qui
        void avanza(float hz, float k, float sr);  // a ogni campione
        float dentro(int ch, float v) {   // la parte dell'effetto che si sente
            float b, a;
            x[ch].separa(v, b, a);
            return (1.0f - alti - bassi) * v + alti * a + bassi * b;
        }
        // SLIP ROLL: la traccia sotto. `secco` = quanta ne passa dentro la zona; fuori è sempre piena. Mentre il roll suona
        // (giro → 1) fa lo stesso giro di fase del filtro: senza, vicino al taglio traccia e ripetizione si annullavano.
        float traccia(int ch, float v, float secco) {
            float b, a;
            x[2 + ch].separa(v, b, a);
            return (v + giro * (alti + bassi) * (b + a - v)) * secco + (1.0f - secco) * (alti * b + bassi * a);
        }
    };
    FiltroFx filtroRoll_, filtroMandate_;

    double sr_ = 48000.0;
    float kRampa_ = 0.0f;   // smoothing per campione (~15 ms) di mandate e livelli
    float kTempo_ = 0.0f;   // smoothing del tempo di ritardo (~80 ms: cambiando tempo l'eco "scivola")
    int incrocioMin_ = 0, incrocioMax_ = 0;  // dissolvenza ai salti del roll: fino a 10 ms (meno sui pezzi corti)

    // Mandate (quanto segnale entra nell'effetto), livelli e "vita" delle code
    float mandata_[3] = {0.0f, 0.0f, 0.0f};  // echo, dub, reverb
    float wet_[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    int vita_[3] = {0, 0, 0};                 // campioni da elaborare ancora dopo che la mandata è a zero

    // ECHO
    Linea eco_;
    double ritardoEco_ = 0.0;
    double ritardoEcoNuovo_ = 0.0;  // cambiando TEMPO a scatti si sfuma dalla vecchia distanza alla nuova
    float passaEco_ = 0.0f;         // 0 = nessun passaggio; altrimenti a che punto è (…1)
    FiltroSVF ecoHp_[2], ecoLp_[2];  // passa-banda nel giro: le ripetizioni non impastano i bassi
    // TAPE
    Linea dub_;
    double ritardoDub_ = 0.0;        // lisciato piano: girando il knob il tono scivola come un nastro
    float macroDub_ = 0.0f;          // knob 2 lisciato
    float kNastro_ = 0.0f;
    FiltroSVF dubLp_[2], dubHp_[2];
    double faseWow_ = 0.0;
    // REVERB: due piastre di Dattorro fisse (15/12, scelta dell'utente): "stanza piccola" e "ampia", la Y sfuma l'uscita
    // dall'una all'altra (ricevono sempre entrambe il suono, così girando cambia anche la coda già partita; la grandezza di una piastra non può cambiare mentre
    // suona senza far scivolare il tono)
    struct Piastra {
        float scala = 1.0f;          // frequenza / 29761 Hz × grandezza
        float preRitardo = 1.0f;     // campioni
        float decad = 0.0f, dampHz = 8000.0f, smorza = 0.0f, escursione = 0.0f, diff = 1.0f, prime = 0.0f, guadagno = 1.0f;
        float rt60 = 1.0f;
        Ritardo pre, riflessioni;
        Diffusore diffusori[4];
        Diffusore ap1[2], ap2[2];    // [0] = metà sinistra, [1] = destra
        Ritardo d1[2], d2[2];
        float lp[2] = {0.0f, 0.0f};
        FiltroSVF hp1, hp2, lpEntrata;
        // grandezza (× la piastra originale), RT60, pre-ritardo (s), entrata hp…lp (Hz), smorzamento (Hz), diffusione,
        // modulazione (× 16 campioni), prime riflessioni, guadagno d'uscita
        void prepara(double sr, double grandezza, float rt60s, float preS, float hpHz, float lpHz, float damp, float diffusione,
                     float modulazione, float primeRiflessioni, float uscita);
        void impostaDamp(float scalaDamp, double sr);  // DAMP (MIDI): × 2^±1
        void azzera();
        void passa(float x, const float mod[2], double sr, float& yl, float& yr);
    };
    Piastra stanza_, ampia_;
    float yRev_ = -1.0f;                     // knob 2 lisciato (stanza → ampia)
    double modS_ = 0.0, modC_ = 1.0;         // oscillatore della modulazione (~1 Hz)
    // tetto: la coda resta sotto la traccia (salvo i 3 ms dell'attacco)
    float invTraccia_ = 0.0f, invCoda_ = 0.0f, tettoRev_ = 1.0f;
    float envDuck_ = 0.0f, envMedio_ = 0.0f, duck_ = 1.0f;  // REVERB: la coda si fa da parte sui colpi della traccia
    float kAttaccoTetto_ = 0.0f, kRilascioTetto_ = 0.0f;
    // ROLL: ripete l'ultimo pezzo del deck (registrato di continuo). Due voci: a ogni salto (ripartenza a tempo o
    // giro del pezzo) quella vecchia sfuma mentre entra la nuova, a potenza costante: niente click né buchi.
    struct VoceRoll {
        double pos = 0.0;        // dentro al pezzo, in campioni (oltre la fine solo mentre sfuma)
        double lunghezza = 1.0;  // del pezzo che legge (cambiando lunghezza quella vecchia sfuma col suo)
        int64_t ancora = 0;      // fine del pezzo nella memoria (ripremendo, la voce vecchia sfuma sul suo)
    };
    float leggiRoll(const VoceRoll& v, double passo, bool indietro, bool sinistro) const;
    std::vector<float> catturaL_, catturaR_;  // ultimi secondi del deck
    int64_t catturati_ = 0;
    int64_t rollAncora_ = 0;   // il pezzo che si ripete è quello appena prima di qui
    // voce che suona (entra in dissolvenza dopo ogni salto) e voci vecchie che sfumano; se i salti si accavallano
    // (cambi di lunghezza mentre sfuma) ogni voce sfuma dal volume che aveva: mai uno stacco
    struct Uscente {
        VoceRoll v;
        int resto = 0, durata = 1;
        float g0 = 0.0f;
    };
    static constexpr int kUscenti = 3;
    VoceRoll voce_;
    int entrata_ = 0, lungEntrata_ = 1;  // campioni di dissolvenza in entrata che mancano
    Uscente uscenti_[kUscenti];
    double periodo_ = 0.0;     // campioni dall'ultima ripartenza
    double trascorsiRoll_ = 0.0;  // campioni da quando il roll si è acceso
    double rapporto_ = 1.0;    // velocità di lettura (tono) lisciata
    bool rollVivo_ = false;
    int64_t attesa_ = 0;         // campioni passati ad aspettare la griglia
    bool rollPremuto_ = false;   // per riconoscere una nuova pressione (anche durante la coda)
    float seccoRoll_ = 1.0f;     // quanta traccia passa sotto il roll (lisciato, ~3 ms)
    float kRampaRoll_ = 0.0f;
    float consumo_ = 1.0f;       // SLIP ROLL: avanzamento della sfumata di rilascio (1 = pieno, 0 = finito)
    float wL_[kPezzo], wR_[kPezzo], secco_[kPezzo];
};

}  // namespace djaaay
