/* Modal Smacker playback. Keep filenames, the asset reader and the host
   event pump outside the demuxer. Only the supplied file is accessible. */
#include "fl/media/cinematic.hpp"
#include "audio/cinematic_filter.hpp"
#include "audio/resampler.hpp"
#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/music.hpp"
#include "fl/surface.hpp"
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <optional>
#include <print>
#include <span>
#include <utility>
extern "C"
{
#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include <libavcodec/avcodec.h>
#include <libavcodec/codec.h>
#include <libavcodec/codec_id.h>
#include <libavcodec/codec_par.h>
#include <libavcodec/packet.h>
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/mem.h>
#include <libavutil/pixfmt.h>
#include <libavutil/samplefmt.h>
}

namespace
{

constexpr int microsecondsPerMs = 1000;
constexpr int microsecondsPerSecond = 1000000;
constexpr int outputRate = audio::outputRate_Hz;
constexpr int inputLimit = 2 * outputRate;
constexpr int audioBlock = 2048;
constexpr int headerBytes = 104;
constexpr int ioBytes = 32 * 1024;

struct Cinematic
{
    Asset file;
    size_t offset{};
    AVIOContext * io{};
    AVFormatContext * format{};
    AVCodecContext * video{};
    AVCodecContext * audio{};
    AVPacket * packet{};
    AVFrame * frame{};
    unsigned number{};
    unsigned frames{};
    unsigned period_us{};
    unsigned audio_phase{};
    std::optional<audio::CinematicFilter> filter;

    Cinematic() = default;
    Cinematic(const Cinematic &) = delete;
    Cinematic & operator=(const Cinematic &) = delete;
    // Input callbacks retain this object's address until the demuxer closes.
    Cinematic(Cinematic &&) = delete;
    Cinematic & operator=(Cinematic &&) = delete;

    ~Cinematic()
    {
        av_frame_free(&frame);
        av_packet_free(&packet);
        avcodec_free_context(&video);
        avcodec_free_context(&audio);
        avformat_close_input(&format);

        if (io != nullptr)
        {
            av_free(std::exchange(io->buffer, nullptr));
        }

        avio_context_free(&io);
    }
};

int readBytes(void * context, uint8_t * out, int count)
{
    Cinematic * cinematic = static_cast<Cinematic *>(context);
    const size_t remaining = cinematic->file.size - cinematic->offset;

    if (remaining == 0U)
    {
        return AVERROR_EOF;
    }

    if (count <= 0)
    {
        return 0;
    }

    if (std::cmp_less(remaining, count))
    {
        count = static_cast<int>(remaining);
    }

    memcpy(out, cinematic->file.view().subspan(cinematic->offset).data(), count);
    cinematic->offset += count;
    return count;
}

int64_t seekBytes(void * context, int64_t offset, int origin)
{
    Cinematic * cinematic = static_cast<Cinematic *>(context);

    if (!std::in_range<int64_t>(cinematic->file.size))
    {
        return -1;
    }

    const auto size = static_cast<int64_t>(cinematic->file.size);
    int64_t base{};

    switch (origin)
    {
        case AVSEEK_SIZE:
            return size;

        case SEEK_SET:
            break;

        case SEEK_CUR:
            base = static_cast<int64_t>(cinematic->offset);
            break;

        case SEEK_END:
            base = size;
            break;

        default:
            return -1;
    }

    if ((offset < -base) || (offset > size - base))
    {
        return -1;
    }

    const auto position = base + offset;
    cinematic->offset = static_cast<size_t>(position);
    return position;
}

bool decoder(AVCodecContext ** context, const AVCodecParameters * p)
{
    const AVCodec * codec = avcodec_find_decoder(p->codec_id);

    if (codec == nullptr)
    {
        return false;
    }

    *context = avcodec_alloc_context3(codec);
    return ((*context) != nullptr) && (avcodec_parameters_to_context(*context, p) >= 0) &&
           (avcodec_open2(*context, codec, nullptr) >= 0);
}

bool openCinematic(Cinematic * cinematic)
{
    Reader reader = {.p = cinematic->file.bytes, .left = cinematic->file.size, .failed = false};

    if ((reader.left < headerBytes) || (memcmp(take(&reader, 4), "SMK2", 4) != 0))
    {
        return false;
    }

    const unsigned w = dword(&reader);
    const unsigned h = dword(&reader);
    const unsigned frames = dword(&reader);
    const int64_t rate = binary::signedDword(&reader);
    constexpr int fineTickUs = 10;
    const int64_t us = rate < 0 ? -fineTickUs * rate : microsecondsPerMs * rate;

    if ((w == 0U) || (w > canvas::width) || (h == 0U) || (h > canvas::height) || (frames == 0U) || (frames > UINT16_MAX) ||
        (us < microsecondsPerMs) || (us > microsecondsPerSecond))
    {
        return false;
    }

    cinematic->period_us = us;
    cinematic->frames = frames;
    const AVInputFormat * smk = av_find_input_format("smk");
    cinematic->format = avformat_alloc_context();
    cinematic->packet = av_packet_alloc();
    cinematic->frame = av_frame_alloc();

    if ((smk == nullptr) || (cinematic->format == nullptr) || (cinematic->packet == nullptr) || (cinematic->frame == nullptr))
    {
        return false;
    }

    uint8_t * buffer = static_cast<uint8_t *>(av_malloc(ioBytes));

    if (buffer == nullptr)
    {
        return false;
    }

    cinematic->io = avio_alloc_context(buffer, ioBytes, 0, cinematic, readBytes, nullptr, seekBytes);

    if (cinematic->io == nullptr)
    {
        av_free(buffer);
        return false;
    }

    cinematic->format->pb = cinematic->io;
    cinematic->format->flags =
        static_cast<int>(static_cast<unsigned>(cinematic->format->flags) | static_cast<unsigned>(AVFMT_FLAG_CUSTOM_IO));

    if ((avformat_open_input(&cinematic->format, nullptr, smk, nullptr) < 0) || (cinematic->format->nb_streams == 0U))
    {
        return false;
    }

    const std::span streams{cinematic->format->streams, cinematic->format->nb_streams};
    const AVCodecParameters * p = streams.front()->codecpar;

    if ((p->codec_id != AV_CODEC_ID_SMACKVIDEO) || !decoder(&cinematic->video, p))
    {
        return false;
    }

    if (cinematic->format->nb_streams > 1)
    {
        p = storage::at(streams, 1)->codecpar;

        if ((p->codec_id != AV_CODEC_ID_SMACKAUDIO) || (p->sample_rate <= 0) || (p->sample_rate > inputLimit) ||
            !decoder(&cinematic->audio, p))
        {
            return false;
        }

        cinematic->filter.emplace(static_cast<unsigned>(p->sample_rate));
    }

    return true;
}

int16_t sampleAt(std::span<const uint8_t> samples, size_t index, bool eightBit)
{
    constexpr int midpoint = 128;
    constexpr int scale = 256;

    if (eightBit)
    {
        return static_cast<int16_t>((storage::at(samples, index) - midpoint) * scale);
    }

    // Packed S16 is native-endian. The decoded plane need not be aligned.
    int16_t sample{};
    memcpy(&sample, samples.subspan(index * sizeof sample).data(), sizeof sample);
    return sample;
}

bool cinematicAudio(const Game * game, Cinematic * cinematic)
{
    const AVFrame * frame = cinematic->frame;
    const int channels = frame->ch_layout.nb_channels;

    if (((channels != 1) && (channels != 2)) || !cinematic->filter || (frame->sample_rate != cinematic->audio->sample_rate) ||
        (frame->sample_rate <= 0) || ((frame->format != AV_SAMPLE_FMT_S16) && (frame->format != AV_SAMPLE_FMT_U8)))
    {
        return false;
    }

    if (game->cinematicAudio == nullptr)
    {
        return true;
    }

    const bool eightBit = frame->format == AV_SAMPLE_FMT_U8;
    const size_t bytesPerFrame = static_cast<size_t>(channels) * (eightBit ? 1 : sizeof(int16_t));

    if ((frame->nb_samples < 0) || (frame->linesize[0] < 0) || (frame->data[0] == nullptr) ||
        (static_cast<size_t>(frame->nb_samples) * bytesPerFrame > static_cast<size_t>(frame->linesize[0])))
    {
        return false;
    }

    const std::span<const uint8_t> samples{frame->data[0], static_cast<size_t>(frame->linesize[0])};
    std::array<float, audioBlock> out{};
    int n = 0;

    for (int i = 0; i < frame->nb_samples; i++)
    {
        const size_t index = static_cast<size_t>(channels) * i;
        const int16_t left = sampleAt(samples, index, eightBit);
        const int16_t right = channels == 2 ? sampleAt(samples, index + 1, eightBit) : left;
        cinematic->filter->push({left, right});
        cinematic->audio_phase += outputRate;

        while (std::cmp_greater_equal(cinematic->audio_phase, frame->sample_rate))
        {
            cinematic->audio_phase -= frame->sample_rate;

            const auto stereo = cinematic->filter->next();
            out.at(n++) = stereo.front();
            out.at(n++) = stereo.back();

            if (n == audioBlock)
            {
                game->cinematicAudio(game->display, out.data(), n / 2);
                n = 0;
            }
        }
    }

    if (n != 0)
    {
        game->cinematicAudio(game->display, out.data(), n / 2);
    }

    return true;
}

bool showFrame(Game * game, Cinematic * cinematic, const char * name, bool * skip)
{
    const AVFrame * frame = cinematic->frame;

    if ((frame->format != AV_PIX_FMT_PAL8) || (frame->data[1] == nullptr) || (frame->width <= 0) ||
        (frame->width > canvas::width) || (frame->height <= 0) || (frame->height > canvas::height))
    {
        return false;
    }

    const int left = (canvas::width - frame->width) / 2;
    const int top = (canvas::height - frame->height) / 2;
    constexpr size_t paletteBytes = (UINT8_MAX + 1) * sizeof(uint32_t);
    const std::span<const uint8_t> palette{frame->data[1], paletteBytes};
    const auto stride = static_cast<ptrdiff_t>(frame->linesize[0]);

    if ((frame->data[0] == nullptr) || (std::abs(stride) < frame->width))
    {
        return false;
    }

    // Smacker may change the palette between frames.
    std::array<std::array<uint8_t, 3>, UINT8_MAX + 1> colours{};

    for (size_t i = 0; i < colours.size(); i++)
    {
        const auto entry = palette.subspan(i * sizeof(uint32_t), sizeof(uint32_t));
        colours.at(i) = {storage::at(entry, 2), storage::at(entry, 1), entry.front()};
    }

    for (int y = 0; y < frame->height; y++)
    {
        // A negative stride starts at the last stored row.
        const std::span<const uint8_t> source{std::next(frame->data[0], y * stride), static_cast<size_t>(frame->width)};
        auto & row = game->surface.rgb.at(top + y);

        int x = left;

        for (const auto index : source)
        {
            row.at(x++) = colours.at(index);
        }
    }

    cinematic->number++;
    *skip = !game->cinematicFrame(game->display,
                                  name,
                                  cinematic->number,
                                  static_cast<uint64_t>(cinematic->number) * cinematic->period_us / microsecondsPerMs);
    return true;
}

AVCodecContext * streamDecoder(const Cinematic * cinematic, int index)
{
    switch (index)
    {
        case 0:
            return cinematic->video;

        case 1:
            return cinematic->audio;

        default:
            return nullptr;
    }
}

bool runCinematic(Game * game, Cinematic * cinematic, const char * name)
{
    game->surface.rgb.fill({});

    while (true)
    {
        const int status = av_read_frame(cinematic->format, cinematic->packet);

        if (status < 0)
        {
            return (status == AVERROR_EOF) && (cinematic->number == cinematic->frames);
        }

        const int streamIndex = cinematic->packet->stream_index;
        AVCodecContext * decoderContext = streamDecoder(cinematic, streamIndex);

        if ((decoderContext == nullptr) || (avcodec_send_packet(decoderContext, cinematic->packet) < 0))
        {
            return false;
        }

        av_packet_unref(cinematic->packet);

        while (true)
        {
            const int received = avcodec_receive_frame(decoderContext, cinematic->frame);

            if (received == AVERROR(EAGAIN))
            {
                break;
            }

            if (received < 0)
            {
                return false;
            }

            bool skip = false;

            if ((streamIndex != 0) ? !cinematicAudio(game, cinematic) : !showFrame(game, cinematic, name, &skip))
            {
                return false;
            }

            av_frame_unref(cinematic->frame);

            if (skip)
            {
                return true;
            }
        }
    }
}

} // namespace

bool cinematicSkip(Input input)
{
    constexpr int escape = 27;
    return (input.type == EventType::Down) || ((input.type == EventType::Key) && ((input.key == escape) || (input.key == ' ')));
}

bool playCinematic(Game * game, const char * name)
{
    /* Check availability even with DoVideo disabled. */
    if (!probeAsset(game->root, name) || (game->options.cinematics == 0) || (game->cinematicFrame == nullptr))
    {
        return false;
    }

    Cinematic cinematic{};

    if (!readAsset(game->root, name, &cinematic.file))
    {
        return false;
    }

    if (game->session.battle)
    {
        game->session.battle->music.cancel();
    }

    if (game->music && (game->cinematicDelay != nullptr))
    {
        // Keep the device fed while the old stream fades. Even a low
        // requested volume that reaches silence early waits two seconds.
        game->fades.resumeTheme = 0;
        audio::fadeMusic(*game);
        game->cinematicDelay(game->display, audio::fadeDuration_ms);
    }

    stopTrack(game);
    game->theme = 0;

    if (game->cinematicAudio != nullptr)
    {
        game->cinematicAudio(game->display, nullptr, 0);
    }

    const bool ok = openCinematic(&cinematic) && runCinematic(game, &cinematic, name);

    if (game->cinematicAudio != nullptr)
    {
        game->cinematicAudio(game->display, nullptr, 0);
    }

    if (!ok)
    {
        std::println(stderr, "Cannot play cinematic: {} (frame {})", name, cinematic.number);
    }

    return ok;
}
