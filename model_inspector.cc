#include <iostream>
#include <fstream>
#include <vector>
#include <cstdint>

#include "tensorflow/lite/schema/schema_generated.h"

int main()
{
    const char* filename = R"(C:\TinyML_DigitalTwin\models\small_int8.tflite)";

    std::ifstream file(filename, std::ios::binary);

    if (!file)
    {
        std::cerr << "ERROR: Cannot open model\n";
        return 1;
    }

    file.seekg(0, std::ios::end);
    size_t size = static_cast<size_t>(file.tellg());
    file.seekg(0, std::ios::beg);

    std::vector<uint8_t> buffer(size);
    file.read(reinterpret_cast<char*>(buffer.data()), size);

    std::cout << "Model size: " << size << " bytes\n";

    const tflite::Model* model =
        tflite::GetModel(buffer.data());

    if (!model)
    {
        std::cerr << "ERROR: GetModel() failed\n";
        return 1;
    }

    std::cout << "Schema version: "
              << model->version() << "\n";

    if (model->operator_codes() == nullptr)
    {
        std::cerr << "ERROR: No operator codes\n";
        return 1;
    }

    std::cout << "\nOperator codes:\n";

    for (uint32_t i = 0;
         i < model->operator_codes()->size();
         ++i)
    {
        const auto* opcode =
            model->operator_codes()->Get(i);

        int builtin =
            opcode->builtin_code();

        std::cout << "  [" << i << "] BuiltinCode = "
                  << builtin << "\n";
    }

    if (model->subgraphs() == nullptr ||
        model->subgraphs()->size() == 0)
    {
        std::cerr << "ERROR: No subgraph\n";
        return 1;
    }

    const auto* graph =
        model->subgraphs()->Get(0);

    std::cout << "\nSubgraph information:\n";

    std::cout << "Inputs: "
              << graph->inputs()->size() << "\n";

    std::cout << "Outputs: "
              << graph->outputs()->size() << "\n";

    std::cout << "Operators: "
              << graph->operators()->size() << "\n";

    std::cout << "\nOperators used:\n";

    for (uint32_t i = 0;
         i < graph->operators()->size();
         ++i)
    {
        const auto* op =
            graph->operators()->Get(i);

        uint32_t opcode_index =
            op->opcode_index();

        int builtin =
            model->operator_codes()
                 ->Get(opcode_index)
                 ->builtin_code();

        std::cout << "  Operator " << i
                  << ": opcode_index="
                  << opcode_index
                  << ", builtin_code="
                  << builtin
                  << "\n";
    }

    return 0;
}
