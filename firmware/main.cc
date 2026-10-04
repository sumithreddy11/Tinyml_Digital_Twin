#include <stdint.h>
#include <stdio.h>

#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/recording_micro_interpreter.h"
#include "tensorflow/lite/micro/recording_micro_allocator.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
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
#define TWIN_INVOKE_CYCLES   (*(volatile uint32_t*)0x20000018)  // DWT cycles: Invoke() only
#define TWIN_ALLOC_CYCLES    (*(volatile uint32_t*)0x2000001C)  // DWT cycles: AllocateTensors() only

// ---- Memory telemetry (valid once TWIN_MEM_VALID == 1, i.e. after AllocateTensors) ----
#define TWIN_REG(off)             (*(volatile uint32_t*)(0x20000000u + (off)))
#define TWIN_ARENA_SIZE           TWIN_REG(0x20)  // configured tensor arena size (bytes)
#define TWIN_ARENA_USED           TWIN_REG(0x24)  // arena bytes used (head + tail)
#define TWIN_ARENA_FREE           TWIN_REG(0x28)  // arena size - used
#define TWIN_ARENA_PERSISTENT     TWIN_REG(0x2C)  // persistent (tail) bytes used
#define TWIN_ARENA_NONPERSISTENT  TWIN_REG(0x30)  // non-persistent (head) bytes used
#define TWIN_MEM_VALID            TWIN_REG(0x34)  // 1 = memory telemetry captured
#define TWIN_ALLOC_TOTAL_COUNT    TWIN_REG(0x38)  // total allocations recorded by allocator
// Per allocation type, 3 words each starting at 0x40: requested, used, count
//   type 0 EvalTensorData | 1 PersistentTfLiteTensor | 2 TensorQuantization
//   type 3 PersistentBuffer | 4 NodeAndRegistration  | 5 OpData
#define TWIN_ALLOC_REC(type, field)  TWIN_REG(0x40u + (type) * 12u + (field) * 4u)

// Cortex-M4 DWT cycle counter
#define DEMCR       (*(volatile uint32_t*)0xE000EDFC)
#define DWT_CTRL    (*(volatile uint32_t*)0xE0001000)
#define DWT_CYCCNT  (*(volatile uint32_t*)0xE0001004)

// Status values
#define TWIN_BOOT            1
#define TWIN_MODEL_OK        2
#define TWIN_INTERPRETER_OK  3
#define TWIN_ALLOCATED       4
#define TWIN_INFERENCE_DONE  5
#define TWIN_ERROR           0xFF

extern const unsigned char small_int8_tflite[];
extern const unsigned int small_int8_tflite_len;

// ============================================================
// Tensor arena
// ============================================================

constexpr int kTensorArenaSize = 96 * 1024;  // RecordingMicroAllocator needs ~1 KB headroom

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

    TWIN_STATUS        = TWIN_BOOT;
    TWIN_ALLOC_STATUS  = 0;
    TWIN_INVOKE_STATUS = 0;
    TWIN_INPUT_BYTES   = 0;
    TWIN_OUTPUT_VALUE  = 0;
    TWIN_ERROR_CODE    = 0;
    TWIN_INVOKE_CYCLES = 0;
    TWIN_ALLOC_CYCLES  = 0;
    for (uint32_t off = 0x20; off < 0x88; off += 4) TWIN_REG(off) = 0;

    DEMCR      |= (1u << 24);   // TRCENA
    DWT_CYCCNT  = 0;
    DWT_CTRL   |= 1u;           // CYCCNTENA

    // --------------------------------------------------------
    // 2. Record model size
    // --------------------------------------------------------

    twin_model_bytes = small_int8_tflite_len;

    // --------------------------------------------------------
    // 3. Parse model
    // --------------------------------------------------------

    const tflite::Model* model =
        tflite::GetModel(small_int8_tflite);

    if (model == nullptr)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 10;

        while (1) {}
    }

    // --------------------------------------------------------
    // 4. Check schema
    // --------------------------------------------------------

    if (model->version() != TFLITE_SCHEMA_VERSION)
    {
        TWIN_STATUS = TWIN_ERROR;

        // Error 11 = schema mismatch.
        // Store actual schema version separately.
        TWIN_ERROR_CODE = 11;

        while (1) {}
    }

    TWIN_STATUS = TWIN_MODEL_OK;

    // --------------------------------------------------------
    // 5. Operator resolver
    // --------------------------------------------------------

    tflite::MicroMutableOpResolver<8> resolver;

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

    // --------------------------------------------------------
    // 6. Create interpreter
    // --------------------------------------------------------

    tflite::RecordingMicroInterpreter interpreter(
        model,
        resolver,
        tensor_arena,
        kTensorArenaSize
    );

    TWIN_STATUS = TWIN_INTERPRETER_OK;

    // --------------------------------------------------------
    // 7. Allocate tensors
    // --------------------------------------------------------

    DWT_CYCCNT = 0;
    TfLiteStatus status = interpreter.AllocateTensors();
    TWIN_ALLOC_CYCLES = DWT_CYCCNT;

    if (status != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;

        // 30 = AllocateTensors failed.
        TWIN_ERROR_CODE = 30;

        while (1) {}
    }

    // Allocation succeeded.
    TWIN_ALLOC_STATUS = 1;
    TWIN_STATUS = TWIN_ALLOCATED;

    // --------------------------------------------------------
    // 7b. Memory telemetry (arena usage + allocation counts)
    // --------------------------------------------------------

    {
        const tflite::RecordingMicroAllocator& rec =
            interpreter.GetMicroAllocator();

        const size_t used = interpreter.arena_used_bytes();

        TWIN_ARENA_SIZE          = (uint32_t)kTensorArenaSize;
        TWIN_ARENA_USED          = (uint32_t)used;
        TWIN_ARENA_FREE          = (uint32_t)(kTensorArenaSize - used);
        TWIN_ARENA_PERSISTENT    = (uint32_t)rec.GetSimpleMemoryAllocator()->GetPersistentUsedBytes();
        TWIN_ARENA_NONPERSISTENT = (uint32_t)rec.GetSimpleMemoryAllocator()->GetNonPersistentUsedBytes();

        static const tflite::RecordedAllocationType kTypes[6] = {
            tflite::RecordedAllocationType::kTfLiteEvalTensorData,
            tflite::RecordedAllocationType::kPersistentTfLiteTensorData,
            tflite::RecordedAllocationType::kPersistentTfLiteTensorQuantizationData,
            tflite::RecordedAllocationType::kPersistentBufferData,
            tflite::RecordedAllocationType::kNodeAndRegistrationArray,
            tflite::RecordedAllocationType::kOpData,
        };

        uint32_t total_count = 0;
        for (unsigned int t = 0; t < 6; ++t)
        {
            const tflite::RecordedAllocation a = rec.GetRecordedAllocation(kTypes[t]);
            TWIN_ALLOC_REC(t, 0) = (uint32_t)a.requested_bytes;
            TWIN_ALLOC_REC(t, 1) = (uint32_t)a.used_bytes;
            TWIN_ALLOC_REC(t, 2) = (uint32_t)a.count;
            total_count += (uint32_t)a.count;
        }
        TWIN_ALLOC_TOTAL_COUNT = total_count;
        TWIN_MEM_VALID = 1;
    }

    // --------------------------------------------------------
    // 8. Get input tensor
    // --------------------------------------------------------

    TfLiteTensor* input = interpreter.input(0);

    if (input == nullptr)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 40;

        while (1) {}
    }

    TWIN_INPUT_BYTES = input->bytes;

    // --------------------------------------------------------
    // 9. Fill input
    // --------------------------------------------------------

    for (unsigned int i = 0; i < input->bytes; ++i)
    {
        input->data.int8[i] = 0;
    }

    // --------------------------------------------------------
    // 10. Invoke model
    // --------------------------------------------------------

    DWT_CYCCNT = 0;
    status = interpreter.Invoke();
    TWIN_INVOKE_CYCLES = DWT_CYCCNT;

    if (status != kTfLiteOk)
    {
        TWIN_STATUS = TWIN_ERROR;
        TWIN_ERROR_CODE = 50;

        while (1) {}
    }

    // --------------------------------------------------------
    // 11. Get output
    // --------------------------------------------------------

    TfLiteTensor* output = interpreter.output(0);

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

    TWIN_STATUS = TWIN_INFERENCE_DONE;

    // --------------------------------------------------------
    // 12. Hold final state
    // --------------------------------------------------------

    while (1)
    {
    }

    return 0;
}