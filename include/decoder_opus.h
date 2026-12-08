#ifndef ONEPLAYER_DECODER_OPUS_H
#define ONEPLAYER_DECODER_OPUS_H

#include <stddef.h>
#include <stdint.h>

typedef struct opus_decoder opus_decoder;

opus_decoder *opus_decoder_open(const char *filename);
long opus_decoder_read(opus_decoder *decoder, int16_t *output,
                       size_t max_frames);
int opus_decoder_seek(opus_decoder *decoder, double seconds);
double opus_decoder_position(const opus_decoder *decoder);
double opus_decoder_duration(const opus_decoder *decoder);
void opus_decoder_close(opus_decoder *decoder);

#endif
