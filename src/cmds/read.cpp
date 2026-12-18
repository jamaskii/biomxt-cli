#include "biomxt/cli/cmds/read.hpp"
#include "biomxt/biomxt_file.hpp"
#include "biomxt/cli/utils/range.hpp"
#include "biomxt/cli/utils/split.hpp"
#include <regex>
#include "biomxt/utils/true_string.hpp"
#include "biomxt/struct/cells.hpp"
#include <algorithm>


#ifdef _WIN32
    #include <io.h>
    #include <fcntl.h>
    #define ISATTY _isatty
    #define FILENO _fileno
    #define SET_BINARY_MODE(handle) _setmode(handle, _O_BINARY)
#else
    #include <unistd.h>
    #define ISATTY isatty
    #define FILENO fileno
#endif


enum class OutputMode {
    UNKNOWN,
    TABLE,
    CSV,
    TSV,
    BINARY,
};

OutputMode mode_from_string(const std::string& mode_str) {
    if (mode_str == "table") return OutputMode::TABLE;
    if (mode_str == "csv") return OutputMode::CSV;
    if (mode_str == "tsv") return OutputMode::TSV;
    if (mode_str == "binary") return OutputMode::BINARY;
    return OutputMode::UNKNOWN;
}

enum class RowORColumn {
    ROW,
    COLUMN,
};

/**
 * @brief Pick ranges from option values
 * 
 * @param opt_values Option values
 * @param header File header
 * @param which Which ranges to pick (0 for row, 1 for column)
 * @param container Container to store picked ranges
 */
void pick_ranges(const std::vector<std::string>& opt_values, const biomxt::FileHeader& header, std::vector<Range>& container, const RowORColumn row_or_column, size_t& specified_sum) {
    for (const auto& opt_value : opt_values) {
        // Split to ["1", "5", "8-15"]
        for (const auto& range_str : split(opt_value, ',')) {
            // Parse range
            Range ranger = Range(range_str);
            // Check format
            if (ranger.empty()) ranger = Range(range_str + '-' + range_str);
            if (ranger.empty()) {
                std::cout << "Warning: Invalid range [" << range_str << "] will be ignored." << std::endl;
                continue;
            }
            // Check bounds
            const uint32_t max_count = row_or_column == RowORColumn::ROW ? header.nrow : header.ncol;
            if (ranger.first() < 1 || ranger.last() > max_count) {
                std::cerr << "Warning: Invalid range [" << range_str << "] is out of bounds, will be ignored." << std::endl;
                std::cerr << "The " << (row_or_column == RowORColumn::ROW ? "row" : "column") << " bounds of specified BioMXt(.bmxt) file is 1" << " to " << max_count << std::endl;
                continue;
            }
            specified_sum += ranger.size();
            container.push_back(std::move(ranger));
        }
    }
}

/**
 * @brief Pick ranges from option values
 * 
 * @param opt_values Option values
 * @param header File header
 * @param which Which ranges to pick (0 for row, 1 for column)
 * @param container Container to store picked ranges
 */
void pick_single(const std::vector<std::string>& opt_values, const biomxt::BiomxtFile& bmxt, std::vector<Range>& container, const RowORColumn row_or_column, size_t& specified_sum) {
    for (const auto& opt_value : opt_values) {
        size_t index = 0;
        const auto user_regex = std::regex(opt_value);
        for (const auto& name : (row_or_column == RowORColumn::ROW ? bmxt.get_row_names() : bmxt.get_column_names())) {
            if (std::regex_match(name, user_regex)) {
                container.emplace_back(index+1);
                specified_sum++;
            }
            index++;
        }
    }
}

void validate_range(
    size_t& head_count, const bool head_count_specified, 
    size_t& tail_count, const bool tail_count_specified, 
    const size_t max_limit, 
    const size_t default_count,
    const bool table_mode,
    const bool show_all
) {
    if (show_all) {
        head_count = max_limit;
        tail_count = 0;
    } else if (!head_count_specified && !tail_count_specified) {
        const size_t clamped_default = (default_count > max_limit) ? max_limit : default_count;
        if (table_mode) {
            head_count = clamped_default;
            tail_count = clamped_default;
        } else {
            head_count = max_limit;
            tail_count = 0;
        }
    }

    if (head_count + tail_count > max_limit) {
        head_count = max_limit;
        tail_count = 0;
    }
}

void pick_specified(
    cliapp::Command& cmd,
    const OutputMode& mode,
    std::vector<Range>& specified_ranges, 
    size_t& specified_sum,
    size_t& head_count,
    size_t& tail_count,
    bool& should_show_ellipsis,
    biomxt::BiomxtFile& bmxt, 
    const biomxt::FileHeader& header, 
    const RowORColumn row_or_column) {
        const cliapp::Option* num_opt = cmd.get_option(row_or_column == RowORColumn::ROW ? "--row-numbers" : "--column-numbers");
        const cliapp::Option* names_opt = cmd.get_option(row_or_column == RowORColumn::ROW ? "--row-names" : "--column-names");
        // Pick rows from --row-numbers
        if (num_opt && num_opt->provided()) {
            pick_ranges(num_opt->values(), header, specified_ranges, RowORColumn::ROW, specified_sum);
        }
        // Pick rows from --row-names
        if (names_opt && names_opt->provided()) {
            pick_single(names_opt->values(), bmxt, specified_ranges, RowORColumn::ROW, specified_sum);
        }
        if (specified_ranges.empty()) {
            specified_ranges.emplace_back(1, row_or_column == RowORColumn::ROW ? header.nrow : header.ncol);
            specified_sum = row_or_column == RowORColumn::ROW ? header.nrow : header.ncol;
        }
        // Check --head-rows and --tail-rows
        const cliapp::Option* head_opt = cmd.get_option(row_or_column == RowORColumn::ROW ? "--head-rows" : "--head-cols");
        const cliapp::Option* tail_opt = cmd.get_option(row_or_column == RowORColumn::ROW ? "--tail-rows" : "--tail-cols");
        const cliapp::Option* all_opt = cmd.get_option(row_or_column == RowORColumn::ROW ? "--all-rows" : "--all-cols");
        head_count = head_opt->provided() ? std::stoi(head_opt->values()[0]) : 0;
        tail_count = tail_opt->provided() ? std::stoi(tail_opt->values()[0]) : 0;
        validate_range(head_count, head_opt->provided(), tail_count, tail_opt->provided(), specified_sum, 2, mode == OutputMode::TABLE, all_opt->provided());
        should_show_ellipsis = mode == OutputMode::TABLE && (head_count + tail_count) < specified_sum && !head_opt->provided() && !tail_opt->provided();
}


bool biomxt::cli::read_command(cliapp::Command& cmd) {
    // Check input argument
    const cliapp::Argument* input_arg = cmd.get_argument("input");
    if (!input_arg || !input_arg->provided()) {
        std::cerr << "Error: Argument [input] is required." << std::endl;
        return false;
    }

    // Open bmxt file
    biomxt::BiomxtFile bmxt = biomxt::BiomxtFile(input_arg->value());
    if (!bmxt.is_open()) {
        std::cerr << "Error: Failed to open file [" << input_arg->value() << "]. " << bmxt.get_error_message() << std::endl;
        return false;
    }

    // Get file header
    const biomxt::FileHeader* header = bmxt.get_header();
    if (!header) {
        std::cerr << "Error: Failed to read file header [" << input_arg->value() << "]. " << bmxt.get_error_message() << std::endl;
        return false;
    }

    // Check show mode
    const cliapp::Option* mode_opt = cmd.get_option("--mode");
    const std::string mode_str = mode_opt ? mode_opt->values()[0] : "table";
    const OutputMode mode = mode_from_string(mode_str);
    if (mode == OutputMode::UNKNOWN) {
        std::cerr << "Error: Invalid output mode [" << mode_str << "]. Please use one of [table, csv, tsv, binary].\n";
        return false;
    }

    // Pick rows
    std::vector<Range> specified_rows;
    size_t specified_rows_sum = 0;
    size_t head_row_count = 0;
    size_t tail_row_count = 0;
    bool row_ellipsis = false;
    pick_specified(cmd, mode, specified_rows, specified_rows_sum, head_row_count, tail_row_count, row_ellipsis, bmxt, *header, RowORColumn::ROW);

    // Check target columns
    std::vector<Range> specified_cols;
    size_t specified_cols_sum = 0;
    size_t head_col_count = 0;
    size_t tail_col_count = 0;
    bool col_ellipsis = false;
    pick_specified(cmd, mode, specified_cols, specified_cols_sum, head_col_count, tail_col_count, col_ellipsis, bmxt, *header, RowORColumn::COLUMN);

    // Calculate max col_0 and col_x width for table mode
    size_t col_0_width = 0;
    size_t col_x_width = 0;
    size_t col_x_count = 0;
    if (mode == OutputMode::TABLE) {
        // Calculate col_0_width
        size_t seen_rows = 0;
        for (const auto& range : specified_rows) {
            for (const size_t number : range) {
                seen_rows++;
                if (!(seen_rows > head_row_count && seen_rows <= specified_rows_sum - tail_row_count)) {
                    size_t width = TrueString::String("[" + std::to_string(number) + "]" + bmxt.get_row_names()[number-1]).get_visual_width();
                    if (width > col_0_width) col_0_width = width;
                }
            }
        }
        // Calculate col_x_width
        size_t seen_cols = 0;
        for (const auto& range : specified_cols) {
            for (const size_t number : range) {
                seen_cols++;
                if (!(seen_cols > head_col_count && seen_cols <= specified_cols_sum - tail_col_count)) {
                    size_t width = TrueString::String("[" + std::to_string(number) + "]" + bmxt.get_column_names()[number-1]).get_visual_width();
                    if (width > col_x_width) col_x_width = width;
                    col_x_count++;
                }
            }
        }
    }
    col_0_width += 2;
    col_x_width += 2;

    // Print table header
    const size_t ellipsis_col_width = 5;
    size_t header_line_width = 0;
    if (mode == OutputMode::TABLE || mode == OutputMode::CSV || mode == OutputMode::TSV) {
        // Dash line
        header_line_width += col_0_width;
        header_line_width += (head_col_count + tail_col_count) * col_x_width;
        header_line_width += col_ellipsis ? ellipsis_col_width : 0;
        if (mode == OutputMode::TABLE) std::cout << std::string(header_line_width, '-') << std::endl;

        // Colnames line
        std::string colnames_line = mode == OutputMode::TABLE ? std::string(col_0_width, ' ') : "";
        size_t seen_cols = 0;
        bool shown_ellipsis = false;
        for (const auto& range : specified_cols) {
            for (const size_t col_num : range) {
                seen_cols++;
                if (seen_cols > head_col_count && seen_cols <= specified_cols_sum - tail_col_count) {
                    if (!shown_ellipsis && col_ellipsis) {
                        colnames_line += TrueString::String("...").fix_width(ellipsis_col_width, TrueString::EllipsisPos::RIGHT, TrueString::Alignment::MIDDLE);
                        shown_ellipsis = true;
                    }
                } else {
                    const std::string col_name = bmxt.get_column_names()[col_num-1];
                    if (mode == OutputMode::TABLE) {
                        const std::string col_num_str = "[" + std::to_string(col_num) + "]";
                        const TrueString::String colname_cell = TrueString::String(col_num_str + col_name);
                        colnames_line += colname_cell.fix_width(col_x_width, TrueString::EllipsisPos::RIGHT, TrueString::Alignment::MIDDLE);
                    } else {
                        colnames_line += mode == OutputMode::CSV ? "," : "\t";
                        colnames_line += col_name;
                    }
                }
            }
        }
        std::cout << colnames_line << std::endl;

        // Dash line
        if (mode == OutputMode::TABLE) std::cout << std::string(header_line_width, '-') << std::endl;
    }

    // Print rows
    std::vector<char> row_data;
    std::vector<char> compress_buffer;
    size_t seen_rows = 0;
    bool shown_row_ellipsis = false;
    const char separator = mode == OutputMode::CSV ? ',' : mode == OutputMode::TSV ? '\t' : ' ';
    for (const auto& range : specified_rows) {
        for (const size_t row_num : range) {
            seen_rows++;
            std::string row_line;
            // Ellipsis row
            if (seen_rows > head_row_count && seen_rows <= specified_rows_sum - tail_row_count) {
                if (!shown_row_ellipsis && row_ellipsis) {
                    row_line += TrueString::String("...").fix_width(col_0_width, TrueString::EllipsisPos::RIGHT, TrueString::Alignment::LEFT);
                    for (size_t i = 0; i < head_col_count; i++) {
                        row_line += TrueString::String("...").fix_width(col_x_width, TrueString::EllipsisPos::RIGHT, TrueString::Alignment::MIDDLE);
                    }
                    row_line += TrueString::String("...").fix_width(ellipsis_col_width, TrueString::EllipsisPos::RIGHT, TrueString::Alignment::MIDDLE);
                    for (size_t i = 0; i < tail_col_count; i++) {
                        row_line += TrueString::String("...").fix_width(col_x_width, TrueString::EllipsisPos::RIGHT, TrueString::Alignment::MIDDLE);
                    }
                    shown_row_ellipsis = true;
                    std::cout << row_line << std::endl;
                }
            // Normal row
            } else {
                // Row name
                const std::string row_name = bmxt.get_row_names()[row_num - 1];
                if (mode == OutputMode::TABLE) {
                    row_line += TrueString::String("[" + std::to_string(row_num) + "]" + row_name).fix_width(col_0_width, TrueString::EllipsisPos::RIGHT, TrueString::Alignment::LEFT);
                } else if (mode == OutputMode::CSV || mode == OutputMode::TSV) {
                    row_line += row_name;
                }

                // Row cells
                if(!bmxt.read_row_data(row_num - 1, row_data, &compress_buffer)) {
                    std::cerr << "Error: Read row " << row_num << " failed: " << bmxt.get_error_message() << std::endl;
                    return false;
                }
                biomxt::as_cells(row_data, header->dtype, [
                    &mode, 
                    &row_line, 
                    &head_col_count, 
                    &tail_col_count, 
                    &specified_cols_sum, 
                    &col_ellipsis, 
                    &ellipsis_col_width, 
                    &col_x_width,
                    &separator
                ](const auto& cells){
                    size_t seen_cols = 0;
                    bool shown_col_ellipsis = false;
                    for (const auto& cell : cells) {
                        seen_cols++;
                        if (seen_cols > head_col_count && seen_cols <= specified_cols_sum - tail_col_count) {
                            if (!shown_col_ellipsis && col_ellipsis) {
                                row_line += TrueString::String("...").fix_width(ellipsis_col_width, TrueString::EllipsisPos::RIGHT, TrueString::Alignment::MIDDLE);
                                shown_col_ellipsis = true;
                            }
                        } else {
                            if (mode == OutputMode::TABLE) {
                                row_line += TrueString::String(std::to_string(cell)).fix_width(col_x_width, TrueString::EllipsisPos::RIGHT, TrueString::Alignment::MIDDLE);
                            } else if (mode == OutputMode::BINARY) {

                                std::cout.write(reinterpret_cast<const char*>(&cell), sizeof(cell));
                            } else {
                                row_line += separator;
                                row_line += std::to_string(cell);
                                
                                // if (mode == OutputMode::LINE) row_line += " ";
                                // else if (mode == OutputMode::CSV) row_line += ",";
                                // else if (mode == OutputMode::TSV) row_line += "\t";
                            }
                        }
                    }
                });
                if (mode != OutputMode::BINARY) {
                    std::cout << row_line;
                    std::cout << std::endl;
                }
                // if (mode != OutputMode::LINE) 
            }
            
        }
    }

    if (mode == OutputMode::TABLE) std::cout << std::string(header_line_width, '-') << std::endl;

    return true;
}