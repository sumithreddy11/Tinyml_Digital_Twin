#include <stdint.h>
#include <stdio.h>

#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/recording_micro_allocator.h"
#include "tensorflow/lite/schema/schema_generated.h"

// ============================================================
// TinyML Digital Twin telemetry registers
// ============================================================

#define TWIN_STATUS          (*(volatile uint32_t*)0x20000000)
#define TWIN_ALLOC_STATUS    (*(volatile uint32_t*)0x20000004)
#define TWIN_INVOKE_STATUS   (*(volatile uint32_t*)0x20000008)
#define TWIN_INPUT_BYTES     (*(volatile uint32_t*)0x2000000C)
#define TWIN_OUTPUT_VALUE    (*(volatile uint32_t*)0x20000010)
#define TWIN_ERROR_CODE      (*(volatile uint32_t*)0x20000014)
#define TWIN_INVOKE_CYCLES   (*(volatile uint32_t*)0x20000018)
#define TWIN_ALLOC_CYCLES    (*(volatile uint32_t*)0x2000001C)

// ============================================================
// Memory telemetry registers
// ============================================================

#define TWIN_ARENA_SIZE              (*(volatile uint32_t*)0x20000020)
#define TWIN_ARENA_USED              (*(volatile uint32_t*)0x20000024)
#define TWIN_ARENA_FREE              (*(volatile uint32_t*)0x20000028)
#define TWIN_ARENA_PERSISTENT_USED   (*(volatile uint32_t*)0x2000002C)
#define TWIN_ARENA_NONPERSISTENT_USED (*(volatile uint32_t*)0x20000030)
#define TWIN_MEM_VALID               (*(volatile uint32_t*)0x20000034)
#define TWIN_ALLOC_TOTAL_COUNT       (*(volatile uint32_t*)0x20000038)

// Allocation-record telemetry
#define TWIN_EVAL_REQUESTED          (*(volatile uint32_t*)0x2000003C)
#define TWIN_EVAL_USED               (*(volatile uint32_t*)0x20000040)
#define TWIN_EVAL_COUNT              (*(volatile uint32_t*)0x20000044)

#define TWIN_TENSOR_REQUESTED        (*(volatile uint32_t*)0x20000048)
#define TWIN_TENSOR_USED             (*(volatile uint32_t*)0x2000004C)
#define TWIN_TENSOR_COUNT            (*(volatile uint32_t*)0x20000050)

#define TWIN_QUANT_REQUESTED         (*(volatile uint32_t*)0x20000054)
#define TWIN_QUANT_USED              (*(volatile uint32_t*)0x20000058)
#define TWIN_QUANT_COUNT             (*(volatile uint32_t*)0x2000005C)

#define TWIN_PERSISTENT_REQUESTED    (*(volatile uint32_t*)0x20000060)
#define TWIN_PERSISTENT_USED         (*(volatile uint32_t*)0x20000064)
#define TWIN_PERSISTENT_COUNT        (*(volatile uint32_t*)0x20000068)

#define TWIN_NODE_REQUESTED         (*(volatile uint32_t*)0x2000006C)
#define TWIN_NODE_USED              (*(volatile uint32_t*)0x20000070)
#define TWIN_NODE_COUNT             (*(volatile uint32_t*)0x20000074)

// ============================================================
// Cortex-M4 DWT cycle counter
// ============================================================

#define DEMCR       (*(volatile uint32_t*)0xE000EDFC)
#define DWT_CTRL    (*(volatile uint32_t*)0xE0001000)
#define DWT_CYCCNT  (*(volatile uint32_t*)0xE0001004)

// ============================================================
// Status values
// ============================================================

#define TWIN_BOOT            1
#define TWIN_MODEL_OK        2
#define TWIN_INTERPRETER_OK  3
#define TWIN_ALLOCATED       4
#define TWIN_INFERENCE_DONE  5
#define TWIN_ERROR           0xFF

// ============================================================
// Moderate model
// ============================================================

extern const unsigned char large_int8_tflite[];
extern const unsigned int large_int8_tflite_len;

// ============================================================
// Tensor arena
// ============================================================

constexpr int kTensorArenaSize = 96 * 1024;

alignas(16)
static uint8_t tensor_arena[kTensorArenaSize];

// ============================================================
// Digital Twin telemetry variables
// ============================================================

extern "C" {

volatile uint32_t twin_ready        = 0;
volatile uint32_t twin_completed    = 0;
volatile uint32_t twin_error        = 0;
volatile uint32_t twin_input_bytes  = 0;
volatile uint32_t twin_output_bytes = 0;
volatile uint32_t twin_model_bytes  = 0;

}

// ============================================================
// Main
// ============================================================

int main()
{
    // --------------------------------------------------------
    // 1. Firmware boot
    // --------------------------------------------------------

    TWIN_STATUS         = TWIN_BOOT;
    TWIN_ALLOC_STATUS   = 0;
    TWIN_INVOKE_STATUS  = 0;
    TWIN_INPUT_BYTES    = 0;
    TWIN_OUTPUT_VALUE   = 0;
    TWIN_ERROR_CODE     = 0;
    TWIN_INVOKE_CYCLES  = 0;
    TWIN_ALLOC_CYCLES   = 0;

    // Clear memory telemetry.
    TWIN_ARENA_SIZE               = 0;
    TWIN_ARENA_USED               = 0;
    TWIN_ARENA_FREE               = 0;
    TWIN_ARENA_PERSISTENT_USED    = 0;
    TWIN_ARENA_NONPERSISTENT_USED = 0;
    TWIN_MEM_VALID                = 0;
    TWIN_ALLOC_TOTAL_COUNT        = 0;

    TWIN_EVAL_REQUESTED       = 0;
    TWIN_EVAL_USED            = 0;
    TWIN_EVAL_COUNT           = 0;

    TWIN_TENSOR_REQUESTED     = 0;
    TWIN_TENSOR_USED          = 0;
    TWIN_TENSOR_COUNT         = 0;

    TWIN_QUANT_REQUESTED      = 0;
    TWIN_QUANT_USED           = 0;
    TWIN_QUANT_COUNT          = 0;

    TWIN_PERSISTENT_REQUESTED = 0;
    TWIN_PERSISTENT_USED      = 0;
    TWIN_PERSISTENT_COUNT     = 0;

    TWIN_NODE_REQUESTED       = 0;
    TWIN_NODE_USED            = 0;
    TWIN_NODE_COUNT           = 0;

    // --------------------------------------------------------
    // 2. Enable DWT
    // --------------------------------------------------------

    DEMCR |= (1u << 24);

    DWT_CYCCNT = 0;

    DWT_CTRL |= 1u;

    // --------------------------------------------------------
    // 3. Record model size
    // --------------------------------------------------------

    twin_model_bytes = large_int8_tflite_len;

    // --------------------------------------------------------
    // 4. Parse model
    // --------------------------------------------------------

    const tflite::Model* model =
        tflite::GetModel(large_int8_tflite);

    if (model == nullptr)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 10;

        while (1) {}
    }

    // --------------------------------------------------------
    // 5. Check schema
    // --------------------------------------------------------

    if (model->version() != TFLITE_SCHEMA_VERSION)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 11;

        while (1) {}
    }

    TWIN_STATUS = TWIN_MODEL_OK;

    // --------------------------------------------------------
    // 6. Operator resolver
    // --------------------------------------------------------

    tflite::MicroMutableOpResolver<9> resolver;

    if (resolver.AddFullyConnected() != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 20;
        while (1) {}
    }

    if (resolver.AddConv2D() != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 21;
        while (1) {}
    }

    if (resolver.AddReshape() != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 22;
        while (1) {}
    }

    if (resolver.AddSoftmax() != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 23;
        while (1) {}
    }

    if (resolver.AddExpandDims() != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 24;
        while (1) {}
    }

    if (resolver.AddMaxPool2D() != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 25;
        while (1) {}
    }

    if (resolver.AddMean() != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 26;
        while (1) {}
    }

    // Large model also uses MUL and ADD (folded batch-norm scale/shift).
    if (resolver.AddMul() != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 27;
        while (1) {}
    }

    if (resolver.AddAdd() != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 28;
        while (1) {}
    }

    // --------------------------------------------------------
    // 7. Create RecordingMicroAllocator
    // --------------------------------------------------------

    tflite::RecordingMicroAllocator* allocator =
        tflite::RecordingMicroAllocator::Create(
            tensor_arena,
            kTensorArenaSize);

    if (allocator == nullptr)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 70;

        while (1) {}
    }

    // --------------------------------------------------------
    // 8. Create interpreter using recording allocator
    // --------------------------------------------------------

    tflite::MicroInterpreter interpreter(
        model,
        resolver,
        allocator);

    TWIN_STATUS = TWIN_INTERPRETER_OK;

    // --------------------------------------------------------
    // 9. Allocate tensors
    // --------------------------------------------------------

    DWT_CYCCNT = 0;

    TfLiteStatus status =
        interpreter.AllocateTensors();

    TWIN_ALLOC_CYCLES = DWT_CYCCNT;

    if (status != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 30;

        while (1) {}
    }

    // --------------------------------------------------------
    // 10. Capture memory telemetry
    // --------------------------------------------------------

    const tflite::RecordingSingleArenaBufferAllocator*
        memory_allocator =
            allocator->GetSimpleMemoryAllocator();

    if (memory_allocator == nullptr)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 71;

        while (1) {}
    }

    TWIN_ARENA_SIZE =
        kTensorArenaSize;

    TWIN_ARENA_USED =
        memory_allocator->GetUsedBytes();

    if (TWIN_ARENA_USED <= TWIN_ARENA_SIZE)
    {
        TWIN_ARENA_FREE =
            TWIN_ARENA_SIZE - TWIN_ARENA_USED;
    }
    else
    {
        TWIN_ARENA_FREE = 0;
    }

    // --------------------------------------------------------
    // Head / tail memory telemetry
    // --------------------------------------------------------
    //
    // Tail  = persistent allocations
    // Head  = non-persistent / activation memory
    // Total = overall allocator usage
    //

    TWIN_ALLOC_TOTAL_COUNT =
        memory_allocator->GetAllocatedCount();

    TWIN_ARENA_PERSISTENT_USED =
        memory_allocator->GetPersistentUsedBytes();

    TWIN_ARENA_NONPERSISTENT_USED =
        memory_allocator->GetNonPersistentUsedBytes();

    // --------------------------------------------------------
    // 11. Capture allocation records
    // --------------------------------------------------------

    tflite::RecordedAllocation rec;

    rec = allocator->GetRecordedAllocation(
        tflite::RecordedAllocationType::kTfLiteEvalTensorData);

    TWIN_EVAL_REQUESTED = rec.requested_bytes;
    TWIN_EVAL_USED      = rec.used_bytes;
    TWIN_EVAL_COUNT     = rec.count;

    rec = allocator->GetRecordedAllocation(
        tflite::RecordedAllocationType::kPersistentTfLiteTensorData);

    TWIN_TENSOR_REQUESTED = rec.requested_bytes;
    TWIN_TENSOR_USED      = rec.used_bytes;
    TWIN_TENSOR_COUNT     = rec.count;

    rec = allocator->GetRecordedAllocation(
        tflite::RecordedAllocationType::kPersistentTfLiteTensorQuantizationData);

    TWIN_QUANT_REQUESTED = rec.requested_bytes;
    TWIN_QUANT_USED      = rec.used_bytes;
    TWIN_QUANT_COUNT     = rec.count;

    rec = allocator->GetRecordedAllocation(
        tflite::RecordedAllocationType::kPersistentBufferData);

    TWIN_PERSISTENT_REQUESTED = rec.requested_bytes;
    TWIN_PERSISTENT_USED      = rec.used_bytes;
    TWIN_PERSISTENT_COUNT     = rec.count;

    rec = allocator->GetRecordedAllocation(
        tflite::RecordedAllocationType::kNodeAndRegistrationArray);

    TWIN_NODE_REQUESTED = rec.requested_bytes;
    TWIN_NODE_USED      = rec.used_bytes;
    TWIN_NODE_COUNT     = rec.count;

    TWIN_MEM_VALID = 1;

    // --------------------------------------------------------
    // 12. Allocation succeeded
    // --------------------------------------------------------

    TWIN_ALLOC_STATUS = 1;
    TWIN_STATUS = TWIN_ALLOCATED;

    // --------------------------------------------------------
    // 13. Get input tensor
    // --------------------------------------------------------

    TfLiteTensor* input =
        interpreter.input(0);

    if (input == nullptr)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 40;

        while (1) {}
    }

    TWIN_INPUT_BYTES =
        input->bytes;

    // --------------------------------------------------------
    // 14. Fill input
    // --------------------------------------------------------

    for (unsigned int i = 0;
         i < input->bytes;
         ++i)
    {
        input->data.int8[i] = 0;
    }

    // --------------------------------------------------------
    // 15. Invoke model
    // --------------------------------------------------------

    DWT_CYCCNT = 0;

    status =
        interpreter.Invoke();

    TWIN_INVOKE_CYCLES =
        DWT_CYCCNT;

    if (status != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 50;

        while (1) {}
    }

    // --------------------------------------------------------
    // 16. Get output
    // --------------------------------------------------------

    TfLiteTensor* output =
        interpreter.output(0);

    if (output == nullptr)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 60;

        while (1) {}
    }

    volatile int8_t result =
        output->data.int8[0];

    TWIN_OUTPUT_VALUE =
        (uint32_t)(uint8_t)result;

    TWIN_INVOKE_STATUS = 1;

    // --------------------------------------------------------
    // 17. Final state
    // --------------------------------------------------------

    TWIN_STATUS =
        TWIN_INFERENCE_DONE;

    while (1)
    {
    }

    return 0;
}
