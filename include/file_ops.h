#ifndef FILE_OPS_H
#define FILE_OPS_H

#include <stddef.h>

int mylink(size_t argc, char **argv);
int mysymlink(size_t argc, char **argv);
int myreadlink(size_t argc, char **argv);

#endif