#include "Mixer.h"

#include <algorithm>
#include <cmath>

namespace djaaay {

Guadagni guadagniCrossfader(float x, int curva, bool inverti) {
    x = std::clamp(x, 0.0f, 1.0f);
    if (inverti) x = 1.0f - x;
    switch (curva) {
        case kCurvaLineare:
            return {1.0f - x, x};
        case kCurvaMorbida:
            return {std::cos(x * kPi * 0.5f), std::sin(x * kPi * 0.5f)};
        default:
            return {x >= 1.0f - kFondoTaglio ? 0.0f : 1.0f, x <= kFondoTaglio ? 0.0f : 1.0f};
    }
}

float dbEQ(float m) {
    m = std::clamp(m, 0.0f, 1.0f);
    if (m >= 0.5f) return (m - 0.5f) * 12.0f;
    return -26.0f * std::min(1.0f, (0.5f - m) / (0.5f - kZonaKill));
}

float killEQ(float m) {
    m = std::clamp(m, 0.0f, 1.0f);
    if (m >= kZonaKill) return 1.0f;
    const float v = m / kZonaKill;
    return v * v * (3.0f - 2.0f * v);  // morbido: parte piano dall'inizio della zona e arriva piano al silenzio
}

namespace {

float dbLineare(float db) { return std::pow(10.0f, db / 20.0f); }

// Passa da `da` ad `a` con uno smoothing per blocco; restituisce il nuovo valore.
float avvicina(float da, float a, float coeff) { return a + (da - a) * coeff; }

}  // namespace

void Mixer::prepara(double sampleRate) {
    sr_ = static_cast<float>(sampleRate);
    for (auto& s : st_) {
        for (int c = 0; c < 2; ++c) {
            s.eq[c].imposta(220.0f, 2500.0f, sr_);  // bassi a 220 Hz (scelta dell'utente; prima 250, poi 180)
            s.eq[c].azzera();
            for (auto& b : s.classico[c]) b.azzera();
            s.filtro[c].azzera();
        }
        s.eqImpostato = false;  // coefficienti da rifare alla frequenza nuova
    }
    smooth_ = coeffSmooth(0.001f, sr_);       // crossfader: 1 ms, i tagli restano netti
    rilascio_ = 1.0f - coeffSmooth(0.15f, sr_);
}

void Mixer::canaleRender(int n, float* l, float* r, int frame) {
    Canale& c = canale[n];
    Stato& s = st_[n];
    // Le manopole si avvicinano al valore nuovo in ~10 ms (a blocchi), con rampa dentro il blocco
    const float k = std::exp(-static_cast<float>(frame) / (0.01f * sr_));
    const float kVeloce = std::exp(-static_cast<float>(frame) / (0.002f * sr_));

    const float gain0 = s.gain, alti0 = s.alti, medi0 = s.medi, bassi0 = s.bassi, vol0 = s.volume;
    s.gain = avvicina(s.gain, dbLineare(-12.0f + 24.0f * std::clamp(c.gain.load(), 0.0f, 1.0f)), k);
    s.alti = avvicina(s.alti, killEQ(c.alti.load()), k);
    s.medi = avvicina(s.medi, killEQ(c.medi.load()), k);
    s.bassi = avvicina(s.bassi, killEQ(c.bassi.load()), k);
    // EQ classico (curve morbide da mixer DJ): guadagni lisciati come le manopole; mentre si muovono, coefficienti
    // calcolati ogni 16 campioni e raggiunti in linea retta (a blocchi la manopola che salta faceva un click)
    const float dbB0 = s.dbB, dbM0 = s.dbM, dbA0 = s.dbA;
    s.dbB = avvicina(s.dbB, dbEQ(c.bassi.load()), k);
    s.dbM = avvicina(s.dbM, dbEQ(c.medi.load()), k);
    s.dbA = avvicina(s.dbA, dbEQ(c.alti.load()), k);
    const bool eqFermo = dbB0 == s.dbB && dbM0 == s.dbM && dbA0 == s.dbA && s.eqImpostato;
    s.eqImpostato = true;
    const float v = std::clamp(c.volume.load(), 0.0f, 1.0f);
    s.volume = avvicina(s.volume, v * v, k);

    // Filtro: a sinistra passa-basso (20 kHz → 120 Hz), a destra passa-alto (20 Hz → 5 kHz). Curva lenta come i mixer
    // professionali, anticipata di un'ora (richiesta dell'utente 19/12): quello che era a ore 3 / ore 9 (~3 kHz /
    // ~180 Hz) arriva a ore 2 / ore 10 (quanto^0,5: manopola da 270°, ore 2 = 0,43 → 0,66 = la vecchia ore 3)
    const float f = std::clamp(c.filtro.load(), -1.0f, 1.0f);
    float fc0 = s.fc;
    const float q0 = s.q;
    const float morta = 0.02f;
    const float quanto = std::max(0.0f, std::fabs(f) - morta) / (1.0f - morta);
    const bool vuoleAlto = f > 0.0f;
    float obiettivoMix;
    if (vuoleAlto != s.passaAlto && s.filtroMix > 0.001f) {
        // cambio di tipo con il filtro attivo (es. salto da MIDI): prima sfuma quello vecchio, senza click
        obiettivoMix = 0.0f;
    } else {
        if (vuoleAlto != s.passaAlto) fc0 = s.fc = vuoleAlto ? 20.0f : 20000.0f;  // a volume zero: si riparte dal fondo
        s.passaAlto = vuoleAlto;  // stesso filtro: cambia solo l'uscita usata, a volume zero
        // frequenza lisciata (in scala logaritmica, come la manopola) e non a scalini: sui bassi pieni (medi e alti
        // in kill) ogni scalino del taglio a ogni blocco/fotogramma si sentiva come un gracchio
        const float fcVuole = vuoleAlto ? 20.0f * std::pow(250.0f, std::pow(quanto, 0.9f))
                                        : 20000.0f * std::pow(0.006f, quanto);
        const float fcLog = avvicina(std::log(s.fc), std::log(fcVuole), k);
        s.fc = std::fabs(fcLog - std::log(fcVuole)) < 1e-4f ? fcVuole : std::exp(fcLog);  // arrivato: filtro fermo
        // risonanza (Q 1,6: bozzo di ~+4,5 dB sul taglio, 19/12 "più importante"; prima 1,13 = +2 dB) sopra 400 Hz;
        // sotto 200 Hz Butterworth: sui bassi farebbe "suonare" il filtro e il kick arriverebbe tardi (sembra fuori SYNC)
        s.q = 0.7071f + 0.89f * std::clamp((s.fc - 200.0f) / 200.0f, 0.0f, 1.0f);
        obiettivoMix = quanto > 0.0f ? 1.0f : 0.0f;
    }
    const bool passaAlto = s.passaAlto;
    // Il suono filtrato si svuota: si compensa con un volume che sale morbido (curva a S sulla frequenza in scala
    // logaritmica), lisciato come le manopole (scelte dell'utente): passa-alto da 0 dB a 150 Hz a +2 dB a 1 kHz,
    // passa-basso da 0 dB a 3 kHz a +1 dB a 500 Hz
    const float tc = passaAlto ? std::clamp(std::log(s.fc / 150.0f) / std::log(1000.0f / 150.0f), 0.0f, 1.0f)
                               : std::clamp(std::log(3000.0f / s.fc) / std::log(3000.0f / 500.0f), 0.0f, 1.0f);
    const float compenso0 = s.compenso;
    s.compenso = avvicina(s.compenso, dbLineare((passaAlto ? 2.0f : 1.0f) * tc * tc * (3.0f - 2.0f * tc)), k);
    const float fcLog0 = std::log(fc0), fcLog1 = std::log(s.fc);
    const bool fcFermo = fc0 == s.fc && q0 == s.q;
    if (fcFermo) for (auto& fl : s.filtro) fl.imposta(s.fc, s.q, sr_);
    const float mix0 = s.filtroMix;
    s.filtroMix = avvicina(s.filtroMix, obiettivoMix, obiettivoMix == 0.0f && quanto > 0.0f ? kVeloce : k);

    const float inv = 1.0f / static_cast<float>(frame);
    float picco = 0.0f;
    for (int i = 0; i < frame; ++i) {
        const float t = static_cast<float>(i + 1) * inv;
        if (!eqFermo && i % 16 == 0) {
            const int passi = std::min(16, frame - i);
            const float te = static_cast<float>(i + passi) * inv;
            const float db[3] = {dbB0 + (s.dbB - dbB0) * te, dbM0 + (s.dbM - dbM0) * te, dbA0 + (s.dbA - dbA0) * te};
            s.classico[0][0].imposta(BandaEQ::MensolaBassa, 70.0f, 0.7071f, db[0], sr_, passi);
            s.classico[0][1].imposta(BandaEQ::Campana, 1000.0f, 0.5f, db[1], sr_, passi);
            s.classico[0][2].imposta(BandaEQ::MensolaAlta, 13000.0f, 0.7071f, db[2], sr_, passi);
            for (int b = 0; b < 3; ++b) s.classico[1][b].copiaCoefficienti(s.classico[0][b]);
        }
        if (!fcFermo) {  // taglio che si muove: coefficienti a ogni campione (ogni 16 restava un gracchio, −53 dB)
            s.filtro[0].imposta(std::exp(fcLog0 + (fcLog1 - fcLog0) * t), q0 + (s.q - q0) * t, sr_);
            s.filtro[1].copiaCoefficienti(s.filtro[0]);
        }
        const float g = gain0 + (s.gain - gain0) * t;
        const float ga = alti0 + (s.alti - alti0) * t;
        const float gm = medi0 + (s.medi - medi0) * t;
        const float gb = bassi0 + (s.bassi - bassi0) * t;
        const float gv = vol0 + (s.volume - vol0) * t;
        const float mx = mix0 + (s.filtroMix - mix0) * t;
        const float gc = compenso0 + (s.compenso - compenso0) * t;
        float* canali[2] = {l, r};
        for (int ch = 0; ch < 2; ++ch) {
            float x = canali[ch][i] * g;
            for (auto& banda : s.classico[ch]) x = banda.processa(x);
            float b, m, a;
            s.eq[ch].separa(x, b, m, a);
            const float eq = b * gb + m * gm + a * ga;
            float lp, hp;
            s.filtro[ch].processa(eq, lp, hp);
            const float filtrato = (passaAlto ? hp : lp) * gc;
            const float pre = eq + (filtrato - eq) * mx;
            if (i < kMaxCuffie) (ch == 0 ? preL_[n] : preR_[n])[i] = pre;  // prima del fader: per le cuffie
            const float y = pre * gv;
            picco = std::max(picco, std::fabs(y));
            canali[ch][i] = y;
        }
    }
    c.livello.store(picco, std::memory_order_relaxed);
}

void Mixer::senzaMixer(float* aL, float* aR, float* bL, float* bR, int frame) {
    float* l[2] = {aL, bL};
    float* r[2] = {aR, bR};
    for (int n = 0; n < 2; ++n) {
        float picco = 0.0f;
        for (int i = 0; i < frame; ++i) {
            l[n][i] = std::clamp(l[n][i], -1.0f, 1.0f);
            r[n][i] = std::clamp(r[n][i], -1.0f, 1.0f);
            picco = std::max(picco, std::max(std::fabs(l[n][i]), std::fabs(r[n][i])));
        }
        canale[n].livello.store(picco, std::memory_order_relaxed);
    }
    livelloL.store(0.0f, std::memory_order_relaxed);
    livelloR.store(0.0f, std::memory_order_relaxed);
}

void Mixer::render(float* aL, float* aR, float* bL, float* bR, float* uscita, int frame, float* cuffie,
                   const float* extraL, const float* extraR) {
    canali(aL, aR, bL, bR, frame);
    somma(aL, aR, bL, bR, uscita, frame, cuffie, extraL, extraR);
}

void Mixer::canali(float* aL, float* aR, float* bL, float* bR, int frame) {
    canaleRender(0, aL, aR, frame);
    canaleRender(1, bL, bR, frame);
    const Guadagni obiettivo = guadagniCrossfader(crossfader.load(), curva.load(), inverti.load());
    for (int i = 0; i < frame; ++i) {
        st_[0].xf = obiettivo.a + (st_[0].xf - obiettivo.a) * smooth_;
        st_[1].xf = obiettivo.b + (st_[1].xf - obiettivo.b) * smooth_;
        aL[i] *= st_[0].xf;
        aR[i] *= st_[0].xf;
        bL[i] *= st_[1].xf;
        bR[i] *= st_[1].xf;
    }
}

void Mixer::somma(const float* aL, const float* aR, const float* bL, const float* bR, float* uscita, int frame,
                  float* cuffie, const float* extraL, const float* extraR) {
    const float m = std::clamp(master.load(), 0.0f, 1.0f);
    const float kMaster = std::exp(-static_cast<float>(frame) / (0.01f * sr_));
    const float master0 = master_;
    master_ = avvicina(master_, m * m, kMaster);
    const float inv = 1.0f / static_cast<float>(frame);

    float pL = 0.0f, pR = 0.0f, rMin = 1.0f;
    const float soglia = 0.95f;
    for (int i = 0; i < frame; ++i) {
        const float gm = master0 + (master_ - master0) * static_cast<float>(i + 1) * inv;
        float l = aL[i] + bL[i];
        float r = aR[i] + bR[i];
        if (extraL != nullptr) {
            l += extraL[i];
            r += extraR[i];
        }
        l *= gm;
        r *= gm;

        // Limitatore: attacco immediato, rilascio 150 ms, poi sicurezza a ±1
        const float picco = std::max(std::fabs(l), std::fabs(r));
        const float vorrei = picco > soglia ? soglia / picco : 1.0f;
        riduzione_ = std::min(vorrei, riduzione_ + (1.0f - riduzione_) * rilascio_);
        rMin = std::min(rMin, riduzione_);
        l = std::clamp(l * riduzione_, -1.0f, 1.0f);
        r = std::clamp(r * riduzione_, -1.0f, 1.0f);

        uscita[2 * i] = l;
        uscita[2 * i + 1] = r;
        pL = std::max(pL, std::fabs(l));
        pR = std::max(pR, std::fabs(r));
    }
    livelloL.store(pL, std::memory_order_relaxed);
    livelloR.store(pR, std::memory_order_relaxed);
    limita.store(rMin, std::memory_order_relaxed);
    if (cuffie == nullptr) return;
    if (frame > kMaxCuffie) {
        std::fill(cuffie, cuffie + 2 * frame, 0.0f);
        return;
    }

    // Pre-ascolto: canali scelti (prima del fader) + master, al volume delle cuffie
    const float kCuffie = std::exp(-1.0f / (0.005f * sr_));
    const float obiettivoA = canale[0].cuffia.load() ? 1.0f : 0.0f;
    const float obiettivoB = canale[1].cuffia.load() ? 1.0f : 0.0f;
    const float mix0 = mixCuffie_, vol0 = volumeCuffie_;
    mixCuffie_ = avvicina(mixCuffie_, std::clamp(mixCuffie.load(), 0.0f, 1.0f), kMaster);
    const float vc = std::clamp(volumeCuffie.load(), 0.0f, 1.0f);
    volumeCuffie_ = avvicina(volumeCuffie_, vc * vc, kMaster);
    for (int i = 0; i < frame; ++i) {
        st_[0].cuffia = obiettivoA + (st_[0].cuffia - obiettivoA) * kCuffie;
        st_[1].cuffia = obiettivoB + (st_[1].cuffia - obiettivoB) * kCuffie;
        const float t = static_cast<float>(i + 1) * inv;
        const float m = mix0 + (mixCuffie_ - mix0) * t;
        const float v = vol0 + (volumeCuffie_ - vol0) * t;
        const float cueL = preL_[0][i] * st_[0].cuffia + preL_[1][i] * st_[1].cuffia;
        const float cueR = preR_[0][i] * st_[0].cuffia + preR_[1][i] * st_[1].cuffia;
        cuffie[2 * i] = std::clamp((cueL * (1.0f - m) + uscita[2 * i] * m) * v, -1.0f, 1.0f);
        cuffie[2 * i + 1] = std::clamp((cueR * (1.0f - m) + uscita[2 * i + 1] * m) * v, -1.0f, 1.0f);
    }
}

}  // namespace djaaay
