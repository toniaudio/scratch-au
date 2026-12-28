// Lettura di un brano a una posizione frazionaria e a una velocità qualsiasi (deck e campionatore).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Traccia.h"

namespace djaaay {

// Interpolazione di Hermite a 4 punti: suono pulito anche a velocità molto diverse da 1.
inline float hermite(float ym1, float y0, float y1, float y2, float t) {
    const float c1 = 0.5f * (y1 - ym1);
    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * t + c2) * t + c1) * t + y0;
}

// `giro` > 0: suono in loop di quel numero di frame (fuori dai bordi si legge dall'altra parte), 0 = silenzio fuori
inline float campioneGiro(const Traccia& t, int64_t i, int canale, int64_t giro) {
    return t.campione(giro > 0 ? (i % giro + giro) % giro : i, canale);
}

inline void leggi(const Traccia& t, double pos, float& l, float& r, int64_t giro) {
    const double p = std::floor(pos);
    const int64_t k = static_cast<int64_t>(p);
    const float fr = static_cast<float>(pos - p);
    const auto c = [&](int64_t i, int canale) { return campioneGiro(t, i, canale, giro); };
    l = hermite(c(k - 1, 0), c(k, 0), c(k + 1, 0), c(k + 2, 0), fr);
    r = hermite(c(k - 1, 1), c(k, 1), c(k + 1, 1), c(k + 2, 1), fr);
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
inline const TabellaSinc kSinc;  // costruita all'avvio, mai nel thread audio

inline void leggiSinc(const Traccia& t, double pos, float& l, float& r, int64_t giro) {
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
        sl += c * campioneGiro(t, inizio + j, 0, giro);
        sr += c * campioneGiro(t, inizio + j, 1, giro);
    }
    l = sl;
    r = sr;
}

// Lettura con anti-aliasing: oltre la velocità normale ogni campione di uscita "scavalca" più campioni del brano,
// e gli acuti si ripiegherebbero in fruscii metallici. Si fa la media dei punti scavalcati (filtro a finestra
// larga quanto il passo), fino a 8 punti. Fino a 1,13×: lettura a banda limitata (sopra).
constexpr int kMaxPunti = 8;
inline void leggiFiltrato(const Traccia& t, double pos, double passo, float& l, float& r, int64_t giro = 0) {
    const double ampiezza = std::fabs(passo);
    if (ampiezza <= 1.13) {  // il taglio del sinc (0,44 del brano) resta sotto metà dell'uscita fino a 1,136
        leggiSinc(t, pos, l, r, giro);
        return;
    }
    const int n = std::min(kMaxPunti, static_cast<int>(std::ceil(ampiezza)));
    float sl = 0.0f, sr = 0.0f;
    for (int j = 0; j < n; ++j) {
        float pl, pr;
        leggi(t, pos + passo * ((j + 0.5) / n - 0.5), pl, pr, giro);
        sl += pl;
        sr += pr;
    }
    l = sl / static_cast<float>(n);
    r = sr / static_cast<float>(n);
}

}  // namespace djaaay
