#include "biomxt/cli/cmds/header.hpp"
#include "biomxt/cli/cliapp.hpp"
#include "biomxt/biomxt_file.hpp"


/**
 * @brief Print file header.
 * @param cmd Command object.
 * @return bool Success flag.
 */
bool biomxt::cli::header_command(cliapp::Command& cmd) {
    // Check input argument
    const cliapp::Argument* input = cmd.get_argument("input");
    if (!input || !input->provided()) return false;

    // Open bmxt file
    biomxt::BiomxtFile bmxt = BiomxtFile(input->value());
    if (!bmxt.is_open()) {
        std::cerr << "Error: Failed to open input file [" << input->value() << "]: " << bmxt.get_error_message() << std::endl;
        return false;
    }

    // Get file header
    const biomxt::FileHeader* header = bmxt.get_header();
    if (!header) {
        std::cerr << "Error: Failed to get file header." << std::endl;
        return false;
    }
    
    // Print header
    std::cout << header->to_string();
    
    // Release resources and return success
    bmxt.close();
    return true;
}
