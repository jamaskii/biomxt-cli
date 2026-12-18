#include "biomxt/cli/cmds/pack.hpp"
#include <string>
#include <vector>
#include <filesystem>
#include <chrono>
#include <charconv>
#include <iostream>
#include <iomanip>
#include <limits>
#include <unordered_map>
#include "biomxt/biomxt_file.hpp"
#include "biomxt/biomxt_converter.hpp"
#include "biomxt/utils/csv_parser.hpp"
#include "biomxt/cli/utils/parse.hpp"
#include "biomxt/cli/utils/path.hpp"

namespace fs = std::filesystem;

/**
 * @brief Report duplicate row/column names of a converted .bmxt file.
 *
 * libbiomxt allows duplicate names and resolves name-based lookups to the
 * first occurrence; the CLI is responsible for warning about them on pack.
 */
static void warn_duplicate_names(const std::string& bmxt_path) {
    biomxt::BiomxtFile file(bmxt_path);
    if (!file.is_open()) {
        std::cerr << "Warning: Failed to open output file for duplicate name check: "
                  << file.get_error_message() << std::endl;
        return;
    }

    const auto check = [](const char* kind, const std::vector<std::string>& names) {
        constexpr size_t kMaxReported = 20;
        struct Occurrence {
            uint32_t first_index;
            uint32_t count;
        };
        std::unordered_map<std::string, Occurrence> seen;
        std::vector<std::string> duplicated;
        seen.reserve(names.size());
        for (size_t i = 0; i < names.size(); ++i) {
            const std::string& name = names[i];
            auto result = seen.try_emplace(name, Occurrence{static_cast<uint32_t>(i), 1});
            if (!result.second) {
                ++result.first->second.count;
                if (result.first->second.count == 2) {
                    duplicated.push_back(name);
                }
            }
        }
        for (size_t i = 0; i < duplicated.size() && i < kMaxReported; ++i) {
            const Occurrence& occ = seen.find(duplicated[i])->second;
            std::cerr << "Warning: Duplicate " << kind << " name [" << duplicated[i]
                      << "] (first at index " << (occ.first_index + 1)
                      << ", " << occ.count << " occurrences); lookups return the first occurrence."
                      << std::endl;
        }
        if (duplicated.size() > kMaxReported) {
            std::cerr << "Warning: " << (duplicated.size() - kMaxReported)
                      << " more duplicated " << kind << " names not shown." << std::endl;
        }
    };

    check("row", file.get_row_names());
    check("column", file.get_column_names());
}



/**
 * @brief Pack a CSV file into a BioXT format.
 * 
 * @param cmd The CLI command object.
 * @return true if the command is successfully executed, false otherwise.
 */
bool biomxt::cli::pack_command(cliapp::Command& cmd) {
    // Check if input file exists
    const cliapp::Argument* input = cmd.get_argument("input");
    if (!input || !input->provided()) {
        std::cerr << "Error: Input file path is required." << std::endl;
        return false;
    }
    if (!std::filesystem::exists(input->value())) {
        std::cerr << "Error: Input file [" << input->value() << "] does not exist." << std::endl;
        return false;
    }
    int64_t input_size = -1;
    try {
        input_size = std::filesystem::file_size(input->value());
    } catch (...) {
        std::cerr << "Warning: Failed to get input file size." << std::endl;
    }

    // Check output file
    const cliapp::Option* output_opt = cmd.get_option("--output");
    std::string output = output_opt && output_opt->provided() ? output_opt->values().back() : fs::path(input->value()).replace_extension(".bmxt").string();
    if (biomxt::cli::same_file(input->value(), output)) {
        std::cerr << "Error: Output file cannot be the same as input file." << std::endl;
        return false;
    }
    // Convert into a temporary file first and rename on success, so that a
    // failed conversion never leaves a partial output or destroys an existing one.
    const std::string temp_output = output + ".temp";
    if (biomxt::cli::same_file(input->value(), temp_output)) {
        std::cerr << "Error: Temporary output file cannot be the same as input file." << std::endl;
        return false;
    }
    
    // Check output file exists
    const cliapp::Option* overwrite_opt = cmd.get_option("--overwrite");
    if (std::filesystem::exists(output) && (!overwrite_opt || !overwrite_opt->provided())) {
        std::cerr << "Error: Output file already exists." << std::endl;
        return false;
    }

    // Make output directory
    if (!fs::path(output).parent_path().empty()) {
        if (!std::filesystem::exists(fs::path(output).parent_path())) {
            if (!std::filesystem::create_directories(fs::path(output).parent_path())) {
                std::cerr << "Error: Failed to create output directory." << std::endl;
                return false;
            }
        }
    }

    // Confirm separator
    char sep = ',';
    const cliapp::Option* sep_opt = cmd.get_option("--separator");
    if (sep_opt && sep_opt->provided()) {
        if (sep_opt->values().back() == ",") sep = ',';
        else if (sep_opt->values().back() == "\\t") sep = '\t';
        else {
            std::cerr << "Warning: Invalid separator, use comma as default." << std::endl;
            sep = ',';
        }
    } else {
        const std::string ext = fs::path(input->value()).extension().string();
        if (ext == ".tsv" || ext == ".TSV") sep = '\t';
        else sep = ',';
    }

    // Confirm data type
    biomxt::DataType dtype = biomxt::DataType::FLOAT32;
    const cliapp::Option* dtype_opt = cmd.get_option("--data-type");
    if (dtype_opt && dtype_opt->provided()) {
        dtype = biomxt::dtype_from_string(dtype_opt->values().back());
        if (dtype == biomxt::DataType::UNKNOWN) {
            std::cerr << "Error: Invalid data type [" << dtype_opt->values().back() << "]. Please use one of [int16, int32, int64, float32, float64]." << std::endl;
            return false;
        }
    }

    // Confirm compression algorithm
    biomxt::CompressAlgorithm algo = biomxt::CompressAlgorithm::ZSTD;
    const cliapp::Option* algo_opt = cmd.get_option("--algorithm");
    if (algo_opt && algo_opt->provided()) {
        algo = biomxt::algo_from_string(algo_opt->values().back());
        if (algo == biomxt::CompressAlgorithm::INVALID) {
            std::cerr << "Error: Invalid compression algorithm [" << algo_opt->values().back() << "]. Please use one of [zstd, gzip, lz4]." << std::endl;
            return false;
        }
    }
    
    // Confirm block width and height
    uint32_t block_width = 512;
    const cliapp::Option* block_width_opt = cmd.get_option("--block-width");
    if (block_width_opt && block_width_opt->provided()) {
        size_t parsed = 0;
        if (!biomxt::cli::parse_size(block_width_opt->values().back(), parsed) || parsed == 0 || parsed > std::numeric_limits<uint32_t>::max()) {
            std::cerr << "Error: Invalid block width value [" << block_width_opt->values().back() << "]." << std::endl;
            return false;
        }
        block_width = static_cast<uint32_t>(parsed);
    }
    uint32_t block_height = 512;
    const cliapp::Option* block_height_opt = cmd.get_option("--block-height");
    if (block_height_opt && block_height_opt->provided()) {
        size_t parsed = 0;
        if (!biomxt::cli::parse_size(block_height_opt->values().back(), parsed) || parsed == 0 || parsed > std::numeric_limits<uint32_t>::max()) {
            std::cerr << "Error: Invalid block height value [" << block_height_opt->values().back() << "]." << std::endl;
            return false;
        }
        block_height = static_cast<uint32_t>(parsed);
    }
    
    // Run conversion
    // Print params
    std::cout << "---- Conversion Parameters ----" << std::endl;
    std::cout << "Input: " << input->value() << std::endl;
    if (input_size > 0) {
        std::cout << "Input file size: " << input_size << " bytes" << std::endl;
    }
    std::cout << "Output: " << output << std::endl;
    std::cout << "Block width: " << block_width << std::endl;
    std::cout << "Block height: " << block_height << std::endl;
    std::cout << "Separator: " << sep << std::endl;
    std::cout << "Data type: " << biomxt::dtype_to_string(dtype) << std::endl;
    std::cout << "Compression algo: " << biomxt::algo_to_string(algo) << std::endl;
    std::cout << "-------------------------------" << std::endl;
    std::cout << "Converting..." << std::endl;

    auto start_time = cliapp::get_timestamp();

    // Convert
    biomxt::FileHeader header;
    std::vector<std::string> warnings;
    try {
        switch (dtype) {
            case biomxt::DataType::INT16:
                header = biomxt::csv_to_bmxt<int16_t>(input->value(), temp_output, block_width, block_height, sep, algo, warnings);
                break;
            case biomxt::DataType::INT32:
                header = biomxt::csv_to_bmxt<int32_t>(input->value(), temp_output, block_width, block_height, sep, algo, warnings);
                break;
            case biomxt::DataType::INT64:
                header = biomxt::csv_to_bmxt<int64_t>(input->value(), temp_output, block_width, block_height, sep, algo, warnings);
                break;
            case biomxt::DataType::FLOAT32:
                header = biomxt::csv_to_bmxt<float>(input->value(), temp_output, block_width, block_height, sep, algo, warnings);
                break;
            case biomxt::DataType::FLOAT64:
                header = biomxt::csv_to_bmxt<double>(input->value(), temp_output, block_width, block_height, sep, algo, warnings);
                break;
            default:
                throw std::runtime_error("biomxt::csv_to_bmxt: Invalid data type.");
        }
        for (const std::string &warn : warnings)
        {
            std::cerr << "Warning: " << warn << std::endl;
        }
    } catch (const std::exception &e) {
        // Flush warnings collected before the failure (e.g. empty cell) so the
        // user can see the actual cause alongside the parser error.
        for (const std::string &warn : warnings) {
            std::cerr << "Warning: " << warn << std::endl;
        }
        biomxt::cli::remove_file_quiet(temp_output);
        std::cerr << "Error: " << e.what() << std::endl;
        return false;
    }
    if (!biomxt::cli::rename_replace(temp_output, output)) {
        biomxt::cli::remove_file_quiet(temp_output);
        std::cerr << "Error: Failed to replace output file [" << output << "]." << std::endl;
        return false;
    }

    // libbiomxt allows duplicate names; warn here in the CLI on pack.
    warn_duplicate_names(output);

    std::cout << "Row count: " << header.nrow << std::endl;
    std::cout << "Col count: " << header.ncol << std::endl;
    std::cout << "Block count: " << header.block_count << std::endl;

    auto end_time = cliapp::get_timestamp();
    std::cout << "Time cost: " << (end_time - start_time)/1000.0 << " s" << std::endl;

    std::cout << "Conversion completed successfully." << std::endl;
    return true;
}