#pragma once
#include "biomxt/cli/cliapp.hpp"


namespace biomxt::cli {
    /**
     * @brief Read names from input file
     * 
     * @param cmd Command object
     * @param which Which names to read (0 for rownames, 1 for colnames)
     * @return true if read names successfully, false otherwise
     */
    bool read_names(cliapp::Command& cmd, size_t which = 0);

    inline bool rownames_command(cliapp::Command& cmd) {return read_names(cmd, 0);}
    
    inline bool colnames_command(cliapp::Command& cmd) {return read_names(cmd, 1);}
    
}