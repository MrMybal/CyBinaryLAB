#include "jpeg_backend.h"

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>

#include <jpeglib.h>

struct cy_jpeg_state {
    struct jpeg_error_mgr errors;
    struct jpeg_decompress_struct decoder;
    jmp_buf on_error;
    enum cy_jpeg_status status;
};

static void decode_error(j_common_ptr decoder) {
    struct cy_jpeg_state* state = (struct cy_jpeg_state*)decoder->err;
    longjmp(state->on_error, 1);
}

static void discard_message(j_common_ptr decoder) {
    (void)decoder;
}

void cy_jpeg_free(struct cy_jpeg_image* output) {
    free(output->coefficients);
    output->coefficients = NULL;
}

enum cy_jpeg_status cy_jpeg_read(const unsigned char* data, unsigned long size, uint64_t limit,
    int (*cancelled)(void*), void* context, struct cy_jpeg_image* output) {
    // The state and result live outside the setjmp stack frame's mutable locals.
    struct cy_jpeg_state* state = calloc(1, sizeof(*state));
    if (state == NULL) return CY_JPEG_IO;
    struct jpeg_decompress_struct* decoder = &state->decoder;
    decoder->err = jpeg_std_error(&state->errors);
    state->errors.error_exit = decode_error;
    state->errors.output_message = discard_message;
    state->status = CY_JPEG_INVALID;
    if (setjmp(state->on_error) != 0) goto cleanup;

    jpeg_create_decompress(decoder);
    jpeg_mem_src(decoder, data, size);
    if (jpeg_read_header(decoder, TRUE) != JPEG_HEADER_OK) goto cleanup;
    if (decoder->data_precision != 8 || decoder->num_components < 1 || decoder->num_components > 4) {
        state->status = CY_JPEG_UNSUPPORTED;
        goto cleanup;
    }
    output->width = decoder->image_width;
    output->height = decoder->image_height;
    output->progressive = decoder->progressive_mode;
    output->components = (unsigned)decoder->num_components;

    uint64_t count = 0;
    for (unsigned i = 0; i < output->components; ++i) {
        const jpeg_component_info* component = &decoder->comp_info[i];
        struct cy_jpeg_component* destination = &output->component[i];
        destination->id = component->component_id;
        destination->columns = component->width_in_blocks;
        destination->rows = component->height_in_blocks;
        count += (uint64_t)destination->columns * destination->rows * DCTSIZE2;
        if (count > limit || count > SIZE_MAX / sizeof(int16_t)) {
            state->status = CY_JPEG_LIMIT;
            goto cleanup;
        }
    }
    if (count == 0) goto cleanup;
    if (cancelled(context)) {
        state->status = CY_JPEG_CANCELLED;
        goto cleanup;
    }
    jvirt_barray_ptr* blocks = jpeg_read_coefficients(decoder);
    if (blocks == NULL) goto cleanup;
    output->coefficients = malloc((size_t)count * sizeof(int16_t));
    if (output->coefficients == NULL) {
        state->status = CY_JPEG_IO;
        goto cleanup;
    }
    int16_t* out = output->coefficients;
    for (unsigned i = 0; i < output->components; ++i) {
        const struct cy_jpeg_component* component = &output->component[i];
        const JQUANT_TBL* table = decoder->comp_info[i].quant_table;
        if (table == NULL) goto cleanup;
        for (unsigned k = 0; k < DCTSIZE2; ++k) output->component[i].quantization[k] = table->quantval[k];
        for (unsigned row = 0; row < component->rows; ++row) {
            if (cancelled(context)) {
                state->status = CY_JPEG_CANCELLED;
                goto cleanup;
            }
            JBLOCKARRAY block_row = decoder->mem->access_virt_barray((j_common_ptr)decoder, blocks[i], row, 1, FALSE);
            for (unsigned col = 0; col < component->columns; ++col) {
                for (unsigned k = 0; k < DCTSIZE2; ++k) {
                    *out++ = (int16_t)block_row[0][col][k];
                }
            }
        }
    }
    if (jpeg_finish_decompress(decoder) && state->errors.num_warnings == 0) state->status = CY_JPEG_OK;

cleanup:;
    const enum cy_jpeg_status status = state->status;
    jpeg_destroy_decompress(decoder);
    free(state);
    if (status != CY_JPEG_OK) cy_jpeg_free(output);
    return status;
}
