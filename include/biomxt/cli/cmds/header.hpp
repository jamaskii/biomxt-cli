#pragma once
#include "biomxt/cli/cliapp.hpp"


namespace biomxt::cli {
    /**
     * @brief Print file header.
     * @param cmd Command object.
     * @return int Exit code.
     */
    bool header_command(cliapp::Command& cmd);
}
