#include <libavcodec/avcodec.h>
#include <libavcodec/codec_par.h>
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

  printf("File's streams info read.\n");

  int best_audio_stream_index =
      av_find_best_stream(ctx, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);

  if (best_audio_stream_index < 0) {

    fprintf(stderr, "Error finding audio stream:\n%s\n",
            av_err2str(best_audio_stream_index));
    avformat_close_input(&ctx);
    return EXIT_FAILURE;
  }

  AVCodecParameters* par = ctx->streams[best_audio_stream_index]->codecpar;

  printf("Found audio stream:\nstream %d: %s, %d Hz, %d channels\n",
         best_audio_stream_index, avcodec_get_name(par->codec_id),
         par->sample_rate, par->ch_layout.nb_channels);

  avformat_close_input(&ctx);

  return EXIT_SUCCESS;
}
