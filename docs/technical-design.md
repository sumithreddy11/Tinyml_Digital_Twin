# Technical Design Documentation

[Back to project overview](../README.md)

## 1. System Objective

The project profiles inference workloads rather than training models. An ARM firmware image runs TensorFlow Lite Micro (TFLM) inside Renode, writes measurement and status words into reserved SRAM, and leaves those words available to the host monitor after one inference. Comparing the same metrics across workloads helps identify whether a model is constrained by computation, the tensor arena, or the surrounding firmware memory budget.

The digital twin is a functional virtual platform. It is useful for testing firmware behavior and studying simulated resource trends; it does not independently validate physical hardware performance.

## 2. Virtual Platform and Boot Sequence

The project-specific platform file is [stm32f446re.repl](../platforms/stm32f446re.repl). It declares a Cortex-M4, 512 KiB Flash, 128 KiB SRAM and a DWT peripheral at `0xE0001000` with a configured 180 MHz frequency. The older generic [stm32f4.repl](../firmware/tflm_test/stm32f4.repl) has a different memory capacity and is not interchangeable for resource-budget comparisons.

| Region | Start | End (inclusive) | Capacity |
|---|---:|---:|---:|
| Flash | `0x08000000` | `0x0807FFFF` | 512 KiB |
| SRAM | `0x20000000` | `0x2001FFFF` | 128 KiB |
| Extended telemetry reservation | `0x20000000` | `0x200000FF` | 256 bytes |
| Remaining firmware SRAM (extended layout) | `0x20000100` | `0x2001FFFF` | 130,816 bytes |

The [extended linker script](../firmware/linker.ld) places the vector table and read-only program sections in Flash, initializes `.data` in SRAM from its Flash load image, and allocates `.bss` and the optional `.stack_watermark` section in SRAM. The initial stack pointer is `_estack` at `0x20020000`.

The [startup assembly](../firmware/startup.s) copies initialized data, zeros BSS and calls `main()`. The [test startup](../firmware/tflm_test/startup.s) additionally enables the FPU through CPACR. Choose startup and compiler/runtime ABI consistently; enabling the FPU alone does not set the compilation ABI.

**Memory-layout requirement:** [the earlier test linker script](../firmware/tflm_test/linker.ld) starts application SRAM at `0x20000024`. The basic eight-word telemetry block fits within that reservation, but the extended variants write through `0x20000074` or `0x20000084`. Reusing the earlier script for an extended variant risks overwriting application data. The 256-byte extended reservation accommodates both layouts. The linker map must also be inspected for stack/heap collisions; the source does not establish a verified stack high-water mark.

## 3. Model and Interpreter

The checked-in [small_int8.tflite](../models/small_int8.tflite) is 5,616 bytes. The byte array in [model_data.cc](../firmware/tflm_test/model_data.cc) has the same length, and its FlatBuffer metadata describes:

| Field | Value |
|---|---|
| Schema version | 3 |
| Subgraphs | 1 |
| Tensors | 21 |
| Operators in the graph | 10 |
| Input type and shape | INT8, `[1, 128, 6]` |
| Output type and shape | INT8, `[1, 6]` |
| Input storage | 768 bytes |
| Output storage | 6 bytes |

The small and moderate firmware register FullyConnected, Conv2D, Reshape, Softmax, ExpandDims, MaxPool2D and Mean. The large variant additionally registers Mul and Add. Registration success is checked before inference; the registered set is not a per-layer benchmark.

Every application declares a static 96 KiB arena aligned to 16 bytes. The basic small variant uses `MicroInterpreter`; the instrumented small variant uses `RecordingMicroInterpreter`; moderate/large variants explicitly create a `RecordingMicroAllocator` and pass it to `MicroInterpreter`.

```mermaid
flowchart TB
    BOOT["1 · BOOT"]
    MODEL["2 · MODEL_OK"]
    INTERP["3 · INTERPRETER_OK"]
    ALLOC["4 · ALLOCATED"]
    DONE["5 · INFERENCE_DONE"]
    ERROR["255 · ERROR"]

    BOOT -->|"Parse and schema check"| MODEL
    MODEL -->|"Register operators + create interpreter"| INTERP
    INTERP -->|"AllocateTensors + optional memory capture"| ALLOC
    ALLOC -->|"Fill input + Invoke + read output"| DONE
    BOOT -.-> ERROR
    MODEL -.-> ERROR
    INTERP -.-> ERROR
    ALLOC -.-> ERROR

    classDef ok fill:#dcfce7,stroke:#16a34a,color:#14532d
    classDef err fill:#fee2e2,stroke:#dc2626,color:#7f1d1d
    class DONE ok
    class ERROR err
```

A successful invocation stores only the first output element's raw byte, zero-extended to a 32-bit unsigned word. If interpreted as signed INT8, a raw value of 255 represents -1, for example. It is not a predicted class, argmax, dequantized probability, or accuracy score.

## 4. Telemetry Register Interface

The term *register* refers to a software-defined volatile 32-bit SRAM word, not a physical STM32 peripheral register. All variants share the following addresses.

| Address | Name | Meaning |
|---|---|---|
| `0x20000000` | TWIN_STATUS | Firmware state |
| `0x20000004` | TWIN_ALLOC_STATUS | 1 after successful allocation stage |
| `0x20000008` | TWIN_INVOKE_STATUS | 1 after successful inference and output read |
| `0x2000000C` | TWIN_INPUT_BYTES | Input tensor storage size |
| `0x20000010` | TWIN_OUTPUT_VALUE | First raw INT8 output byte |
| `0x20000014` | TWIN_ERROR_CODE | 0 on success; diagnostic code on failure |
| `0x20000018` | TWIN_INVOKE_CYCLES | DWT count for Invoke |
| `0x2000001C` | TWIN_ALLOC_CYCLES | DWT count for AllocateTensors |

### Error codes

| Code | Failure |
|---:|---|
| 10 | Null model pointer |
| 11 | Schema version mismatch |
| 20–26 | Operator registration failure in listed order: FullyConnected, Conv2D, Reshape, Softmax, ExpandDims, MaxPool2D, Mean |
| 27–28 | Mul or Add registration failure (large variant) |
| 30 | Tensor allocation failed |
| 40 | Missing input tensor |
| 50 | Inference failed |
| 60 | Missing output tensor |
| 70 | Recording allocator creation failed (moderate/large) |
| 71 | Underlying recording memory allocator unavailable (moderate/large) |

The firmware enters an infinite loop on error or after success, so the host can inspect the last reported state. Error 10 is a null-pointer check, not full FlatBuffer validation.

### Extended memory telemetry

The basic small test does not publish this block. The three instrumented entry points publish the common memory fields below after tensor allocation.

| Address | Field | Unit |
|---|---|---|
| `0x20000020` | Arena size | bytes |
| `0x20000024` | Arena used | bytes |
| `0x20000028` | Arena free | bytes |
| `0x2000002C` | Persistent (tail) used | bytes |
| `0x20000030` | Non-persistent (head/buffer) used | bytes |
| `0x20000034` | Memory valid | flag (1 = captured) |
| `0x20000038` | Allocation count | count (variant-dependent) |

`firmware/main.cc` sums counts across six recorded categories for the allocation-count field. Moderate/large use the underlying arena allocator's `GetAllocatedCount()` instead. Do not assume the counts are directly comparable.

The per-category layout differs across implementations. Each row contains three words at the listed start address, at offsets +0 (requested bytes), +4 (used bytes), and +8 (allocation count).

| Allocation category | Instrumented small start | Moderate / large start |
|---|---|---|
| Eval tensor data | `0x20000040` | `0x2000003C` |
| Persistent tensor data | `0x2000004C` | `0x20000048` |
| Tensor quantization data | `0x20000058` | `0x20000054` |
| Persistent buffers | `0x20000064` | `0x20000060` |
| Node and registration array | `0x20000070` | `0x2000006C` |
| Operator data | `0x2000007C` | Not reported separately |

The [large Renode readout](../firmware/tflm_test/run_large_tflm.resc) follows the moderate/large layout. Reading an instrumented small build with that layout produces mismatched allocation categories.

## 5. Cycle Profiling

The Cortex-M4 Data Watchpoint and Trace (DWT) cycle counter is enabled by setting DEMCR.TRCENA (bit 24) and DWT_CTRL.CYCCNTENA (bit 0).

| Register | Address | Purpose |
|---|---|---|
| DEMCR | `0xE000EDFC` | Enable trace facilities |
| DWT_CTRL | `0xE0001000` | Enable cycle counting |
| DWT_CYCCNT | `0xE0001004` | 32-bit counter |

Immediately before each measured API call, firmware resets CYCCNT to zero; immediately after return it reads the counter into the appropriate telemetry word. The allocation measurement excludes interpreter construction, and the inference measurement excludes input initialization and output extraction.

For an assumed counter frequency of 180 MHz:

```text
Estimated time (seconds) = measured DWT cycles / 180,000,000
Estimated time (ms)      = measured DWT cycles / 180,000
```

This conversion describes configured simulated time, not measured physical latency. Renode's DWT is modeled using virtual time; the large-run script sets `cpu PerformanceInMips 180` to align simulated throughput with the configured counter frequency. The monitor's `cpu ExecutedInstructions` reports instructions since boot, not inference-only cycles. A 32-bit counter can wrap, so unusually long measurements need overflow handling before interpretation.

## 6. Tensor Arena and Bottleneck Analysis

The 96 KiB tensor arena provides 98,304 bytes for runtime-managed tensors and metadata. Conceptually, persistent objects occupy the tail of the arena, and non-persistent activation and working buffers occupy the head/buffer region. The recording allocator exposes the bytes used by each portion and distinguishes requested bytes from bytes actually consumed, including allocator overhead/alignment.

```text
Arena free (bytes)           = arena size - arena used
Arena utilization (%)        = 100 × arena used / arena size
Allocation overhead (bytes)  = recorded used - recorded requested
```

Apply these calculations to a valid, compatible recording. The moderate/large firmware clamps the free value to zero if reported use exceeds the configured size; treat such a reading as an inconsistency to investigate.

The arena alone reserves 96/128 = 75% of the modeled MCU SRAM. Under the extended linker layout, 130,816 − 98,304 = 32,512 bytes remain for other sections and runtime needs before accounting for other allocations. This is a static budget calculation, not measured free RAM.

| Observation | Interpretation / next check |
|---|---|
| Allocation fails (error 30) | Inspect missing operators, model compatibility and tensor-arena capacity; do not infer an out-of-memory failure from this code alone. |
| Low arena headroom | Reduce model activation footprint or inspect persistent metadata allocations before resizing the arena. |
| Inference cycles dominate | Investigate operator mix and kernel implementation; the aggregate timing does not identify an individual slow operator. |
| High used-minus-requested bytes | Inspect recording categories and alignment overhead. |
| ELF/data/stack exceed SRAM budget | Inspect linker map and runtime stack/heap needs separately from tensor-arena statistics. |

Memory telemetry is a snapshot following `AllocateTensors()`, not a measured peak over all inference phases. The allocator instrumentation itself introduces overhead, so compare builds with equivalent instrumentation.

## 7. Reproduction and Validation Checklist

The current checkout is a research source snapshot. Follow the [build and simulation instructions](../README.md#build-and-simulation-instructions) after assembling the external TFLM dependency and a working cross-build for the chosen entry point. Keep the platform and linker layout consistent and replace Windows-specific paths in Renode scripts as needed.

Once the firmware ELF is available:

1. Confirm its sections, memory map and model symbol match the intended workload.
2. Use the project-specific STM32F446RE platform; keep DWT frequency and CPU throughput identical for comparisons.
3. Start a fresh Renode machine and run long enough for inference to finish.
4. Read final status, allocation status, invoke status and error code. A successful run must report 5, 1, 1 and 0 respectively.
5. For the small model, check the input byte count against the expected 768 bytes.
6. Read the two DWT counters; investigate zero or implausible counts rather than treating them as a benchmark.
7. For instrumented firmware, verify memory-valid is 1 and check `used <= size` and `free = size - used`. Decode allocation records using the correct variant layout.
8. Record model identity, toolchain/TFLM revision, optimization flags, Renode version, CPU throughput, virtual run duration and telemetry for each run.

Suggested experiment record (fill with actual readings):

| Workload | Model bytes | Arena used / free (bytes) | Allocation cycles | Inference cycles | Status |
|---|---:|---|---:|---:|---|
| Small | 5,616 (tracked file) | Not measured | Not measured | Not measured | Not rerun |
| Moderate | Model not tracked | Not measured | Not measured | Not measured | Not rerun |
| Large | Model not tracked | Not measured | Not measured | Not measured | Not rerun |

The older baseline and Python profiler scripts expect READY/COMPLETED handshake semantics and local Windows paths. They are retained as development history and do not implement the current status-enum protocol. Use the current telemetry words directly instead.

## 8. Validation Boundaries and Next Steps

- Restore a pinned, reproducible TFLM build configuration and the missing moderate/large model artifacts.
- Use the extended memory reservation for all instrumented experiments; verify the linker map and ABI.
- Collect actual Renode traces and comparative measurements under a common configuration.
- Measure physical-board latency and total memory requirements independently, with repeated runs and real inputs where relevant.
- No classification-accuracy, power-consumption or physical cycle-accuracy claim is established by the checked-in source.
