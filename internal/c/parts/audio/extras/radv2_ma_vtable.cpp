//----------------------------------------------------------------------------------------------------------------------
//  QB64-PE Audio Engine powered by miniaudio (https://miniaud.io/)
//
//  This implements a data source that decodes Reality Adlib Tracker 2 tunes
//  https://realityproductions.itch.io/rad (Public Domain)
//----------------------------------------------------------------------------------------------------------------------

#include "../framework.h"
#include "radv2/opal.h"
#define RAD_DETECT_REPEATS 1
#include "radv2/player20.hpp"
#include "radv2/validate20.hpp"
#include <new>

struct ma_radv2 {
    // This part is for miniaudio
    ma_data_source_base ds; /* The decoder can be used independently as a data source. */
    ma_seek_proc onSeek;
    ma_tell_proc onTell;
    void *pReadSeekTellUserData;
    ma_format format;

    // This part is format specific
    RADPlayer *player;  // RADv2 player object
    Opal *adlib;        // Opal Adlib emulator object
    ma_uint8 *tune;     // The song data (RADv2 needs this to be alive for rendering samples!)
    uint32_t totalTime; // Total time in seconds
    int sampleCount;    // The number of samples generated in each update
    int sampleUpdate;   // Size of each update in samples after which the player must be updated
};

static void ma_radv2_init_opal(Opal *adlib) {
    opalInit(adlib, MA_DEFAULT_SAMPLE_RATE);
    // RADPlayer clears both register banks before it writes the OPL3 mode register.
    opalWriteReg(adlib, 0x105, 1);
}

static ma_result ma_radv2_seek_to_pcm_frame(ma_radv2 *pRadv2, ma_uint64 frameIndex) {
    if (!pRadv2) {
        return MA_INVALID_ARGS;
    }

    // We can only reset the player to the beginning
    if (frameIndex == 0) {
        ma_radv2_init_opal(pRadv2->adlib);
        pRadv2->player->Stop();
        opalFlushWriteBuf(pRadv2->adlib);
        pRadv2->sampleCount = 0;
        return MA_SUCCESS;
    }

    return MA_INVALID_OPERATION; // Anything else is not seekable
}

static ma_result ma_radv2_get_data_format(ma_radv2 *pRadv2, ma_format *pFormat, ma_uint32 *pChannels, ma_uint32 *pSampleRate, ma_channel *pChannelMap,
                                          size_t channelMapCap) {
    /* Defaults for safety. */
    if (pFormat != NULL) {
        *pFormat = ma_format_unknown;
    }
    if (pChannels != NULL) {
        *pChannels = 0;
    }
    if (pSampleRate != NULL) {
        *pSampleRate = 0;
    }
    if (pChannelMap != NULL) {
        memset(pChannelMap, 0, sizeof(*pChannelMap) * channelMapCap);
    }

    if (!pRadv2) {
        return MA_INVALID_OPERATION;
    }

    if (pFormat != NULL) {
        *pFormat = pRadv2->format;
    }

    if (pChannels != NULL) {
        *pChannels = 2; // Stereo
    }

    if (pSampleRate != NULL) {
        *pSampleRate = MA_DEFAULT_SAMPLE_RATE;
    }

    if (pChannelMap != NULL) {
        ma_channel_map_init_standard(ma_standard_channel_map_default, pChannelMap, channelMapCap, 2);
    }

    return MA_SUCCESS;
}

static ma_result ma_radv2_read_pcm_frames(ma_radv2 *pRadv2, void *pFramesOut, ma_uint64 frameCount, ma_uint64 *pFramesRead) {
    if (pFramesRead != NULL) {
        *pFramesRead = 0;
    }

    if (frameCount == 0 || pFramesOut == NULL || pRadv2 == NULL) {
        return MA_INVALID_ARGS;
    }

    ma_result result = MA_SUCCESS; /* Must be initialized to MA_SUCCESS. */
    ma_uint64 totalFramesRead = 0;
    auto *buffer = static_cast<int16_t *>(pFramesOut);
    bool repeat = false;

    while (totalFramesRead < frameCount) {
        opalSample(pRadv2->adlib, &buffer[0], &buffer[1]);
        buffer += 2;
        ++totalFramesRead;

        // Time to update player?
        pRadv2->sampleCount++;
        if (pRadv2->sampleCount >= pRadv2->sampleUpdate) {
            pRadv2->sampleCount = 0;
            repeat = pRadv2->player->Update();
        }

        if (repeat) {
            result = MA_AT_END;
            audio_log_trace("Finished rendering RAD music");
            break;
        }
    }

    if (pFramesRead != NULL) {
        *pFramesRead = totalFramesRead;
    }

    return result;
}

static ma_result ma_radv2_get_cursor_in_pcm_frames(ma_radv2 *pRadv2, ma_uint64 *pCursor) {
    if (!pCursor) {
        return MA_INVALID_ARGS;
    }

    *pCursor = 0; /* Safety. */

    if (!pRadv2) {
        return MA_INVALID_ARGS;
    }

    ma_int64 offset = (ma_int64)pRadv2->player->GetPlayTimeInSeconds() * MA_DEFAULT_SAMPLE_RATE;
    if (offset < 0) {
        return MA_INVALID_FILE;
    }

    *pCursor = (ma_uint64)offset;

    return MA_SUCCESS;
}

static ma_result ma_radv2_get_length_in_pcm_frames(ma_radv2 *pRadv2, ma_uint64 *pLength) {
    if (!pLength) {
        return MA_INVALID_ARGS;
    }

    *pLength = 0; /* Safety. */

    if (!pRadv2) {
        return MA_INVALID_ARGS;
    }

    // Total time in seconds * Opal sample rate
    ma_int64 length = (ma_int64)pRadv2->totalTime * MA_DEFAULT_SAMPLE_RATE;
    if (length < 0) {
        return MA_INVALID_FILE;
    }

    *pLength = (ma_uint64)length;

    return MA_SUCCESS;
}

static ma_result ma_radv2_ds_read(ma_data_source *pDataSource, void *pFramesOut, ma_uint64 frameCount, ma_uint64 *pFramesRead) {
    return ma_radv2_read_pcm_frames((ma_radv2 *)pDataSource, pFramesOut, frameCount, pFramesRead);
}

static ma_result ma_radv2_ds_seek(ma_data_source *pDataSource, ma_uint64 frameIndex) {
    return ma_radv2_seek_to_pcm_frame((ma_radv2 *)pDataSource, frameIndex);
}

static ma_result ma_radv2_ds_get_data_format(ma_data_source *pDataSource, ma_format *pFormat, ma_uint32 *pChannels, ma_uint32 *pSampleRate,
                                             ma_channel *pChannelMap, size_t channelMapCap) {
    return ma_radv2_get_data_format((ma_radv2 *)pDataSource, pFormat, pChannels, pSampleRate, pChannelMap, channelMapCap);
}

static ma_result ma_radv2_ds_get_cursor(ma_data_source *pDataSource, ma_uint64 *pCursor) {
    return ma_radv2_get_cursor_in_pcm_frames((ma_radv2 *)pDataSource, pCursor);
}

static ma_result ma_radv2_ds_get_length(ma_data_source *pDataSource, ma_uint64 *pLength) {
    return ma_radv2_get_length_in_pcm_frames((ma_radv2 *)pDataSource, pLength);
}

// clang-format off
static ma_data_source_vtable ma_data_source_vtable_radv2 = {
    ma_radv2_ds_read,
    ma_radv2_ds_seek,
    ma_radv2_ds_get_data_format,
    ma_radv2_ds_get_cursor,
    ma_radv2_ds_get_length
};
// clang-format on

static int ma_radv2_of_callback__seek(void *pUserData, ma_int64 offset, int whence) {
    ma_radv2 *pRadv2 = (ma_radv2 *)pUserData;
    ma_result result;
    ma_seek_origin origin;

    if (whence == SEEK_SET) {
        origin = ma_seek_origin_start;
    } else if (whence == SEEK_END) {
        origin = ma_seek_origin_end;
    } else {
        origin = ma_seek_origin_current;
    }

    result = pRadv2->onSeek(pRadv2->pReadSeekTellUserData, offset, origin);
    if (result != MA_SUCCESS) {
        return -1;
    }

    return 0;
}

static ma_int64 ma_radv2_of_callback__tell(void *pUserData) {
    ma_radv2 *pRadv2 = (ma_radv2 *)pUserData;
    ma_result result;
    ma_int64 cursor;

    if (pRadv2->onTell == NULL) {
        return -1;
    }

    result = pRadv2->onTell(pRadv2->pReadSeekTellUserData, &cursor);
    if (result != MA_SUCCESS) {
        return -1;
    }

    return cursor;
}

static ma_result ma_radv2_init_internal(const ma_decoding_backend_config *pConfig, ma_radv2 *pRadv2) {
    ma_result result;
    ma_data_source_config dataSourceConfig;

    if (!pRadv2) {
        return MA_INVALID_ARGS;
    }

    memset(pRadv2, 0, sizeof(*pRadv2));
    pRadv2->format = ma_format::ma_format_s16; // RADv2 Opal outputs 16-bit signed samples by default

    if (pConfig != NULL && pConfig->preferredFormat == ma_format::ma_format_s16) {
        pRadv2->format = pConfig->preferredFormat;
    } else {
        /* Getting here means something other than s16 was specified. Just leave this unset to use the default format. */
    }

    dataSourceConfig = ma_data_source_config_init();
    dataSourceConfig.vtable = &ma_data_source_vtable_radv2;

    result = ma_data_source_init(&dataSourceConfig, &pRadv2->ds);
    if (result != MA_SUCCESS) {
        return result; /* Failed to initialize the base data source. */
    }

    return MA_SUCCESS;
}

static ma_result ma_radv2_init_tune(ma_radv2 *pRadv2, std::unique_ptr<uint8_t[]> tune, size_t tuneSize) {
    // The RAD v1 validator allows one trailing zero byte for older tracks.
    tune[tuneSize] = 0;
    if (const auto *reason = RADValidate(tune.get(), tuneSize)) {
        audio_log_warn("Not a valid RAD file: %s", reason);
        return MA_INVALID_FILE;
    }

    std::unique_ptr<RADPlayer> player(new (std::nothrow) RADPlayer());
    std::unique_ptr<Opal> adlib(new (std::nothrow) Opal);
    if (!player || !adlib) {
        return MA_OUT_OF_MEMORY;
    }

    ma_radv2_init_opal(adlib.get());
    player->Init(
        tune.get(),
        [](void *arg, uint16_t reg, uint8_t data) {
            // A RAD tick can key a voice off and back on. Give the chip time to see both writes.
            opalWriteRegBuffered(static_cast<Opal *>(arg), reg, data);
        },
        adlib.get());

    const auto hertz = player->GetHertz();
    if (hertz <= 0) {
        return MA_INVALID_FILE;
    }

    pRadv2->totalTime = player->ComputeTotalTime();
    // Apply the reset writes before playback begins.
    opalFlushWriteBuf(adlib.get());
    pRadv2->sampleUpdate = MA_DEFAULT_SAMPLE_RATE / hertz;
    pRadv2->player = player.release();
    pRadv2->adlib = adlib.release();
    pRadv2->tune = tune.release();
    return MA_SUCCESS;
}

static ma_result ma_radv2_init(ma_read_proc onRead, ma_seek_proc onSeek, ma_tell_proc onTell, void *pReadSeekTellUserData,
                               const ma_decoding_backend_config *pConfig, const ma_allocation_callbacks *pAllocationCallbacks, ma_radv2 *pRadv2) {
    (void)pAllocationCallbacks;

    auto result = ma_radv2_init_internal(pConfig, pRadv2);
    if (result != MA_SUCCESS) {
        return result;
    }

    if (onRead == NULL || onSeek == NULL) {
        return MA_INVALID_ARGS; /* onRead and onSeek are mandatory. */
    }

    pRadv2->onSeek = onSeek;
    pRadv2->onTell = onTell;
    pRadv2->pReadSeekTellUserData = pReadSeekTellUserData;

    // Find the size of the file
    if (ma_radv2_of_callback__seek(pRadv2, 0, SEEK_END) != 0) {
        return MA_BAD_SEEK;
    }

    // Calculate the length
    auto file_size = ma_radv2_of_callback__tell(pRadv2);
    if (file_size < 17 || file_size >= std::numeric_limits<ptrdiff_t>::max()) {
        return MA_INVALID_FILE;
    }

    // Seek to the beginning of the file
    if (ma_radv2_of_callback__seek(pRadv2, 0, SEEK_SET) != 0) {
        return MA_BAD_SEEK;
    }

    // The resource manager probes custom formats before its built-in decoders.
    // Reject non-RAD streams before allocating a buffer for the entire file.
    uint8_t header[17];
    size_t headerRead = 0;
    if (onRead(pReadSeekTellUserData, header, sizeof(header), &headerRead) != MA_SUCCESS || headerRead != sizeof(header)) {
        return MA_IO_ERROR;
    }
    if (std::memcmp(header, "RAD by REALiTY!!", 16) != 0 || (header[16] != 0x10 && header[16] != 0x21)) {
        return MA_INVALID_FILE;
    }
    if (ma_radv2_of_callback__seek(pRadv2, 0, SEEK_SET) != 0) {
        return MA_BAD_SEEK;
    }

    const auto tuneSize = static_cast<size_t>(file_size);
    std::unique_ptr<uint8_t[]> tune(new (std::nothrow) uint8_t[tuneSize + 1]);
    if (!tune) {
        return MA_OUT_OF_MEMORY;
    }

    size_t bytesRead = 0;
    if (onRead(pReadSeekTellUserData, tune.get(), tuneSize, &bytesRead) != MA_SUCCESS || bytesRead != tuneSize) {
        return MA_IO_ERROR;
    }

    result = ma_radv2_init_tune(pRadv2, std::move(tune), tuneSize);
    if (result != MA_SUCCESS) {
        return result;
    }

    audio_log_trace("Loaded RAD music file from memory (%zu bytes)", tuneSize);

    return MA_SUCCESS;
}

static ma_result ma_radv2_init_file(const char *pFilePath, const ma_decoding_backend_config *pConfig, const ma_allocation_callbacks *pAllocationCallbacks,
                                    ma_radv2 *pRadv2) {
    ma_result result;

    (void)pAllocationCallbacks;

    result = ma_radv2_init_internal(pConfig, pRadv2);
    if (result != MA_SUCCESS) {
        return result;
    }

    // Check the file extension
    if (!filepath_has_extension(pFilePath, "rad")) {
        return MA_INVALID_FILE;
    }

    // Open the file for reading
    auto fd = std::fopen(pFilePath, "rb");
    if (!fd) {
        return MA_INVALID_FILE;
    }

    // Find the size of the file
    if (std::fseek(fd, 0, SEEK_END) != 0) {
        std::fclose(fd);
        return MA_BAD_SEEK;
    }

    // Calculate the length
    const auto file_size = static_cast<ma_int64>(std::ftell(fd));
    if (file_size < 1 || file_size >= std::numeric_limits<ptrdiff_t>::max()) {
        std::fclose(fd);
        return MA_INVALID_FILE;
    }

    // Seek to the beginning of the file
    std::rewind(fd);

    const auto tuneSize = static_cast<size_t>(file_size);
    std::unique_ptr<uint8_t[]> tune(new (std::nothrow) uint8_t[tuneSize + 1]);
    if (!tune) {
        std::fclose(fd);
        return MA_OUT_OF_MEMORY;
    }

    if (std::fread(tune.get(), 1, tuneSize, fd) != tuneSize || std::ferror(fd)) {
        std::fclose(fd);
        return MA_IO_ERROR;
    }

    std::fclose(fd);

    result = ma_radv2_init_tune(pRadv2, std::move(tune), tuneSize);
    if (result != MA_SUCCESS) {
        return result;
    }

    audio_log_trace("Loaded RAD music file from disk (%s)", pFilePath);

    return MA_SUCCESS;
}

static void ma_radv2_uninit(ma_radv2 *pRadv2, const ma_allocation_callbacks *pAllocationCallbacks) {
    if (!pRadv2) {
        return;
    }

    (void)pAllocationCallbacks;

    delete pRadv2->adlib;
    pRadv2->adlib = nullptr;
    delete pRadv2->player;
    pRadv2->player = nullptr;
    delete[] pRadv2->tune;
    pRadv2->tune = nullptr;

    ma_data_source_uninit(&pRadv2->ds);

    audio_log_trace("Unloaded RAD music file");
}

static ma_result ma_decoding_backend_init__radv2(void *pUserData, ma_read_proc onRead, ma_seek_proc onSeek, ma_tell_proc onTell, void *pReadSeekTellUserData,
                                                 const ma_decoding_backend_config *pConfig, const ma_allocation_callbacks *pAllocationCallbacks,
                                                 ma_data_source **ppBackend) {
    ma_result result;
    ma_radv2 *pRadv2;

    (void)pUserData;

    pRadv2 = (ma_radv2 *)ma_malloc(sizeof(ma_radv2), pAllocationCallbacks);
    if (!pRadv2) {
        return MA_OUT_OF_MEMORY;
    }

    result = ma_radv2_init(onRead, onSeek, onTell, pReadSeekTellUserData, pConfig, pAllocationCallbacks, pRadv2);
    if (result != MA_SUCCESS) {
        ma_free(pRadv2, pAllocationCallbacks);
        return result;
    }

    *ppBackend = pRadv2;

    return MA_SUCCESS;
}

static ma_result ma_decoding_backend_init_file__radv2(void *pUserData, const char *pFilePath, const ma_decoding_backend_config *pConfig,
                                                      const ma_allocation_callbacks *pAllocationCallbacks, ma_data_source **ppBackend) {
    ma_result result;
    ma_radv2 *pRadv2;

    (void)pUserData;

    pRadv2 = (ma_radv2 *)ma_malloc(sizeof(ma_radv2), pAllocationCallbacks);
    if (!pRadv2) {
        return MA_OUT_OF_MEMORY;
    }

    result = ma_radv2_init_file(pFilePath, pConfig, pAllocationCallbacks, pRadv2);
    if (result != MA_SUCCESS) {
        ma_free(pRadv2, pAllocationCallbacks);
        return result;
    }

    *ppBackend = pRadv2;

    return MA_SUCCESS;
}

static void ma_decoding_backend_uninit__radv2(void *pUserData, ma_data_source *pBackend, const ma_allocation_callbacks *pAllocationCallbacks) {
    ma_radv2 *pRadv2 = (ma_radv2 *)pBackend;

    (void)pUserData;

    ma_radv2_uninit(pRadv2, pAllocationCallbacks);
    ma_free(pRadv2, pAllocationCallbacks);
}

// clang-format off
ma_decoding_backend_vtable ma_vtable_radv2 = {
    ma_decoding_backend_init__radv2,
    ma_decoding_backend_init_file__radv2,
    NULL, /* onInitFileW() */
    NULL, /* onInitMemory() */
    ma_decoding_backend_uninit__radv2
};
// clang-format on
