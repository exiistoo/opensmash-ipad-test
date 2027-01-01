#pragma once
#include <stddef.h>
void lt_line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int lt_metal(void *memory, size_t bytes);   /* 1: a compute-free copy within this memory by the GPU gave the right bytes */
int lt_run(void);                            /* how many checks failed */
