#include "AndroidAudio.h"
#include <android/log.h>
#include <AL/alc.h>
#include <AL/al.h>
#include <mutex>

#define LOG_TAG "IXRayAudio"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

namespace { std::mutex g_audio_mutex; ALCdevice* g_device = nullptr; ALCcontext* g_context = nullptr; bool g_initialized = false, g_suspended = false, g_has_audio_focus = false; }

namespace AndroidAudio {
    bool Initialize() {
        std::lock_guard<std::mutex> lock(g_audio_mutex);
        if (g_initialized) return true;
        LOGI("Initializing OpenAL Soft with OpenSL ES backend");
        g_device = alcOpenDevice(nullptr);
        if (!g_device) { LOGE("Failed to open OpenAL device"); return false; }
        const ALCchar* exts = alcGetString(g_device, ALC_EXTENSIONS);
        if (exts && strstr(exts, "ALC_EXT_OPENSL_ES")) LOGI("OpenSL ES backend available"); else LOGW("OpenSL ES backend not advertised");
        g_context = alcCreateContext(g_device, nullptr);
        if (!g_context) { LOGE("Failed to create OpenAL context"); alcCloseDevice(g_device); g_device = nullptr; return false; }
        if (!alcMakeContextCurrent(g_context)) { LOGE("Failed to make context current"); alcDestroyContext(g_context); alcCloseDevice(g_device); g_context = nullptr; g_device = nullptr; return false; }
        alListener3f(AL_POSITION, 0, 0, 0); alListener3f(AL_VELOCITY, 0, 0, 0); ALfloat orient[] = {0, 0, -1, 0, 1, 0}; alListenerfv(AL_ORIENTATION, orient); alListenerf(AL_GAIN, 1); alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);
        ALenum err = alGetError(); if (err != AL_NO_ERROR) { LOGE("OpenAL init error: 0x%x", err); alcMakeContextCurrent(nullptr); alcDestroyContext(g_context); alcCloseDevice(g_device); g_context = g_device = nullptr; return false; }
        g_initialized = true; LOGI("OpenAL Soft initialized: %s / %s / %s", alGetString(AL_VENDOR), alGetString(AL_RENDERER), alGetString(AL_VERSION)); return true;
    }
    void Shutdown() { std::lock_guard<std::mutex> lock(g_audio_mutex); if (!g_initialized) return; alcMakeContextCurrent(nullptr); if (g_context) { alcDestroyContext(g_context); g_context = nullptr; } if (g_device) { alcCloseDevice(g_device); g_device = nullptr; } g_initialized = g_suspended = false; LOGI("OpenAL shutdown"); }
    ALCdevice* OpenDevice(const char* n) { std::lock_guard<std::mutex> lock(g_audio_mutex); if (g_device) return g_device; g_device = alcOpenDevice(n); return g_device; }
    void CloseDevice(ALCdevice* d) { std::lock_guard<std::mutex> lock(g_audio_mutex); if (d == g_device && g_context) { alcMakeContextCurrent(nullptr); alcDestroyContext(g_context); g_context = nullptr; } if (d == g_device) { alcCloseDevice(g_device); g_device = nullptr; } }
    ALCcontext* CreateContext(ALCdevice* d, const ALCint* a) { if (!d) d = g_device; if (!d) return nullptr; return alcCreateContext(d, a); }
    void DestroyContext(ALCcontext* c) { if (c) alcDestroyContext(c); }
    bool MakeContextCurrent(ALCcontext* c) { if (alcMakeContextCurrent(c)) { g_context = c; return true; } return false; }
    ALCcontext* GetCurrentContext() { return alcGetCurrentContext(); }
    ALCdevice* GetContextsDevice(ALCcontext* c) { return c ? alcGetContextsDevice(c) : nullptr; }
    ALuint CreateBuffer() { ALuint b = 0; alGenBuffers(1, &b); return b; }
    void DeleteBuffer(ALuint b) { if (b) alDeleteBuffers(1, &b); }
    void BufferData(ALuint b, Format f, const void* d, ALsizei s, ALsizei fq) { alBufferData(b, (ALenum)f, d, s, fq); }
    void BufferDataStatic(ALuint b, Format f, const void* d, ALsizei s, ALsizei fq) { alBufferData(b, (ALenum)f, d, s, fq); }
    ALuint CreateSource() { ALuint s = 0; alGenSources(1, &s); return s; }
    void DeleteSource(ALuint s) { if (s) { alSourceStop(s); alDeleteSources(1, &s); } }
    void SourcePlay(ALuint s) { alSourcePlay(s); } void SourcePause(ALuint s) { alSourcePause(s); } void SourceStop(ALuint s) { alSourceStop(s); } void SourceRewind(ALuint s) { alSourceRewind(s); }
    void SourceQueueBuffers(ALuint s, ALsizei n, const ALuint* b) { alSourceQueueBuffers(s, n, b); }
    void SourceUnqueueBuffers(ALuint s, ALsizei n, ALuint* b) { alSourceUnqueueBuffers(s, n, b); }
    void Sourcef(ALuint s, ALenum p, ALfloat v) { alSourcef(s, p, v); }
    void Source3f(ALuint s, ALenum p, ALfloat v1, ALfloat v2, ALfloat v3) { alSource3f(s, p, v1, v2, v3); }
    void Sourcei(ALuint s, ALenum p, ALint v) { alSourcei(s, p, v); }
    void SourcePosition(ALuint s, float x, float y, float z) { alSource3f(s, AL_POSITION, x, y, z); }
    void SourceVelocity(ALuint s, float x, float y, float z) { alSource3f(s, AL_VELOCITY, x, y, z); }
    void SourceDirection(ALuint s, float x, float y, float z) { alSource3f(s, AL_DIRECTION, x, y, z); }
    void SourceGain(ALuint s, float g) { alSourcef(s, AL_GAIN, g); }
    void SourcePitch(ALuint s, float p) { alSourcef(s, AL_PITCH, p); }
    void SourceLooping(ALuint s, bool l) { alSourcei(s, AL_LOOPING, l ? AL_TRUE : AL_FALSE); }
    void SourceMaxDistance(ALuint s, float d) { alSourcef(s, AL_MAX_DISTANCE, d); }
    void SourceRolloffFactor(ALuint s, float f) { alSourcef(s, AL_ROLLOFF_FACTOR, f); }
    void SourceReferenceDistance(ALuint s, float d) { alSourcef(s, AL_REFERENCE_DISTANCE, d); }
    ALint GetSourceState(ALuint s) { ALint st = 0; alGetSourcei(s, AL_SOURCE_STATE, &st); return st; }
    ALint GetSourceBuffersQueued(ALuint s) { ALint q = 0; alGetSourcei(s, AL_BUFFERS_QUEUED, &q); return q; }
    ALint GetSourceBuffersProcessed(ALuint s) { ALint p = 0; alGetSourcei(s, AL_BUFFERS_PROCESSED, &p); return p; }
    void ListenerPosition(float x, float y, float z) { alListener3f(AL_POSITION, x, y, z); }
    void ListenerVelocity(float x, float y, float z) { alListener3f(AL_VELOCITY, x, y, z); }
    void ListenerOrientation(float atx, float aty, float atz, float upx, float upy, float upz) { ALfloat o[6] = {atx, aty, atz, upx, upy, upz}; alListenerfv(AL_ORIENTATION, o); }
    void ListenerGain(float g) { alListenerf(AL_GAIN, g); }
    void DistanceModel(ALenum m) { alDistanceModel(m); }
    ALenum GetError() { return alGetError(); }
    const char* GetErrorString(ALenum e) { switch(e){case AL_NO_ERROR:return"AL_NO_ERROR";case AL_INVALID_NAME:return"AL_INVALID_NAME";case AL_INVALID_ENUM:return"AL_INVALID_ENUM";case AL_INVALID_VALUE:return"AL_INVALID_VALUE";case AL_INVALID_OPERATION:return"AL_INVALID_OPERATION";case AL_OUT_OF_MEMORY:return"AL_OUT_OF_MEMORY";default:return"UNKNOWN";} }
    bool IsExtensionPresent(const char* e) { return alIsExtensionPresent(e) == AL_TRUE; }
    void* GetProcAddress(const char*) { return nullptr; }
    void Suspend() { std::lock_guard<std::mutex> lock(g_audio_mutex); if (!g_initialized || g_suspended) return; LOGI("Suspending audio"); alcSuspendContext(g_context); g_suspended = true; AbandonAudioFocus(); LOGI("Audio suspended"); }
    void Resume() { std::lock_guard<std::mutex> lock(g_audio_mutex); if (!g_initialized || !g_suspended) return; LOGI("Resuming audio"); alcProcessContext(g_context); g_suspended = false; RequestAudioFocus(); LOGI("Audio resumed"); }
    void RequestAudioFocus() { g_has_audio_focus = true; }
    void AbandonAudioFocus() { g_has_audio_focus = false; }
    StreamingSource::StreamingSource() { alGenSources(1, &m_source); alGenBuffers(4, m_buffers); }
    StreamingSource::~StreamingSource() { Close(); if (m_source) alDeleteSources(1, &m_source); if (m_buffers[0]) alDeleteBuffers(4, m_buffers); }
    bool StreamingSource::Open(std::unique_ptr<StreamBuffer> stream) { if (!stream) return false; m_stream = std::move(stream); ALenum fmt = (ALenum)m_stream->GetFormat(); ALsizei fq = m_stream->GetFrequency(); std::vector<char> buf(m_buffer_size); for (int i = 0; i < 4; ++i) { size_t r = m_stream->Read(buf.data(), m_buffer_size); if (r > 0) { alBufferData(m_buffers[i], fmt, buf.data(), (ALsizei)r, fq); alSourceQueueBuffers(m_source, 1, &m_buffers[i]); } else if (m_looping) { m_stream->Seek(0); r = m_stream->Read(buf.data(), m_buffer_size); if (r > 0) { alBufferData(m_buffers[i], fmt, buf.data(), (ALsizei)r, fq); alSourceQueueBuffers(m_source, 1, &m_buffers[i]); } } } return true; }
    void StreamingSource::Close() { Stop(); if (m_source) { ALint q = 0; alGetSourcei(m_source, AL_BUFFERS_QUEUED, &q); while (q--) { ALuint b; alSourceUnqueueBuffers(m_source, 1, &b); } } m_stream.reset(); }
    void StreamingSource::Play() { if (!m_source || !m_stream) return; alSourcePlay(m_source); m_playing = true; }
    void StreamingSource::Pause() { if (m_source) { alSourcePause(m_source); m_playing = false; } }
    void StreamingSource::Stop() { if (m_source) { alSourceStop(m_source); alSourceRewind(m_source); m_playing = false; } }
    void StreamingSource::SetLooping(bool l) { m_looping = l; }
    void StreamingSource::SetGain(float g) { if (m_source) alSourcef(m_source, AL_GAIN, g); }
    void StreamingSource::SetPitch(float p) { if (m_source) alSourcef(m_source, AL_PITCH, p); }
    void StreamingSource::SetPosition(float x, float y, float z) { if (m_source) alSource3f(m_source, AL_POSITION, x, y, z); }
    bool StreamingSource::Update() { if (!m_source || !m_stream || !m_playing) return false; ALint processed = 0; alGetSourcei(m_source, AL_BUFFERS_PROCESSED, &processed); ALenum fmt = (ALenum)m_stream->GetFormat(); ALsizei fq = m_stream->GetFrequency(); std::vector<char> buf(m_buffer_size); while (processed--) { ALuint b; alSourceUnqueueBuffers(m_source, 1, &b); size_t r = m_stream->Read(buf.data(), m_buffer_size); if (r > 0) { alBufferData(b, fmt, buf.data(), (ALsizei)r, fq); alSourceQueueBuffers(m_source, 1, &b); } else if (m_looping) { m_stream->Seek(0); r = m_stream->Read(buf.data(), m_buffer_size); if (r > 0) { alBufferData(b, fmt, buf.data(), (ALsizei)r, fq); alSourceQueueBuffers(m_source, 1, &b); } else { m_playing = false; return false; } } else { m_playing = false; return false; } } ALint st = 0; alGetSourcei(m_source, AL_SOURCE_STATE, &st); if (st != AL_PLAYING && m_playing) alSourcePlay(m_source); return true; }
    bool StreamingSource::IsPlaying() const { return m_playing.load(); }
}
