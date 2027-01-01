/* The iOS SDK has no <sys/random.h>, though libSystem has the function. */
#pragma once
#include <stddef.h>
int getentropy(void *buffer, size_t size);
