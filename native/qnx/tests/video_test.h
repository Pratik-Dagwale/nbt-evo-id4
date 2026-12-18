#ifndef EVOBENCH_QNX_TEST_VIDEO_H
#define EVOBENCH_QNX_TEST_VIDEO_H
#include "../video.h"

/* Alternate transport for the existing in-memory TLS stream test. */
ev_result ev_qnx_test_video(ev_wired *s, ev_attachment *current, ev_bulk_fn version,
                            ev_bulk_fn stream, void *peer, ev_tls_client *client,
                            ev_stream_workspace *work, ev_video_sink sink, void *context);
#endif
