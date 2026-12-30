#ifndef BASE_QNX_TRACE_H_
#define BASE_QNX_TRACE_H_

#include <cstdio>
#include <unistd.h>

inline bool g_qnx_trace_enabled = false;

#define QNX_TRACE_MSG(message)                          \
  do {                                                  \
    if (g_qnx_trace_enabled) {                          \
      const char* qnx_trace_message = (message);        \
      write(STDERR_FILENO, qnx_trace_message,           \
            sizeof(message) - 1);                       \
    }                                                   \
  } while (0)

#define QNX_TRACE_FMT(format, ...)                               \
  do {                                                           \
    if (g_qnx_trace_enabled) {                                   \
      char qnx_trace_buffer[512];                                \
      int qnx_trace_length =                                      \
          std::snprintf(qnx_trace_buffer, sizeof(qnx_trace_buffer), \
                        (format), __VA_ARGS__);                  \
      if (qnx_trace_length > 0) {                                \
        size_t qnx_trace_size = static_cast<size_t>(qnx_trace_length); \
        if (qnx_trace_size >= sizeof(qnx_trace_buffer))          \
          qnx_trace_size = sizeof(qnx_trace_buffer) - 1;          \
        write(STDERR_FILENO, qnx_trace_buffer, qnx_trace_size);  \
      }                                                          \
    }                                                            \
  } while (0)

#endif  // BASE_QNX_TRACE_H_
