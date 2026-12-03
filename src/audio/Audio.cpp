//
// Created by mt917 on 12/3/2026.
//

#include "./Audio.hpp"

#define MA_NO_MP3
#define MA_NO_FLAC
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION

#include "miniaudio.h"
#include <algorithm>
#include <atomic>

namespace audio {

struct Recorder::Impl {

    ma_encoder encoder;
    ma_device device;
    bool encoderReady = false;
    bool deviceReady = false;
    std::atomic<uint64_t> frames{0};
};

static void OnCapture(ma_device* device, void*, const void* input,
                      ma_uint32 frameCount) {
    auto* impl = static_cast<Recorder::Impl*>(device->pUserData);
    ma_uint64 written = 0;
    ma_encoder_write_pcm_frames(&impl->encoder, input, frameCount, &written);
    impl->frames += written;
}

Recorder::Recorder() = default;
Recorder::~Recorder() { Stop(); }

bool Recorder::Active() const { return impl && impl->deviceReady; }

int64_t Recorder::ElapsedMs() const {
    return impl ? static_cast<int64_t>(impl->frames.load() * 1000 / kSampleRate)
                : 0;
}

std::string Recorder::Start(const std::filesystem::path& wav) {
    Stop();
    impl = std::make_unique<Impl>();

    ma_encoder_config encoderConfig = ma_encoder_config_init(
        ma_encoding_format_wav, ma_format_s16, 1, kSampleRate);
#if defined(_WIN32)
    // Windows paths can hold characters the narrow functions would mangle
    ma_result result =
        ma_encoder_init_file_w(wav.c_str(), &encoderConfig, &impl->encoder);
#else
    ma_result result =
        ma_encoder_init_file(wav.c_str(), &encoderConfig, &impl->encoder);
#endif
    if (result != MA_SUCCESS) {
        impl.reset();
        return std::string("Couldn't create the recording file: ") +
               ma_result_description(result);
    }
    impl->encoderReady = true;

    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    config.capture.format = ma_format_s16;
    config.capture.channels = 1;
    config.sampleRate = kSampleRate;
    config.dataCallback = OnCapture;
    config.pUserData = impl.get();

    result = ma_device_init(nullptr, &config, &impl->device);
    if (result != MA_SUCCESS) {
        ma_encoder_uninit(&impl->encoder);
        impl.reset();
        return std::string("Couldn't open a microphone: ") +
               ma_result_description(result);
    }
    impl->deviceReady = true;

    result = ma_device_start(&impl->device);
    if (result != MA_SUCCESS) {
        Stop();
        return std::string("Couldn't start the microphone: ") +
               ma_result_description(result);
    }
    return "";
}

void Recorder::Stop() {
    if (!impl) {
        return;
    }
    // The device first, so the callback can't write to a closed file
    if (impl->deviceReady) {
        ma_device_uninit(&impl->device);
        impl->deviceReady = false;
    }
    if (impl->encoderReady) {
        ma_encoder_uninit(&impl->encoder); // writes the WAV header's length
        impl->encoderReady = false;
    }
}

// ---------------------------------------------------------------------------
// Player
// ---------------------------------------------------------------------------

struct Player::Impl {
    ma_decoder decoder;
    ma_device device;
    bool decoderReady = false;
    bool deviceReady = false;
    uint64_t length = 0; // frames
    uint32_t rate = kSampleRate;
    std::atomic<bool> playing{false};
    std::atomic<bool> finished{false};
    std::atomic<int64_t> pendingSeek{-1}; // frame, or -1
    std::atomic<uint64_t> cursor{0};      // frame
};

// Runs on the audio thread. The device keeps running while a recording is
// loaded and plays silence when paused, so seeking works without
// starting and stopping the device
static void OnPlayback(ma_device* device, void* output, const void*,
                       ma_uint32 frameCount) {
    auto* impl = static_cast<Player::Impl*>(device->pUserData);
    ma_decoder& decoder = impl->decoder;

    int64_t seek = impl->pendingSeek.exchange(-1);
    if (seek >= 0) {
        ma_decoder_seek_to_pcm_frame(&decoder, static_cast<ma_uint64>(seek));
    }

    if (impl->playing.load()) {
        ma_uint64 read = 0;
        ma_decoder_read_pcm_frames(&decoder, output, frameCount, &read);
        if (read < frameCount) {
            size_t bytes = ma_get_bytes_per_frame(decoder.outputFormat,
                                                  decoder.outputChannels);
            ma_silence_pcm_frames(static_cast<char*>(output) + read * bytes,
                                  frameCount - read, decoder.outputFormat,
                                  decoder.outputChannels);
            impl->playing = false;
            impl->finished = true;
        }
    } else {
        ma_silence_pcm_frames(output, frameCount, decoder.outputFormat,
                              decoder.outputChannels);
    }

    ma_uint64 at = 0;
    ma_decoder_get_cursor_in_pcm_frames(&decoder, &at);
    impl->cursor = at;
}

Player::Player() = default;
Player::~Player() { Unload(); }

bool Player::Loaded() const { return impl != nullptr; }

std::string Player::Load(const std::filesystem::path& wav) {
    Unload();
    impl = std::make_unique<Impl>();

    ma_decoder_config decoderConfig = ma_decoder_config_init_default();
#if defined(_WIN32)
    ma_result result =
        ma_decoder_init_file_w(wav.c_str(), &decoderConfig, &impl->decoder);
#else
    ma_result result =
        ma_decoder_init_file(wav.c_str(), &decoderConfig, &impl->decoder);
#endif
    if (result != MA_SUCCESS) {
        impl.reset();
        return std::string("Couldn't open the recording: ") +
               ma_result_description(result);
    }
    impl->decoderReady = true;
    impl->rate = std::max<uint32_t>(1, impl->decoder.outputSampleRate);
    ma_decoder_get_length_in_pcm_frames(&impl->decoder,
                                        (ma_uint64*)&impl->length);

    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = impl->decoder.outputFormat;
    config.playback.channels = impl->decoder.outputChannels;
    config.sampleRate = impl->decoder.outputSampleRate;
    config.dataCallback = OnPlayback;
    config.pUserData = impl.get();

    result = ma_device_init(nullptr, &config, &impl->device);
    if (result != MA_SUCCESS) {
        Unload();
        return std::string("Couldn't open the speakers: ") +
               ma_result_description(result);
    }
    impl->deviceReady = true;

    result = ma_device_start(&impl->device);
    if (result != MA_SUCCESS) {
        Unload();
        return std::string("Couldn't start playback: ") +
               ma_result_description(result);
    }
    return "";
}

void Player::Unload() {
    if (!impl) {
        return;
    }
    if (impl->deviceReady) {
        ma_device_uninit(&impl->device);
    }
    if (impl->decoderReady) {
        ma_decoder_uninit(&impl->decoder);
    }
    impl.reset();
}

void Player::Play() {
    if (!impl) {
        return;
    }
    if (impl->finished) {
        SeekMs(0);
    }
    impl->finished = false;
    impl->playing = true;
}

void Player::Pause() {
    if (impl) {
        impl->playing = false;
    }
}

bool Player::Playing() const { return impl && impl->playing.load(); }
bool Player::Finished() const { return impl && impl->finished.load(); }

void Player::SeekMs(int64_t ms) {
    if (!impl) {
        return;
    }
    int64_t frame = std::max<int64_t>(0, ms) * impl->rate / 1000;
    if (impl->length > 0) {
        frame = std::min<int64_t>(frame, static_cast<int64_t>(impl->length));
    }
    impl->finished = false;
    impl->pendingSeek = frame;
}

int64_t Player::PositionMs() const {
    if (!impl) {
        return 0;
    }
    // A seek the audio thread hasn't reached yet counts as already done
    int64_t frame = impl->pendingSeek.load();
    if (frame < 0) {
        frame = static_cast<int64_t>(impl->cursor.load());
    }
    return frame * 1000 / impl->rate;
}

int64_t Player::LengthMs() const {
    return impl ? static_cast<int64_t>(impl->length * 1000 / impl->rate) : 0;
}

} // namespace audio
