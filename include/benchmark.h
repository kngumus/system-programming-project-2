#ifndef BENCHMARK_H
#define BENCHMARK_H

#include <stdio.h>
#include <stddef.h>

int copy_byte(int source_fd, int target_fd);

int copy_buffered(int source_fd, int target_fd,
                  size_t buffer_size);

int mycat_bench(size_t argc, char **argv);

int copy_character(FILE *source, FILE *target);

int copy_stdio_buffered(FILE *source, FILE *target,
                        size_t buffer_size);

#endif