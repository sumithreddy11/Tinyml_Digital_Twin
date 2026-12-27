# TinyML Digital Twin — Resource Profiling and Bottleneck Analysis

![Embedded C++](https://img.shields.io/badge/Language-Embedded_C%2B%2B-blue)
![STM32F446RE](https://img.shields.io/badge/MCU-STM32F446RE-orange)
![ARM Cortex-M4](https://img.shields.io/badge/Architecture-ARM_Cortex--M4-red)
![TFLite Micro](https://img.shields.io/badge/Inference-TensorFlow_Lite_Micro-green)
![Renode](https://img.shields.io/badge/Platform-Renode-purple)
![INT8](https://img.shields.io/badge/Model-INT8-teal)

## Overview

An embedded systems research project that uses a Renode-based digital twin of the STM32F446RE to investigate the resource requirements of TinyML inference. Bare-metal firmware runs quantized TensorFlow Lite Micro (TFLM) workloads and exposes execution status, allocation time, inference time and, in instrumented variants, tensor-arena consumption through a reserved SRAM telemetry region.

The objective is to identify memory and compute bottlenecks before deploying a model to a resource-constrained microcontroller, rather than to train a model or evaluate classification accuracy.

## System Architecture

The model is embedded into the firmware at build time. Renode executes the resulting ARM ELF against a virtual STM32F446RE. The firmware publishes profiling measurements to memory, and the Renode monitor reads them through the system bus.

```mermaid
flowchart TB
    MODEL["INT8 TFLite model"]
    DATA["Embedded model array<br/>model_data.cc"]
    BUILD["ARM cross-compiler + TFLM<br/>Startup and linker script"]
    ELF["Firmware ELF"]

    subgraph TWIN["Renode · STM32F446RE digital twin"]
        direction TB
        CPU["ARM Cortex-M4<br/>512 KiB Flash · 128 KiB SRAM"]
        APP["Bare-metal C++ application<br/>Schema check + operator resolver"]
        ALLOC["AllocateTensors()<br/>96 KiB tensor arena"]
        INVOKE["Invoke()<br/>Zero-filled INT8 input"]
        DWT["DWT cycle counter<br/>Allocation and inference"]
        REC["Recording allocator<br/>Arena and allocation statistics"]
        MEM["SRAM telemetry<br/>Status · cycles · memory · output"]

        CPU --> APP --> ALLOC --> INVOKE --> MEM
        ALLOC -. allocation telemetry .-> REC
        ALLOC -. timing .-> DWT
        INVOKE -. timing .-> DWT
        REC --> MEM
        DWT --> MEM
    end

    MON["Renode monitor<br/>System-bus reads"]
    ANALYSIS["Resource analysis<br/>Memory pressure · compute cost"]

    MODEL --> DATA --> BUILD --> ELF --> CPU
    MEM ==>|"ReadDoubleWord"| MON --> ANALYSIS

    classDef input fill:#f1f5f9,stroke:#64748b,color:#0f172a
    classDef logic fill:#e0f2fe,stroke:#0284c7,color:#0c4a6e
    classDef timing fill:#fef3c7,stroke:#d97706,color:#78350f
    classDef output fill:#dcfce7,stroke:#16a34a,color:#14532d
    class MODEL,DATA,BUILD,ELF input
    class CPU,APP,ALLOC,INVOKE logic
    class DWT,REC timing
    class MEM,MON,ANALYSIS output
```

**Data path:** solid arrows represent model preparation, execution and reported telemetry. Dashed arrows show the timing and allocator instrumentation. The recording-allocator path is present in the instrumented variants; the basic small-model test reports status and timing only.

## Key Features

- Bare-metal ARM Cortex-M4 firmware using Embedded C++ and assembly startup code.
- Renode virtual platform configured for STM32F446RE memory capacity and a DWT peripheral.
- TensorFlow Lite Micro operator registration, tensor allocation and INT8 inference.
- Separate cycle-counter readings for `AllocateTensors()` and `Invoke()`.
- Fixed-size, 16-byte-aligned tensor arena with persistent and non-persistent allocation profiling.
- Memory telemetry with per-category requested bytes, used bytes and allocation counts.
- Small, moderate and large workload firmware variants for comparative profiling.
- Memory-mapped status/error reporting and a Renode monitor script for collecting measurements.

## Hardware and Development Environment

| Component | Specification |
|---|---|
| Target MCU | STM32F446RE |
| Processor | ARM Cortex-M4 |
| Simulated Flash | 512 KiB (`0x08000000`) |
| Simulated SRAM | 128 KiB (`0x20000000`) |
| Tensor arena | 96 KiB (98,304 bytes) |
| Inference runtime | TensorFlow Lite Micro |
| Model format | Quantized INT8 TFLite FlatBuffer |
| Profiling | DWT CYCCNT + recording allocator |
| Simulation | Renode |
| Language / toolchain | C++, C, ARM Thumb assembly / GNU Arm Embedded toolchain |
| Host scripting | Renode monitor and embedded Python scripts |

## Repository Structure

```text
Tinyml_Digital_Twin/
├── firmware/
│   ├── main.cc                     # Instrumented small-model firmware
│   ├── startup.s                   # Reset and memory initialization
│   ├── linker.ld                   # Flash/SRAM and telemetry reservation
│   ├── syscalls.c                   # Bare-metal library stubs
│   ├── Makefile                     # Legacy baseline build
│   └── tflm_test/
│       ├── main.cc                  # Basic small-model inference / timing
│       ├── model_data.cc            # Embedded small INT8 model
│       ├── moderate_main_FINAL.cc   # Moderate-model profiling variant
│       ├── large_main.cc            # Large-model profiling variant
│       ├── startup.s                # Startup with FPU enable
│       ├── linker.ld                # Earlier telemetry memory layout
│       └── run_large_tflm.resc      # Large-workload Renode run/readout
├── models/
│   └── small_int8.tflite             # Tracked quantized model
├── platforms/
│   └── stm32f446re.repl             # Virtual MCU definition
├── renode/                          # Baseline and profiling experiments
├── model_inspector.cc               # Host-side FlatBuffer inspection
└── docs/
    └── technical-design.md         # Implementation and profiling details
```

## Firmware Workflow

1. Reset the MCU, initialize SRAM and enter the C++ application.
2. Initialize telemetry and enable the DWT cycle counter.
3. Parse the embedded TFLite FlatBuffer and check its schema version.
4. Register the required TFLM operators and construct the interpreter.
5. Allocate tensors, recording the allocation-cycle count.
6. For instrumented variants, capture arena usage and allocator statistics.
7. Fill the input tensor with zero-valued INT8 elements.
8. Run inference once and record its cycle count and first output byte.
9. Publish the completion or error status and remain in an idle loop for inspection.

## Workload Configuration

| Workload | Firmware | Arena | Availability |
|---|---|---:|---|
| Small (basic) | [tflm_test/main.cc](firmware/tflm_test/main.cc) | 96 KiB | Model tracked; timing/status |
| Small (instrumented) | [main.cc](firmware/main.cc) | 96 KiB | Model tracked; timing and memory |
| Moderate | [moderate_main_FINAL.cc](firmware/tflm_test/moderate_main_FINAL.cc) | 96 KiB | Firmware tracked; model array required |
| Large | [large_main.cc](firmware/tflm_test/large_main.cc) | 96 KiB | Firmware and run script tracked; model array required |

The small model is 5,616 bytes, with INT8 input shape `[1, 128, 6]` (768 elements) and output shape `[1, 6]`. A single zero-filled input is a repeatable inference smoke test, not an accuracy benchmark.

## Profiling Metrics and Validation

| Metric | Source | Interpretation |
|---|---|---|
| Allocation cycles | `0x2000001C` | DWT count during tensor allocation |
| Inference cycles | `0x20000018` | DWT count during one invocation |
| Arena size / used / free | `0x20000020–0x20000028` | Capacity and remaining arena space |
| Persistent / non-persistent | `0x2000002C–0x20000030` | Runtime metadata versus non-persistent buffer use |
| Memory valid | `0x20000034` | 1 after instrumented memory telemetry is captured |
| Final status | `0x20000000` | 5 = inference done; 255 = error |

**Expected successful readout:** `TWIN_STATUS = 5`, `TWIN_ALLOC_STATUS = 1`, `TWIN_INVOKE_STATUS = 1`, and `TWIN_ERROR_CODE = 0`. In an instrumented build, memory telemetry must also be valid. The arena metrics are not total MCU RAM usage.

The repository contains source code, the small model and generated diagnostic artifacts, but no verified benchmark table or target-board measurements. The expected readout above is a validation criterion derived from the code, not a newly measured result. Timing values from Renode are simulated and should not be presented as physical MCU benchmarks.

## Build and Simulation Instructions

### Prerequisites

- GNU Arm Embedded cross-toolchain (`arm-none-eabi-gcc`, `arm-none-eabi-g++`, binutils).
- Compatible TensorFlow Lite Micro source, headers, dependencies and Cortex-M4 build/library.
- Renode with Cortex-M4 and DWT support.
- A matching embedded model array for the selected workload.

Clone the repository:

```bash
git clone https://github.com/sumithreddy11/Tinyml_Digital_Twin.git
cd Tinyml_Digital_Twin
```

### Building the Firmware

1. Select **one** application entry point from the workload table. Do not compile multiple files defining `main()` together.
2. Link the corresponding model array, TFLM runtime, startup assembly, appropriate syscall stubs and linker script.
3. Use the STM32F446RE Flash/SRAM limits; for a recording-allocator build reserve the first 256 SRAM bytes as in `firmware/linker.ld`. Check the map file for arena, data, stack and heap placement.
4. Generate an ARM ELF and inspect its sections with `arm-none-eabi-size`. Use consistent Cortex-M4/Thumb/FPU ABI options across the application and runtime.

**Current build status:** this is a source-level reconstruction guide, not a tested one-command build. The tracked legacy Makefile references `main.c`, which is absent, and does not link TFLM. The local TFLM tree and compiled ELFs are ignored. A compatible TFLM revision, complete build configuration, and the moderate/large model arrays are required to reproduce those experiments.

### Running the Simulation

Once a matching ELF has been built, launch Renode and enter the following in a fresh monitor session (replace the paths with absolute paths to your checkout and built ELF):

```text
mach create "stm32f446re"
machine LoadPlatformDescription @/absolute/path/Tinyml_Digital_Twin/platforms/stm32f446re.repl
sysbus LoadELF @/absolute/path/to/firmware.elf
cpu PerformanceInMips 180
emulation RunFor "4"
sysbus ReadDoubleWord 0x20000000
sysbus ReadDoubleWord 0x20000004
sysbus ReadDoubleWord 0x20000008
sysbus ReadDoubleWord 0x20000014
sysbus ReadDoubleWord 0x20000018
sysbus ReadDoubleWord 0x2000001C
```

Use Windows drive-qualified paths on Windows. Increase the virtual run duration if the selected workload is still running; inspect the error code if it reports `0xFF`. For an instrumented build, read the memory registers after `TWIN_MEM_VALID` becomes 1.

The existing [large-workload script](firmware/tflm_test/run_large_tflm.resc) also reads detailed memory telemetry. Its fixed Windows paths must be adjusted for your local layout; it requires the missing large-model ELF. It assumes the moderate/large register layout, not the instrumented small-model allocation-record offsets.

## Technical Documentation

Detailed register-level instrumentation, tensor-arena memory accounting, cycle calculations, firmware variants, and a validation checklist are available in the [Technical Design Documentation](docs/technical-design.md).

## Known Limitations

- Renode timing depends on modeled virtual time and configured instruction throughput; the implementation is not a cycle-accurate or energy/power model of physical silicon.
- No complete reproducible TFLM build or pinned toolchain revision is checked in.
- The moderate/large variants require model arrays that are not currently tracked.
- The earlier `firmware/tflm_test/linker.ld` reserves only 36 bytes; this is insufficient for the extended profiling registers. Use a matching memory layout before running those variants.
- Memory records are collected after allocation, not continuously during inference. This project does not measure total SRAM peak, stack high-water mark, or per-operator latency.
- Legacy READY/COMPLETED scripts use a different handshake; they should not be used to control the current status-enum firmware.
- No physical-board validation, classification accuracy, or measured comparative results are included in the current repository.
