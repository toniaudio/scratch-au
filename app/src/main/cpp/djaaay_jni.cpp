// Ponte tra Kotlin e il motore audio, più l'uscita audio con Oboe.
#include <jni.h>
#include <android/log.h>
#include <oboe/Oboe.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <sys/resource.h>

#include <unistd.h>

#include "Analisi.h"
#include "Anticipo.h"
#include "Motore.h"
#include "UsbDiretto.h"

namespace {

const char* kTag = "DVS";

// Registro degli eventi audio (aperture, chiusure, errori) mostrato in Opzioni › Audio › Diagnostica: serve a capire
// cosa fa la scheda dell'utente. Mai dal thread audio (solo aperture e callback d'errore).
class Registro {
public:
    void scrivi(const char* formato, ...) {
        char riga[256];
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - inizio_).count();
        const int n = std::snprintf(riga, sizeof riga, "%7.1f s  ", t);
        va_list args;
        va_start(args, formato);
        std::vsnprintf(riga + n, sizeof riga - static_cast<size_t>(n), formato, args);
        va_end(args);
        __android_log_print(ANDROID_LOG_INFO, kTag, "%s", riga);
        std::lock_guard<std::mutex> lock(mutex_);
        righe_.emplace_back(riga);
        if (righe_.size() > 30) righe_.pop_front();
    }
    std::string testo() {
        std::lock_guard<std::mutex> lock(mutex_);
        std::string t;
        for (const auto& r : righe_) t += r + "\n";
        return t;
    }

private:
    std::mutex mutex_;
    std::deque<std::string> righe_;
    const std::chrono::steady_clock::time_point inizio_ = std::chrono::steady_clock::now();
};

Registro& registro() {
    static Registro r;
    return r;
}

// "id 12, 48000 Hz, 2 can., condiviso, AAudio" del flusso aperto
std::string descrivi(oboe::AudioStream* s) {
    char t[160];
    std::snprintf(t, sizeof t, "dispositivo %d, %d Hz, %d canali, %s", s->getDeviceId(), s->getSampleRate(),
                  s->getChannelCount(), s->getSharingMode() == oboe::SharingMode::Exclusive ? "esclusivo" : "condiviso");
    return t;
}


void chiudiIngressoDvs();  // definita sotto IngressoDvs

class Uscita : public oboe::AudioStreamDataCallback, public oboe::AudioStreamErrorCallback {
public:
    ~Uscita() {  // a fine processo un thread ancora attaccato farebbe terminare male
        if (produttore_.joinable()) {
            calcola_ = false;
            produttore_.join();
        }
    }

    bool apri() {
        std::lock_guard<std::mutex> lock(mutex_);
        // già in funzione (es. l'Activity è stata ricreata): non si riapre, la musica non si interrompe
        if (diretto_ || (stream_ && stream_->getState() == oboe::StreamState::Started)) return true;
        return apriSenzaLock();
    }

    // Pre-ascolto: con `attiva` l'uscita si apre a 4 canali sulla scheda `deviceId` (master 1-2, cuffie 3-4).
    // Senza, stereo su `deviceId` (0 = quella di Android). Restituisce "" se va, altrimenti il problema
    // (e si torna all'uscita stereo normale).
    std::string impostaCuffie(bool attiva, int deviceId) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (diretto_) {  // collegamento diretto: si cambia solo cosa va su quali uscite della scheda
            canali_ = attiva && usb_.uscite() >= 4 ? 4 : 2;
            usb_.canaliRender.store(canali_);
            canaliAperti_.store(canali_);
            return attiva && canali_ < 4 ? "la scheda ha " + std::to_string(usb_.uscite()) + " uscite, ne servono 4" : "";
        }
        chiudiSenzaLock();
        canali_ = attiva ? 4 : 2;
        deviceId_ = deviceId;
        if (apriSenzaLock() && stream_->getChannelCount() >= canali_) return "";
        std::string errore = attiva ? "la scheda non ha 4 uscite (o non si apre a 4 canali)" : "l'audio non si apre";
        chiudiSenzaLock();
        canali_ = 2;  // stereo sulla stessa scheda; se non si apre nemmeno così, quella di Android
        if (!apriSenzaLock() && deviceId_ != 0) {
            deviceId_ = 0;
            apriSenzaLock();
        }
        return errore;
    }

private:
    // il WAV ha la frequenza scritta all'inizio: se l'uscita cambia frequenza la registrazione si chiude lì
    void fermaRecSeCambia(int sr) {
        if (motore.registratore.attiva() && static_cast<int>(motore.sampleRate()) != sr) {
            motore.registratore.ferma();
            registro().scrivi("REC fermato: la frequenza è cambiata (%d Hz)", sr);
        }
    }

    bool apriSenzaLock() {
        chiudiSenzaLock();
        oboe::AudioStreamBuilder b;
        b.setDirection(oboe::Direction::Output)
            ->setAudioApi(oboe::AudioApi::AAudio)
            ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
            ->setSharingMode(oboe::SharingMode::Exclusive)
            ->setFormat(oboe::AudioFormat::Float)
            ->setChannelCount(canali_)  // frequenza non impostata: quella nativa (48 kHz), niente conversione
            ->setChannelConversionAllowed(canali_ == 2)  // a 4 canali servono proprio 4 uscite vere
            ->setDataCallback(this)
            ->setErrorCallback(this);
        if (deviceId_ > 0) b.setDeviceId(deviceId_);
        oboe::Result r = b.openStream(stream_);
        if (r != oboe::Result::OK) {  // alcune schede USB non accettano l'esclusivo: si riprova in condiviso
            registro().scrivi("USCITA esclusiva non si apre: %s, provo condivisa", oboe::convertToText(r));
            b.setSharingMode(oboe::SharingMode::Shared);
            r = b.openStream(stream_);
        }
        if (r != oboe::Result::OK) {
            registro().scrivi("USCITA non si apre (dispositivo %d, %d canali): %s", deviceId_, canali_, oboe::convertToText(r));
            stream_.reset();
            return false;
        }
        registro().scrivi("USCITA aperta: %s (chiesto dispositivo %d)", descrivi(stream_.get()).c_str(), deviceId_);
        stream_->setPerformanceHintEnabled(true);  // il sistema tiene la CPU pronta per il thread audio (meno click)
        // buffer che cresce di un burst a ogni interruzione (LatencyTuner, nel thread audio); minimo = scelta delle opzioni
        const int burst = stream_->getFramesPerBurst();
        tuner_ = std::make_unique<oboe::LatencyTuner>(
            *stream_, std::min(stream_->getBufferCapacityInFrames(), std::max(16, multiplo_ * 2) * burst));
        multiploApplicato_ = -1;  // il thread audio applica il minimo appena parte
        xrunVisti_ = 0;
        registro().scrivi("USCITA %s, %s, MMAP %s, burst %d, buffer %d, capacità %d",
                          stream_->getAudioApi() == oboe::AudioApi::AAudio ? "AAudio" : "OpenSL ES",
                          stream_->getPerformanceMode() == oboe::PerformanceMode::LowLatency ? "bassa latenza" : "latenza normale",
                          oboe::OboeExtensions::isMMapUsed(stream_.get()) ? "sì" : "no", burst,
                          stream_->getBufferSizeInFrames(), stream_->getBufferCapacityInFrames());
        canaliAperti_.store(stream_->getChannelCount());
        // il flusso non è ancora partito: si può preparare il motore senza disturbare il thread audio
        fermaRecSeCambia(stream_->getSampleRate());
        motore.prepara(stream_->getSampleRate());
        caricoPicco_.store(0.0f);
        // strada lenta di Android (niente MMAP, blocchi grandi: succede a 4 canali sulla scheda USB): il suono lo
        // calcola un thread nostro a piccoli pezzi, in anticipo; il callback copia soltanto (niente click per un picco)
        anticipoAttivo_ = !oboe::OboeExtensions::isMMapUsed(stream_.get()) && burst >= 256;
        if (anticipoAttivo_) {
            // Android può chiedere tutto il buffer di fila (2 burst alla partenza o dopo un ritardo): + mezzo burst
            obiettivo_ = std::max(2 * burst, stream_->getBufferSizeInFrames()) + burst / 2;
            // sempre più grande dell'obiettivo, altrimenti riempi() non finirebbe mai
            anticipo_.prepara(std::max(4 * burst, stream_->getBufferCapacityInFrames()) + burst, stream_->getChannelCount());
            riempi(obiettivo_);  // pieno prima della partenza
            calcola_ = true;
            produttore_ = std::thread([this] { produci(); });
            registro().scrivi("USCITA: calcolo in anticipo di %d frame (thread nostro)", obiettivo_);
        }
        __android_log_print(ANDROID_LOG_INFO, kTag, "audio %d Hz, %d canali, burst %d", stream_->getSampleRate(),
                            stream_->getChannelCount(), stream_->getFramesPerBurst());
        return stream_->requestStart() == oboe::Result::OK;
    }

public:

    void chiudi() {
        std::lock_guard<std::mutex> lock(mutex_);
        chiudiSenzaLock();
        if (diretto_) {
            usb_.ferma();
            diretto_ = false;
        }
    }

    // Collegamento USB diretto (la scheda la gestiamo noi, non Android): "" = in funzione, altrimenti il problema
    // (e si torna all'audio di Android). `fd` resta di Kotlin, che lo chiude dopo usbDirettoChiudi.
    std::string apriDiretto(int fd, const uint8_t* descrittori, int n) {
        std::lock_guard<std::mutex> lock(mutex_);
        chiudiSenzaLock();
        if (diretto_) usb_.ferma();
        diretto_ = false;
        const std::string errore = usb_.prepara(fd, descrittori, n);
        if (!errore.empty()) {
            registro().scrivi("DIRETTO non parte: %s", errore.c_str());
            usb_.ferma();
            apriSenzaLock();
            return errore;
        }
        diretto_ = true;
        canali_ = 2;  // il pre-ascolto lo richiede l'app (impostaCuffie)
        usb_.canaliRender.store(2);
        canaliAperti_.store(2);
        fermaRecSeCambia(usb_.frequenza());
        motore.prepara(usb_.frequenza());  // Oboe è chiuso e il thread della scheda non è ancora partito
        usb_.parti(motore);
        registro().scrivi("DIRETTO in funzione: %d Hz, %d uscite, %d ingressi", usb_.frequenza(), usb_.uscite(),
                          usb_.ingressi());
        return "";
    }

    void chiudiDiretto() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!diretto_) return;
        usb_.ferma();
        diretto_ = false;
        canali_ = 2;
        deviceId_ = 0;
        registro().scrivi("DIRETTO spento: scheda restituita ad Android");
        apriSenzaLock();
    }

    // 0 spento, 1 in funzione, -1 interrotto (scheda staccata); poi frequenza, uscite, ingressi
    std::vector<int> statoDiretto() {  // senza lock: lo legge l'interfaccia a ogni fotogramma
        if (!diretto_) return {0, 0, 0, 0};
        return {usb_.attivo() ? 1 : -1, usb_.frequenza(), usb_.uscite(), usb_.ingressi()};
    }

    bool direttoAttivo() {
        return diretto_ && usb_.attivo();
    }
    std::string erroreDiretto() { return usb_.errore(); }
    // giradischi sul collegamento diretto (primo canale, -1 = nessuno)
    std::string dvsDiretto(int a, int b) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!diretto_) return "il collegamento diretto non è attivo";
        if (a >= 0 && a + 2 > usb_.ingressi()) return "la scheda non ha gli ingressi " + std::to_string(a + 1) + "-" + std::to_string(a + 2);
        if (b >= 0 && b + 2 > usb_.ingressi()) return "la scheda non ha gli ingressi " + std::to_string(b + 1) + "-" + std::to_string(b + 2);
        usb_.dvsPrimo.store(a);
        usb_.dvsSecondo.store(b);
        return "";
    }

    int sampleRate() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (diretto_) return usb_.frequenza();
        return stream_ ? stream_->getSampleRate() : 0;
    }

    std::string diagnostica() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& d : motore.deck) d.raccogliTracceVecchie();  // libera i brani sostituiti
        if (diretto_) {
            const std::string e = usb_.errore();
            return usb_.descrizione() + (e.empty() ? "" : "\nProblema: " + e) + "\n\nREGISTRO\n" + registro().testo();
        }
        if (!stream_) return "Audio non aperto\n\nREGISTRO\n" + registro().testo();
        const int sr = stream_->getSampleRate();
        const int burst = stream_->getFramesPerBurst();
        const int buffer = stream_->getBufferSizeInFrames();
        const auto latenza = stream_->calculateLatencyMillis();
        const auto xrun = stream_->getXRunCount();
        const std::string testoLatenza =
            latenza ? std::to_string(static_cast<int>(std::lround(latenza.value()))) + " ms" : "non disponibile";
        const std::string testoXrun = xrun ? std::to_string(xrun.value()) : "non disponibile";
        if (xrun && xrun.value() > xrunVisti_) {
            registro().scrivi("INTERRUZIONI: %d (buffer ora %d frame, carico picco %.0f%%)", xrun.value(), buffer,
                              100.0f * caricoPicco_.load());
            xrunVisti_ = xrun.value();
        }
        const std::string testoRec =
            motore.registratore.attiva()
                ? std::to_string(static_cast<int>(motore.registratore.secondi())) + " s, frame persi " +
                      std::to_string(motore.registratore.framePersi())
                : "spenta";
        char testo[768];
        std::snprintf(testo, sizeof testo,
                      "Frequenza: %d Hz\n"
                      "Buffer: %d frame = %.1f ms (minimo %d × burst %d, cresce da solo se si interrompe)\n"
                      "Ritardo totale stimato: %s\n"
                      "Interruzioni del suono: %s\n"
                      "Carico audio: %.0f%% (picco %.0f%%)\n"
                      "Modo: %s, %s, MMAP %s%s\n"
                      "Keylock deck A: %s\n"
                      "REC: %s",
                      sr, buffer, 1000.0 * buffer / sr, multiplo_, burst, testoLatenza.c_str(), testoXrun.c_str(),
                      100.0f * caricoUltimo_.load(), 100.0f * caricoPicco_.exchange(0.0f),
                      stream_->getAudioApi() == oboe::AudioApi::AAudio ? "AAudio" : "OpenSL ES",
                      stream_->getSharingMode() == oboe::SharingMode::Exclusive ? "esclusivo" : "condiviso",
                      oboe::OboeExtensions::isMMapUsed(stream_.get()) ? "sì" : "no",
                      anticipoAttivo_ ? (", calcolo in anticipo (blocchi vuoti " + std::to_string(anticipo_.vuoti()) + (prioritaOk_ ? ", priorità audio" : ", priorità normale") + ")").c_str() : "",
                      !motore.deck[0].keylock.load() ? "spento" : motore.deck[0].keylockInUso() ? "in uso" : "acceso, in attesa",
                      testoRec.c_str());
        return std::string(testo) + "\n\nREGISTRO\n" + registro().testo();
    }


    bool avviaRegistrazione(int fd) {
        const int sr = sampleRate();
        if (sr <= 0) {
            close(fd);  // audio spento: il file descriptor ricevuto va comunque chiuso
            return false;
        }
        return motore.registratore.avvia(fd, sr);
    }

    oboe::DataCallbackResult onAudioReady(oboe::AudioStream* s, void* dati, int32_t frame) override {
        if (anticipoAttivo_) {  // il calcolo lo fa il thread produttore
            anticipo_.leggi(static_cast<float*>(dati), frame);
            return oboe::DataCallbackResult::Continue;
        }
        const auto inizio = std::chrono::steady_clock::now();
        if (tuner_) {
            const int m = multiploRichiesto_.load(std::memory_order_relaxed);
            if (m != multiploApplicato_) {  // nuovo minimo dalle opzioni: il tuner riparte da lì
                multiploApplicato_ = m;
                tuner_->setMinimumBufferSize(m * s->getFramesPerBurst());
                tuner_->requestReset();
            }
            tuner_->tune();
        }
        motore.render(static_cast<float*>(dati), frame, s->getChannelCount());
        // carico = tempo di calcolo / durata del blocco (vicino al 100% il suono si interrompe)
        const double usato = std::chrono::duration<double>(std::chrono::steady_clock::now() - inizio).count();
        const float carico = static_cast<float>(usato * s->getSampleRate() / std::max(1, frame));
        caricoUltimo_.store(carico, std::memory_order_relaxed);
        if (carico > caricoPicco_.load(std::memory_order_relaxed)) caricoPicco_.store(carico, std::memory_order_relaxed);
        return oboe::DataCallbackResult::Continue;
    }

    // Cuffie/altoparlante/scheda USB cambiati: Oboe ha già chiuso il flusso, lo riapriamo sul nuovo dispositivo
    void onErrorAfterClose(oboe::AudioStream* chiuso, oboe::Result errore) override {
        registro().scrivi("USCITA chiusa da Android: %s", oboe::convertToText(errore));
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stream_.get() != chiuso) return;  // nel frattempo l'app l'ha chiuso o riaperto lei
            stream_.reset();
            // scheda scollegata: si torna all'uscita stereo normale (l'app lo vede da canaliAperti)
            canali_ = 2;
            deviceId_ = 0;
            // da qui il motore lo fa girare questo thread: il produttore del calcolo in anticipo si ferma
            if (produttore_.joinable()) {
                calcola_ = false;
                produttore_.join();
            }
            anticipoAttivo_ = false;
        }
        const int prima = chiuso->getSampleRate();
        // scheda appena collegata: Android sta ancora registrando i suoi ingressi, e un'uscita esclusiva aperta
        // subito su di lei glieli faceva perdere. Si aspetta (siamo nel thread degli errori di Oboe, non nell'audio),
        // ma il motore continua a girare muto: i comandi (tocchi, Play) non si accumulano e i brani restano a tempo
        {
            const int pezzo = std::max(1, prima / 100);
            std::vector<float> muto(static_cast<size_t>(pezzo) * 2);
            auto prossimo = std::chrono::steady_clock::now();
            for (int i = 0; i < 300; ++i) {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (stream_ || diretto_) break;  // l'app ha già riaperto: il motore lo fa girare l'uscita nuova
                    motore.render(muto.data(), pezzo, 2);
                }
                prossimo += std::chrono::milliseconds(10);
                std::this_thread::sleep_until(prossimo);
            }
        }
        apri();
        // a un'altra frequenza il timecode si leggerebbe sbagliato: si chiude l'ingresso, l'app spegne il DVS e lo dice
        if (sampleRate() != prima) chiudiIngressoDvs();
    }

    int canaliAperti() const { return canaliAperti_.load(); }

    djaaay::Motore motore;

private:
    void chiudiSenzaLock() {
        if (stream_) {
            stream_->stop();
            stream_->close();
            stream_.reset();
        }
        tuner_.reset();  // dopo la chiusura: il thread audio non lo usa più
        if (produttore_.joinable()) {  // anche se Android ha già chiuso il flusso (onErrorAfterClose)
            calcola_ = false;
            produttore_.join();
        }
        anticipoAttivo_ = false;
    }

    // Thread produttore: tiene l'anello pieno fino all'obiettivo, a pezzi piccoli (un picco di calcolo si assorbe).
    void produci() {
        // come THREAD_PRIORITY_URGENT_AUDIO (concesso alle app); qui niente registro: lo scrive chi apre
        prioritaOk_ = setpriority(PRIO_PROCESS, gettid(), -19) == 0;
        while (calcola_.load(std::memory_order_relaxed)) {
            if (anticipo_.pieni() < obiettivo_) riempi(obiettivo_);
            else std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    void riempi(int fino) {
        constexpr int kPezzo = 96;
        float buf[kPezzo * 8];
        const int canali = anticipo_.canali();
        const int sr = std::max(1, static_cast<int>(motore.sampleRate()));
        while (anticipo_.pieni() < fino) {
            const auto inizio = std::chrono::steady_clock::now();
            motore.render(buf, kPezzo, canali);
            anticipo_.scrivi(buf, kPezzo);
            const double usato = std::chrono::duration<double>(std::chrono::steady_clock::now() - inizio).count();
            const float carico = static_cast<float>(usato * sr / kPezzo);
            caricoUltimo_.store(carico, std::memory_order_relaxed);
            if (carico > caricoPicco_.load(std::memory_order_relaxed)) caricoPicco_.store(carico, std::memory_order_relaxed);
        }
    }

    std::shared_ptr<oboe::AudioStream> stream_;
    std::mutex mutex_;
    int multiplo_ = 2;
    std::atomic<int> multiploRichiesto_{2};
    int multiploApplicato_ = -1;  // solo thread audio (e apertura, a flusso fermo)
    std::unique_ptr<oboe::LatencyTuner> tuner_;
    int32_t xrunVisti_ = 0;       // per scrivere nel registro le interruzioni nuove (diagnostica, thread dell'interfaccia)
    int canali_ = 2;    // 4 = pre-ascolto sulla scheda (master 1-2, cuffie 3-4)
    int deviceId_ = 0;  // 0 = uscita scelta da Android
    std::atomic<int> canaliAperti_{2};
    std::atomic<float> caricoUltimo_{0.0f};
    std::atomic<float> caricoPicco_{0.0f};
    djaaay::Anticipo anticipo_;
    bool anticipoAttivo_ = false;  // scritto solo a flusso fermo
    int obiettivo_ = 0;
    std::atomic<bool> calcola_{false};
    std::atomic<bool> prioritaOk_{false};
    std::thread produttore_;
    UsbDiretto usb_;
    std::atomic<bool> diretto_{false};  // scritto sotto mutex_: Oboe chiuso, suona il thread della scheda
};

Uscita* uscita() {
    static Uscita u;
    return &u;
}

// Ingresso della scheda audio per il DVS: il giradischi col vinile timecode. I campioni (due canali scelti)
// vanno nell'anello del motore, che li decodifica nel thread di uscita.
class IngressoDvs : public oboe::AudioStreamDataCallback, public oboe::AudioStreamErrorCallback {
public:
    // `canali` = ingressi della scheda (0 = non dichiarati); `a` = coppia del giradischi 1 (0 = ingressi 1-2,
    // 1 = 3-4, …), `giradischi2` = coppia del giradischi 2 (< 0 = nessuno). Restituisce "" se va, altrimenti il problema.
    std::string apri(int deviceId, int canali, int a, int giradischi2) {
        std::lock_guard<std::mutex> lock(mutex_);
        errore_ = "";
        return apriSenzaLock(deviceId, canali, a, giradischi2);
    }

    void chiudi() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stream_) registro().scrivi("INGRESSO chiuso dall'app");
        chiudiSenzaLock();
    }

    // giradischi sugli ingressi del collegamento USB diretto (coppie come in apri)
    std::string apriDiretto(int a, int giradischi2) {
        std::lock_guard<std::mutex> lock(mutex_);
        chiudiSenzaLock();
        errore_ = "";
        const std::string e = uscita()->dvsDiretto(2 * std::max(0, a), giradischi2 >= 0 ? 2 * giradischi2 : -1);
        if (!e.empty()) return e;
        diretto_ = true;
        uscita()->motore.dueGiradischi.store(giradischi2 >= 0);
        return "";
    }

    bool aperto() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (diretto_) return uscita()->direttoAttivo();
        if (!stream_) return false;
        // se la chiamata dell'errore si è persa (mutex occupato), il flusso risulta comunque chiuso
        const oboe::StreamState s = stream_->getState();
        return s != oboe::StreamState::Closed && s != oboe::StreamState::Disconnected;
    }

    // perché l'ingresso si è chiuso da solo ("" = non si è chiuso da solo)
    std::string errore() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (diretto_ && !uscita()->direttoAttivo()) {
            const std::string e = uscita()->erroreDiretto();
            return e.empty() ? "collegamento diretto spento" : e;
        }
        return errore_;
    }

    oboe::DataCallbackResult onAudioReady(oboe::AudioStream* s, void* dati, int32_t frame) override {
        djaaay::Motore& m = uscita()->motore;
        m.ingresso[0].scrivi(static_cast<const float*>(dati), frame, s->getChannelCount(), primo_);
        if (secondo_ >= 0) m.ingresso[1].scrivi(static_cast<const float*>(dati), frame, s->getChannelCount(), secondo_);
        return oboe::DataCallbackResult::Continue;
    }

    // L'ingresso si è chiuso da solo: niente riaperture automatiche (con la Flow 8 ogni riapertura la faceva
    // scollegare di nuovo, in un giro continuo che ha fatto ripartire il telefono). L'app spegne il DVS e lo dice.
    void onErrorAfterClose(oboe::AudioStream* chiuso, oboe::Result r) override {
        // se l'app sta già chiudendo (mutex occupato) non serve fare niente: e si evita di aspettarsi a vicenda
        std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
        if (!lock.owns_lock() || stream_.get() != chiuso) return;
        stream_.reset();
        errore_ = oboe::convertToText(r);
        registro().scrivi("INGRESSO chiuso da Android: %s", errore_.c_str());
    }

private:
    std::string apriSenzaLock(int deviceId, int canali, int a, int giradischi2) {
        chiudiSenzaLock();
        deviceId_ = deviceId;
        canali_ = canali;
        coppiaA_ = a;
        coppiaB_ = giradischi2;
        const int sr = uscita()->sampleRate();
        if (sr <= 0) return "l'audio di uscita non è attivo";
        a = std::max(0, a);
        primo_ = 2 * a;
        secondo_ = giradischi2 >= 0 ? 2 * giradischi2 : -1;
        uscita()->motore.dueGiradischi.store(giradischi2 >= 0);
        // si aprono tutti gli ingressi della scheda (niente conversione dei canali), almeno quelli che servono
        const int servono = std::max(primo_, secondo_) + 2;
        // tentativi: con tutti gli ingressi, poi solo con quelli che servono. Sempre in condiviso: l'esclusivo
        // (MMAP) sulle schede USB è il più fragile (si stacca appena Android riconfigura la scheda)
        constexpr int kTentativi = 2;
        for (int tentativo = 0; tentativo < kTentativi; ++tentativo) {
            oboe::AudioStreamBuilder b;
            b.setDirection(oboe::Direction::Input)
                ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
                ->setSharingMode(oboe::SharingMode::Shared)
                ->setFormat(oboe::AudioFormat::Float)
                ->setChannelCount(tentativo == 0 ? std::max(servono, canali) : servono)
                ->setSampleRate(sr)  // stessa frequenza dell'uscita: il timecode si legge a quella
                ->setSampleRateConversionQuality(oboe::SampleRateConversionQuality::Medium)
                ->setInputPreset(oboe::InputPreset::Unprocessed)  // niente filtri "voce": il segnale deve arrivare intatto
                ->setDataCallback(this)
                ->setErrorCallback(this);
            if (deviceId > 0) b.setDeviceId(deviceId);
            const oboe::Result r = b.openStream(stream_);
            if (r != oboe::Result::OK) {
                registro().scrivi("INGRESSO non si apre (dispositivo %d, %d canali, %d Hz): %s", deviceId,
                                  tentativo == 0 ? std::max(servono, canali) : servono, sr, oboe::convertToText(r));
                stream_.reset();
                if (tentativo == kTentativi - 1) return std::string("la scheda non si apre (") + oboe::convertToText(r) + ")";
                continue;
            }
            registro().scrivi("INGRESSO aperto: %s (servono %d canali)", descrivi(stream_.get()).c_str(), servono);
            if (deviceId > 0 && stream_->getDeviceId() > 0 && stream_->getDeviceId() != deviceId) {
                // la scheda non c'è più e Android ha dato il microfono del telefono: no
                chiudiSenzaLock();
                return "la scheda non c'è più";
            }
            if (stream_->getChannelCount() < servono) {
                chiudiSenzaLock();
                if (tentativo < kTentativi - 1) continue;
                return "la scheda non ha gli ingressi " + std::to_string(servono - 1) + "-" + std::to_string(servono);
            }
            if (const oboe::Result avvio = stream_->requestStart(); avvio != oboe::Result::OK) {
                registro().scrivi("INGRESSO non parte: %s", oboe::convertToText(avvio));
                chiudiSenzaLock();
                if (tentativo == kTentativi - 1) return "la scheda non parte";
                continue;
            }
            __android_log_print(ANDROID_LOG_INFO, kTag, "ingresso DVS %d Hz, %d canali", stream_->getSampleRate(),
                                stream_->getChannelCount());
            return "";
        }
        return "la scheda non si apre";
    }

    void chiudiSenzaLock() {
        if (stream_) {
            stream_->stop();
            stream_->close();
            stream_.reset();
        }
        if (diretto_) uscita()->dvsDiretto(-1, -1);
        diretto_ = false;
    }

    std::shared_ptr<oboe::AudioStream> stream_;
    std::mutex mutex_;
    bool diretto_ = false;  // giradischi sul collegamento USB diretto
    int primo_ = 0, secondo_ = -1;  // primo canale del giradischi 1 e del 2 (-1 = nessuno)
    int deviceId_ = 0, canali_ = 0, coppiaA_ = 0, coppiaB_ = -1;  // ultima apertura
    std::string errore_;
};

IngressoDvs* ingressoDvs() {
    static IngressoDvs i;
    return &i;
}

void chiudiIngressoDvs() { ingressoDvs()->chiudi(); }


// Un brano in caricamento: si riempie a pezzi dal decodificatore Android e si può già mettere in un deck (che prende
// un suo riferimento alla traccia). L'analisi (waveform e BPM) va in parallelo, su un altro thread: legge solo i frame
// già pubblicati. aggiungiPcm/frequenzaTraccia li chiama solo il thread che decodifica, analizza/concludi/waveform
// solo quello che analizza (concludi dopo la fine della decodifica).
struct Caricamento {
    djaaay::Traccia* traccia = new djaaay::Traccia();
    std::unique_ptr<djaaay::AnalisiProgressiva> analisi;
    djaaay::Waveform waveform;
    djaaay::Tempo tempo;
    bool daCache = false;   // waveform e tempo letti dal file di analisi: niente da calcolare
    bool concluso = false;
    std::vector<int16_t> conversione;  // PCM float → 16 bit, riusato a ogni pezzo
    ~Caricamento() {
        traccia->concludi();  // se un deck la sta usando, la fine vera è dove si è arrivati
        djaaay::Traccia::rilascia(traccia);
    }
};

Caricamento* caricamento(jlong h) { return reinterpret_cast<Caricamento*>(h); }

}  // namespace

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_toniaudio_djaaay_Motore_avvia(JNIEnv*, jobject) {
    return uscita()->apri() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_ferma(JNIEnv*, jobject) {
    ingressoDvs()->chiudi();
    uscita()->motore.registratore.ferma();
    uscita()->chiudi();
}

JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_keylock(JNIEnv*, jobject, jint deck, jboolean acceso) {
    if (deck >= 0 && deck < 2) uscita()->motore.deck[deck].keylock.store(acceso == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_pitch(JNIEnv*, jobject, jint deck, jfloat valore) {
    if (deck >= 0 && deck < 2) uscita()->motore.deck[deck].pitch.store(std::clamp(valore, -0.5f, 0.5f));
}

JNIEXPORT jstring JNICALL Java_com_toniaudio_djaaay_Motore_diagnostica(JNIEnv* env, jobject) {
    return env->NewStringUTF(uscita()->diagnostica().c_str());
}

JNIEXPORT jboolean JNICALL Java_com_toniaudio_djaaay_Motore_avviaRegistrazione(JNIEnv*, jobject, jint fd) {
    return uscita()->avviaRegistrazione(fd) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_fermaRegistrazione(JNIEnv*, jobject) {
    uscita()->motore.registratore.ferma();
}

JNIEXPORT jboolean JNICALL Java_com_toniaudio_djaaay_Motore_registrazioneAttiva(JNIEnv*, jobject) {
    return uscita()->motore.registratore.attiva() ? JNI_TRUE : JNI_FALSE;
}

// ---------------------------------------------------------------------------------------------------------------
// Caricamento dei brani

JNIEXPORT jlong JNICALL Java_com_toniaudio_djaaay_Motore_nuovaTraccia(JNIEnv* env, jobject, jint sampleRate, jlong frameAttesi,
                                                                      jstring cache) {
    auto* c = new Caricamento();
    c->traccia->sampleRate = sampleRate > 0 ? sampleRate : 44100;
    c->traccia->riserva(frameAttesi);
    // brano già analizzato una volta: waveform e BPM pronti subito
    const char* percorso = cache ? env->GetStringUTFChars(cache, nullptr) : nullptr;
    if (percorso != nullptr) {
        c->daCache = djaaay::caricaWaveform(percorso, c->waveform, c->tempo);
        env->ReleaseStringUTFChars(cache, percorso);
    }
    return reinterpret_cast<jlong>(c);
}

// PCM dal decodificatore: 16 bit (formatoFloat = false) o float, `canali` canali interleaved, in un ByteBuffer diretto
JNIEXPORT jboolean JNICALL Java_com_toniaudio_djaaay_Motore_aggiungiPcm(JNIEnv* env, jobject, jlong h, jobject buffer,
                                                                        jint offset, jint byte, jint canali,
                                                                        jboolean formatoFloat) {
    auto* dati = static_cast<uint8_t*>(env->GetDirectBufferAddress(buffer));
    if (h == 0 || dati == nullptr || canali <= 0 || byte <= 0) return JNI_FALSE;
    dati += offset;
    Caricamento* c = caricamento(h);
    if (formatoFloat == JNI_TRUE) {
        const int64_t frame = byte / (4 * canali);
        const auto* f = reinterpret_cast<const float*>(dati);
        c->conversione.resize(static_cast<size_t>(frame * canali));
        for (size_t i = 0; i < c->conversione.size(); ++i)
            c->conversione[i] = static_cast<int16_t>(std::lround(std::clamp(f[i], -1.0f, 1.0f) * 32767.0f));
        c->traccia->aggiungi(c->conversione.data(), frame, canali);
    } else {
        const int64_t frame = byte / (2 * canali);
        c->traccia->aggiungi(reinterpret_cast<const int16_t*>(dati), frame, canali);
    }
    return JNI_TRUE;
}

// La frequenza vera si sa solo dal primo pezzo decodificato (es. AAC con SBR): si corregge qui, prima dei dati
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_frequenzaTraccia(JNIEnv*, jobject, jlong h, jint sampleRate) {
    if (h == 0 || sampleRate <= 0) return;
    djaaay::Traccia* t = caricamento(h)->traccia;
    if (t->frame() > 0) return;
    const double secondi = t->secondi();  // durata prevista, che non cambia
    t->sampleRate = sampleRate;
    t->riserva(static_cast<int64_t>(secondi * sampleRate));
}

// Analizza i frame arrivati dall'ultima volta. Restituisce i secondi decodificati.
JNIEXPORT jdouble JNICALL Java_com_toniaudio_djaaay_Motore_analizza(JNIEnv*, jobject, jlong h) {
    if (h == 0) return 0.0;
    Caricamento* c = caricamento(h);
    const djaaay::Traccia& t = *c->traccia;
    if (!c->daCache && !c->concluso && t.frame() > 0) {
        if (!c->analisi) c->analisi = std::make_unique<djaaay::AnalisiProgressiva>(t.sampleRate);
        c->analisi->aggiorna(t);
    }
    return static_cast<double>(t.frame()) / t.sampleRate;
}

// Decodifica finita: analisi completata (e salvata nel file `cache`). Restituisce [bpm, prima battuta, durata in s,
// guadagno dell'autogain]
JNIEXPORT jdoubleArray JNICALL Java_com_toniaudio_djaaay_Motore_concludi(JNIEnv* env, jobject, jlong h, jstring cache) {
    if (h == 0) return nullptr;
    Caricamento* c = caricamento(h);
    djaaay::Traccia& t = *c->traccia;
    t.concludi();
    if (!c->daCache && !c->concluso) {
        if (!c->analisi) c->analisi = std::make_unique<djaaay::AnalisiProgressiva>(t.sampleRate);
        c->analisi->finisci(t);
        c->waveform = c->analisi->waveform();
        c->tempo = c->analisi->tempo(t);
        c->analisi.reset();
        const char* percorso = cache ? env->GetStringUTFChars(cache, nullptr) : nullptr;
        if (percorso != nullptr) {
            djaaay::salvaWaveform(c->waveform, c->tempo, percorso);
            env->ReleaseStringUTFChars(cache, percorso);
        }
    }
    c->concluso = true;
    const jdouble valori[4] = {c->tempo.bpm, c->tempo.primoBattito, t.secondi(), djaaay::guadagnoAutomatico(t)};
    jdoubleArray r = env->NewDoubleArray(4);
    env->SetDoubleArrayRegion(r, 0, 4, valori);
    return r;
}

// Tempo già noto (dal file di analisi o dopo concludi): [bpm, prima battuta, frequenza del brano]; bpm 0 = non ancora
JNIEXPORT jdoubleArray JNICALL Java_com_toniaudio_djaaay_Motore_tempo(JNIEnv* env, jobject, jlong h) {
    if (h == 0) return nullptr;
    const Caricamento* c = caricamento(h);
    const jdouble valori[3] = {c->tempo.bpm, c->tempo.primoBattito, c->traccia->sampleRate};
    jdoubleArray r = env->NewDoubleArray(3);
    env->SetDoubleArrayRegion(r, 0, 3, valori);
    return r;
}

// Griglia variabile: l'istante di ogni battuta (s); vuota se il tempo è costante (o non ancora noto)
JNIEXPORT jdoubleArray JNICALL Java_com_toniaudio_djaaay_Motore_battiti(JNIEnv* env, jobject, jlong h) {
    if (h == 0) return nullptr;
    const auto& b = caricamento(h)->tempo.battiti;
    jdoubleArray r = env->NewDoubleArray(static_cast<jsize>(b.size()));
    if (!b.empty()) env->SetDoubleArrayRegion(r, 0, static_cast<jsize>(b.size()), b.data());
    return r;
}

// Livelli della waveform per l'interfaccia (fin dove è arrivata l'analisi): per livello [bassi…, medi…, alti…]
// (colonne di 64·2^livello frame)
JNIEXPORT jobjectArray JNICALL Java_com_toniaudio_djaaay_Motore_waveform(JNIEnv* env, jobject, jlong h) {
    if (h == 0) return nullptr;
    const Caricamento* c = caricamento(h);
    const djaaay::Waveform parziale = c->analisi ? c->analisi->waveform() : djaaay::Waveform{};
    const auto& livelli = c->analisi ? parziale.livelli : c->waveform.livelli;
    jobjectArray r = env->NewObjectArray(static_cast<jsize>(livelli.size()), env->FindClass("[B"), nullptr);
    for (size_t i = 0; i < livelli.size(); ++i) {
        const auto& l = livelli[i];
        const auto n = static_cast<jsize>(l.colonne());
        jbyteArray a = env->NewByteArray(3 * n);
        env->SetByteArrayRegion(a, 0, n, reinterpret_cast<const jbyte*>(l.bassi.data()));
        env->SetByteArrayRegion(a, n, n, reinterpret_cast<const jbyte*>(l.medi.data()));
        env->SetByteArrayRegion(a, 2 * n, n, reinterpret_cast<const jbyte*>(l.alti.data()));
        env->SetObjectArrayElement(r, static_cast<jsize>(i), a);
        env->DeleteLocalRef(a);
    }
    return r;
}

// Il brano va nel deck (anche mentre si decodifica ancora: il deck prende un suo riferimento)
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_caricaNelDeck(JNIEnv*, jobject, jlong h, jint deck) {
    if (h == 0 || deck < 0 || deck > 1) return;
    djaaay::Traccia* t = caricamento(h)->traccia;
    if (t->frame() == 0) return;
    t->trattieni();
    uscita()->motore.deck[deck].carica(t);
}

// Fine del caricamento (finito, annullato o fallito): si lascia la traccia a chi la usa
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_scartaTraccia(JNIEnv*, jobject, jlong h) {
    delete caricamento(h);
}

// ---------------------------------------------------------------------------------------------------------------
// Comandi e stato

JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_comando(JNIEnv*, jobject, jint deck, jint tipo, jdouble a, jdouble b) {
    if (deck < 0 || deck > 1 || tipo < djaaay::ComandoDeck::Play ||
        (tipo > djaaay::ComandoDeck::Loop && tipo < djaaay::ComandoDeck::Allinea) || tipo > djaaay::ComandoDeck::HotCueSu) return;  // Carica e Griglia no
    djaaay::ComandoDeck c;
    c.tipo = static_cast<djaaay::ComandoDeck::Tipo>(tipo);
    c.a = a;
    c.b = b;
    c.aggancia = c.tipo == djaaay::ComandoDeck::Loop;  // i loop si agganciano ai colpi veri vicini alla griglia
    uscita()->motore.deck[deck].invia(c);
}

// Griglia delle battute del brano nel deck (per il SYNC continuo): fissa (periodo, prima battuta) o variabile
// (`battiti`, null o vuoto = fissa). periodo <= 0 = nessuna griglia (tempo non noto).
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_grigliaDeck(JNIEnv* env, jobject, jint deck, jdouble periodo, jdouble primo,
                                                                    jdoubleArray battiti) {
    if (deck < 0 || deck > 1) return;
    djaaay::Griglia* g = nullptr;
    if (periodo > 0.0) {
        g = new djaaay::Griglia();
        g->periodo = periodo;
        g->primo = primo;
        if (battiti != nullptr && env->GetArrayLength(battiti) >= 2) {
            g->battiti.resize(static_cast<size_t>(env->GetArrayLength(battiti)));
            env->GetDoubleArrayRegion(battiti, 0, env->GetArrayLength(battiti), g->battiti.data());
        }
    }
    uscita()->motore.deck[deck].impostaGriglia(g);
}

// Parametri del deck: 0 pitch, 1 frizione, 2 avvio (s), 3 frenata (s), 4 keylock (0/1), 5 DVS (0/1), 6 SYNC (0/1), 7 SLIP (0/1), 8 AUTOGAIN (lineare), 9 spinta
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_impostaDeck(JNIEnv*, jobject, jint deck, jint parametro, jfloat v) {
    if (deck < 0 || deck > 1) return;
    djaaay::Deck& d = uscita()->motore.deck[deck];
    switch (parametro) {
        case 0: d.pitch.store(std::clamp(v, -0.5f, 0.5f)); break;
        case 1: d.frizione.store(std::clamp(v, 0.0f, 1.0f)); break;
        case 2: d.avvioSecondi.store(std::clamp(v, 0.0f, 5.0f)); break;
        case 3: d.frenataSecondi.store(std::clamp(v, 0.0f, 5.0f)); break;
        case 4: d.keylock.store(v >= 0.5f); break;
        case 5: d.dvs.store(v >= 0.5f); break;
        case 6: d.sincro.store(v >= 0.5f); break;
        case 7: d.slip.store(v >= 0.5f); break;
        case 9: d.spinta.store(std::clamp(v, -0.2f, 0.2f)); break;
        case 8: uscita()->motore.volumeAuto[deck].store(std::clamp(v, 0.25f, 4.0f)); break;
        default: break;
    }
}

// Mixer: per canale 0 gain, 1 alti, 2 medi, 3 bassi, 4 filtro, 5 volume, 6 cuffia (pre-ascolto);
// generali 10 crossfader, 11 curva, 12 inverti, 13 master, 14 mix cuffie (0 pre-ascolto … 1 master), 15 volume cuffie
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_impostaMixer(JNIEnv*, jobject, jint parametro, jint canale, jfloat v) {
    djaaay::Mixer& m = uscita()->motore.mixer;
    if (parametro < 10) {
        if (canale < 0 || canale > 1) return;
        djaaay::Canale& c = m.canale[canale];
        switch (parametro) {
            case 0: c.gain.store(v); break;
            case 1: c.alti.store(v); break;
            case 2: c.medi.store(v); break;
            case 3: c.bassi.store(v); break;
            case 4: c.filtro.store(v); break;
            case 5: c.volume.store(v); break;
            case 6: c.cuffia.store(v >= 0.5f); break;
            default: break;
        }
        return;
    }
    switch (parametro) {
        case 10: m.crossfader.store(v); break;
        case 11: m.curva.store(static_cast<int>(v)); break;
        case 12: m.inverti.store(v >= 0.5f); break;
        case 13: m.master.store(v); break;
        case 14: m.mixCuffie.store(std::clamp(v, 0.0f, 1.0f)); break;
        case 15: m.volumeCuffie.store(std::clamp(v, 0.0f, 1.0f)); break;
        case 16: m.esterno.store(v >= 0.5f); break;
        case 17: m.campionatoreSuB.store(v >= 0.5f); break;
        case 18: m.volumeCampionatore.store(std::clamp(v, 0.0f, 1.0f)); break;
        default: break;
    }
}

// --- DVS
JNIEXPORT jstring JNICALL Java_com_toniaudio_djaaay_Motore_dvsApri(JNIEnv* env, jobject, jint deviceId, jint canali,
                                                                  jint a, jint b) {
    if (deviceId == -2) return env->NewStringUTF(ingressoDvs()->apriDiretto(a, b).c_str());  // collegamento diretto
    return env->NewStringUTF(ingressoDvs()->apri(deviceId, canali, a, b).c_str());
}

// Collegamento USB diretto: fd e descrittori dalla UsbDeviceConnection di Kotlin. "" = in funzione
JNIEXPORT jstring JNICALL Java_com_toniaudio_djaaay_Motore_usbDirettoApri(JNIEnv* env, jobject, jint fd, jbyteArray descrittori) {
    ingressoDvs()->chiudi();  // l'ingresso di Android sulla scheda sta per sparire
    const jsize n = descrittori ? env->GetArrayLength(descrittori) : 0;
    std::vector<uint8_t> d(static_cast<size_t>(n));
    if (n > 0) env->GetByteArrayRegion(descrittori, 0, n, reinterpret_cast<jbyte*>(d.data()));
    return env->NewStringUTF(uscita()->apriDiretto(fd, d.data(), n).c_str());
}

JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_usbDirettoChiudi(JNIEnv*, jobject) {
    ingressoDvs()->chiudi();
    uscita()->chiudiDiretto();
}

// [stato (0 spento, 1 in funzione, -1 interrotto), frequenza, uscite, ingressi]
JNIEXPORT jintArray JNICALL Java_com_toniaudio_djaaay_Motore_usbDirettoStato(JNIEnv* env, jobject) {
    const std::vector<int> v = uscita()->statoDiretto();
    jintArray a = env->NewIntArray(4);
    env->SetIntArrayRegion(a, 0, 4, reinterpret_cast<const jint*>(v.data()));
    return a;
}

JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_dvsChiudi(JNIEnv*, jobject) { ingressoDvs()->chiudi(); }

// perché l'ingresso DVS si è chiuso da solo (testo di Oboe), "" = non si è chiuso da solo
JNIEXPORT jstring JNICALL Java_com_toniaudio_djaaay_Motore_dvsErrore(JNIEnv* env, jobject) {
    return env->NewStringUTF(ingressoDvs()->errore().c_str());
}

// 0 tipo di timecode, 1 45 giri, 2 assoluta, 3 sensibilità a disco fermo, 4 protezione salto puntina,
// 5 livello d'ingresso (dB), 6 calibra, 7 azzera (6 e 7: v = giradischi 0/1), 8 tipo e 9 45 giri del giradischi 2,
// 10 e 11 punto 0 (secondi del disco) del giradischi 1 e 2, 12 REC del segnale grezzo (v = giradischi, < 0 = no).
// 0 e 1 valgono per il giradischi 1, il resto per tutti e due.
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_impostaDvs(JNIEnv*, jobject, jint parametro, jfloat v) {
    djaaay::Motore& m = uscita()->motore;
    djaaay::Timecode& scelto = m.timecode[v >= 0.5f ? 1 : 0];
    for (djaaay::Timecode& t : m.timecode) {
        switch (parametro) {
            case 3: t.sensibilita.store(std::clamp(v, 0.0f, 1.0f)); break;
            case 5: t.guadagnoDb.store(std::clamp(v, -12.0f, 24.0f)); break;
            default: break;
        }
    }
    switch (parametro) {
        case 2: m.dvsAssoluta.store(v >= 0.5f); break;
        case 4: m.dvsProtezione.store(v >= 0.5f); break;
        case 0: m.timecode[0].impostaTipo(static_cast<int>(v)); break;  // la prima volta costruisce la tabella
        case 1: m.timecode[0].giri45.store(v >= 0.5f); break;
        case 8: m.timecode[1].impostaTipo(static_cast<int>(v)); break;
        case 9: m.timecode[1].giri45.store(v >= 0.5f); break;
        case 10: m.timecode[0].inizio.store(std::clamp(static_cast<double>(v), -60.0, 1200.0)); break;
        case 11: m.timecode[1].inizio.store(std::clamp(static_cast<double>(v), -60.0, 1200.0)); break;
        case 6: scelto.chiediCalibra.store(true); break;
        case 12: m.registraTimecode.store(v < 0.0f ? -1 : v >= 0.5f ? 1 : 0); break;
        case 13: for (djaaay::Deck& d : m.deck) d.tempoVinile.store(v >= 0.5f); break;
        case 7: scelto.chiediAzzera.store(true); break;
        default: break;
    }
}

// [0 qualità, 1 velocità, 2 posizione (-1e9 = non nota), 3 livello d'ingresso, 4 ingresso aperto, 5 calibrato,
//  6 canali invertiti, 7 —] poi lo scope: 256 punti (x, y)
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_statoDvs(JNIEnv* env, jobject, jfloatArray dest, jint giradischi) {
    constexpr int kPunti = djaaay::Timecode::kPuntiScope;
    if (env->GetArrayLength(dest) < 8 + 2 * kPunti) return;
    const djaaay::Timecode& t = uscita()->motore.timecode[giradischi == 1 ? 1 : 0];
    jfloat v[8 + 2 * kPunti];
    v[0] = t.qualita();
    v[1] = t.velocitaLetta();
    v[2] = static_cast<jfloat>(t.posizioneLetta());
    v[3] = t.livello();
    v[4] = ingressoDvs()->aperto() ? 1.0f : 0.0f;
    v[5] = t.calibrato() ? 1.0f : 0.0f;
    v[6] = t.canaliInvertiti() ? 1.0f : 0.0f;
    v[7] = 0.0f;
    t.copiaScope(v + 8);
    env->SetFloatArrayRegion(dest, 0, 8 + 2 * kPunti, v);
}

// Effetti del deck (t: 0 beat echo, 1 tape, 2 reverb, 3 roll): 0 acceso (0/1), 1 nulla, 6 secondi per battito, 7 filtro;
// per tipo `t`: 2 dry/wet, 3 parametro 1, 4 parametro 2, 5 scelta della riga in basso (indice)
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_impostaFx(JNIEnv*, jobject, jint deck, jint parametro, jint t, jfloat v) {
    if (deck < 0 || deck > 1 || t < 0 || t > 3) return;
    djaaay::Effetto& e = uscita()->motore.effetto[deck];
    switch (parametro) {
        case 0: e.acceso[t].store(v >= 0.5f); break;  // ogni effetto ha il suo interruttore
        case 1: break;                                 // (l'effetto scelto conta solo per l'interfaccia)
        case 2: e.dryWet[t].store(std::clamp(v, 0.0f, 1.0f)); break;
        case 3: e.param1[t].store(std::clamp(v, 0.0f, 1.0f)); break;
        case 4: e.param2[t].store(std::clamp(v, 0.0f, 1.0f)); break;
        case 5: e.scelta[t].store(static_cast<int>(v)); break;
        case 6: e.secondiBattito.store(std::clamp(v, 0.05f, 4.0f)); break;
        case 7: e.filtro.store(std::clamp(v, -20000.0f, 20000.0f)); break;  // filtro unico: +Hz in su, −Hz in giù, 0 spento
        default: break;
    }
}

// Istantanea per l'interfaccia (a ogni fotogramma), senza allocazioni:
// per deck (×8, da 0 e da 8): posizione, durata, velocità, in play, cue, keylock in uso, livello canale, pitch effettivo;
// 16 livello master L, 17 livello master R, 18 REC attiva, 19 secondi registrati;
// 20…27 pad del campionatore che suonano, 28…35 avanzamento dei pad (0…1), 36 canali dell'uscita (4 = cuffie)
constexpr int kValoriStato = 42;
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_stato(JNIEnv* env, jobject, jdoubleArray dest) {
    if (env->GetArrayLength(dest) < kValoriStato) return;
    djaaay::Motore& m = uscita()->motore;
    for (auto& d : m.deck) d.raccogliTracceVecchie();  // libera i brani sostituiti (sempre dal thread dell'interfaccia)
    m.campionatore.raccogliTracceVecchie();
    jdouble v[kValoriStato] = {};
    for (int d = 0; d < 2; ++d) {
        const djaaay::Deck& k = m.deck[d];
        v[d * 8 + 0] = k.posizioneSecondi();
        v[d * 8 + 1] = k.durataSecondi();
        v[d * 8 + 2] = k.velocita();
        v[d * 8 + 3] = k.inPlay() ? 1.0 : 0.0;
        v[d * 8 + 4] = k.cueSecondi();
        v[d * 8 + 5] = k.keylockInUso() ? 1.0 : 0.0;
        v[d * 8 + 6] = m.mixer.canale[d].livello.load();
        v[d * 8 + 7] = k.pitchEffettivo();  // col SYNC acceso il pitch lo decide il motore
    }
    v[16] = m.mixer.livelloL.load();
    v[17] = m.mixer.livelloR.load();
    v[18] = m.registratore.attiva() ? 1.0 : 0.0;
    v[19] = m.registratore.secondi();
    for (int p = 0; p < djaaay::Campionatore::kPad; ++p) {
        v[20 + p] = m.campionatore.suona(p) ? 1.0 : 0.0;
        v[28 + p] = m.campionatore.avanzamento(p);
    }
    v[36] = uscita()->canaliAperti();
    for (int d = 0; d < 2; ++d) v[37 + d] = m.deck[d].ombraSecondi();  // SLIP: −1 = niente linea verde
    for (int d = 0; d < 2; ++d) v[39 + d] = m.deck[d].inAnteprima() ? 1.0 : 0.0;  // suona col CUE/hot cue tenuto
    v[41] = m.mixer.limita.load();  // limitatore del master: < 1 = sta abbassando
    env->SetDoubleArrayRegion(dest, 0, kValoriStato, v);
}

// Pre-ascolto: uscita a 4 canali sulla scheda (master 1-2, cuffie 3-4) o di nuovo stereo. "" = fatto
JNIEXPORT jstring JNICALL Java_com_toniaudio_djaaay_Motore_uscitaCuffie(JNIEnv* env, jobject, jboolean attiva, jint deviceId) {
    return env->NewStringUTF(uscita()->impostaCuffie(attiva == JNI_TRUE, deviceId).c_str());
}

// Campionatore: 0 premi, 1 lascia, 2 togli, 3 modo (valore: 0 una volta, 1 loop, 2 tieni), 4 ferma tutti i pad
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_campionatore(JNIEnv*, jobject, jint tipo, jint pad, jint valore) {
    djaaay::Campionatore& c = uscita()->motore.campionatore;
    if (pad < 0 || pad >= djaaay::Campionatore::kPad) return;
    djaaay::ComandoCampionatore k;
    k.pad = pad;
    switch (tipo) {
        case 0: k.tipo = djaaay::ComandoCampionatore::Premi; break;
        case 1: k.tipo = djaaay::ComandoCampionatore::Lascia; break;
        case 2: k.tipo = djaaay::ComandoCampionatore::Togli; break;
        case 3: c.modo[pad].store(std::clamp(static_cast<int>(valore), 0, 2)); return;
        case 4: k.tipo = djaaay::ComandoCampionatore::Ferma; break;
        default: return;
    }
    c.invia(k);
}

// EDIT di un pad: suona da `inizio` a `fine` secondi (fine <= inizio = fino alla fine)
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_taglioCampione(JNIEnv*, jobject, jint pad, jfloat inizio, jfloat fine) {
    if (pad < 0 || pad >= djaaay::Campionatore::kPad) return;
    djaaay::Campionatore& c = uscita()->motore.campionatore;
    c.inizio[pad].store(std::max(0.0f, static_cast<float>(inizio)));
    c.fine[pad].store(std::max(0.0f, static_cast<float>(fine)));
}

// A TEMPO di un pad: parte sulla battuta del deck che suona, ai suoi BPM (`bpm` = BPM del suono, 0 = sconosciuti)
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_tempoCampione(JNIEnv*, jobject, jint pad, jboolean aTempo, jfloat bpm) {
    if (pad < 0 || pad >= djaaay::Campionatore::kPad) return;
    djaaay::Campionatore& c = uscita()->motore.campionatore;
    c.bpm[pad].store(std::isfinite(bpm) ? std::max(0.0f, static_cast<float>(bpm)) : 0.0f);
    c.aTempo[pad].store(aTempo == JNI_TRUE);
}

// Un brano caricato va in un pad del campionatore (che prende un suo riferimento)
JNIEXPORT void JNICALL Java_com_toniaudio_djaaay_Motore_caricaNelCampionatore(JNIEnv*, jobject, jlong h, jint pad) {
    if (h == 0) return;
    djaaay::Traccia* t = caricamento(h)->traccia;
    if (t->frame() > 0) {
        t->trattieni();
        uscita()->motore.campionatore.carica(pad, t);
    }
}

}  // extern "C"
