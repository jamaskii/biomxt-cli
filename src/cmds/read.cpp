#include "biomxt/cli/cmds/read.hpp"
#include "biomxt/biomxt_file.hpp"
#include "biomxt/cli/utils/range.hpp"
#include "biomxt/cli/utils/split.hpp"
#include "biomxt/cli/utils/format.hpp"
#include "biomxt/cli/utils/parse.hpp"
#include <regex>
#include "biomxt/cli/utils/display_string.hpp"
#include "biomxt/struct/cells.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <unordered_set>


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
 * @param container Container to store picked ranges
 * @param row_or_column Which ranges to pick (row or column)
 * @param specified_sum Sum of picked range sizes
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
                std::cerr << "Warning: Invalid range [" << range_str << "] will be ignored." << std::endl;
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
 * @brief Pick row/column indices matching names (regex)
 * 
 * @param opt_values Option values
 * @param bmxt Opened BioMXt file
 * @param container Container to store picked ranges
 * @param row_or_column Which names to match (row or column)
 * @param specified_sum Sum of picked range sizes
 * @return true on success, false on invalid regex
 */
bool pick_single(const std::vector<std::string>& opt_values, const biomxt::BiomxtFile& bmxt, std::vector<Range>& container, const RowORColumn row_or_column, size_t& specified_sum) {
    const auto& names = row_or_column == RowORColumn::ROW ? bmxt.get_row_names() : bmxt.get_column_names();
    for (const auto& opt_value : opt_values) {
        try {
            const auto user_regex = std::regex(opt_value);
            size_t index = 0;
            for (const auto& name : names) {
                if (std::regex_match(name, user_regex)) {
                    container.emplace_back(index+1);
                    specified_sum++;
                }
                index++;
            }
        } catch (const std::regex_error& e) {
            std::cerr << "Error: Invalid regex [" << opt_value << "]: " << e.what() << std::endl;
            return false;
        }
    }
    return true;
}

/**
 * @brief Remove duplicated indices while keeping first-occurrence order.
 */
void make_unique(std::vector<Range>& ranges, size_t& specified_sum) {
    std::unordered_set<size_t> seen;
    std::vector<Range> unique_ranges;
    unique_ranges.reserve(ranges.size());
    size_t total = 0;
    for (const auto& range : ranges) {
        for (const size_t value : range) {
            if (seen.insert(value).second) {
                unique_ranges.emplace_back(value);
                total++;
            }
        }
    }
    ranges = std::move(unique_ranges);
    specified_sum = total;
}

/**
 * @brief Check whether the seen-th item is displayed (not hidden by head/tail trimming).
 */
bool is_shown(const size_t seen, const size_t head_count, const size_t total_count, const size_t tail_count) {
    const size_t tail_begin = total_count > tail_count ? total_count - tail_count : 0;
    return !(seen > head_count && seen <= tail_begin);
}

// ---------------------------------------------------------------------------
// Binary output (BMXB): self-describing little-endian container.
//
// Layout:
//   magic[4]          = "BMXB"
//   version           = uint16 little-endian (currently 1)
//   dtype             = uint8 (same codes as biomxt::DataType)
//   reserved          = uint8 (0)
//   nrow              = uint32 little-endian (selected rows)
//   ncol              = uint32 little-endian (selected columns)
//   ncol column names : each is uint32 little-endian length + bytes
//   nrow row names    : each is uint32 little-endian length + bytes
//   cells             : nrow * ncol values, row-major, little-endian
// ---------------------------------------------------------------------------
constexpr char kBinaryMagic[4] = {'B', 'M', 'X', 'B'};
constexpr uint16_t kBinaryVersion = 1;

bool host_is_little_endian() {
    const uint16_t value = 1;
    unsigned char bytes[sizeof(value)];
    std::memcpy(bytes, &value, sizeof(value));
    return bytes[0] == 1;
}

bool write_bytes(const void* data, const size_t size) {
    if (size == 0) return true;
    std::cout.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    return static_cast<bool>(std::cout);
}

bool write_u16_le(const uint16_t value) {
    const char bytes[2] = {
        static_cast<char>(value & 0xFF),
        static_cast<char>((value >> 8) & 0xFF),
    };
    return write_bytes(bytes, sizeof(bytes));
}

bool write_u32_le(const uint32_t value) {
    const char bytes[4] = {
        static_cast<char>(value & 0xFF),
        static_cast<char>((value >> 8) & 0xFF),
        static_cast<char>((value >> 16) & 0xFF),
        static_cast<char>((value >> 24) & 0xFF),
    };
    return write_bytes(bytes, sizeof(bytes));
}

bool write_u8(const uint8_t value) {
    const char byte = static_cast<char>(value);
    return write_bytes(&byte, 1);
}

bool write_string_le(const std::string& text) {
    if (text.size() > std::numeric_limits<uint32_t>::max()) return false;
    return write_u32_le(static_cast<uint32_t>(text.size())) && write_bytes(text.data(), text.size());
}

bool write_binary_output(
    biomxt::BiomxtFile& bmxt,
    const biomxt::FileHeader& header,
    const std::vector<size_t>& row_numbers,
    const std::vector<size_t>& col_numbers
) {
#ifdef _WIN32
    SET_BINARY_MODE(FILENO(stdout));
#endif
    if (row_numbers.size() > std::numeric_limits<uint32_t>::max() ||
        col_numbers.size() > std::numeric_limits<uint32_t>::max()) {
        std::cerr << "Error: Selection is too large for binary output." << std::endl;
        return false;
    }

    const bool write_header_ok =
        write_bytes(kBinaryMagic, sizeof(kBinaryMagic)) &&
        write_u16_le(kBinaryVersion) &&
        write_u8(static_cast<uint8_t>(header.dtype)) &&
        write_u8(0) &&
        write_u32_le(static_cast<uint32_t>(row_numbers.size())) &&
        write_u32_le(static_cast<uint32_t>(col_numbers.size()));
    if (!write_header_ok) {
        std::cerr << "Error: Failed to write binary header to stdout." << std::endl;
        return false;
    }

    const auto& colnames = bmxt.get_column_names();
    for (const size_t col_num : col_numbers) {
        if (!write_string_le(colnames[col_num - 1])) {
            std::cerr << "Error: Failed to write column name to stdout." << std::endl;
            return false;
        }
    }
    const auto& rownames = bmxt.get_row_names();
    for (const size_t row_num : row_numbers) {
        if (!write_string_le(rownames[row_num - 1])) {
            std::cerr << "Error: Failed to write row name to stdout." << std::endl;
            return false;
        }
    }

    const bool little_endian = host_is_little_endian();
    std::vector<char> row_data;
    std::vector<char> compress_buffer;
    for (const size_t row_num : row_numbers) {
        if (!bmxt.read_row_data(static_cast<uint32_t>(row_num - 1), row_data, &compress_buffer)) {
            std::cerr << "Error: Read row " << row_num << " failed: " << bmxt.get_error_message() << std::endl;
            return false;
        }
        try {
            biomxt::as_cells(row_data, header.dtype, [&](const auto& cells) {
                using T = typename std::decay_t<decltype(cells)>::value_type;
                if (little_endian) {
                    std::vector<T> values;
                    values.reserve(col_numbers.size());
                    for (const size_t col_num : col_numbers) {
                        values.push_back(cells[col_num - 1]);
                    }
                    std::cout.write(
                        reinterpret_cast<const char*>(values.data()),
                        static_cast<std::streamsize>(values.size() * sizeof(T))
                    );
                } else {
                    for (const size_t col_num : col_numbers) {
                        const T value = cells[col_num - 1];
                        unsigned char bytes[sizeof(T)];
                        std::memcpy(bytes, &value, sizeof(T));
                        std::reverse(bytes, bytes + sizeof(T));
                        std::cout.write(reinterpret_cast<const char*>(bytes), static_cast<std::streamsize>(sizeof(T)));
                    }
                }
            });
        } catch (const std::exception& e) {
            std::cerr << "Error: Failed to encode row " << row_num << " for binary output: " << e.what() << std::endl;
            return false;
        }
        if (!std::cout) {
            std::cerr << "Error: Failed to write row " << row_num << " to stdout." << std::endl;
            return false;
        }
    }

    std::cout.flush();
    if (!std::cout) {
        std::cerr << "Error: Failed to flush binary output to stdout." << std::endl;
        return false;
    }
    return true;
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

    if (head_count > max_limit) head_count = max_limit;
    if (tail_count > max_limit) tail_count = max_limit;
    if (head_count > max_limit - tail_count) {
        head_count = max_limit;
        tail_count = 0;
    }
}

bool pick_specified(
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
        const bool is_row = row_or_column == RowORColumn::ROW;
        const cliapp::Option* num_opt = cmd.get_option(is_row ? "--row-numbers" : "--col-numbers");
        const cliapp::Option* names_opt = cmd.get_option(is_row ? "--row-names" : "--col-names");
        const bool selection_requested =
            (num_opt && num_opt->provided()) || (names_opt && names_opt->provided());
        // Pick rows/columns from numbers option
        if (num_opt && num_opt->provided()) {
            pick_ranges(num_opt->values(), header, specified_ranges, row_or_column, specified_sum);
        }
        // Pick rows/columns from names option
        if (names_opt && names_opt->provided()) {
            if (!pick_single(names_opt->values(), bmxt, specified_ranges, row_or_column, specified_sum)) {
                return false;
            }
        }
        if (specified_ranges.empty()) {
            if (selection_requested) {
                std::cerr << "Error: No valid or matched " << (is_row ? "rows" : "columns") << " selected." << std::endl;
                return false;
            }
            specified_ranges.emplace_back(1, is_row ? header.nrow : header.ncol);
            specified_sum = is_row ? header.nrow : header.ncol;
        }
        // Optionally drop duplicated indices; by default duplicates are kept
        // so that e.g. overlapping ranges are output repeatedly.
        const cliapp::Option* unique_opt = cmd.get_option(is_row ? "--unique-rows" : "--unique-cols");
        if (selection_requested && unique_opt && unique_opt->provided()) {
            make_unique(specified_ranges, specified_sum);
        }
        // Check --head-rows/--tail-rows or --head-cols/--tail-cols
        const cliapp::Option* head_opt = cmd.get_option(is_row ? "--head-rows" : "--head-cols");
        const cliapp::Option* tail_opt = cmd.get_option(is_row ? "--tail-rows" : "--tail-cols");
        const cliapp::Option* all_opt = cmd.get_option(is_row ? "--all-rows" : "--all-cols");
        const bool head_specified = head_opt && head_opt->provided();
        const bool tail_specified = tail_opt && tail_opt->provided();
        size_t parsed_head = 0;
        size_t parsed_tail = 0;
        if (head_specified && !biomxt::cli::parse_size(head_opt->values()[0], parsed_head)) {
            std::cerr << "Error: Invalid " << head_opt->name << " value [" << head_opt->values()[0] << "]." << std::endl;
            return false;
        }
        if (tail_specified && !biomxt::cli::parse_size(tail_opt->values()[0], parsed_tail)) {
            std::cerr << "Error: Invalid " << tail_opt->name << " value [" << tail_opt->values()[0] << "]." << std::endl;
            return false;
        }
        head_count = parsed_head;
        tail_count = parsed_tail;
        validate_range(head_count, head_specified, tail_count, tail_specified, specified_sum, 2, mode == OutputMode::TABLE, all_opt && all_opt->provided());
        should_show_ellipsis = mode == OutputMode::TABLE && (head_count + tail_count) < specified_sum;
        return true;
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
    if (!pick_specified(cmd, mode, specified_rows, specified_rows_sum, head_row_count, tail_row_count, row_ellipsis, bmxt, *header, RowORColumn::ROW)) {
        return false;
    }

    // Check target columns
    std::vector<Range> specified_cols;
    size_t specified_cols_sum = 0;
    size_t head_col_count = 0;
    size_t tail_col_count = 0;
    bool col_ellipsis = false;
    if (!pick_specified(cmd, mode, specified_cols, specified_cols_sum, head_col_count, tail_col_count, col_ellipsis, bmxt, *header, RowORColumn::COLUMN)) {
        return false;
    }

    // Binary mode writes a self-describing BMXB stream with metadata.
    if (mode == OutputMode::BINARY) {
        std::vector<size_t> output_rows;
        std::vector<size_t> output_cols;
        size_t seen = 0;
        for (const auto& range : specified_rows) {
            for (const size_t row_num : range) {
                seen++;
                if (is_shown(seen, head_row_count, specified_rows_sum, tail_row_count)) {
                    output_rows.push_back(row_num);
                }
            }
        }
        seen = 0;
        for (const auto& range : specified_cols) {
            for (const size_t col_num : range) {
                seen++;
                if (is_shown(seen, head_col_count, specified_cols_sum, tail_col_count)) {
                    output_cols.push_back(col_num);
                }
            }
        }
        return write_binary_output(bmxt, *header, output_rows, output_cols);
    }

    // Calculate max col_0 and col_x width for table mode
    size_t col_0_width = 0;
    size_t col_x_width = 0;
    if (mode == OutputMode::TABLE) {
        // Calculate col_0_width
        size_t seen_rows = 0;
        for (const auto& range : specified_rows) {
            for (const size_t number : range) {
                seen_rows++;
                if (is_shown(seen_rows, head_row_count, specified_rows_sum, tail_row_count)) {
                    size_t width = biomxt::cli::DisplayString("[" + std::to_string(number) + "]" + bmxt.get_row_names()[number-1]).get_visual_width();
                    if (width > col_0_width) col_0_width = width;
                }
            }
        }
        // Calculate col_x_width from column headers
        size_t seen_cols = 0;
        for (const auto& range : specified_cols) {
            for (const size_t number : range) {
                seen_cols++;
                if (is_shown(seen_cols, head_col_count, specified_cols_sum, tail_col_count)) {
                    size_t width = biomxt::cli::DisplayString("[" + std::to_string(number) + "]" + bmxt.get_column_names()[number-1]).get_visual_width();
                    if (width > col_x_width) col_x_width = width;
                }
            }
        }
        // Widen col_x_width so displayed numeric values are never truncated.
        size_t max_cell_width = 0;
        std::vector<char> width_row_data;
        std::vector<char> width_compress_buffer;
        size_t width_seen_rows = 0;
        for (const auto& range : specified_rows) {
            for (const size_t row_num : range) {
                width_seen_rows++;
                if (!is_shown(width_seen_rows, head_row_count, specified_rows_sum, tail_row_count)) {
                    continue;
                }
                if (!bmxt.read_row_data(static_cast<uint32_t>(row_num - 1), width_row_data, &width_compress_buffer)) {
                    std::cerr << "Error: Read row " << row_num << " failed: " << bmxt.get_error_message() << std::endl;
                    return false;
                }
                biomxt::as_cells(width_row_data, header->dtype, [&](const auto& cells) {
                    size_t width_seen_cols = 0;
                    for (const auto& col_range : specified_cols) {
                        for (const size_t col_num : col_range) {
                            width_seen_cols++;
                            if (!is_shown(width_seen_cols, head_col_count, specified_cols_sum, tail_col_count)) {
                                continue;
                            }
                            const std::string cell_str = biomxt::cli::format_cell(cells[col_num - 1]);
                            if (cell_str.size() > max_cell_width) max_cell_width = cell_str.size();
                        }
                    }
                });
            }
        }
        if (max_cell_width > col_x_width) col_x_width = max_cell_width;
        col_0_width += 2;
        col_x_width += 2;
    } else {
        col_0_width += 2;
        col_x_width += 2;
    }

    // Print table header
    const size_t ellipsis_col_width = 5;
    const char separator = mode == OutputMode::CSV ? ',' : mode == OutputMode::TSV ? '\t' : ' ';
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
                if (!is_shown(seen_cols, head_col_count, specified_cols_sum, tail_col_count)) {
                    if (!shown_ellipsis && col_ellipsis) {
                        colnames_line += biomxt::cli::DisplayString("...").fix_width(ellipsis_col_width, biomxt::cli::DisplayString::EllipsisPos::RIGHT, biomxt::cli::DisplayString::Alignment::MIDDLE);
                        shown_ellipsis = true;
                    }
                } else {
                    const std::string col_name = bmxt.get_column_names()[col_num-1];
                    if (mode == OutputMode::TABLE) {
                        const std::string col_num_str = "[" + std::to_string(col_num) + "]";
                        const biomxt::cli::DisplayString colname_cell = biomxt::cli::DisplayString(col_num_str + col_name);
                        colnames_line += colname_cell.fix_width(col_x_width, biomxt::cli::DisplayString::EllipsisPos::RIGHT, biomxt::cli::DisplayString::Alignment::MIDDLE);
                    } else {
                        colnames_line += separator;
                        colnames_line += biomxt::cli::escape_csv_field(col_name, separator);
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
    for (const auto& range : specified_rows) {
        for (const size_t row_num : range) {
            seen_rows++;
            std::string row_line;
            // Ellipsis row
            if (!is_shown(seen_rows, head_row_count, specified_rows_sum, tail_row_count)) {
                if (!shown_row_ellipsis && row_ellipsis) {
                    row_line += biomxt::cli::DisplayString("...").fix_width(col_0_width, biomxt::cli::DisplayString::EllipsisPos::RIGHT, biomxt::cli::DisplayString::Alignment::LEFT);
                    for (size_t i = 0; i < head_col_count; i++) {
                        row_line += biomxt::cli::DisplayString("...").fix_width(col_x_width, biomxt::cli::DisplayString::EllipsisPos::RIGHT, biomxt::cli::DisplayString::Alignment::MIDDLE);
                    }
                    if (col_ellipsis) {
                        row_line += biomxt::cli::DisplayString("...").fix_width(ellipsis_col_width, biomxt::cli::DisplayString::EllipsisPos::RIGHT, biomxt::cli::DisplayString::Alignment::MIDDLE);
                    }
                    for (size_t i = 0; i < tail_col_count; i++) {
                        row_line += biomxt::cli::DisplayString("...").fix_width(col_x_width, biomxt::cli::DisplayString::EllipsisPos::RIGHT, biomxt::cli::DisplayString::Alignment::MIDDLE);
                    }
                    shown_row_ellipsis = true;
                    std::cout << row_line << std::endl;
                }
            // Normal row
            } else {
                // Row name
                const std::string row_name = bmxt.get_row_names()[row_num - 1];
                if (mode == OutputMode::TABLE) {
                    row_line += biomxt::cli::DisplayString("[" + std::to_string(row_num) + "]" + row_name).fix_width(col_0_width, biomxt::cli::DisplayString::EllipsisPos::RIGHT, biomxt::cli::DisplayString::Alignment::LEFT);
                } else if (mode == OutputMode::CSV || mode == OutputMode::TSV) {
                    row_line += biomxt::cli::escape_csv_field(row_name, separator);
                }

                // Row cells
                if(!bmxt.read_row_data(static_cast<uint32_t>(row_num - 1), row_data, &compress_buffer)) {
                    std::cerr << "Error: Read row " << row_num << " failed: " << bmxt.get_error_message() << std::endl;
                    return false;
                }
                biomxt::as_cells(row_data, header->dtype, [
                    &mode, 
                    &row_line, 
                    &head_col_count, 
                    &tail_col_count, 
                    &specified_cols,
                    &specified_cols_sum, 
                    &col_ellipsis, 
                    &ellipsis_col_width, 
                    &col_x_width,
                    &separator
                ](const auto& cells){
                    size_t seen_cols = 0;
                    bool shown_col_ellipsis = false;
                    for (const auto& col_range : specified_cols) {
                        for (const size_t col_num : col_range) {
                            seen_cols++;
                            if (!is_shown(seen_cols, head_col_count, specified_cols_sum, tail_col_count)) {
                                if (!shown_col_ellipsis && col_ellipsis) {
                                    row_line += biomxt::cli::DisplayString("...").fix_width(ellipsis_col_width, biomxt::cli::DisplayString::EllipsisPos::RIGHT, biomxt::cli::DisplayString::Alignment::MIDDLE);
                                    shown_col_ellipsis = true;
                                }
                            } else {
                                const auto& cell = cells[col_num - 1];
                                if (mode == OutputMode::TABLE) {
                                    row_line += biomxt::cli::DisplayString(biomxt::cli::format_cell(cell)).fix_width(col_x_width, biomxt::cli::DisplayString::EllipsisPos::RIGHT, biomxt::cli::DisplayString::Alignment::MIDDLE);
                                } else {
                                    row_line += separator;
                                    row_line += biomxt::cli::format_cell(cell);
                                }
                            }
                        }
                    }
                });
                std::cout << row_line;
                std::cout << std::endl;
            }
            
        }
    }

    if (mode == OutputMode::TABLE) std::cout << std::string(header_line_width, '-') << std::endl;

    return true;
}
