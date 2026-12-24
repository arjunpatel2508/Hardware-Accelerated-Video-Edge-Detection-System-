#include "ap_axi_sdata.h"
#include "hls_stream.h"
#include "ap_int.h"

#define MAX_WIDTH 640

typedef ap_axiu<8, 1, 1, 1> axis_t;

void sobel_edge(hls::stream<axis_t>& src, hls::stream<axis_t>& dst, int rows, int cols) {
#pragma HLS INTERFACE axis port=src
#pragma HLS INTERFACE axis port=dst
#pragma HLS INTERFACE s_axilite port=rows bundle=CTRL
#pragma HLS INTERFACE s_axilite port=cols bundle=CTRL
#pragma HLS INTERFACE s_axilite port=return bundle=CTRL

    // Line buffers to store 2 previous rows of 640 pixels
    ap_uint<8> line_buf[2][MAX_WIDTH];
#pragma HLS ARRAY_PARTITION variable=line_buf complete dim=1

    // 3x3 sliding pixel window
    ap_uint<8> win[3][3];
#pragma HLS ARRAY_PARTITION variable=win complete dim=0

    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
#pragma HLS PIPELINE II=1
            axis_t in_pix = src.read();
            ap_uint<8> pix = in_pix.data;

            // Shift sliding window left
            for (int i = 0; i < 3; i++) {
                win[i][0] = win[i][1];
                win[i][1] = win[i][2];
            }

            // Bring in column from line buffers and current pixel
            win[0][2] = line_buf[0][c];
            win[1][2] = line_buf[1][c];
            win[2][2] = pix;

            // Update line buffers
            line_buf[0][c] = line_buf[1][c];
            line_buf[1][c] = pix;

            // Compute 3x3 Sobel Gx and Gy gradients
            ap_uint<8> edge_val = 0;
            if (r >= 2 && c >= 2) {
                int gx = -win[0][0] + win[0][2]
                         -2 * win[1][0] + 2 * win[1][2]
                         -win[2][0] + win[2][2];

                int gy = -win[0][0] - 2 * win[0][1] - win[0][2]
                         +win[2][0] + 2 * win[2][1] + win[2][2];

                int abs_gx = (gx < 0) ? -gx : gx;
                int abs_gy = (gy < 0) ? -gy : gy;
                int sum = abs_gx + abs_gy;

                edge_val = (sum > 255) ? (ap_uint<8>)255 : (ap_uint<8>)sum;
            }

            // Output AXI4-Stream pixel with proper TLAST at end of frame
            axis_t out_pix;
            out_pix.data = edge_val;
            out_pix.keep = in_pix.keep;
            out_pix.strb = in_pix.strb;
            out_pix.user = (r == 0 && c == 0) ? 1 : 0;
            out_pix.last = (r == rows - 1 && c == cols - 1) ? 1 : 0;
            out_pix.id   = in_pix.id;
            out_pix.dest = in_pix.dest;
            dst.write(out_pix);
        }
    }
}
