#include <errno.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE* out, const char* prog) {
  fprintf(out,
          "Usage: %s URL\n"
          "\n"
          "Play the audio of a YouTube video in the background.\n"
          "\n"
          "Options:\n"
          "  -h, --help  show this help and exit\n",
          prog);
}

// Converts one decoded frame to the output format (f32 stereo 48 kHz) and
// writes it to out. A NULL frame flushes the resampler: it hands out the
// samples it still buffers. Returns 0 on success or a negative AVERROR code.
static int resample(SwrContext* swr, const AVFrame* frame, FILE* out) {
  const uint8_t* const* in =
      frame ? (const uint8_t* const*)frame->extended_data : NULL;
  int in_count = frame ? frame->nb_samples : 0;

  // Upper bound of output samples per channel for this call
  int max_out = swr_get_out_samples(swr, in_count);
  if (max_out <= 0) {
    return max_out;  // error, or nothing buffered to flush
  }

  // 2 channels x 4 bytes (f32) per sample
  size_t sample_size = 2 * sizeof(float);
  uint8_t* buf = malloc((size_t)max_out * sample_size);
  if (buf == NULL) {
    return AVERROR(ENOMEM);
  }

  // Returns the samples per channel actually written, which can be fewer
  // than max_out
  int ret = swr_convert(swr, &buf, max_out, in, in_count);
  if (ret < 0) {
    goto cleanup;
  }
  if (fwrite(buf, sample_size, (size_t)ret, out) != (size_t)ret) {
    ret = AVERROR(EIO);
    goto cleanup;
  }
  ret = 0;

cleanup:
  free(buf);
  return ret;
}

// Sends one packet to the decoder and resamples every frame it produces.
// A NULL pkt flushes the decoder: it hands out the frames it still buffers.
// Returns 0 on success or a negative AVERROR code.
static int decode(AVCodecContext* decoder_ctx, SwrContext* swr, FILE* out,
                  AVFrame* frame, const AVPacket* pkt, size_t* total_frames,
                  size_t* total_audio_samples) {
  int ret = avcodec_send_packet(decoder_ctx, pkt);
  if (ret < 0) {
    return ret;
  }

  // 0: a frame came out.
  // AVERROR(EAGAIN): the decoder needs the next packet.
  // AVERROR_EOF: fully drained after a flush.
  while ((ret = avcodec_receive_frame(decoder_ctx, frame)) >= 0) {
    (*total_frames)++;
    *total_audio_samples += frame->nb_samples;
    ret = resample(swr, frame, out);
    av_frame_unref(frame);
    if (ret < 0) {
      return ret;
    }
  }

  if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
    return 0;
  }
  return ret;
}

int main(int argc, char* argv[]) {
  const char* prog = argc > 0 ? argv[0] : "minipodcast";

  if (argc < 2) {
    usage(stderr, prog);
    return EXIT_FAILURE;
  }

  if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
    usage(stdout, prog);
    return EXIT_SUCCESS;
  }

  // Resources declaration
  int status = EXIT_FAILURE;
  int ret;
  AVFormatContext* ctx = NULL;
  AVPacket* pkt = NULL;
  AVCodecContext* decoder_ctx = NULL;
  AVFrame* frame = NULL;
  FILE* out = NULL;  // Temporary file to check resampler output converting
                     // test.webm -> our.raw
  SwrContext* swr = NULL;

  size_t total_stream_bytes = 0;   // Total bytes in the audio stream
  size_t pkt_count = 0;            // Total audio packets read
  size_t total_frames = 0;         // Total decoded audio frames
  size_t total_audio_samples = 0;  // Total samples in those frames

  ret = avformat_open_input(&ctx, argv[1], NULL, NULL);
  if (ret < 0) {
    fprintf(stderr, "Error opening the file:\n   %s\n", av_err2str(ret));
    goto cleanup;
  }
  printf("Opened: %s\n", argv[1]);

  ret = avformat_find_stream_info(ctx, NULL);
  if (ret < 0) {
    fprintf(stderr, "Error getting stream info:\n   %s\n", av_err2str(ret));
    goto cleanup;
  }
  printf("Streams info read.\n");

  int best_audio_stream_index =
      av_find_best_stream(ctx, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
  if (best_audio_stream_index < 0) {
    fprintf(stderr, "Error finding audio stream:\n   %s\n",
            av_err2str(best_audio_stream_index));
    goto cleanup;
  }

  AVCodecParameters* par = ctx->streams[best_audio_stream_index]->codecpar;
  printf("Found audio stream:\n   stream %d: %s, %d Hz, %d channels\n",
         best_audio_stream_index, avcodec_get_name(par->codec_id),
         par->sample_rate, par->ch_layout.nb_channels);

  // Reusable packet: av_read_frame fills it, av_packet_unref empties it
  pkt = av_packet_alloc();
  if (!pkt) {
    fprintf(stderr, "Error creating packet to decode audio\n");
    goto cleanup;
  }

  // Find the decoder needed for the audio codec
  const AVCodec* decoder = avcodec_find_decoder(par->codec_id);
  if (!decoder) {
    fprintf(stderr, "Error: no decoder found for that audio codec\n");
    goto cleanup;
  }

  // Give the decoder a context to operate in
  decoder_ctx = avcodec_alloc_context3(decoder);
  if (!decoder_ctx) {
    fprintf(stderr, "Error: unable to create decoder context\n");
    goto cleanup;
  }

  // Copy the stream's settings into decoder's context
  ret = avcodec_parameters_to_context(decoder_ctx, par);
  if (ret < 0) {
    fprintf(stderr,
            "Error: copying stream settings into decoder context\n   %s\n",
            av_err2str(ret));
    goto cleanup;
  }

  ret = avcodec_open2(decoder_ctx, decoder, NULL);
  if (ret < 0) {
    fprintf(stderr, "Error: opening the decoder\n   %s\n", av_err2str(ret));
    goto cleanup;
  }

  // Decoder has now set its sample format and layout, so the resampler can get
  // the right input.

  // Set the options for the resampler
  // Some audio theory that will be needed
  // Sound is a pressure wave. A microphone turns it into a voltage that changes
  // over time. To store it digitally that wave is measured many times per
  // second. Each measurement is a **sample**: one number for how far the
  // speaker should be pushed out or pulled in at that moment.
  //
  // **Sample rate**: how many samples per second you take, in Hz. A rate can
  // only capture frequencies up to half its value (the Nyquist limit). People
  // hear up to about 20 kHz, so you need at least 40 kHz. That's why the common
  // rates are 44100 Hz and 48000 Hz (video, Opus).
  //
  // **Sample format (bit depth)**: how each number is stored.
  // - s16: signed 16-bit int. Classic CD format. Values outside its range have
  // to be clipped.
  // - flt: 32-bit float, normally from -1.0 to 1.0, but it can go past that
  // without overflowing. Opus decodes to it and PipeWire mixes in it, so we
  // output it too and the values never get rounded to integers.
  //
  // Planar vs Interleaved: the two ways to put several channels in memory.
  // - **Planar**: the p in fltp: one array per channel, L L L L and R R R R
  // - **Interleaved**: one array that alternates, L R L R L R. Most audio
  // devices want this.

  AVChannelLayout out_layout = AV_CHANNEL_LAYOUT_STEREO;
  ret = swr_alloc_set_opts2(&swr, &out_layout, AV_SAMPLE_FMT_FLT, 48000,
                            &decoder_ctx->ch_layout, decoder_ctx->sample_fmt,
                            decoder_ctx->sample_rate, 0, NULL);

  if (ret < 0) {
    fprintf(stderr, "Error: setting resampler options:\n   %s\n",
            av_err2str(ret));
    goto cleanup;
  }

  ret = swr_init(swr);
  if (ret < 0) {
    fprintf(stderr, "Error: initializing resampler:\n   %s\n", av_err2str(ret));
    goto cleanup;
  }

  out = fopen("testfiles/out.raw", "wb");
  if (out == NULL) {
    fprintf(stderr, "Error: opening testfiles/out.raw:\n   %s\n",
            strerror(errno));
    goto cleanup;
  }

  // A packet holds compressed Opus data. The decoder turns packets into
  // frames (AVFrame), which contain raw PCM samples you could send to a
  // speaker. One packet isn't necessarily one frame, so decode() asks for
  // frames until the decoder wants more input.
  frame = av_frame_alloc();
  if (!frame) {
    fprintf(stderr, "Error: allocating an audio frame\n");
    goto cleanup;
  }

  // Main loop:
  // - Reads a packet from the file
  // - Skips packets of other streams
  // - Decodes packets of the audio stream
  while ((ret = av_read_frame(ctx, pkt)) >= 0) {
    if (pkt->stream_index == best_audio_stream_index) {
      total_stream_bytes += pkt->size;
      pkt_count++;
      ret = decode(decoder_ctx, swr, out, frame, pkt, &total_frames,
                   &total_audio_samples);
    }
    // Unref current packet so av_read_frame can read the next
    av_packet_unref(pkt);

    if (ret < 0) {
      fprintf(stderr, "Error: decoding audio packet:\n   %s\n",
              av_err2str(ret));
      goto cleanup;
    }
  }

  if (ret != AVERROR_EOF) {
    fprintf(stderr, "Error: reading packet:\n   %s\n", av_err2str(ret));
    goto cleanup;
  }

  // End of file: a NULL packet tells the decoder there's no more input, so it
  // hands out the samples it still buffers.
  ret = decode(decoder_ctx, swr, out, frame, NULL, &total_frames,
               &total_audio_samples);
  if (ret < 0) {
    fprintf(stderr, "Error: flushing the decoder:\n   %s\n", av_err2str(ret));
    goto cleanup;
  }

  // Same for the resampler: a NULL frame makes it hand out what it buffers.
  ret = resample(swr, NULL, out);
  if (ret < 0) {
    fprintf(stderr, "Error: flushing the resampler:\n   %s\n", av_err2str(ret));
    goto cleanup;
  }

  printf("Total pkts read: %zu\nTotal stream bytes: %zu\n", pkt_count,
         total_stream_bytes);
  printf("Total audio frames: %zu\nTotal audio samples: %zu\n", total_frames,
         total_audio_samples);

  status = EXIT_SUCCESS;

cleanup:
  if (out) {
    fclose(out);
  }
  swr_free(&swr);
  av_frame_free(&frame);
  avcodec_free_context(&decoder_ctx);
  av_packet_free(&pkt);
  avformat_close_input(&ctx);
  return status;
}
