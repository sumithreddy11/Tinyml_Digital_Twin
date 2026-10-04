#include <iostream>
#include <fstream>
#include <vector>

#include "flatbuffers/flatbuffers.h"
#include "tensorflow/lite/schema/schema_generated.h"

int main() {
    const char* model_path =
        "C:/TinyML_DigitalTwin/models/small_int8.tflite";

    std::ifstream file(model_path, std::ios::binary | std::ios::ate);

    if (!file) {
        std::cerr << "ERROR: Could not open model\n";
        return 1;
    }

    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);

    std::vector<uint8_t> buffer(size);

    if (!file.read(reinterpret_cast<char*>(buffer.data()), size)) {
        std::cerr << "ERROR: Could not read model\n";
        return 1;
    }

    const tflite::Model* model =
        tflite::GetModel(buffer.data());

    if (!model) {
        std::cerr << "ERROR: GetModel() failed\n";
        return 1;
    }

    std::cout << "====================================\n";
    std::cout << " TFLITE MODEL INSPECTOR\n";
    std::cout << "====================================\n";

    std::cout << "Model file size : "
              << size << " bytes\n";

    std::cout << "Model version   : "
              << model->version() << "\n";

    const tflite::SubGraph* graph =
        model->subgraphs()->Get(0);

    const auto* tensors = graph->tensors();

    std::cout << "\nINPUTS: "
              << graph->inputs()->size() << "\n";

    for (unsigned int i = 0;
         i < graph->inputs()->size();
         ++i) {

        int tensor_index =
            graph->inputs()->Get(i);

        const tflite::Tensor* tensor =
            tensors->Get(tensor_index);

        std::cout << "\nInput " << i << "\n";
        std::cout << "  Tensor index : "
                  << tensor_index << "\n";
        std::cout << "  Name         : "
                  << (tensor->name()
                          ? tensor->name()->str()
                          : "(none)")
                  << "\n";

        std::cout << "  Type         : "
                  << static_cast<int>(tensor->type())
                  << "\n";

        std::cout << "  Shape        : ";

        for (unsigned int d = 0;
             d < tensor->shape()->size();
             ++d) {

            std::cout << tensor->shape()->Get(d);

            if (d + 1 < tensor->shape()->size())
                std::cout << " x ";
        }

        std::cout << "\n";

        if (tensor->quantization() &&
            tensor->quantization()->scale()) {

            std::cout << "  Scale        : ";

            for (unsigned int j = 0;
                 j < tensor->quantization()->scale()->size();
                 ++j) {

                std::cout
                    << tensor->quantization()->scale()->Get(j)
                    << " ";
            }

            std::cout << "\n";
        }

        if (tensor->quantization() &&
            tensor->quantization()->zero_point()) {

            std::cout << "  Zero point   : ";

            for (unsigned int j = 0;
                 j < tensor->quantization()->zero_point()->size();
                 ++j) {

                std::cout
                    << tensor->quantization()->zero_point()->Get(j)
                    << " ";
            }

            std::cout << "\n";
        }
    }

    std::cout << "\nOUTPUTS: "
              << graph->outputs()->size() << "\n";

    for (unsigned int i = 0;
         i < graph->outputs()->size();
         ++i) {

        int tensor_index =
            graph->outputs()->Get(i);

        const tflite::Tensor* tensor =
            tensors->Get(tensor_index);

        std::cout << "\nOutput " << i << "\n";
        std::cout << "  Tensor index : "
                  << tensor_index << "\n";

        std::cout << "  Name         : "
                  << (tensor->name()
                          ? tensor->name()->str()
                          : "(none)")
                  << "\n";

        std::cout << "  Type         : "
                  << static_cast<int>(tensor->type())
                  << "\n";

        std::cout << "  Shape        : ";

        for (unsigned int d = 0;
             d < tensor->shape()->size();
             ++d) {

            std::cout << tensor->shape()->Get(d);

            if (d + 1 < tensor->shape()->size())
                std::cout << " x ";
        }

        std::cout << "\n";

        if (tensor->quantization() &&
            tensor->quantization()->scale()) {

            std::cout << "  Scale        : ";

            for (unsigned int j = 0;
                 j < tensor->quantization()->scale()->size();
                 ++j) {

                std::cout
                    << tensor->quantization()->scale()->Get(j)
                    << " ";
            }

            std::cout << "\n";
        }

        if (tensor->quantization() &&
            tensor->quantization()->zero_point()) {

            std::cout << "  Zero point   : ";

            for (unsigned int j = 0;
                 j < tensor->quantization()->zero_point()->size();
                 ++j) {

                std::cout
                    << tensor->quantization()->zero_point()->Get(j)
                    << " ";
            }

            std::cout << "\n";
        }
    }

    std::cout << "\nOPERATORS: "
              << graph->operators()->size()
              << "\n";

    for (unsigned int i = 0;
         i < graph->operators()->size();
         ++i) {

        const auto* op =
            graph->operators()->Get(i);

        std::cout << "  Operator "
                  << i
                  << " opcode index = "
                  << op->opcode_index()
                  << "\n";
    }

    std::cout << "\n====================================\n";

    return 0;
}
