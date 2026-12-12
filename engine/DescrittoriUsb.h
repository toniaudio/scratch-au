// Lettura dei descrittori USB di una scheda audio "class compliant" (USB Audio 1.0 e 2.0): quali interfacce,
// endpoint, canali e formato usare per suonare e registrare senza passare da Android (collegamento diretto).
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace djaaay {

struct FlussoUsb {
    int interfaccia = -1;  // -1 = la scheda non ha questo flusso
    int alt = 0;
    int endpoint = 0;      // indirizzo (bit 7 = verso il telefono)
    int canali = 0;
    int byte = 0;          // byte per campione (2, 3 o 4)
    int sincro = 0;        // bit 2-3 degli attributi: 1 asincrono, 2 adattivo, 3 sincrono
    int intervallo = 1;    // bInterval
    int maxPacchetto = 0;  // byte per pacchetto (con le transazioni in più dell'alta velocità)
    int feedback = -1;     // endpoint del feedback esplicito (-1 = nessuno)
    int maxFeedback = 3;   // byte del pacchetto di feedback
    std::vector<int> frequenze;  // USB Audio 1: frequenze dichiarate (vuoto = continue o USB Audio 2)
};

struct EndpointUsb {
    int indirizzo, attributi, maxPacchetto, intervallo, sincro;  // sincro = bSynchAddress (USB Audio 1)
};

struct SchedaUsb {
    int versione = 1;      // 1 o 2 (USB Audio)
    int controllo = -1;    // interfaccia Audio Control
    std::vector<int> orologi;  // USB Audio 2: sorgenti di clock
    std::vector<int> altre;    // altre interfacce audio (es. MIDI): da ricollegare al driver di Android
    FlussoUsb uscita, ingresso;
};

inline SchedaUsb leggiDescrittoriUsb(const uint8_t* d, int n) {
    SchedaUsb s;
    int configurazioni = 0;
    int classe = -1, sotto = -1, numero = -1, alt = 0;
    FlussoUsb corrente;  // l'alternativa che si sta leggendo
    std::vector<EndpointUsb> endpoint;
    bool pcm = false;
    auto chiudiAlt = [&] {
        // feedback: "usage" 1 (USB 2.0) o indicato dal bSynchAddress dell'endpoint dati (USB Audio 1)
        auto diFeedback = [&](const EndpointUsb& e) {
            if (((e.attributi >> 4) & 3) == 1) return true;
            for (const EndpointUsb& x : endpoint)
                if (x.sincro != 0 && x.sincro == e.indirizzo) return true;
            return false;
        };
        for (const EndpointUsb& e : endpoint) {
            if (diFeedback(e)) {
                corrente.feedback = e.indirizzo;
                corrente.maxFeedback = std::max(1, e.maxPacchetto & 0x7FF);
            } else if (corrente.endpoint == 0) {
                corrente.endpoint = e.indirizzo;
                corrente.sincro = (e.attributi >> 2) & 3;
                corrente.intervallo = e.intervallo;
                corrente.maxPacchetto = (e.maxPacchetto & 0x7FF) * (1 + ((e.maxPacchetto >> 11) & 3));
            }
        }
        if (!(corrente.feedback & 0x80) || (corrente.endpoint & 0x80)) corrente.feedback = -1;  // solo IN, per un'uscita
        if (corrente.endpoint == 0 || corrente.canali <= 0 || !pcm || corrente.byte < 2 || corrente.byte > 4) return;
        FlussoUsb& f = (corrente.endpoint & 0x80) ? s.ingresso : s.uscita;
        if (corrente.canali > f.canali) f = corrente;  // l'alternativa con più canali
    };
    for (int i = 0; i + 2 <= n;) {
        const int len = d[i], tipo = d[i + 1];
        if (len < 2 || i + len > n) break;
        const uint8_t* p = d + i;
        if (tipo == 2 && ++configurazioni > 1) break;  // solo la prima configurazione
        if (tipo == 4 && len >= 9) {  // interfaccia
            if (sotto == 2) chiudiAlt();
            numero = p[2];
            alt = p[3];
            classe = p[5];
            sotto = p[6];
            corrente = FlussoUsb();
            corrente.interfaccia = numero;
            corrente.alt = alt;
            endpoint.clear();
            pcm = false;
            if (classe == 1 && sotto != 1 && sotto != 2 && alt == 0 &&
                std::find(s.altre.begin(), s.altre.end(), numero) == s.altre.end())
                s.altre.push_back(numero);
            if (classe == 1 && sotto == 1) {
                s.controllo = numero;
                s.versione = p[7] == 0x20 ? 2 : 1;
            }
        } else if (tipo == 0x24 && classe == 1 && len >= 3) {  // descrittore della classe audio
            const int sub = p[2];
            if (sotto == 1 && s.versione == 2 && sub == 0x0A && len >= 4) s.orologi.push_back(p[3]);
            if (sotto == 2 && sub == 1) {  // AS_GENERAL
                if (s.versione == 2 && len >= 11) {
                    pcm = (p[6] & 1) != 0;
                    corrente.canali = p[10];
                } else if (len >= 7) {
                    pcm = (p[5] | p[6] << 8) == 1;
                }
            } else if (sotto == 2 && sub == 2 && len >= 6 && p[3] == 1) {  // FORMAT_TYPE I
                if (s.versione == 2) {
                    corrente.byte = p[4];
                } else if (len >= 8) {
                    corrente.canali = p[4];
                    corrente.byte = p[5];
                    for (int k = 0; k < p[7] && 8 + 3 * k + 3 <= len; ++k) {
                        const uint8_t* q = p + 8 + 3 * k;
                        corrente.frequenze.push_back(q[0] | q[1] << 8 | q[2] << 16);
                    }
                }
            }
        } else if (tipo == 5 && len >= 7 && classe == 1 && sotto == 2 && (p[3] & 3) == 1) {  // endpoint isocrono
            endpoint.push_back({p[2], p[3], p[4] | p[5] << 8, p[6], len >= 9 ? p[8] : 0});
        }
        i += len;
    }
    if (sotto == 2) chiudiAlt();
    return s;
}

}  // namespace djaaay
