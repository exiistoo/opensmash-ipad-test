#pragma once
#include <stddef.h>
void lt_line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int lt_metal(void *memory, size_t bytes);   /* 1: what was written there went through the GPU and came back right */
int lt_run(void);                            /* how many checks failed */
