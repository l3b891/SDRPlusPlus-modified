#pragma once
#include "../processor.h"
#include <cmath>
#include <algorithm>

namespace dsp::loop {
    enum AGCType {
        AGC_OFF,            // Signal is passed through unchanged
        AGC_ON,             // Attack and release use the same MU
        AGC_INSTANT_ATTACK  // Attack MU is 1.0, release uses the MU
    };

    // Envelope follower AGC, amp starts at the magnitude of the first sample:
    //   amp += (|x| - amp) * (amp < |x| ? attackMu : releaseMu)
    //   y = x / amp
    // MU is given as rate_hz / samplerate.
    template <class T>
    class AGC : public Processor<T, T> {
        using base_type = Processor<T, T>;
    public:
        AGC() {}

        AGC(stream<T>* in, AGCType type, double mu) { init(in, type, mu); }

        void init(stream<T>* in, AGCType type, double mu) {
            _type = type;
            _mu = clampMu(mu);
            seeded = false;
            skip = 0;
            base_type::init(in);
        }

        void setType(AGCType type) {
            assert(base_type::_block_init);
            std::lock_guard<std::recursive_mutex> lck(base_type::ctrlMtx);
            _type = type;
            seeded = false;
            skip = 0;
        }

        AGCType getType() { return _type; }

        void setMu(double mu) {
            assert(base_type::_block_init);
            std::lock_guard<std::recursive_mutex> lck(base_type::ctrlMtx);
            _mu = clampMu(mu);
        }

        // 'settle' samples are muted first, so that filters ahead of the AGC can fill up
        void reset(int settle = 0) {
            assert(base_type::_block_init);
            std::lock_guard<std::recursive_mutex> lck(base_type::ctrlMtx);
            seeded = false;
            skip = settle;
        }

        inline int process(int count, T* in, T* out) {
            const AGCType type = _type;
            if (type == AGC_OFF) {
                if (in != out) { memcpy(out, in, count * sizeof(T)); }
                return count;
            }
            const float releaseMu = _mu;
            const float attackMu = (type == AGC_INSTANT_ATTACK) ? 1.0f : releaseMu;

            for (int i = 0; i < count; i++) {
                if (skip > 0) {
                    skip--;
                    out[i] = T{};
                    continue;
                }

                float f;
                if constexpr (std::is_same_v<T, complex_t>) {
                    f = in[i].amplitude();
                }
                if constexpr (std::is_same_v<T, float>) {
                    f = fabsf(in[i]);
                }
                if constexpr (std::is_same_v<T, stereo_t>) {
                    f = std::max<float>(fabsf(in[i].l), fabsf(in[i].r));
                }

                // Start from the first sample. Leading silence (closed squelch) is not one.
                if (!seeded) {
                    if (!std::isfinite(f) || f <= 0.0f) {
                        out[i] = T{};
                        continue;
                    }
                    amp = f;
                    seeded = true;
                }

                // A single NaN/Inf sample must not poison the envelope forever
                if (std::isfinite(f)) {
                    amp += (f - amp) * ((amp < f) ? attackMu : releaseMu);
                }

                // Floor only prevents a division by zero after long silence
                if (amp < MIN_AMP) { amp = MIN_AMP; }

                out[i] = in[i] * (1.0f / amp);
            }
            return count;
        }

        int run() {
            int count = base_type::_in->read();
            if (count < 0) { return -1; }

            process(count, base_type::_in->readBuf, base_type::out.writeBuf);

            base_type::_in->flush();
            if (!base_type::out.swap(count)) { return -1; }
            return count;
        }

    protected:
        static constexpr float MIN_AMP = 1e-7f;

        static float clampMu(double mu) {
            if (!(mu > 0.0)) { return 0.0f; }
            return (mu < 1.0) ? (float)mu : 1.0f;
        }

        AGCType _type;
        float _mu;
        float amp = 0.0f;
        bool seeded = false;
        int skip = 0;

    };
}
