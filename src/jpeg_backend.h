#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum cy_jpeg_status {
    CY_JPEG_OK, CY_JPEG_INVALID, CY_JPEG_LIMIT, CY_JPEG_IO, CY_JPEG_UNSUPPORTED, CY_JPEG_CANCELLED
};

struct cy_jpeg_component {
    int id;
    unsigned columns;
    unsigned rows;
    uint16_t quantization[64];
};

struct cy_jpeg_image {
    unsigned width;
    unsigned height;
    int progressive;
    unsigned components;
    struct cy_jpeg_component component[4];
    int16_t* coefficients;
};

enum cy_jpeg_status cy_jpeg_read(const unsigned char* data, unsigned long size, uint64_t limit,
    int (*cancelled)(void*), void* context, struct cy_jpeg_image* output);
void cy_jpeg_free(struct cy_jpeg_image* output);

#ifdef __cplusplus
}
#endif
