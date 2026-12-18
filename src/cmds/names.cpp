#include "biomxt/cli/cmds/names.hpp"
#include "biomxt/cli/utils/range.hpp"
#include "biomxt/biomxt_file.hpp"
#include "biomxt/cli/utils/split.hpp"
#include <regex>


/**
 * @brief Read names from input file
 * 
 * @param cmd Command object
 * @param which Which names to read (0 for rownames, 1 for colnames)
 * @return true if read names successfully, false otherwise
 */
bool biomxt::cli::read_names(cliapp::Command& cmd, size_t which) {
    if (which != 0 && which != 1) {
        std::cerr << "Error: Invalid [which] value. Must be 0(rownames) or 1(colnames)." << std::endl;
        return false;
    }
    // Check if input argument is provided
    const auto* input_arg = cmd.get_argument("input");
    if (!input_arg || !input_arg->provided()) {
        std::cerr << "Error: Argument [input] is required." << std::endl;
        return false;
    }

    // Open input file
    biomxt::BiomxtFile bmxt = biomxt::BiomxtFile(input_arg->value());
    const biomxt::FileHeader* header;
    if (!bmxt.is_open()) {
        std::cerr << "Error: Failed to open file: " << input_arg->value() << std::endl;
        return false;
    }
    header = bmxt.get_header();
    if (!header) {
        std::cerr << "Error: Failed to read header from file: " << input_arg->value() << std::endl;
        return false;
    }

    // Check if count-only option is provided
    const auto* count_only_opt = cmd.get_option("--count-only");
    const bool count_only = count_only_opt && count_only_opt->provided();

    size_t total_count = 0;

    const auto* numbers_opt = cmd.get_option("--numbers");
    const auto* regex_opt = cmd.get_option("--regex");
    const bool has_numbers = numbers_opt && numbers_opt->provided();
    const bool has_regex = regex_opt && regex_opt->provided();

    // Without -n or -e, list all names.
    if (!has_numbers && !has_regex) {
        const auto& names = which == 0 ? bmxt.get_row_names() : bmxt.get_column_names();
        for (size_t index = 0; index < names.size(); ++index) {
            if (!count_only) std::cout << "[" << index + 1 << "] " << names[index] << " " << std::endl;
            total_count++;
        }
    }

    // Print names from numbers option
    if (has_numbers) {
        // Get "1,5,8-15"
        for (const auto& num_opt_value : numbers_opt->values()) {
            // Split to ["1", "5", "8-15"]
            for (const auto& range_str : split(num_opt_value, ',')) {
                // Parse range
                Range ranger = Range(range_str);
                // Check format
                if (ranger.empty()) ranger = Range(range_str + '-' + range_str);
                if (ranger.empty()) {
                    std::cerr << "Warning: Invalid range [" << range_str << "] will be ignored." << std::endl;
                    continue;
                }
                // Check bounds
                const uint32_t max_count = which == 0 ? header->nrow : header->ncol;
                if (ranger.first() < 1 || ranger.last() > max_count) {
                    std::cerr << "Warning: Invalid range [" << range_str << "] is out of bounds, will be ignored." << std::endl;
                    std::cerr << "The " << (which == 0 ? "row" : "column") << " bounds of specified BioMXt(.bmxt) file is 1" << " to " << max_count << std::endl;
                    continue;
                }
                // Check pass
                for (const size_t index : ranger) {
                    if (!count_only) {
                        std::cout << "[" << index << "] ";
                        if (which == 0) std::cout << bmxt.get_row_names()[index-1];
                        else std::cout << bmxt.get_column_names()[index-1];
                        std::cout << " " << std::endl;
                    }
                    total_count++;
                }
            }
        }
    }

    // Print names from regex option
    if (has_regex) {
        const auto& names = which == 0 ? bmxt.get_row_names() : bmxt.get_column_names();
        for (const auto& regex_opt_value : regex_opt->values()) {
            try {
                const auto user_regex = std::regex(regex_opt_value);
                size_t index = 0;
                for (const auto& name : names) {
                    if (std::regex_match(name, user_regex)) {
                        if (!count_only) std::cout << "[" << index+1 << "] " << name << " " << std::endl;
                        total_count++;
                    }
                    index++;
                }
            } catch (const std::regex_error& e) {
                std::cerr << "Error: Invalid regex [" << regex_opt_value << "]: " << e.what() << std::endl;
                return false;
            }
        }
    }

    // Print total count
    if (count_only) std::cout << total_count << std::endl;
    else std::cout << "In total: " << total_count << " items." << std::endl;
    return true;
}
