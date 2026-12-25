# ZCU106 Memory-to-Memory Hardware Video Processing Pipeline

| **Target Hardware** | **Design Suite** | **Languages** | **Bus Architecture** |
| :--- | :--- | :--- | :--- |
| Xilinx ZCU106 (Zynq UltraScale+) | Vivado & Vitis HLS 2025.2 | C / C++ / Verilog | AXI4-Stream & AXI DMA |

> **Executive Summary:** A real-time, memory-to-memory **Sobel Edge Detection** video processing pipeline implemented on the **AMD/Xilinx Zynq UltraScale+ MPSoC (ZCU106)**. Video frames are decoded in DDR4 memory by the ARM Cortex-A53 Processing System (PS), streamed via **AXI DMA** into a custom **Vitis HLS** hardware accelerator in Programmable Logic (PL), and written back to memory with zero intermediate disk I/O.

---

## ◈ 1. System Architecture

![Vivado Block Design](assets/block_diagram.png)
> **Deep Dive:** For cache coherency details, BRAM line-buffer microarchitecture, and the AXI4-Lite register map, see [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

### Hardware Dataflow Pipeline

```mermaid
graph LR
    A[DDR4 Memory<br/>H.264 / MP4 Frame] -->|ARM Cortex-A53<br/>h264bsd Decode| B[DDR4 Raw Frame Buffer]
    B -->|HP0_FPD<br/>MM2S DMA| C[AXI DMA Engine]
    C -->|AXI4-Stream<br/>8-bit Pixel Stream| D[sobel_edge_0 IP<br/>3x3 BRAM Line Buffer]
    D -->|AXI4-Stream<br/>Edge Gradient| C
    C -->|HP0_FPD<br/>S2MM DMA| E[DDR4 Output Buffer]
```

* **Stage 1 — PS Video Decoding (`ARM Cortex-A53`):** Bare-metal C firmware (`main.c`) parses MP4/H.264 streams in memory using `minimp4` and `h264bsd` decoders.
* **Stage 2 — MM2S DMA Transfer (`AXI DMA`):** Decoded raw frames are pushed from DDR4 memory over the High-Performance (`HP0_FPD`) port into an `AXI4-Stream`.
* **Stage 3 — Hardware Acceleration (`sobel_edge_0` IP):** Custom HLS kernel utilizes on-chip BRAM line buffers to compute 3×3 horizontal ($G_x$) and vertical ($G_y$) Sobel gradients in a pipelined streaming loop.
* **Stage 4 — S2MM DMA Transfer (`AXI DMA`):** Processed edge-detected frames stream back into DDR4 memory for verification and output packaging.

---

## ◈ 2. FPGA Synthesis & Resource Utilization

Synthesized for **Xilinx Zynq UltraScale+ (`xczu7ev-ffvc1156-2-e`)** in Vitis HLS 2025.2:

| Metric / Resource | Used | Available | Utilization / Status |
| :--- | :--- | :--- | :--- |
| **Clock Period (`ap_clk`)** | **6.792 ns** (~147.2 MHz max) | 10.00 ns (100 MHz target) | **✓ Timing Met** (`2.70 ns` uncertainty) |
| **Loop Architecture** | Pipelined (`loop pipeline stp`) | Dynamic frame dimensions | Streaming (`AXI4-Stream` + `AXI4-Lite` CTRL) |
| **BRAM_18K** | **2** | 624 | **0.32%** (Line buffers) |
| **DSP** | **4** | 1,728 | **0.23%** |
| **Flip-Flops (FF)** | **648** | 460,800 | **0.14%** |
| **Look-Up Tables (LUT)** | **1,540** | 230,400 | **0.67%** |
| **URAM** | **0** | 96 | **0.00%** |

---

## ◈ 3. Hardware Verification & Demo Results

| Original Input (`Original_Video1.mp4`) | FPGA Sobel Output (`Output1.mp4`) |
| :---: | :---: |
| ![Original Input Video](assets/demo_input.gif) | ![FPGA Sobel Edge Output](assets/demo_output.gif) |
| **Full Resolution MP4:** [`assets/Original_Video1.mp4`](assets/Original_Video1.mp4) | **Full Resolution MP4:** [`assets/Output1.mp4`](assets/Output1.mp4) |

---

## ◈ 4. Repository Structure

* **`docs/`** — Technical architecture specification (`ARCHITECTURE.md`), cache coherency notes, and AXI4-Lite register map.
* **`hls/`** — Vitis HLS C++ source (`sobel.cpp`), configuration (`hls_config.cfg`), and synthesis timing/resource reports (`sobel_edge_csynth.rpt`).
* **`vivado/`** — Block design Tcl script (`design_1.tcl`), top-level HDL wrapper (`design_1_wrapper.v`), hardware handoff platform (`design_123_wrapper.xsa`), and compiled FPGA bitstream (`design_123_wrapper.bit`).
* **`software/`** — Standalone bare-metal C application (`main.c`), linker script (`lscript.ld`), and embedded H.264/MP4 decoders running on `psu_cortexa53_0`.
* **`assets/`** — Vivado block design diagram, GIF previews, and input/output demo videos.

---

## ◈ 5. Hardware & Software Stack

* **Target Board:** Xilinx Zynq UltraScale+ ZCU106 Evaluation Kit
* **Design Suite:** AMD Vivado & Vitis Unified IDE (2025.2)
* **PS Configuration:** Standalone Bare-Metal on ARM Cortex-A53 (`psu_cortexa53_0`)
* **Key IPs Used:** `zynq_ultra_ps_e`, `axi_dma`, `axi_smc` (SmartConnect), `sobel_edge` (Custom HLS IP)

---

## ◈ 6. Build & Execution Guide

1. **Synthesize the HLS IP:** Open `hls/sobel.cpp` in Vitis HLS with `hls_config.cfg` and export the RTL IP (`xilinx_com_hls_sobel_edge_1_0`).
2. **Build Hardware:** Source `vivado/design_1.tcl` in Vivado (or load `vivado/design_123_wrapper.xsa` directly in Vitis Unified IDE).
3. **Compile & Run Firmware:** Create a standalone application targeting `psu_cortexa53_0`, import the files from `software/`, program the FPGA with `design_123_wrapper.bit`, and run `edge_app.elf`.
