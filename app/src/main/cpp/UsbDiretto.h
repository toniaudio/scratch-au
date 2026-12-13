// Collegamento USB diretto con la scheda audio: il telefono la usa senza Android (usbfs, trasferimenti isocroni).
// Serve quando Android non vede gli ingressi della scheda (Pixel 8a con Android 17). Un thread nostro manda il suono
// del motore alle uscite e porta gli ingressi al DVS. La scheda intanto sparisce dall'audio di Android.
#pragma once

#include <linux/usb/ch9.h>
#include <linux/usbdevice_fs.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "DescrittoriUsb.h"
#include "Motore.h"

class UsbDiretto {
public:
    ~UsbDiretto() { ferma(); }

    // Legge i descrittori, prende la scheda ad Android e la imposta. "" = pronta (poi `parti`).
    std::string prepara(int fd, const uint8_t* descrittori, int n) {
        ferma();
        fd_ = fd;
        s_ = djaaay::leggiDescrittoriUsb(descrittori, n);
        if (s_.uscita.interfaccia < 0) return "la scheda non ha uscite audio che conosco";
        // un pacchetto deve contenere almeno un frame (descrittori strani: si scriverebbe fuori dal buffer)
        if (s_.uscita.maxPacchetto < s_.uscita.canali * s_.uscita.byte ||
            (s_.ingresso.interfaccia >= 0 && s_.ingresso.maxPacchetto < s_.ingresso.canali * s_.ingresso.byte))
            return "la scheda dichiara pacchetti USB troppo piccoli";
        const int velocita = ioctl(fd_, USBDEVFS_GET_SPEED);
        alta_ = velocita >= USB_SPEED_HIGH || (velocita < 0 && s_.versione == 2);
        // la scheda si toglie ad Android (driver del kernel staccato): controllo prima, poi i flussi
        prese_.clear();
        for (int i : {s_.controllo, s_.uscita.interfaccia, s_.ingresso.interfaccia}) {
            if (i < 0 || std::find(prese_.begin(), prese_.end(), i) != prese_.end()) continue;
            usbdevfs_ioctl stacca{i, USBDEVFS_DISCONNECT, nullptr};
            ioctl(fd_, USBDEVFS_IOCTL, &stacca);  // errore = nessun driver: va bene
            unsigned int num = static_cast<unsigned int>(i);
            if (ioctl(fd_, USBDEVFS_CLAIMINTERFACE, &num) == 0) prese_.push_back(i);
            else if (i != s_.controllo) return rilascia("non riesco a prendere la scheda (" + std::string(strerror(errno)) + ")");
        }
        // frequenza: 48 kHz se uscita e ingresso la accettano, altrimenti 44,1 o la prima dell'uscita
        // shortcut: USB Audio 1 a frequenza continua (elenco vuoto) si prova 48 kHz senza guardare l'intervallo
        auto va = [&](int f) {
            for (const auto* e : {&s_.uscita.frequenze, &s_.ingresso.frequenze})
                if (!e->empty() && !std::count(e->begin(), e->end(), f)) return false;
            return true;
        };
        frequenza_ = va(48000) ? 48000 : va(44100) ? 44100 : s_.uscita.frequenze.empty() ? 48000 : s_.uscita.frequenze.front();
        if (s_.versione == 2) {
            for (int clock : s_.orologi) {
                uint8_t v[4] = {uint8_t(frequenza_), uint8_t(frequenza_ >> 8), uint8_t(frequenza_ >> 16), 0};
                controllo(0x21, 0x01, 0x0100, (clock << 8) | s_.controllo, v, 4);
                if (controllo(0xA1, 0x01, 0x0100, (clock << 8) | s_.controllo, v, 4) == 4) {
                    const int letta = v[0] | v[1] << 8 | v[2] << 16 | v[3] << 24;
                    if (letta >= 8000 && letta <= 384000) frequenza_ = letta;
                }
            }
        }
        for (const djaaay::FlussoUsb* f : {&s_.uscita, &s_.ingresso}) {
            if (f->interfaccia < 0) continue;
            usbdevfs_setinterface zero{static_cast<unsigned>(f->interfaccia), 0};
            ioctl(fd_, USBDEVFS_SETINTERFACE, &zero);
            usbdevfs_setinterface si{static_cast<unsigned>(f->interfaccia), static_cast<unsigned>(f->alt)};
            if (ioctl(fd_, USBDEVFS_SETINTERFACE, &si) != 0)
                return rilascia("la scheda non accetta il formato (" + std::string(strerror(errno)) + ")");
            if (s_.versione == 1) {  // USB Audio 1: la frequenza si imposta sull'endpoint
                uint8_t v[3] = {uint8_t(frequenza_), uint8_t(frequenza_ >> 8), uint8_t(frequenza_ >> 16)};
                controllo(0x22, 0x01, 0x0100, f->endpoint, v, 3);
            }
        }
        return "";
    }

    // Avvia il thread che fa girare la scheda (il motore va già preparato alla frequenza della scheda).
    void parti(djaaay::Motore& m) {
        motore_ = &m;
        fermare_ = false;
        errore_.clear();
        costruisci();
        attivo_ = true;
        thread_ = std::thread([this] { gira(); });
    }

    // Ferma il thread e restituisce la scheda ad Android (se non torna, va staccata e ricollegata).
    void ferma() {
        if (thread_.joinable()) {
            fermare_ = true;
            for (Urb& x : urb_) ioctl(fd_, USBDEVFS_DISCARDURB, x.u());  // tornano subito (errore = non in volo)
            thread_.join();
        }
        attivo_ = false;
        if (fd_ >= 0) rilascia("");
        fd_ = -1;
    }

    bool attivo() const { return attivo_.load(); }
    std::string errore() {
        std::lock_guard<std::mutex> l(mutexErrore_);
        return errore_;
    }
    int frequenza() const { return frequenza_; }
    int uscite() const { return s_.uscita.canali; }
    int ingressi() const { return s_.ingresso.interfaccia >= 0 ? s_.ingresso.canali : 0; }

    std::atomic<int> canaliRender{2};  // 4 = master 1-2 + cuffie 3-4 (pre-ascolto / mixer esterno)
    std::atomic<int> dvsPrimo{-1}, dvsSecondo{-1};  // primo canale d'ingresso dei giradischi (-1 = nessuno)

    std::string descrizione() const {
        char t[512];
        const auto& u = s_.uscita;
        const auto& i = s_.ingresso;
        std::snprintf(t, sizeof t,
                      "Collegamento USB DIRETTO (USB Audio %d, %s velocità)\n"
                      "Frequenza: %d Hz, pacchetto ogni %.3f ms\n"
                      "Uscite: %d (%d bit, %s%s)\nIngressi: %d%s\n"
                      "Campioni per pacchetto: %.3f mandati, %.3f nominali\n"
                      "Pacchetti persi: %d, ingresso vuoto: %d, uscita senza suono: %d\n%s",
                      s_.versione, alta_ ? "alta" : "piena", frequenza_, periodo(u) * 1000.0, u.canali, 8 * u.byte,
                      u.sincro == 1 ? "asincrona" : u.sincro == 2 ? "adattiva" : "sincrona",
                      u.feedback >= 0 ? ", feedback" : implicito_ ? ", segue l'ingresso" : "",
                      ingressi(), i.interfaccia >= 0 ? (" (" + std::to_string(8 * i.byte) + " bit)").c_str() : "",
                      mediaPacchetto_.load(), nominale_, persi_.load(), vuoti_.load(), ritardi_.load(), attivo_ ? "In funzione" : "Fermo");
        return t;
    }

private:
    enum Tipo { UrbUscita, UrbIngresso, UrbFeedback };
    struct Urb {
        Tipo tipo;
        std::vector<uint8_t> memoria;  // usbdevfs_urb + descrittori dei pacchetti
        std::vector<uint8_t> dati;
        usbdevfs_urb* u() { return reinterpret_cast<usbdevfs_urb*>(memoria.data()); }
    };

    int controllo(int tipo, int richiesta, int valore, int indice, uint8_t* dati, int n) {
        usbdevfs_ctrltransfer c{};
        c.bRequestType = static_cast<uint8_t>(tipo);
        c.bRequest = static_cast<uint8_t>(richiesta);
        c.wValue = static_cast<uint16_t>(valore);
        c.wIndex = static_cast<uint16_t>(indice);
        c.wLength = static_cast<uint16_t>(n);
        c.timeout = 1000;
        c.data = dati;
        return ioctl(fd_, USBDEVFS_CONTROL, &c);
    }

    std::string rilascia(const std::string& errore) {
        for (const djaaay::FlussoUsb* f : {&s_.uscita, &s_.ingresso}) {
            if (f->interfaccia < 0 || std::find(prese_.begin(), prese_.end(), f->interfaccia) == prese_.end()) continue;
            usbdevfs_setinterface zero{static_cast<unsigned>(f->interfaccia), 0};
            ioctl(fd_, USBDEVFS_SETINTERFACE, &zero);
        }
        for (int i : prese_) {
            unsigned int num = static_cast<unsigned int>(i);
            ioctl(fd_, USBDEVFS_RELEASEINTERFACE, &num);
        }
        if (prese_.empty()) return errore;  // già restituita
        for (int i : s_.altre) {  // es. il MIDI: lo si stacca perché il driver lo riprenda insieme al resto
            usbdevfs_ioctl stacca{i, USBDEVFS_DISCONNECT, nullptr};
            ioctl(fd_, USBDEVFS_IOCTL, &stacca);
        }
        for (int i : s_.altre) prese_.push_back(i);
        for (int i : prese_) {  // il driver di Android riprende la scheda
            usbdevfs_ioctl collega{i, USBDEVFS_CONNECT, nullptr};
            ioctl(fd_, USBDEVFS_IOCTL, &collega);
        }
        prese_.clear();
        return errore;
    }

    // secondi tra un pacchetto e l'altro dell'endpoint
    double periodo(const djaaay::FlussoUsb& f) const {
        const int esp = std::clamp(f.intervallo, 1, 16) - 1;
        return (alta_ ? 0.000125 : 0.001) * static_cast<double>(1 << esp);
    }

    Urb nuovo(Tipo tipo, int endpoint, int pacchetti, int byte) {
        Urb x;
        x.tipo = tipo;
        x.memoria.assign(sizeof(usbdevfs_urb) + pacchetti * sizeof(usbdevfs_iso_packet_desc), 0);
        x.dati.assign(static_cast<size_t>(pacchetti * byte), 0);
        usbdevfs_urb* u = x.u();
        u->type = USBDEVFS_URB_TYPE_ISO;
        u->endpoint = static_cast<unsigned char>(endpoint);
        u->flags = USBDEVFS_URB_ISO_ASAP;
        u->number_of_packets = pacchetti;
        for (int p = 0; p < pacchetti; ++p) u->iso_frame_desc[p].length = static_cast<unsigned>(byte);
        return x;
    }

    void costruisci() {
        urb_.clear();
        const auto& o = s_.uscita;
        const auto& i = s_.ingresso;
        frameUscita_ = o.canali * o.byte;
        frameIngresso_ = i.interfaccia >= 0 ? i.canali * i.byte : 0;
        nominale_ = frequenza_ * periodo(o);
        frame_ = nominale_;
        accumulo_ = 0.0;
        // asincrona senza feedback: la scheda va al suo orologio, che si legge dall'ingresso (pacchetto per pacchetto)
        implicito_ = o.sincro == 1 && o.feedback < 0 && frameIngresso_ > 0 && i.intervallo == o.intervallo;
        codaIngresso_.assign(64, 0);
        testa_ = coda_ = 0;
        // ~2 ms di suono per URB, kUrb in volo per lato. Con 3 (4 ms di margine) Android a volte teneva fermo il
        // thread più a lungo e l'uscita restava senza suono (crack anche senza DVS): 6 = ~10 ms di margine
        pacchetti_ = std::max(1, static_cast<int>(std::lround(0.002 / periodo(o))));
        const int maxFrame = std::max(1, o.maxPacchetto / std::max(1, frameUscita_));
        maxFramePacchetto_ = maxFrame;
        for (int k = 0; k < kUrb; ++k) urb_.push_back(nuovo(UrbUscita, o.endpoint, pacchetti_, o.maxPacchetto));
        if (frameIngresso_ > 0) {
            const int pi = std::max(1, static_cast<int>(std::lround(0.002 / periodo(i))));
            for (int k = 0; k < kUrb; ++k) urb_.push_back(nuovo(UrbIngresso, i.endpoint, pi, i.maxPacchetto));
            ingressoF_.assign(static_cast<size_t>(pi * (i.maxPacchetto / std::max(1, frameIngresso_)) * i.canali), 0.0f);
        }
        if (o.feedback >= 0)
            for (int k = 0; k < 2; ++k) urb_.push_back(nuovo(UrbFeedback, o.feedback, 1, o.maxFeedback));
        renderF_.assign(static_cast<size_t>(pacchetti_ * maxFrame * 4), 0.0f);
    }

    // Dati di uscita: dimensioni dei pacchetti (frame a pacchetto dalla scheda) e suono del motore
    void riempiUscita(Urb& x) {
        usbdevfs_urb* u = x.u();
        // tra un URB d'uscita e l'altro passano ~2 ms: se sono passati più dei kUrb − 1 ancora in volo, la scheda è
        // rimasta senza suono (un crack)
        const auto ora = std::chrono::steady_clock::now();
        if (ultimaUscita_.time_since_epoch().count() != 0 &&
            ora - ultimaUscita_ > std::chrono::microseconds(static_cast<int64_t>((kUrb - 1) * pacchetti_ * periodo(s_.uscita) * 1e6)))
            ritardi_.fetch_add(1, std::memory_order_relaxed);
        ultimaUscita_ = ora;
        int totale = 0;
        for (int p = 0; p < u->number_of_packets; ++p) {
            int f;
            if (implicito_ && testa_ != coda_) {
                f = codaIngresso_[coda_];
                coda_ = (coda_ + 1) % static_cast<int>(codaIngresso_.size());
            } else {
                accumulo_ += frame_;
                f = static_cast<int>(accumulo_);
                accumulo_ -= f;
            }
            f = std::clamp(f, 0, maxFramePacchetto_);
            u->iso_frame_desc[p].length = static_cast<unsigned>(f * frameUscita_);
            totale += f;
        }
        u->buffer_length = totale * frameUscita_;
        // per la diagnostica: campioni mandati per pacchetto (devono stare attaccati a quelli che la scheda consuma)
        const double perPacchetto = static_cast<double>(totale) / std::max(1, u->number_of_packets);
        mediaPacchetto_.store(0.99 * mediaPacchetto_.load(std::memory_order_relaxed) + 0.01 * perPacchetto, std::memory_order_relaxed);
        const int cr = std::min(canaliRender.load(std::memory_order_relaxed), s_.uscita.canali >= 4 ? 4 : 2);
        motore_->render(renderF_.data(), totale, cr);
        const int canali = s_.uscita.canali, byte = s_.uscita.byte;
        const double scala = std::ldexp(1.0, 8 * byte - 1) - 1.0;
        uint8_t* out = x.dati.data();
        for (int i = 0; i < totale; ++i) {
            for (int c = 0; c < canali; ++c) {
                const float v = c < cr ? renderF_[static_cast<size_t>(i * cr + c)] : 0.0f;
                const auto s = static_cast<int32_t>(std::lrint(std::clamp(static_cast<double>(v), -1.0, 1.0) * scala));
                for (int b = 0; b < byte; ++b) *out++ = static_cast<uint8_t>(s >> (8 * b));
            }
        }
    }

    void leggiIngresso(Urb& x) {
        usbdevfs_urb* u = x.u();
        const auto& in = s_.ingresso;
        const int byte = in.byte, canali = in.canali;
        const int spost = 32 - 8 * byte;
        const float scala = 1.0f / 2147483648.0f;
        int frame = 0;
        const uint8_t* base = x.dati.data();
        for (int p = 0; p < u->number_of_packets; ++p) {
            const auto& d = u->iso_frame_desc[p];
            const int f = d.status == 0 ? static_cast<int>(d.actual_length) / frameIngresso_ : 0;
            if (d.status != 0) persi_.fetch_add(1, std::memory_order_relaxed);
            if (implicito_) {
                const int dopo = (testa_ + 1) % static_cast<int>(codaIngresso_.size());
                if (dopo != coda_) {
                    codaIngresso_[testa_] = f > 0 ? f : static_cast<int>(std::lround(nominale_));
                    testa_ = dopo;
                }
            }
            const uint8_t* q = base + static_cast<size_t>(p) * in.maxPacchetto;
            for (int i = 0; i < f * canali; ++i, q += byte) {
                uint32_t v = 0;
                for (int b = 0; b < byte; ++b) v |= static_cast<uint32_t>(q[b]) << (8 * b);
                ingressoF_[static_cast<size_t>(frame * canali + i)] = static_cast<float>(static_cast<int32_t>(v << spost)) * scala;
            }
            frame += f;
        }
        if (frame == 0) {
            vuoti_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        const int a = dvsPrimo.load(std::memory_order_relaxed), b = dvsSecondo.load(std::memory_order_relaxed);
        if (a >= 0 && a < canali) motore_->ingresso[0].scrivi(ingressoF_.data(), frame, canali, a);
        if (b >= 0 && b < canali) motore_->ingresso[1].scrivi(ingressoF_.data(), frame, canali, b);
    }

    // Feedback esplicito: frame per (micro)frame USB, 10.14 (piena velocità) o 16.16 (alta); alcune schede usano
    // l'altro formato: si prende la scala che dà un valore vicino a quello nominale (come fa Linux)
    void leggiFeedback(Urb& x) {
        const auto& d = x.u()->iso_frame_desc[0];
        if (d.status != 0 || d.actual_length < 3) return;
        const uint8_t* q = x.dati.data();
        uint32_t v = q[0] | q[1] << 8 | q[2] << 16;
        if (d.actual_length >= 4) v |= static_cast<uint32_t>(q[3]) << 24;
        const double perFrameUsb = frequenza_ * (alta_ ? 0.000125 : 0.001);
        const double moltiplica = frame_ > 0 ? nominale_ / perFrameUsb : 1.0;  // frame USB per pacchetto
        for (int scala = 10; scala <= 20; ++scala) {
            const double f = std::ldexp(static_cast<double>(v), -scala) * moltiplica;
            if (std::fabs(f - nominale_) < 0.125 * nominale_) {
                frame_ = f;
                return;
            }
        }
    }

    void gira() {
        setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), -19);
        ultimaUscita_ = {};
        mediaPacchetto_.store(nominale_);
        int inVolo = 0;
        for (Urb& x : urb_) {
            if (x.tipo == UrbUscita) riempiUscita(x);
            x.u()->buffer = x.dati.data();
            if (x.tipo != UrbUscita) x.u()->buffer_length = static_cast<int>(x.dati.size());
            x.u()->usercontext = &x;
            if (ioctl(fd_, USBDEVFS_SUBMITURB, x.u()) == 0) ++inVolo;
            else segnala("la scheda non accetta il flusso (" + std::string(strerror(errno)) + ")");
        }
        if (inVolo < static_cast<int>(urb_.size())) fermare_ = true;
        while (inVolo > 0) {
            usbdevfs_urb* u = nullptr;
            if (ioctl(fd_, USBDEVFS_REAPURB, &u) != 0) {
                if (errno == EINTR) continue;
                segnala("scheda scollegata (" + std::string(strerror(errno)) + ")");
                break;  // gli URB rimasti li ha già tolti il kernel
            }
            Urb& x = *static_cast<Urb*>(u->usercontext);
            if (u->status == -ENODEV || u->status == -ESHUTDOWN || u->status == -EPROTO) {
                segnala("scheda scollegata");
                fermare_ = true;
            }
            if (fermare_) {
                --inVolo;
                continue;
            }
            if (x.tipo == UrbIngresso) leggiIngresso(x);
            else if (x.tipo == UrbFeedback) leggiFeedback(x);
            else riempiUscita(x);
            for (int p = 0; p < u->number_of_packets; ++p) {
                u->iso_frame_desc[p].actual_length = 0;
                u->iso_frame_desc[p].status = 0;
            }
            u->status = 0;
            if (ioctl(fd_, USBDEVFS_SUBMITURB, u) != 0) {
                segnala("il flusso si è interrotto (" + std::string(strerror(errno)) + ")");
                fermare_ = true;
                --inVolo;
            }
        }
        attivo_ = false;
    }

    void segnala(const std::string& e) {
        std::lock_guard<std::mutex> l(mutexErrore_);
        if (errore_.empty()) errore_ = e;
    }

    int fd_ = -1;
    djaaay::SchedaUsb s_;
    bool alta_ = false;
    int frequenza_ = 48000;
    std::vector<int> prese_;
    djaaay::Motore* motore_ = nullptr;
    std::vector<Urb> urb_;
    std::thread thread_;
    std::atomic<bool> fermare_{false}, attivo_{false};
    std::mutex mutexErrore_;
    std::string errore_;
    std::atomic<int> persi_{0}, vuoti_{0}, ritardi_{0};
    std::atomic<double> mediaPacchetto_{0.0};
    static constexpr int kUrb = 6;
    std::chrono::steady_clock::time_point ultimaUscita_{};
    // solo il thread della scheda
    int frameUscita_ = 0, frameIngresso_ = 0, pacchetti_ = 1, maxFramePacchetto_ = 1;
    double nominale_ = 48.0, frame_ = 48.0, accumulo_ = 0.0;
    bool implicito_ = false;
    std::vector<int> codaIngresso_;
    int testa_ = 0, coda_ = 0;
    std::vector<float> renderF_, ingressoF_;
};
