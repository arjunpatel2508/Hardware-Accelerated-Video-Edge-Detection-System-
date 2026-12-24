# 🚀 ZCU106 Memory-to-Memory Hardware Video Processing Pipeline

![Platform](https://shields.io)
![Tools](https://shields.io)
![Language](https://shields.io)
![Interface](https://shields.io)

A real-time, memory-to-memory **Sobel Edge Detection** video processing pipeline implemented on the **AMD/Xilinx Zynq UltraScale+ MPSoC (ZCU106)**. Video frames are decoded in DDR memory by the ARM Cortex-A53 Processing System (PS), streamed via **AXI DMA** into a custom **Vitis HLS** hardware accelerator in Programmable Logic (PL), and written back to memory with zero intermediate disk I/O.

---

## 🏗️ System Architecture

![Vivado Block Design](assets/block_diagram.png)

### Dataflow Overview
1. **PS Video Decoding (`ARM Cortex-A53`):** Bare-metal C firmware (`main.c`) parses MP4/H.264 streams in memory using `minimp4` and `h264bsd` decoders.
2. **MM2S DMA Transfer (`AXI DMA`):** Decoded raw frames are pushed from DDR4 memory over the High-Performance (`HP0_FPD`) port into an `AXI4-Stream`.
3. **Hardware Acceleration (`sobel_edge_0` IP):** Custom HLS kernel utilizes on-chip BRAM line buffers to compute 3×3 horizontal ($G_x$) and vertical ($G_y$) Sobel gradients in a pipelined streaming loop.
4. **S2MM DMA Transfer (`AXI DMA`):** Processed edge-detected frames stream back into DDR4 memory for verification and output packaging.

---

## 🎥 Demo Results

| Original Input (`Original_Video1.mp4`) | FPGA Hardware Output (`Output1.mp4`) |
| :---: | :---: |
| <video src="assets/Original_Video1.mp4" width="400" controls></video> | <video src="assets/Output1.mp4" width="400" controls></video> |

*(If videos do not auto-render in your browser, download them directly from the [`assets/`](assets/) folder.)*

---

## 📂 Repository Structure

* **`hls/`** — Vitis HLS C++ source (`sobel.cpp`), configuration (`hls_config.cfg`), and synthesis timing/resource reports (`sobel_edge_csynth.rpt`).
* **`vivado/`** — Top-level HDL wrapper (`design_1_wrapper.v`), hardware handoff platform (`design_123_wrapper.xsa`), and compiled FPGA bitstream (`design_123_wrapper.bit`).
* **`software/`** — Standalone bare-metal C application (`main.c`), linker script (`lscript.ld`), and embedded H.264/MP4 decoders running on `psu_cortexa53_0`.
* **`assets/`** — Vivado block design diagram and input/output demo videos.

---

## 🛠️ Hardware & Software Stack

* **Target Board:** Xilinx Zynq UltraScale+ ZCU106 Evaluation Kit
* **Design Suite:** AMD Vivado & Vitis Unified IDE (2025.2)
* **PS Configuration:** Standalone Bare-Metal on ARM Cortex-A53 (`psu_cortexa53_0`)
* **Key IPs Used:** `zynq_ultra_ps_e`, `axi_dma`, `axi_smc` (SmartConnect), `sobel_edge` (Custom HLS IP)

---

## 🚀 How to Reproduce

1. **Synthesize the HLS IP:** Open `hls/sobel.cpp` in Vitis HLS with `hls_config.cfg` and export the RTL IP (`xilinx_com_hls_sobel_edge_1_0`).
2. **Build Hardware:** Load `vivado/design_123_wrapper.xsa` in Vitis Unified IDE (or recreate the block design using the diagram in `assets/block_diagram.png`).
3. **Compile & Run Firmware:** Create a standalone application targeting `psu_cortexa53_0`, import the files from `software/`, program the FPGA with `design_123_wrapper.bit`, and run `edge_app.elf`.
