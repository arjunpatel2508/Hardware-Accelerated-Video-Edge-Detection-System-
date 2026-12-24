#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xil_printf.h"
#include "xil_cache.h"
#include "xparameters.h"
#include "xaxidma.h"
#include "xsobel_edge.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#include "stb_image.h"


/* DDR4 Memory Map */
#define MJPEG_DDR_ADDR      0x10000000
#define MJPEG_FILE_SIZE     2400000
#define FRAME_IN_ADDR       0x20000000
#define FRAME_OUT_TMP       0x21000000
#define JPG_ALIGNED_BUF     0x22000000
#define AVI_OUT_ADDR        0x30000000
#define DIAG_ADDR           0x2FF00000

#define WIDTH               640
#define HEIGHT              360
#define FRAME_BYTES         (WIDTH * HEIGHT)
#define MAX_FRAMES          150
#define FPS                 25
#define AVI_HEADER_SIZE     1336

static void put_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}
static void put_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}
static void put_fourcc(uint8_t *p, const char *s) {
    p[0] = (uint8_t)s[0]; p[1] = (uint8_t)s[1]; p[2] = (uint8_t)s[2]; p[3] = (uint8_t)s[3];
}

static uint32_t finalize_avi(uint8_t *base, uint32_t num_frames) {
    uint32_t movi_data_size = num_frames * (8 + FRAME_BYTES);
    uint32_t idx1_size = num_frames * 16;
    uint32_t riff_size = (AVI_HEADER_SIZE - 8) + movi_data_size + 8 + idx1_size;

    for (uint32_t i = 0; i < AVI_HEADER_SIZE; i++) base[i] = 0;

    put_fourcc(base + 0, "RIFF");
    put_le32(base + 4, riff_size);
    put_fourcc(base + 8, "AVI ");

    put_fourcc(base + 12, "LIST");
    put_le32(base + 16, 1296);
    put_fourcc(base + 20, "hdrl");

    put_fourcc(base + 24, "avih");
    put_le32(base + 28, 56);
    put_le32(base + 32, 1000000 / FPS);
    put_le32(base + 36, FRAME_BYTES * FPS);
    put_le32(base + 44, 0x10);
    put_le32(base + 48, num_frames);
    put_le32(base + 56, 1);
    put_le32(base + 60, FRAME_BYTES);
    put_le32(base + 64, WIDTH);
    put_le32(base + 68, HEIGHT);

    put_fourcc(base + 88, "LIST");
    put_le32(base + 92, 1220);
    put_fourcc(base + 96, "strl");

    put_fourcc(base + 100, "strh");
    put_le32(base + 104, 56);
    put_fourcc(base + 108, "vids");
    put_fourcc(base + 112, "DIB ");
    put_le32(base + 128, 1);
    put_le32(base + 132, FPS);
    put_le32(base + 140, num_frames);
    put_le32(base + 144, FRAME_BYTES);
    put_le16(base + 160, WIDTH);
    put_le16(base + 162, HEIGHT);

    put_fourcc(base + 164, "strf");
    put_le32(base + 168, 1064);
    put_le32(base + 172, 40);
    put_le32(base + 176, WIDTH);
    put_le32(base + 180, (uint32_t)(-HEIGHT));
    put_le16(base + 184, 1);
    put_le16(base + 186, 8);
    put_le32(base + 192, FRAME_BYTES);
    put_le32(base + 204, 256);

    for (int i = 0; i < 256; i++) {
        base[212 + i * 4 + 0] = (uint8_t)i;
        base[212 + i * 4 + 1] = (uint8_t)i;
        base[212 + i * 4 + 2] = (uint8_t)i;
        base[212 + i * 4 + 3] = 0;
    }

    put_fourcc(base + 1236, "JUNK");
    put_le32(base + 1240, 80);

    put_fourcc(base + 1324, "LIST");
    put_le32(base + 1328, movi_data_size + 4);
    put_fourcc(base + 1332, "movi");

    uint8_t *idx1 = base + AVI_HEADER_SIZE + movi_data_size;
    put_fourcc(idx1, "idx1");
    put_le32(idx1 + 4, idx1_size);
    uint32_t movi_offset = 4;
    for (uint32_t f = 0; f < num_frames; f++) {
        uint8_t *entry = idx1 + 8 + f * 16;
        put_fourcc(entry + 0, "00db");
        put_le32(entry + 4, 0x10);
        put_le32(entry + 8, movi_offset);
        put_le32(entry + 12, FRAME_BYTES);
        movi_offset += 8 + FRAME_BYTES;
    }

    return riff_size + 8;
}

int main() {
    volatile uint32_t *diag = (volatile uint32_t *)DIAG_ADDR;
    diag[0] = 0x11110001;
    diag[1] = 0;
    diag[2] = 0;
    Xil_DCacheFlushRange(DIAG_ADDR, 64);

    Xil_DCacheInvalidateRange(MJPEG_DDR_ADDR, MJPEG_FILE_SIZE);

    XAxiDma AxiDma;
    XAxiDma_Config *DmaCfg = XAxiDma_LookupConfig(0);
    if (!DmaCfg || XAxiDma_CfgInitialize(&AxiDma, DmaCfg) != XST_SUCCESS) { diag[0] = 0xDEAD0001; while(1); }
    XAxiDma_IntrDisable(&AxiDma, XAXIDMA_IRQ_ALL_MASK, XAXIDMA_DEVICE_TO_DMA);
    XAxiDma_IntrDisable(&AxiDma, XAXIDMA_IRQ_ALL_MASK, XAXIDMA_DMA_TO_DEVICE);

    XSobel_edge SobelIp;
    if (XSobel_edge_Initialize(&SobelIp, 0) != XST_SUCCESS) { diag[0] = 0xDEAD0002; while(1); }

    uint8_t *mjpeg = (uint8_t *)MJPEG_DDR_ADDR;
    uint8_t *frame_in = (uint8_t *)FRAME_IN_ADDR;
    uint8_t *frame_out = (uint8_t *)FRAME_OUT_TMP;
    uint8_t *jpg_aligned = (uint8_t *)JPG_ALIGNED_BUF;
    uint8_t *avi_base = (uint8_t *)AVI_OUT_ADDR;

    uint32_t decoded_frames = 0;
    uint32_t pos = 0;

    while (pos + 4 < MJPEG_FILE_SIZE && decoded_frames < MAX_FRAMES) {
        if (mjpeg[pos] == 0xFF && mjpeg[pos + 1] == 0xD8) {
            uint32_t end = pos + 2;
            while (end + 1 < MJPEG_FILE_SIZE) {
                if (mjpeg[end] == 0xFF && mjpeg[end + 1] == 0xD9) {
                    end += 2;
                    break;
                }
                end++;
            }
            uint32_t jpeg_len = end - pos;
            if (jpeg_len > 100 && jpeg_len < 500000) {
                for (uint32_t b = 0; b < jpeg_len; b++) jpg_aligned[b] = mjpeg[pos + b];

                int w = 0, h = 0, comp = 0;
                uint8_t *gray = stbi_load_from_memory(jpg_aligned, (int)jpeg_len, &w, &h, &comp, 1);
                if (gray && w == WIDTH && h == HEIGHT) {
                    for (uint32_t k = 0; k < FRAME_BYTES; k++) frame_in[k] = gray[k];
                    stbi_image_free(gray);

                    Xil_DCacheFlushRange((UINTPTR)frame_in, FRAME_BYTES);
                    Xil_DCacheInvalidateRange((UINTPTR)frame_out, FRAME_BYTES);

                    XSobel_edge_Set_rows(&SobelIp, HEIGHT);
                    XSobel_edge_Set_cols(&SobelIp, WIDTH);
                    XSobel_edge_Start(&SobelIp);

                    XAxiDma_SimpleTransfer(&AxiDma, (UINTPTR)frame_out, FRAME_BYTES, XAXIDMA_DEVICE_TO_DMA);
                    XAxiDma_SimpleTransfer(&AxiDma, (UINTPTR)frame_in, FRAME_BYTES, XAXIDMA_DMA_TO_DEVICE);

                    while (XAxiDma_Busy(&AxiDma, XAXIDMA_DMA_TO_DEVICE));
                    while (XAxiDma_Busy(&AxiDma, XAXIDMA_DEVICE_TO_DMA));
                    while (!XSobel_edge_IsDone(&SobelIp));

                    Xil_DCacheInvalidateRange((UINTPTR)frame_out, FRAME_BYTES);

                    uint8_t *chunk = avi_base + AVI_HEADER_SIZE + decoded_frames * (8 + FRAME_BYTES);
                    put_fourcc(chunk, "00db");
                    put_le32(chunk + 4, FRAME_BYTES);
                    uint8_t *pixel_dst = chunk + 8;
                    for (uint32_t k = 0; k < FRAME_BYTES; k++) pixel_dst[k] = frame_out[k];

                    decoded_frames++;
                    diag[2] = decoded_frames;
                } else if (gray) {
                    stbi_image_free(gray);
                }
            }
            pos = end;
        } else {
            pos++;
        }
    }

    volatile uint32_t total_avi_bytes = finalize_avi(avi_base, decoded_frames);
    diag[0] = 0x600D0000;
    diag[3] = total_avi_bytes;
    Xil_DCacheFlushRange(DIAG_ADDR, 64);
    Xil_DCacheFlushRange((UINTPTR)avi_base, total_avi_bytes);

    while (1);
    return 0;
}
