#include "biomxt/cli/cmds/dump.hpp"
#include <string>
#include <vector>
#include <filesystem>
#include <chrono>
#include <charconv>
#include <iostream>
#include <iomanip>
#include "biomxt/cache/block_cache.hpp"
#include "biomxt/biomxt_file.hpp"
#include "biomxt/biomxt_converter.hpp"
#include "biomxt/utils/csv_parser.hpp"
#include "biomxt/utils/true_string.hpp"
#include "biomxt/struct/cells.hpp"
#include "biomxt/cli/utils/path.hpp"
#include "biomxt/cli/utils/format.hpp"

namespace fs = std::filesystem;


bool biomxt::cli::dump_command(cliapp::Command& cmd) {
    // Check input file
    const cliapp::Argument* input = cmd.get_argument("input");
    if (!input || !input->provided()) {
        std::cerr << "Error: Argument [input] is required." << std::endl;
        return false;
    }
    biomxt::BiomxtFile bmxt = biomxt::BiomxtFile(input->value());
    if (!bmxt.is_open()) {
        std::cerr << "Error: Failed to open input file [" << input->value() << "]." << std::endl;
        return false;
    }

    // Check output file
    const cliapp::Option* output_opt = cmd.get_option("--output");
    std::string output = output_opt && output_opt->provided() ? output_opt->values().back() : fs::path(input->value()).replace_extension(".csv").string();
    if (biomxt::cli::same_file(input->value(), output)) {
        std::cerr << "Error: Output file cannot be the same as input file." << std::endl;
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

    // Open output file
    std::ofstream out(output, std::ios::binary);
    if (!out.is_open()) {
        std::cerr << "Error: Failed to open output file [" << output << "]." << std::endl;
        return false;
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

    // Show arguments
    const biomxt::FileHeader* header = bmxt.get_header();
    if (!header) {
        std::cerr << "Error: Failed to get input file header." << std::endl;
        return false;
    }
    std::cout << TrueString::String("Input file:").fix_width(20) << input->value() << std::endl;
    std::cout << header->to_string();
    std::cout << TrueString::String("Output file:").fix_width(20) << output << std::endl;
    std::cout << TrueString::String("Separator:").fix_width(20) << sep << std::endl;
    std::cout << TrueString::String("Cache memory limit:").fix_width(20) << bmxt.get_block_cache_memory_limit() / 1024.0 / 1024.0 << " MB" << std::endl;
    
    uint64_t start_time = cliapp::get_timestamp();

    // Use outer buffer
    std::vector<char> compressed_buffer = std::vector<char>(bmxt.get_max_compressed_block_size());

    // Write colnames
    const std::vector<std::string> colnames = bmxt.get_column_names();
    std::string colnames_str;
    if (colnames.size() > 0) colnames_str.reserve(colnames.size() * colnames[0].size());
    for (const std::string& colname : colnames) {
        colnames_str += sep + colname;
    }
    colnames_str += '\n';
    out << colnames_str;
    if (!out) {
        std::cerr << "Error: Failed to write header to output file [" << output << "]." << std::endl;
        return false;
    }

    // Write per row
    const std::vector<std::string>& rownames = bmxt.get_row_names();
    std::vector<char> row_data;
    std::string line_str;
    size_t line_str_reserved = 1024 * 1024;
    line_str.reserve(line_str_reserved);
    size_t write_count = 0;
    for (size_t i=0; i<rownames.size(); ++i) {
        line_str.clear();

        line_str += rownames[i];

        if (!bmxt.read_row_data(i, row_data, &compressed_buffer)) {
            std::cerr << "Error: Failed to read row data: " << bmxt.get_error_message() << std::endl;
            return false;
        }
        biomxt::as_cells(row_data, header->dtype, [&line_str, sep](const auto& row) {
            for (const auto& cell : row) {
                line_str += sep;
                line_str += biomxt::cli::format_cell(cell);
            }
        });
        line_str += '\n';
        out.write(line_str.data(), line_str.size());
        if (!out) {
            std::cerr << "Error: Failed to write row " << (i + 1) << " to output file [" << output << "]." << std::endl;
            return false;
        }

        // Check line_str reserved size
        if (line_str.size() > line_str_reserved) {
            line_str_reserved = line_str.size();
            line_str.reserve(line_str_reserved);
        }

        // Progress hint
        write_count++;
        if (write_count % 5000 == 0) {
            std::cout << "Dumped " << write_count << " rows." << std::endl;
        }
    }

    out.close();
    if (out.fail()) {
        std::cerr << "Error: Failed to close output file [" << output << "]." << std::endl;
        return false;
    }
    bmxt.close();

    std::cout << "Dumped " << write_count << " rows." << std::endl;
    uint64_t end_time = cliapp::get_timestamp();
    std::cout << "Time cost: \t" << (end_time - start_time) / 1000.0 << " s" << std::endl;
    
    return true;
}