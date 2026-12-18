#include "biomxt/cli/cmds/compare.hpp"
#include <string>
#include <vector>
#include <filesystem>
#include <chrono>
#include <charconv>
#include <iostream>
#include <iomanip>
#include "zstd.h"
#include "biomxt/biomxt_file.hpp"
#include "biomxt/biomxt_converter.hpp"
#include "biomxt/utils/csv_parser.hpp"
#include "biomxt/struct/cells.hpp"

namespace fs = std::filesystem;


// Compare two biomxt files
bool compare_two_bmxts(std::string input1_path, std::string input2_path, bool show_diff, bool lazy_comp)
{
    bool has_diff = false;
    biomxt::BiomxtFile file1 = biomxt::BiomxtFile(input1_path);
    biomxt::BiomxtFile file2 = biomxt::BiomxtFile(input2_path);
    const biomxt::FileHeader* header1 = file1.get_header();
    const biomxt::FileHeader* header2 = file2.get_header();
    if (!header1 || !header2)
    {
        std::cerr << "Error: Failed to read header from file." << std::endl;
        return false;
    }
    std::vector<char> buffer;
    std::vector<char> file1_row_data;
    std::vector<char> file2_row_data;
    size_t row_diff = 0;
    bool shown_header = false;

    // Magic difference is intolerable
    if (std::memcmp(header1->magic, header2->magic, 4) != 0) {
        if (show_diff) std::cerr << "Difference in magic number: input1 is " << header1->magic << ", input2 is " << header2->magic << std::endl;
        has_diff = true;
        goto two_bmxts_comp_finish;
    }

    // Version difference is intolerable
    if (header1->version != header2->version) {
        if (show_diff) std::cerr << "Difference in version: input1 is " << header1->version << ", input2 is " << header2->version << std::endl;
        has_diff = true;
        goto two_bmxts_comp_finish;
    }

    // Data type difference is intolerable
    if (header1->dtype != header2->dtype) {
        if (show_diff) std::cerr << "Difference in data type: input1 is " << header1->dtype << ", input2 is " << header2->dtype << std::endl;
        has_diff = true;
        goto two_bmxts_comp_finish;
    }

    // Dimension difference is intolerable
    if (header1->ncol != header2->ncol || header1->nrow != header2->nrow) {
        if (show_diff) std::cerr << "Difference in matrix dimension: input1 is " << header1->nrow << "x" << header1->ncol << ", input2 is " << header2->nrow << "x" << header2->ncol << std::endl;
        has_diff = true;
        goto two_bmxts_comp_finish;
    }

    // Algorithm difference is tolerable
    if (header1->algo != header2->algo) {
        if (show_diff) std::cerr << "Difference in algorithm: input1 is " << header1->algo << ", input2 is " << header2->algo << std::endl;
        has_diff = true;
        if (lazy_comp) goto two_bmxts_comp_finish;
    }

    // Column names difference is tolerable
    for (size_t col_index=0; col_index<header1->ncol; col_index++) {
        if (file1.get_column_names()[col_index] != file2.get_column_names()[col_index]) {
            has_diff = true;
            if (show_diff) {
                std::cerr << "colnames(input1)[" << col_index << "] = " << file1.get_column_names()[col_index];
                std::cerr << ", but colnames(input2)[" << col_index << "] = " << file2.get_column_names()[col_index] << std::endl;
            }
            if (lazy_comp) goto two_bmxts_comp_finish;
        }
    }

    // Row names difference is tolerable
    for (size_t row_index=0; row_index<header1->nrow; row_index++) {
        if (file1.get_row_names()[row_index] != file2.get_row_names()[row_index]) {
            has_diff = true;
            if (show_diff) {
                std::cerr << "rownames(input1)[" << row_index << "] = " << file1.get_row_names()[row_index];
                std::cerr << ", but rownames(input2)[" << row_index << "] = " << file2.get_row_names()[row_index] << std::endl;
            }
            if (lazy_comp) goto two_bmxts_comp_finish;
        }
    }

    // Values difference is tolerable
    for (size_t row_index=0; row_index<header1->nrow; row_index++) {
        // compare row values
        file1.read_row_data(row_index, file1_row_data, &buffer);
        file2.read_row_data(row_index, file2_row_data, &buffer);
        biomxt::as_cells(file1_row_data, header1->dtype, [&file1, &file2, &shown_header, &show_diff, &row_diff, &row_index, &file2_row_data, &lazy_comp](auto row1) {
            using T = typename std::decay_t<decltype(row1)>::value_type;
            biomxt::Cells<T> row2(file2_row_data);
            for (size_t col_index = 0; col_index < row1.size(); col_index++) {
                if (row1[col_index] != row2[col_index]) {
                    // print header
                    if (!shown_header) {
                        std::cout << std::string(COMPARE_COLUMN_WIDTH_NUM+COMPARE_COLUMN_WIDTH_ROWID+COMPARE_COLUMN_WIDTH_ROWNAME+COMPARE_COLUMN_WIDTH_COLID+COMPARE_COLUMN_WIDTH_COLNAME+COMPARE_COLUMN_WIDTH_INPUT1+COMPARE_COLUMN_WIDTH_INPUT2, '-') << std::endl;
                        cliapp::ConsoleHelper::printw("#", COMPARE_COLUMN_WIDTH_NUM);
                        cliapp::ConsoleHelper::printw("Row", COMPARE_COLUMN_WIDTH_ROWID);
                        cliapp::ConsoleHelper::printw("Name", COMPARE_COLUMN_WIDTH_ROWNAME);
                        cliapp::ConsoleHelper::printw("Col", COMPARE_COLUMN_WIDTH_COLID);
                        cliapp::ConsoleHelper::printw("Name", COMPARE_COLUMN_WIDTH_COLNAME);
                        cliapp::ConsoleHelper::printw("Input1", COMPARE_COLUMN_WIDTH_INPUT1);
                        cliapp::ConsoleHelper::printw("Input2", COMPARE_COLUMN_WIDTH_INPUT2);
                        std::cout << "\n" << std::string(COMPARE_COLUMN_WIDTH_NUM+COMPARE_COLUMN_WIDTH_ROWID+COMPARE_COLUMN_WIDTH_ROWNAME+COMPARE_COLUMN_WIDTH_COLID+COMPARE_COLUMN_WIDTH_COLNAME+COMPARE_COLUMN_WIDTH_INPUT1+COMPARE_COLUMN_WIDTH_INPUT2, '-') << std::endl;
                        shown_header = true;
                    }
                    // print difference
                    if (show_diff) {
                        cliapp::ConsoleHelper::printw(std::to_string(row_diff + 1), COMPARE_COLUMN_WIDTH_NUM);
                        cliapp::ConsoleHelper::printw(std::to_string(row_index + 1), COMPARE_COLUMN_WIDTH_ROWID);
                        cliapp::ConsoleHelper::printw(file1.get_row_names()[row_index], COMPARE_COLUMN_WIDTH_ROWNAME);
                        cliapp::ConsoleHelper::printw(std::to_string(col_index + 1), COMPARE_COLUMN_WIDTH_COLID);
                        cliapp::ConsoleHelper::printw(file2.get_column_names()[col_index], COMPARE_COLUMN_WIDTH_COLNAME);
                        
                        // values is always en char, just use std::setw to align
                        std::cout << std::left << std::setw(COMPARE_COLUMN_WIDTH_INPUT1) << row1[col_index];
                        std::cout << std::left << std::setw(COMPARE_COLUMN_WIDTH_INPUT2) << row2[col_index];
                        std::cout << std::endl;
                    }
                    // mark row as different
                    row_diff++;
                    if (lazy_comp) break;
                }
            }
        });

        if (row_diff) {
            has_diff = true;
            if (lazy_comp) goto two_bmxts_comp_finish;
        }
    }

    two_bmxts_comp_finish:
        if (show_diff && row_diff) {
            std::cout << std::string(COMPARE_COLUMN_WIDTH_NUM+COMPARE_COLUMN_WIDTH_ROWID+COMPARE_COLUMN_WIDTH_ROWNAME+COMPARE_COLUMN_WIDTH_COLID+COMPARE_COLUMN_WIDTH_COLNAME+COMPARE_COLUMN_WIDTH_INPUT1+COMPARE_COLUMN_WIDTH_INPUT2, '-') << std::endl;
        }
        file1.close();
        file2.close();
        return has_diff;
}


/**
 * @brief Compare two files for differences.
 * 
 * @param cmd The CLI command object.
 * @return true if the command is executed successfully, false otherwise.
 */
bool biomxt::cli::compare_command(cliapp::Command& cmd) {
    // Prepare arguments and options
    const cliapp::Argument* input1_arg = cmd.get_argument("input1");
    const cliapp::Argument* input2_arg = cmd.get_argument("input2");

    if (!input1_arg || !input1_arg->provided() || !input2_arg || !input2_arg->provided()) {
        std::cerr << "Error: Input1 and Input2 are required." << std::endl;
        return false;
    }

    const std::string input1 = input1_arg->value();
    const std::string input2 = input2_arg->value();
    std::string ext1 = fs::path(input1).extension().string();
    std::string ext2 = fs::path(input2).extension().string();

    const cliapp::Option* show_diff_opt = cmd.get_option("--show-diff");
    const cliapp::Option* lazy_opt = cmd.get_option("--lazy");

    bool show_diff = show_diff_opt && show_diff_opt->provided();
    bool lazy = lazy_opt && lazy_opt->provided();

    bool has_diff;

    if (ext1 == ext2 && ext1 == ".bmxt") {
        // Compare BMXT files
        has_diff = compare_two_bmxts(input1, input2, show_diff, lazy);
    } else {
        std::cerr << "Error: Input1 and Input2 must be the same type. Only BMXT files are supported for other file types." << std::endl;
        return false;
    }

    // Show result
    std::cout << (has_diff ? "Differences found." : "Differences not found.") << std::endl;
    return true;
}