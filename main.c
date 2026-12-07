#include <libavcodec/avcodec.h>
#include <libavcodec/codec_par.h>
#include <libavcodec/packet.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/error.h>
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

  AVFormatContext* ctx = NULL;
  int open_error = avformat_open_input(&ctx, argv[1], NULL, NULL);

  if (open_error < 0) {
    fprintf(stderr, "Error opening the file:\n%s\n", av_err2str(open_error));
    return EXIT_FAILURE;
  }

  printf("Opened: %s\n", argv[1]);

  int read_stream_error = avformat_find_stream_info(ctx, NULL);

  if (read_stream_error < 0) {
    fprintf(stderr, "Error getting stream info:\n%s\n",
            av_err2str(read_stream_error));
    avformat_close_input(&ctx);
    return EXIT_FAILURE;
  }

  printf("Streams info read.\n");

  int best_audio_stream_index =
      av_find_best_stream(ctx, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);

  if (best_audio_stream_index < 0) {
    fprintf(stderr, "Error finding audio stream:\n%s\n",
            av_err2str(best_audio_stream_index));
    avformat_close_input(&ctx);
    return EXIT_FAILURE;
  }

  AVCodecParameters* par = ctx->streams[best_audio_stream_index]->codecpar;

  printf("Found audio stream:\n   stream %d: %s, %d Hz, %d channels\n",
         best_audio_stream_index, avcodec_get_name(par->codec_id),
         par->sample_rate, par->ch_layout.nb_channels);

  // Allocate the size of a pkt
  AVPacket* pkt = av_packet_alloc();

  // Check for correct allocation
  if (!pkt) {
    fprintf(stderr, "Error creating packet to decode audio\n");
    avformat_close_input(&ctx);
    return EXIT_FAILURE;
  }

  size_t total_stream_bytes = 0;
  size_t pkt_count = 0;
  int ret;

  while ((ret = av_read_frame(ctx, pkt)) >= 0) {
    if (pkt->stream_index == best_audio_stream_index) {
      total_stream_bytes += pkt->size;
      pkt_count++;
    }

    // Unref current audio stream so av_read_frame can read the next
    av_packet_unref(pkt);
  }

  // Error reading the frame
  if (ret != AVERROR_EOF) {
    fprintf(stderr, "Error reading audio frame:\n%s", av_err2str(ret));
    av_packet_free(&pkt);
    avformat_close_input(&ctx);
    return EXIT_FAILURE;
  }

  printf("Total pkts read: %zu\nTotal stream bytes: %zu\n", pkt_count,
         total_stream_bytes);

  av_packet_free(&pkt);
  avformat_close_input(&ctx);

  return EXIT_SUCCESS;
}
