#include "AudioEngine.h"
#include <rubberband/RubberBandStretcher.h>
#include <algorithm>
#include <cmath>
#include <vector>

using RBS = RubberBand::RubberBandStretcher;

//==============================================================================
AudioEngine::AudioEngine()
    : juce::Thread("AnalysisThread")
{
    formatManager.registerBasicFormats();
    deviceManager.initialiseWithDefaultDevices(0, 2);
    deviceManager.addAudioCallback(this);
}

AudioEngine::~AudioEngine()
{
    stopThread(2000);
    deviceManager.removeAudioCallback(this);
    deviceManager.closeAudioDevice();
}

//==============================================================================
bool AudioEngine::loadFile(const juce::File& f)
{
    if (analysisRunning.load()) return false;
    if (!f.existsAsFile())     return false;

    stop();

    auto loaded = loadToBuffer(f);
    if (loaded.getNumSamples() == 0)
    {
        if (onError) onError("Could not read file. Supported: WAV, AIFF, MP3, OGG, FLAC.");
        return false;
    }

    {
        juce::ScopedLock sl(bufferLock);
        fileBuffer = loaded;
        correctedBuffer.makeCopyOf(fileBuffer);
        monoBuffer = downmixToMono(fileBuffer);
    }

    pendingFile = f;
    startThread();
    return true;
}

//==============================================================================
void AudioEngine::run()
{
    analysisRunning.store(true);

    NoteSegmenter seg;
    auto detected = seg.segment(monoBuffer.getReadPointer(0),
        monoBuffer.getNumSamples(),
        fileSampleRate);

    analysisRunning.store(false);
    notes = detected;

    if (onAnalysisComplete)
        juce::MessageManager::callAsync([this, detected] { onAnalysisComplete(detected); });
}

//==============================================================================
void AudioEngine::applyNoteCorrection(int noteIndex, float newDisplayY)
{
    if (noteIndex < 0 || noteIndex >= (int)notes.size()) return;

    notes[noteIndex].setDisplayY(newDisplayY);
    renderSegment(notes[noteIndex]);
}

//==============================================================================
void AudioEngine::renderSegment(const Note& note)
{
    const int totalSamples = fileBuffer.getNumSamples();
    const int nCh = fileBuffer.getNumChannels();

    const int innerStart = (int)(note.startTime * fileSampleRate);
    const int innerEnd = std::min((int)(note.endTime * fileSampleRate), totalSamples);
    const int innerLen = innerEnd - innerStart;
    if (innerLen <= 0) return;

    if (std::abs(note.userCentsAdjust) < 0.5f)
    {
        juce::ScopedLock sl(bufferLock);
        for (int ch = 0; ch < nCh; ++ch)
            correctedBuffer.copyFrom(ch, innerStart, fileBuffer, ch, innerStart, innerLen);
        return;
    }

    const int kSnapWindow = (int)(0.020 * fileSampleRate);
    const int kRmsWin = std::max(1, (int)(0.002 * fileSampleRate));

    auto findRmsMinimum = [&](int centre) -> int
        {
            int lo = std::max(0, centre - kSnapWindow);
            int hi = std::min(totalSamples - kRmsWin, centre + kSnapWindow);
            int best = centre;
            float bestRms = std::numeric_limits<float>::max();
            for (int pos = lo; pos <= hi; ++pos)
            {
                float rms = 0.0f;
                for (int ch = 0; ch < nCh; ++ch)
                    for (int s = pos; s < pos + kRmsWin; ++s)
                        rms += fileBuffer.getSample(ch, s) * fileBuffer.getSample(ch, s);
                rms = std::sqrt(rms / (nCh * kRmsWin));
                if (rms < bestRms) { bestRms = rms; best = pos; }
            }
            return best;
        };

    const int writeStart = findRmsMinimum(innerStart);
    const int writeEnd = std::max(writeStart + 1, findRmsMinimum(innerEnd));
    const int procLen = writeEnd - writeStart;
    if (procLen <= 0) return;

    const double pitchScale = (double)note.pitchScaleRatio();

    RBS stretcher(
        (size_t)fileSampleRate,
        (size_t)nCh,
        RBS::OptionProcessRealTime |
        RBS::OptionPitchHighQuality |
        RBS::OptionTransientsCrisp |
        RBS::OptionChannelsTogether
    );
    stretcher.setPitchScale(pitchScale);

    const int latency = (int)stretcher.getLatency();
    const int kBlock = 512;
    {
        std::vector<std::vector<float>> sil(nCh, std::vector<float>(kBlock, 0.0f));
        std::vector<std::vector<float>> drn(nCh, std::vector<float>(kBlock, 0.0f));
        std::vector<const float*> sp(nCh);
        std::vector<float*> dp(nCh);
        for (int ch = 0; ch < nCh; ++ch) { sp[ch] = sil[ch].data(); dp[ch] = drn[ch].data(); }
        int drained = 0;
        while (drained < latency)
        {
            stretcher.process(sp.data(), kBlock, false);
            int av = stretcher.available();
            if (av > 0) { int tr = std::min(av, kBlock); stretcher.retrieve(dp.data(), tr); drained += tr; }
        }
    }

    const int outCap = procLen + latency + 512;
    std::vector<std::vector<float>> outData(nCh, std::vector<float>(outCap, 0.0f));

    int inPos = 0, outPos = 0;
    while (inPos < procLen || stretcher.available() > 0)
    {
        if (inPos < procLen)
        {
            int toFeed = std::min(kBlock, procLen - inPos);
            bool isFinal = (inPos + toFeed >= procLen);
            std::vector<const float*> ip(nCh);
            for (int ch = 0; ch < nCh; ++ch)
                ip[ch] = fileBuffer.getReadPointer(ch) + writeStart + inPos;
            stretcher.process(ip.data(), toFeed, isFinal);
            inPos += toFeed;
        }
        int av = stretcher.available();
        if (av > 0)
        {
            int toRead = std::min(av, outCap - outPos);
            if (toRead <= 0) break;
            std::vector<float*> op(nCh);
            for (int ch = 0; ch < nCh; ++ch)
                op[ch] = outData[ch].data() + outPos;
            int got = (int)stretcher.retrieve(op.data(), toRead);
            outPos += got;
        }
        if (inPos >= procLen && stretcher.available() <= 0) break;
    }

    // Blend against correctedBuffer (not fileBuffer) at edges.
    // correctedBuffer may already have shifted audio from an adjacent edited note
    // right up to writeStart. Blending against fileBuffer causes a jump there
    // because fileBuffer != correctedBuffer at that point.
    // Blending against correctedBuffer guarantees zero discontinuity at both edges.
    // 8ms is short enough that pitch mixing is inaudible.
    const int kFadeLen = std::min((int)(0.008 * fileSampleRate), procLen / 3);

    {
        juce::ScopedLock sl(bufferLock);
        int copyLen = std::min(outPos, procLen);
        for (int ch = 0; ch < nCh; ++ch)
        {
            for (int i = 0; i < copyLen; ++i)
            {
                float shifted = outData[ch][i];
                float existing = correctedBuffer.getSample(ch, writeStart + i);

                float blend;
                if (i < kFadeLen)            blend = (float)i / (float)kFadeLen;
                else if (i >= copyLen - kFadeLen) blend = (float)(copyLen - 1 - i) / (float)kFadeLen;
                else                              blend = 1.0f;

                correctedBuffer.setSample(ch, writeStart + i,
                    shifted * blend + existing * (1.0f - blend));
            }
        }
    }
}

//==============================================================================
void AudioEngine::play() { playing.store(true); }
void AudioEngine::pause() { playing.store(false); }

void AudioEngine::stop()
{
    playing.store(false);
    playheadPos.store(0.0);
}

void AudioEngine::setPosition(double s)
{
    playheadPos.store(juce::jlimit(0.0, getDuration(), s));
}

double AudioEngine::getDuration() const noexcept
{
    if (fileSampleRate <= 0) return 0.0;
    return (double)fileBuffer.getNumSamples() / fileSampleRate;
}

//==============================================================================
void AudioEngine::audioDeviceIOCallbackWithContext(
    const float* const*, int,
    float* const* outputs, int numOutputs,
    int numSamples,
    const juce::AudioIODeviceCallbackContext&)
{
    for (int ch = 0; ch < numOutputs; ++ch)
        juce::FloatVectorOperations::clear(outputs[ch], numSamples);

    if (!playing.load()) return;

    juce::ScopedTryLock sl(bufferLock);
    if (!sl.isLocked()) return; // skip if segment is being rendered

    if (correctedBuffer.getNumSamples() == 0) return;

    double pos = playheadPos.load();
    int    startS = (int)(pos * fileSampleRate);
    int    srcChs = correctedBuffer.getNumChannels();

    for (int i = 0; i < numSamples; ++i)
    {
        int idx = startS + i;
        if (idx >= correctedBuffer.getNumSamples())
        {
            playing.store(false);
            break;
        }
        for (int ch = 0; ch < numOutputs; ++ch)
            outputs[ch][i] = correctedBuffer.getSample(ch % srcChs, idx);
    }

    playheadPos.store(pos + (double)numSamples / deviceSampleRate);

    if (onPlaybackPositionChanged)
        juce::MessageManager::callAsync([this, p = playheadPos.load()] {
        onPlaybackPositionChanged(p);
            });
}

void AudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    deviceSampleRate = (int)device->getCurrentSampleRate();
}
void AudioEngine::audioDeviceStopped() {}

//==============================================================================
bool AudioEngine::exportWav(const juce::File& dest)
{
    juce::ScopedLock sl(bufferLock);
    if (correctedBuffer.getNumSamples() == 0) return false;

    dest.deleteFile();
    auto stream = std::unique_ptr<juce::FileOutputStream>(dest.createOutputStream());
    if (!stream) return false;

    juce::WavAudioFormat fmt;
    auto writer = std::unique_ptr<juce::AudioFormatWriter>(
        fmt.createWriterFor(stream.get(),
            fileSampleRate,
            (unsigned int)correctedBuffer.getNumChannels(),
            24, {}, 0));
    if (!writer) return false;
    stream.release();

    writer->writeFromAudioSampleBuffer(correctedBuffer, 0, correctedBuffer.getNumSamples());
    return true;
}

//==============================================================================
juce::AudioBuffer<float> AudioEngine::loadToBuffer(const juce::File& f)
{
    auto* reader = formatManager.createReaderFor(f);
    if (!reader) return {};

    std::unique_ptr<juce::AudioFormatReader> rdr(reader);
    fileSampleRate = reader->sampleRate;

    juce::AudioBuffer<float> buf((int)reader->numChannels,
        (int)reader->lengthInSamples);
    rdr->read(&buf, 0, buf.getNumSamples(), 0, true, true);
    return buf;
}

juce::AudioBuffer<float> AudioEngine::downmixToMono(const juce::AudioBuffer<float>& src)
{
    const int ns = src.getNumSamples();
    const int nc = src.getNumChannels();
    juce::AudioBuffer<float> mono(1, ns);
    mono.clear();
    for (int ch = 0; ch < nc; ++ch)
        mono.addFrom(0, 0, src, ch, 0, ns, 1.0f / nc);
    return mono;
}