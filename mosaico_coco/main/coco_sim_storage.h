#pragma once
#include <stdbool.h>
#include <stddef.h>

bool coco_sim_storage_read(const char *route, const char *scope, void *data, size_t capacity, size_t *size);
bool coco_sim_storage_write(const char *route, const char *scope, const void *data, size_t size);
