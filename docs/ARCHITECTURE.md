# Technical Architecture & Design Specification

## 1. System-Level Memory-to-Memory Dataflow

Traditional embedded video pipelines often rely on filesystem reads/writes (SD card or Linux V4L2/GStreamer overhead) between processing stages, introducing significant latency and CPU overhead. This design implements a **zero-copy bare-metal memory-to-memory architecture** on the **Zynq UltraScale+ MPSoC (`xczu7ev-ffvc1156-2-e`)**:

```text
+-----------------------------------------------------------------------------------+

|                        Processing System (ARM Cortex-A53)                         |
|                                                                                   |
|  [DDR4: Compressed MP4] ---> (minimp4 + h264bsd) ---> [DDR4: Raw Frame Buffer]    |
|                                                                 |                 |
|  [DDR4: Edge Output]    <--- (Cache Invalidate)  <---+          | (Cache Flush)   |
+------------------------------------------------------|----------|-----------------+
                                                       |          v
============================== AXI4 HP0_FPD (64-bit) ==|==========|==================

                                                       |          |
+------------------------------------------------------|----------|-----------------+

|                        Programmable Logic (FPGA Fabric)  |          v                 |
|                                                      |   +-------------+          |
|  +-----------------------+    AXI4-Stream     +------+---|   AXI DMA   |          |
|  |   sobel_edge_0 IP     | <----------------  |          | (MM2S/S2MM) |          |
|  | (2x BRAM Line Buffer) | ---------------->  |          +-------------+          |
|  +-----------------------+    AXI4-Stream     +-----------------------------------+
+-----------------------------------------------------------------------------------+
```

### Cache Coherency Management
Because the ARM Cortex-A53 operates with L1/L2 data caches enabled while `axi_dma_0` reads/writes directly to physical DDR4 over `HP0_FPD` (non-coherent High-Performance port), the bare-metal driver enforces strict cache maintenance:
1. **`Xil_DCacheFlushRange()`** is called on the source frame buffer prior to triggering the `MM2S` DMA transfer so the PL reads updated pixel data.
2. **`Xil_DCacheInvalidateRange()`** is called on the destination buffer after `S2MM` DMA completion so the CPU reads the newly processed Sobel edges rather than stale cache lines.

---

## 2. Vitis HLS Accelerator Microarchitecture (`sobel_edge`)

### Sliding Window & Line Buffer Strategy
Computing a 2D $3 \times 3$ Sobel convolution over a streaming AXI4-Stream (`1 pixel/clock`) requires simultaneous access to three consecutive rows of pixels. Rather than reading each pixel from DDR4 three times, the HLS kernel caches two full rows in on-chip **BRAM_18K** line buffers (`2 BRAMs` utilized) and shifts a $3 \times 3$ register window on every clock cycle:

* **Initiation Interval (`II = 1`):** After filling the initial two-row pipeline latency, the kernel outputs one processed edge pixel per `ap_clk` cycle.
* **Sobel Gradient Kernels:**
  $$G_x = \begin{bmatrix} -1 & 0 & +1 \\ -2 & 0 & +2 \\ -1 & 0 & +1 \end{bmatrix} * I, \quad G_y = \begin{bmatrix} -1 & -2 & -1 \\ 0 & 0 & 0 \\ +1 & +2 & +1 \end{bmatrix} * I$$
* **Gradient Magnitude Approximation:** To avoid expensive hardware square-root (`sqrt`) logic and save DSP slices, magnitude is computed using the $L_1$-norm approximation $|G| = \min(255, |G_x| + |G_y|)$, keeping DSP usage to just **4 slices** (used solely for frame dimension multiplication `rows * cols`).

### AXI4-Lite Control Register Map (`s_axi_CTRL`)
The ARM processor configures frame dimensions and controls execution via memory-mapped registers synthesized by Vitis HLS:

| Offset | Register Name | Access | Description |
| :--- | :--- | :--- | :--- |
| `0x00` | `AP_CTRL` | R/W | Control signals (`bit 0: ap_start`, `bit 1: ap_done`, `bit 2: ap_idle`, `bit 3: ap_ready`) |
| `0x04` | `GIE` | R/W | Global Interrupt Enable |
| `0x08` | `IER` | R/W | IP Interrupt Enable Register (`bit 0: ap_done`, `bit 1: ap_ready`) |
| `0x0C` | `ISR` | R/TOW | IP Interrupt Status Register |
| `0x10` | `rows` | W | Active video frame height in pixels (32-bit integer) |
| `0x18` | `cols` | W | Active video frame width in pixels (32-bit integer) |

---

## 3. Timing & Power Efficiency Summary

* **Timing Closure:** Synthesized with a `10.00 ns` (`100 MHz`) target clock period and achieved a worst-case critical path of **`6.792 ns`** (`~147.2 MHz` $F_{max}$), leaving **`3.208 ns`** of positive slack.
* **Scalability:** Because the core Sobel accelerator consumes less than **0.7% of available LUTs** and **0.32% of BRAMs** on the ZU7EV device, up to **8–16 parallel pixel lanes** (`AXI4-Stream` 64-bit/128-bit vectorization) can be unrolled to support **4K UHD @ 60 FPS** real-time throughput within the same fabric budget.
