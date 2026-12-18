#include "biomxt/cli/cmds/compare.hpp"
#include <string>
#include <vector>
#include <filesystem>
#include <cstring>
#include <type_traits>
#include <iostream>
#include "biomxt/biomxt_file.hpp"
#include "biomxt/biomxt_converter.hpp"
#include "biomxt/utils/true_string.hpp"
#include "biomxt/cli/utils/format.hpp"
#include "biomxt/struct/cells.hpp"

namespace fs = std::filesystem;

namespace {

enum class CompareStatus {
    SAME,
    DIFFERENT,
    ERROR,
};

constexpr size_t kTableWidth =
    COMPARE_COLUMN_WIDTH_NUM +
    COMPARE_COLUMN_WIDTH_ROWID +
    COMPARE_COLUMN_WIDTH_ROWNAME +
    COMPARE_COLUMN_WIDTH_COLID +
    COMPARE_COLUMN_WIDTH_COLNAME +
    COMPARE_COLUMN_WIDTH_INPUT1 +
    COMPARE_COLUMN_WIDTH_INPUT2;

/**
 * @brief Print a value padded to the given visual width without truncation.
 */
void print_value(const std::string& text, const size_t width) {
    std::cout << text;
    const size_t visual_width = TrueString::String(text).get_visual_width();
    if (visual_width < width) {
        std::cout << std::string(width - visual_width, ' ');
    }
}

void print_diff_header() {
    std::cout << std::string(kTableWidth, '-') << std::endl;
    cliapp::ConsoleHelper::printw("#", COMPARE_COLUMN_WIDTH_NUM);
    cliapp::ConsoleHelper::printw("Row", COMPARE_COLUMN_WIDTH_ROWID);
    cliapp::ConsoleHelper::printw("Name", COMPARE_COLUMN_WIDTH_ROWNAME);
    cliapp::ConsoleHelper::printw("Col", COMPARE_COLUMN_WIDTH_COLID);
    cliapp::ConsoleHelper::printw("Name", COMPARE_COLUMN_WIDTH_COLNAME);
    cliapp::ConsoleHelper::printw("Input1", COMPARE_COLUMN_WIDTH_INPUT1);
    cliapp::ConsoleHelper::printw("Input2", COMPARE_COLUMN_WIDTH_INPUT2);
    std::cout << "\n" << std::string(kTableWidth, '-') << std::endl;
}

} // namespace


// Compare two biomxt files
CompareStatus compare_two_bmxts(const std::string& input1_path, const std::string& input2_path, const bool show_diff, const bool lazy_comp)
{
    biomxt::BiomxtFile file1(input1_path);
    if (!file1.is_open()) {
        std::cerr << "Error: Failed to open file [" << input1_path << "]: " << file1.get_error_message() << std::endl;
        return CompareStatus::ERROR;
    }
    biomxt::BiomxtFile file2(input2_path);
    if (!file2.is_open()) {
        std::cerr << "Error: Failed to open file [" << input2_path << "]: " << file2.get_error_message() << std::endl;
        return CompareStatus::ERROR;
    }
    const biomxt::FileHeader* header1 = file1.get_header();
    const biomxt::FileHeader* header2 = file2.get_header();
    if (!header1 || !header2) {
        std::cerr << "Error: Failed to read header from file." << std::endl;
        return CompareStatus::ERROR;
    }

    bool has_diff = false;

    // Magic difference is intolerable
    if (std::memcmp(header1->magic, header2->magic, 4) != 0) {
        if (show_diff) {
            std::cerr << "Difference in magic number: input1 is "
                      << std::string(header1->magic, 4) << ", input2 is "
                      << std::string(header2->magic, 4) << std::endl;
        }
        has_diff = true;
        return CompareStatus::DIFFERENT;
    }

    // Version difference is intolerable
    if (header1->version != header2->version) {
        if (show_diff) {
            std::cerr << "Difference in version: input1 is " << header1->version
                      << ", input2 is " << header2->version << std::endl;
        }
        return CompareStatus::DIFFERENT;
    }

    // Data type difference is intolerable
    if (header1->dtype != header2->dtype) {
        if (show_diff) {
            std::cerr << "Difference in data type: input1 is " << biomxt::dtype_to_string(header1->dtype)
                      << ", input2 is " << biomxt::dtype_to_string(header2->dtype) << std::endl;
        }
        return CompareStatus::DIFFERENT;
    }

    // Dimension difference is intolerable
    if (header1->ncol != header2->ncol || header1->nrow != header2->nrow) {
        if (show_diff) {
            std::cerr << "Difference in matrix dimension: input1 is " << header1->nrow << "x" << header1->ncol
                      << ", input2 is " << header2->nrow << "x" << header2->ncol << std::endl;
        }
        return CompareStatus::DIFFERENT;
    }

    // Algorithm difference is tolerable
    if (header1->algo != header2->algo) {
        if (show_diff) {
            std::cerr << "Difference in algorithm: input1 is " << biomxt::algo_to_string(header1->algo)
                      << ", input2 is " << biomxt::algo_to_string(header2->algo) << std::endl;
        }
        has_diff = true;
        if (lazy_comp) return CompareStatus::DIFFERENT;
    }

    // Column names difference is tolerable
    const auto& colnames1 = file1.get_column_names();
    const auto& colnames2 = file2.get_column_names();
    for (size_t col_index = 0; col_index < header1->ncol; col_index++) {
        if (colnames1[col_index] != colnames2[col_index]) {
            has_diff = true;
            if (show_diff) {
                std::cerr << "colnames(input1)[" << (col_index + 1) << "] = " << colnames1[col_index]
                          << ", but colnames(input2)[" << (col_index + 1) << "] = " << colnames2[col_index] << std::endl;
            }
            if (lazy_comp) return CompareStatus::DIFFERENT;
        }
    }

    // Row names difference is tolerable
    const auto& rownames1 = file1.get_row_names();
    const auto& rownames2 = file2.get_row_names();
    for (size_t row_index = 0; row_index < header1->nrow; row_index++) {
        if (rownames1[row_index] != rownames2[row_index]) {
            has_diff = true;
            if (show_diff) {
                std::cerr << "rownames(input1)[" << (row_index + 1) << "] = " << rownames1[row_index]
                          << ", but rownames(input2)[" << (row_index + 1) << "] = " << rownames2[row_index] << std::endl;
            }
            if (lazy_comp) return CompareStatus::DIFFERENT;
        }
    }

    // Values difference is tolerable
    std::vector<char> buffer;
    std::vector<char> file1_row_data;
    std::vector<char> file2_row_data;
    size_t diff_count = 0;
    bool shown_header = false;

    for (size_t row_index = 0; row_index < header1->nrow; row_index++) {
        if (!file1.read_row_data(static_cast<uint32_t>(row_index), file1_row_data, &buffer)) {
            std::cerr << "Error: Failed to read row " << (row_index + 1) << " from input1: " << file1.get_error_message() << std::endl;
            return CompareStatus::ERROR;
        }
        if (!file2.read_row_data(static_cast<uint32_t>(row_index), file2_row_data, &buffer)) {
            std::cerr << "Error: Failed to read row " << (row_index + 1) << " from input2: " << file2.get_error_message() << std::endl;
            return CompareStatus::ERROR;
        }
        if (file1_row_data.size() != file2_row_data.size()) {
            std::cerr << "Error: Row " << (row_index + 1) << " has different byte sizes between input1 and input2." << std::endl;
            return CompareStatus::ERROR;
        }

        bool row_has_diff = false;
        try {
            biomxt::as_cells(file1_row_data, header1->dtype, [&](auto row1) {
                using T = typename std::decay_t<decltype(row1)>::value_type;
                biomxt::Cells<T> row2(file2_row_data);
                for (size_t col_index = 0; col_index < row1.size(); col_index++) {
                    if (row1[col_index] == row2[col_index]) continue;
                    has_diff = true;
                    row_has_diff = true;
                    if (show_diff) {
                        if (!shown_header) {
                            print_diff_header();
                            shown_header = true;
                        }
                        cliapp::ConsoleHelper::printw(std::to_string(diff_count + 1), COMPARE_COLUMN_WIDTH_NUM);
                        cliapp::ConsoleHelper::printw(std::to_string(row_index + 1), COMPARE_COLUMN_WIDTH_ROWID);
                        cliapp::ConsoleHelper::printw(rownames1[row_index], COMPARE_COLUMN_WIDTH_ROWNAME);
                        cliapp::ConsoleHelper::printw(std::to_string(col_index + 1), COMPARE_COLUMN_WIDTH_COLID);
                        cliapp::ConsoleHelper::printw(colnames1[col_index], COMPARE_COLUMN_WIDTH_COLNAME);
                        print_value(biomxt::cli::format_cell(row1[col_index]), COMPARE_COLUMN_WIDTH_INPUT1);
                        print_value(biomxt::cli::format_cell(row2[col_index]), COMPARE_COLUMN_WIDTH_INPUT2);
                        std::cout << std::endl;
                    }
                    diff_count++;
                    if (lazy_comp) break;
                }
            });
        } catch (const std::exception& e) {
            std::cerr << "Error: Failed to compare row " << (row_index + 1) << ": " << e.what() << std::endl;
            return CompareStatus::ERROR;
        }

        if (lazy_comp && row_has_diff) break;
    }

    if (show_diff && diff_count > 0) {
        std::cout << std::string(kTableWidth, '-') << std::endl;
    }
    return has_diff ? CompareStatus::DIFFERENT : CompareStatus::SAME;
}


int biomxt::cli::compare_command(cliapp::Command& cmd) {
    // Prepare arguments and options
    const cliapp::Argument* input1_arg = cmd.get_argument("input1");
    const cliapp::Argument* input2_arg = cmd.get_argument("input2");

    if (!input1_arg || !input1_arg->provided() || !input2_arg || !input2_arg->provided()) {
        std::cerr << "Error: Input1 and Input2 are required." << std::endl;
        return 2;
    }

    const std::string input1 = input1_arg->value();
    const std::string input2 = input2_arg->value();
    std::string ext1 = fs::path(input1).extension().string();
    std::string ext2 = fs::path(input2).extension().string();

    const cliapp::Option* show_diff_opt = cmd.get_option("--show-diff");
    const cliapp::Option* lazy_opt = cmd.get_option("--lazy");

    const bool show_diff = show_diff_opt && show_diff_opt->provided();
    const bool lazy = lazy_opt && lazy_opt->provided();

    if (!(ext1 == ext2 && ext1 == ".bmxt")) {
        std::cerr << "Error: Input1 and Input2 must be the same type. Only BMXT files are supported for other file types." << std::endl;
        return 2;
    }

    const CompareStatus status = compare_two_bmxts(input1, input2, show_diff, lazy);
    if (status == CompareStatus::ERROR) {
        return 2;
    }

    // Show result
    std::cout << (status == CompareStatus::DIFFERENT ? "Differences found." : "Differences not found.") << std::endl;
    return status == CompareStatus::DIFFERENT ? 1 : 0;
}
