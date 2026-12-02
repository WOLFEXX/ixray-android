#pragma once
#include <AL/alc.h>
#include <AL/al.h>
#include <vector>
#include <string>
#include <mutex>
#include <atomic>
#include <memory>

namespace AndroidAudio {
    bool Initialize(); void Shutdown();
    ALCdevice* OpenDevice(const char* device_name = nullptr); void CloseDevice(ALCdevice* device);
    ALCcontext* CreateContext(ALCdevice* device, const ALCint* attr_list = nullptr); void DestroyContext(ALCcontext* context);
    bool MakeContextCurrent(ALCcontext* context); ALCcontext* GetCurrentContext(); ALCdevice* GetContextsDevice(ALCcontext* context);
    enum class Format { Mono8 = AL_FORMAT_MONO8, Mono16 = AL_FORMAT_MONO16, Stereo8 = AL_FORMAT_STEREO8, Stereo16 = AL_FORMAT_STEREO16, MonoFloat32 = AL_FORMAT_MONO_FLOAT32, StereoFloat32 = AL_FORMAT_STEREO_FLOAT32 };
    ALuint CreateBuffer(); void DeleteBuffer(ALuint buffer); void BufferData(ALuint buffer, Format format, const void* data, ALsizei size, ALsizei freq); void BufferDataStatic(ALuint buffer, Format format, const void* data, ALsizei size, ALsizei freq);
    ALuint CreateSource(); void DeleteSource(ALuint source); void SourcePlay(ALuint source); void SourcePause(ALuint source); void SourceStop(ALuint source); void SourceRewind(ALuint source);
    void SourceQueueBuffers(ALuint source, ALsizei num_buffers, const ALuint* buffers); void SourceUnqueueBuffers(ALuint source, ALsizei num_buffers, ALuint* buffers);
    void Sourcef(ALuint source, ALenum param, ALfloat value); void Source3f(ALuint source, ALenum param, ALfloat v1, ALfloat v2, ALfloat v3); void Sourcei(ALuint source, ALenum param, ALint value);
    void SourcePosition(ALuint source, float x, float y, float z); void SourceVelocity(ALuint source, float x, float y, float z); void SourceDirection(ALuint source, float x, float y, float z); void SourceGain(ALuint source, float gain); void SourcePitch(ALuint source, float pitch); void SourceLooping(ALuint source, bool looping); void SourceMaxDistance(ALuint source, float distance); void SourceRolloffFactor(ALuint source, float factor); void SourceReferenceDistance(ALuint source, float distance);
    ALint GetSourceState(ALuint source); ALint GetSourceBuffersQueued(ALuint source); ALint GetSourceBuffersProcessed(ALuint source);
    void ListenerPosition(float x, float y, float z); void ListenerVelocity(float x, float y, float z); void ListenerOrientation(float at_x, float at_y, float at_z, float up_x, float up_y, float up_z); void ListenerGain(float gain);
    void DistanceModel(ALenum model);
    ALenum GetError(); const char* GetErrorString(ALenum error);
    bool IsExtensionPresent(const char* ext_name); void* GetProcAddress(const char* func_name);
    void Suspend(); void Resume(); void RequestAudioFocus(); void AbandonAudioFocus();
    struct StreamBuffer { virtual ~StreamBuffer() = default; virtual size_t Read(void* buffer, size_t size) = 0; virtual bool Seek(size_t position) = 0; virtual size_t Tell() const = 0; virtual size_t Size() const = 0; virtual Format GetFormat() const = 0; virtual ALsizei GetFrequency() const = 0; };
    class StreamingSource { ALuint m_source = 0; ALuint m_buffers[4] = {0}; std::unique_ptr<StreamBuffer> m_stream; std::atomic<bool> m_playing{false}, m_looping{false}; size_t m_buffer_size = 4096; public: StreamingSource(); ~StreamingSource(); bool Open(std::unique_ptr<StreamBuffer> stream); void Close(); void Play(); void Pause(); void Stop(); void SetLooping(bool loop); void SetGain(float gain); void SetPitch(float pitch); void SetPosition(float x, float y, float z); bool Update(); bool IsPlaying() const; ALuint GetSource() const { return m_source; } };
    struct DeviceInfo { std::string name, specifier; bool is_default = false, is_capture = false; };
    std::vector<DeviceInfo> EnumerateDevices(bool capture = false); const char* GetDefaultDeviceName(bool capture = false);
}
#define AL_CHECK(call) do { call; ALenum err = alGetError(); if (err != AL_NO_ERROR) __android_log_print(ANDROID_LOG_ERROR, "IXRayAudio", "OpenAL error at %s:%d: %s (0x%x)", __FILE__, __LINE__, AndroidAudio::GetErrorString(err), err); } while(0)
#define ALC_CHECK(device, call) do { call; ALCenum err = alcGetError(device); if (err != ALC_NO_ERROR) __android_log_print(ANDROID_LOG_ERROR, "IXRayAudio", "ALC error at %s:%d: %d", __FILE__, __LINE__, err); } while(0)
