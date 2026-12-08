#include "decoder_opus.h"
#include "audio.h"

#include <opus/opusfile.h>
#include <stdlib.h>

struct opus_decoder {
    OggOpusFile *file;
};

opus_decoder *opus_decoder_open(const char *filename)
{
    int error = 0;
    opus_decoder *decoder;

    if (!filename)
        return NULL;

    decoder = (opus_decoder *)calloc(1, sizeof(*decoder));
    if (!decoder)
        return NULL;

    decoder->file = op_open_file(filename, &error);
    if (!decoder->file) {
        free(decoder);
        return NULL;
    }

    return decoder;
}

long opus_decoder_read(opus_decoder *decoder, int16_t *output,
                       size_t max_frames)
{
    if (!decoder || !decoder->file || !output || max_frames == 0)
        return -1;

    if (max_frames > 4096)
        max_frames = 4096;

    return op_read_stereo(decoder->file, output, (int)max_frames * 2);
}

int opus_decoder_seek(opus_decoder *decoder, double seconds)
{
    ogg_int64_t sample;

    if (!decoder || !decoder->file || seconds < 0.0)
        return -1;

    sample = (ogg_int64_t)(seconds * PLAYER_SAMPLE_RATE);
    return op_pcm_seek(decoder->file, sample);
}

double opus_decoder_position(const opus_decoder *decoder)
{
    if (!decoder || !decoder->file)
        return 0.0;

    return (double)op_pcm_tell(decoder->file) / PLAYER_SAMPLE_RATE;
}

double opus_decoder_duration(const opus_decoder *decoder)
{
    if (!decoder || !decoder->file)
        return 0.0;

    return (double)op_pcm_total(decoder->file, -1) / PLAYER_SAMPLE_RATE;
}

void opus_decoder_close(opus_decoder *decoder)
{
    if (!decoder)
        return;

    if (decoder->file)
        op_free(decoder->file);

    free(decoder);
}
