#include "iq_frontend.h"
#include "../dsp/window/hann.h"
#include <cstring>
#include <cmath>
#include <utils/flog.h>
#include <gui/gui.h>
#include <core.h>

IQFrontEnd::~IQFrontEnd() {
    if (!_init) { return; }
    stop();
    freeFFTBuffers();
}

void IQFrontEnd::init(dsp::stream<dsp::complex_t>* in, double sampleRate, bool buffering, int decimRatio, bool dcBlocking, int fftSize, double fftRate, float* (*acquireFFTBuffer)(void* ctx), void (*releaseFFTBuffer)(void* ctx), void* fftCtx) {
    _sampleRate = sampleRate;
    _decimRatio = decimRatio;
    _fftSize = fftSize;
    _fftRate = fftRate;
    _acquireFFTBuffer = acquireFFTBuffer;
    _releaseFFTBuffer = releaseFFTBuffer;
    _fftCtx = fftCtx;

    effectiveSr = _sampleRate / _decimRatio;

    inBuf.init(in);
    inBuf.bypass = !buffering;

    decim.init(NULL, _decimRatio);
    dcBlock.init(NULL, genDCBlockRate(effectiveSr));
    conjugate.init(NULL);

    preproc.init(&inBuf.out);
    preproc.addBlock(&decim, _decimRatio > 1);
    preproc.addBlock(&dcBlock, dcBlocking);
    preproc.addBlock(&conjugate, false); // TODO: Replace by parameter

    split.init(preproc.out);

    fftSink.init(&fftIn, handler, this);
    allocFFTBuffers();

    split.bindStream(&fftIn);

    _init = true;
}

void IQFrontEnd::setInput(dsp::stream<dsp::complex_t>* in) {
    inBuf.setInput(in);
}

void IQFrontEnd::setSampleRate(double sampleRate) {
    // Temp stop the necessary blocks
    dcBlock.tempStop();
    for (auto& [name, vfo] : vfos) {
        vfo->tempStop();
    }

    // Update the samplerate
    _sampleRate = sampleRate;
    effectiveSr = _sampleRate / _decimRatio;
    dcBlock.setRate(genDCBlockRate(effectiveSr));
    for (auto& [name, vfo] : vfos) {
        vfo->setInSamplerate(effectiveSr);
    }

    // Reconfigure the FFT
    updateFFTPath();

    // Restart blocks
    dcBlock.tempStart();
    for (auto& [name, vfo] : vfos) {
        vfo->tempStart();
    }
}

void IQFrontEnd::setBuffering(bool enabled) {
    inBuf.bypass = !enabled;
}

void IQFrontEnd::setDecimation(int ratio) {
    // Temp stop the decimator
    decim.tempStop();

    // Update the decimation ratio
    _decimRatio = ratio;
    if (_decimRatio > 1) { decim.setRatio(_decimRatio); }
    setSampleRate(_sampleRate);

    // Restart the decimator if it was running
    decim.tempStart();

    // Enable or disable in the chain
    preproc.setBlockEnabled(&decim, _decimRatio > 1, [=](dsp::stream<dsp::complex_t>* out){ split.setInput(out); });

    // Update the DSP sample rate (TODO: Find a way to get rid of this)
    core::setInputSampleRate(_sampleRate);
}

void IQFrontEnd::setDCBlocking(bool enabled) {
    preproc.setBlockEnabled(&dcBlock, enabled, [=](dsp::stream<dsp::complex_t>* out){ split.setInput(out); });
}

void IQFrontEnd::setInvertIQ(bool enabled) {
    preproc.setBlockEnabled(&conjugate, enabled, [=](dsp::stream<dsp::complex_t>* out){ split.setInput(out); });
}

void IQFrontEnd::bindIQStream(dsp::stream<dsp::complex_t>* stream) {
    split.bindStream(stream);
}

void IQFrontEnd::unbindIQStream(dsp::stream<dsp::complex_t>* stream) {
    split.unbindStream(stream);
}

dsp::channel::RxVFO* IQFrontEnd::addVFO(std::string name, double sampleRate, double bandwidth, double offset) {
    // Make sure no other VFO with that name already exists
    if (vfos.find(name) != vfos.end()) {
        flog::error("[IQFrontEnd] Tried to add VFO with existing name.");
        return NULL;
    }

    // Create VFO and its input stream
    dsp::stream<dsp::complex_t>* vfoIn = new dsp::stream<dsp::complex_t>;
    dsp::channel::RxVFO* vfo = new dsp::channel::RxVFO(vfoIn, effectiveSr, sampleRate, bandwidth, offset);

    // Register them
    vfoStreams[name] = vfoIn;
    vfos[name] = vfo;
    bindIQStream(vfoIn);

    // Start VFO
    vfo->start();

    return vfo;
}

void IQFrontEnd::removeVFO(std::string name) {
    // Make sure that a VFO with that name exists
    if (vfos.find(name) == vfos.end()) {
        flog::error("[IQFrontEnd] Tried to remove a VFO that doesn't exist.");
        return;
    }

    // Remove the VFO and stream from registry
    dsp::stream<dsp::complex_t>* vfoIn = vfoStreams[name];
    dsp::channel::RxVFO* vfo = vfos[name];

    // Stop the VFO
    vfo->stop();

    unbindIQStream(vfoIn);
    vfoStreams.erase(name);
    vfos.erase(name);

    // Delete the VFO and its input stream
    delete vfo;
    delete vfoIn;
}

void IQFrontEnd::setFFTSize(int size) {
    _fftSize = size;
    updateFFTPath(true);
}

void IQFrontEnd::setFFTRate(double rate) {
    _fftRate = rate;
    updateFFTPath();
}

void IQFrontEnd::flushInputBuffer() {
    inBuf.flush();
}

void IQFrontEnd::start() {
    // Start input buffer
    inBuf.start();

    // Start pre-proc chain (automatically start all bound blocks)
    preproc.start();

    // Start IQ splitter
    split.start();

    // Start all VFOs
    for (auto& [name, vfo] : vfos) {
        vfo->start();
    }

    // Start FFT chain
    fftSink.start();
}

void IQFrontEnd::stop() {
    // Stop input buffer
    inBuf.stop();

    // Stop pre-proc chain (automatically start all bound blocks)
    preproc.stop();

    // Stop IQ splitter
    split.stop();

    // Stop all VFOs
    for (auto& [name, vfo] : vfos) {
        vfo->stop();
    }

    // Stop FFT chain
    fftSink.stop();
}

double IQFrontEnd::getEffectiveSamplerate() {
    return effectiveSr;
}

void IQFrontEnd::allocFFTBuffers() {
    const int N = _fftSize;
    const int hop = N / 2;

    // Samples between two displayed frames
    emitInterval = std::max<double>(1.0, effectiveSr / _fftRate);
    sinceEmit = 0.0;

    // Hann window (periodic form, so 50% overlapped frames sum to a constant).
    // Multiplying by (-1)^n shifts the spectrum by N/2 so DC ends up in the center.
    fftWindowBuf = dsp::buffer::alloc<float>(N);
    double sum = 0.0;
    for (int i = 0; i < N; i++) {
        double w = dsp::window::hann(i, N);
        sum += w;
        fftWindowBuf[i] = (float)w * ((i % 2) ? -1.0f : 1.0f);
    }
    fftWindowSum = (float)sum;

    frameBuf = dsp::buffer::alloc<dsp::complex_t>(N);
    dsp::buffer::clear(frameBuf, N);
    frameFill = 0;

    fftInBuf = (fftwf_complex*)fftwf_malloc(N * sizeof(fftwf_complex));
    fftOutBuf = (fftwf_complex*)fftwf_malloc(N * sizeof(fftwf_complex));
    fftwPlan = fftwf_plan_dft_1d(N, fftInBuf, fftOutBuf, FFTW_FORWARD, FFTW_ESTIMATE);

    powerBuf = dsp::buffer::alloc<float>(N);
    accumBuf = dsp::buffer::alloc<float>(N);
    dsp::buffer::clear(accumBuf, N);
    accumCount = 0;
    (void)hop;
}

void IQFrontEnd::freeFFTBuffers() {
    if (fftWindowBuf) { dsp::buffer::free(fftWindowBuf); fftWindowBuf = NULL; }
    if (frameBuf) { dsp::buffer::free(frameBuf); frameBuf = NULL; }
    if (powerBuf) { dsp::buffer::free(powerBuf); powerBuf = NULL; }
    if (accumBuf) { dsp::buffer::free(accumBuf); accumBuf = NULL; }
    if (fftwPlan) { fftwf_destroy_plan(fftwPlan); fftwPlan = NULL; }
    if (fftInBuf) { fftwf_free(fftInBuf); fftInBuf = NULL; }
    if (fftOutBuf) { fftwf_free(fftOutBuf); fftOutBuf = NULL; }
}

void IQFrontEnd::handler(dsp::complex_t* data, int count, void* ctx) {
    IQFrontEnd* _this = (IQFrontEnd*)ctx;

    // Collect samples into frames of _fftSize. After each FFT the second half of the
    // frame is moved to the front, which gives exactly 50% overlap and drops no samples.
    int pos = 0;
    while (pos < count) {
        int n = std::min<int>(count - pos, _this->_fftSize - _this->frameFill);
        memcpy(&_this->frameBuf[_this->frameFill], &data[pos], n * sizeof(dsp::complex_t));
        _this->frameFill += n;
        pos += n;

        if (_this->frameFill == _this->_fftSize) {
            _this->processFrame();
        }
    }
}

void IQFrontEnd::processFrame() {
    const int N = _fftSize;
    const int hop = N / 2;

    // Window + FFT
    volk_32fc_32f_multiply_32fc((lv_32fc_t*)fftInBuf, (lv_32fc_t*)frameBuf, fftWindowBuf, N);
    fftwf_execute(fftwPlan);

    // Accumulate linear power
    volk_32fc_magnitude_squared_32f(powerBuf, (lv_32fc_t*)fftOutBuf, N);
    volk_32f_x2_add_32f(accumBuf, accumBuf, powerBuf, N);
    accumCount++;

    // Keep the second half for the next (50% overlapped) frame
    memmove(frameBuf, &frameBuf[hop], (N - hop) * sizeof(dsp::complex_t));
    frameFill = N - hop;

    // Send a frame to the display once enough time has passed. If the FFT is so large
    // that a new FFT only completes after the interval, every FFT is sent as it is.
    sinceEmit += hop;
    if (sinceEmit >= emitInterval) {
        sinceEmit = fmod(sinceEmit, emitInterval);
        emitFrame();
    }
}

void IQFrontEnd::emitFrame() {
    const int N = _fftSize;

    // Aquire buffer
    float* fftBuf = _acquireFFTBuffer(_fftCtx);

    if (fftBuf) {
        // Average, normalize by the window's coherent gain (a full scale tone reads 0 dB) and convert to dB
        const float scale = 1.0f / ((float)accumCount * fftWindowSum * fftWindowSum);
        for (int i = 0; i < N; i++) {
            fftBuf[i] = 10.0f * log10f((accumBuf[i] * scale) + 1e-20f);
        }

        // Update the auto range from this frame before it gets drawn
        gui::autoRange.process(fftBuf, N);
    }

    // Release buffer (draws the frame)
    _releaseFFTBuffer(_fftCtx);

    dsp::buffer::clear(accumBuf, N);
    accumCount = 0;
}

void IQFrontEnd::updateFFTPath(bool updateWaterfall) {
    // Temp stop branch
    fftSink.tempStop();

    // Rebuild everything that depends on the size, rate and samplerate
    freeFFTBuffers();
    allocFFTBuffers();

    // Update waterfall (TODO: This is annoying, it makes this module non testable and will constantly clear the waterfall for any reason)
    if (updateWaterfall) { gui::waterfall.setRawFFTSize(_fftSize); }

    // Restart branch
    fftSink.tempStart();
}
