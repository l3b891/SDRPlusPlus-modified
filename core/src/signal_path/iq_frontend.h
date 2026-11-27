#pragma once
#include "../dsp/buffer/frame_buffer.h"
#include "../dsp/buffer/reshaper.h"
#include "../dsp/multirate/power_decimator.h"
#include "../dsp/correction/dc_blocker.h"
#include "../dsp/chain.h"
#include "../dsp/routing/splitter.h"
#include "../dsp/channel/rx_vfo.h"
#include "../dsp/sink/handler_sink.h"
#include "../dsp/math/conjugate.h"
#include <fftw3.h>

class IQFrontEnd {
public:
    ~IQFrontEnd();

    void init(dsp::stream<dsp::complex_t>* in, double sampleRate, bool buffering, int decimRatio, bool dcBlocking, int fftSize, int hopDivider, float* (*acquireFFTBuffer)(void* ctx), void (*releaseFFTBuffer)(void* ctx), void* fftCtx);

    void setInput(dsp::stream<dsp::complex_t>* in);
    void setSampleRate(double sampleRate);
    inline double getSampleRate() { return _sampleRate / _decimRatio; }

    void setBuffering(bool enabled);
    void setDecimation(int ratio);
    void setInvertIQ(bool enabled);
    void setDCBlocking(bool enabled);

    void bindIQStream(dsp::stream<dsp::complex_t>* stream);
    void unbindIQStream(dsp::stream<dsp::complex_t>* stream);

    dsp::channel::RxVFO* addVFO(std::string name, double sampleRate, double bandwidth, double offset);
    void removeVFO(std::string name);

    void setFFTSize(int size);
    void setHopDivider(int divider);

    // Natural frame rate from current sample rate, FFT size and hop divider
    double getFFTFrameRate();

    void flushInputBuffer();

    void start();
    void stop();

    double getEffectiveSamplerate();

protected:
    static void handler(dsp::complex_t* data, int count, void* ctx);
    void updateFFTPath(bool updateWaterfall = false);

    static inline double genDCBlockRate(double sampleRate) {
        return 50.0 / sampleRate;
    }

    // Allocates/frees everything that depends on the FFT size, hop divider or samplerate
    void allocFFTBuffers();
    void freeFFTBuffers();

    // Runs one windowed FFT on the (full) frame buffer and emits the power spectrum
    void processFrame();

    // Converts the latest power spectrum to dB and pushes it to the display
    void emitFrame();

    // Input buffer
    dsp::buffer::SampleFrameBuffer<dsp::complex_t> inBuf;

    // Pre-processing chain
    dsp::multirate::PowerDecimator<dsp::complex_t> decim;
    dsp::math::Conjugate conjugate;
    dsp::correction::DCBlocker<dsp::complex_t> dcBlock;
    dsp::chain<dsp::complex_t> preproc;

    // Splitting
    dsp::routing::Splitter<dsp::complex_t> split;

    // FFT
    dsp::stream<dsp::complex_t> fftIn;
    dsp::sink::Handler<dsp::complex_t> fftSink;

    // VFOs
    std::map<std::string, dsp::stream<dsp::complex_t>*> vfoStreams;
    std::map<std::string, dsp::channel::RxVFO*> vfos;

    // Parameters
    double _sampleRate;
    double _decimRatio;
    int _fftSize;
    int _hopDivider;  // Power of 2. hop = fftSize / hopDivider. 2 = 50% overlap, 4 = 75%, etc.
    float* (*_acquireFFTBuffer)(void* ctx);
    void (*_releaseFFTBuffer)(void* ctx);
    void* _fftCtx;

    // Processing data
    // Uses a Hann window. Consecutive frames overlap by (1 - 1/hopDivider).
    // Every completed FFT is converted to dB and sent to the display; the resulting
    // frame rate is sampleRate * hopDivider / fftSize.
    float* fftWindowBuf = NULL;       // Hann window, premultiplied by (-1)^n to center DC
    float fftWindowSum = 1.0f;        // Sum of the Hann window (coherent gain), used for normalization
    dsp::complex_t* frameBuf = NULL;  // Input samples of the FFT being collected
    int frameFill = 0;
    fftwf_complex *fftInBuf = NULL, *fftOutBuf = NULL;
    fftwf_plan fftwPlan = NULL;
    float* powerBuf = NULL;           // |X|^2 of the latest FFT

    double effectiveSr;

    bool _init = false;

};
