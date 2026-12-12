// Suono calcolato in anticipo da un thread nostro, per le uscite che Android manda sulla strada lenta (niente MMAP,
// blocchi da 20 ms e thread di Android senza priorità audio): il callback copia soltanto, così un blocco calcolato
// in ritardo non diventa un click. Anello senza lock: scrive il thread di calcolo, legge il callback.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

namespace djaaay {

class Anticipo {
public:
    // Fuori dal thread audio (a flusso fermo): `frame` = capacità.
    void prepara(int frame, int canali) {
        canali_ = canali;
        dati_.assign(static_cast<size_t>(frame) * canali, 0.0f);
        capacita_ = frame;
        scritti_.store(0);
        letti_.store(0);
        vuoti_.store(0);
    }

    int canali() const { return canali_; }
    int pieni() const {
        return static_cast<int>(scritti_.load(std::memory_order_acquire) - letti_.load(std::memory_order_acquire));
    }

    // Thread di calcolo: aggiunge `frame` frame (interleaved), quanti ce ne stanno.
    int scrivi(const float* src, int frame) {
        const int64_t s = scritti_.load(std::memory_order_relaxed);
        const int n = std::min<int>(frame, capacita_ - static_cast<int>(s - letti_.load(std::memory_order_acquire)));
        for (int i = 0; i < n; ++i) {
            const auto k = static_cast<size_t>((s + i) % capacita_) * canali_;
            std::memcpy(&dati_[k], src + static_cast<size_t>(i) * canali_, sizeof(float) * canali_);
        }
        scritti_.store(s + n, std::memory_order_release);
        return n;
    }

    // Callback audio: copia `frame` frame; se non ce ne sono abbastanza il resto è silenzio (contato in `vuoti`).
    void leggi(float* dst, int frame) {
        const int64_t g = letti_.load(std::memory_order_relaxed);
        const int n = std::min(frame, static_cast<int>(scritti_.load(std::memory_order_acquire) - g));
        for (int i = 0; i < n; ++i) {
            const auto k = static_cast<size_t>((g + i) % capacita_) * canali_;
            std::memcpy(dst + static_cast<size_t>(i) * canali_, &dati_[k], sizeof(float) * canali_);
        }
        if (n < frame) {
            std::memset(dst + static_cast<size_t>(n) * canali_, 0, sizeof(float) * canali_ * (frame - n));
            vuoti_.fetch_add(1, std::memory_order_relaxed);
        }
        letti_.store(g + n, std::memory_order_release);
    }

    int vuoti() const { return vuoti_.load(std::memory_order_relaxed); }

private:
    std::vector<float> dati_;
    int capacita_ = 1;
    int canali_ = 2;
    std::atomic<int64_t> scritti_{0}, letti_{0};
    std::atomic<int> vuoti_{0};
};

}  // namespace djaaay
