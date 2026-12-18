#pragma once
#include "biomxt/cli/cliapp.hpp"

#define COMPARE_COLUMN_WIDTH_NUM        8
#define COMPARE_COLUMN_WIDTH_ROWID      8
#define COMPARE_COLUMN_WIDTH_ROWNAME    16
#define COMPARE_COLUMN_WIDTH_COLID      8
#define COMPARE_COLUMN_WIDTH_COLNAME    16
#define COMPARE_COLUMN_WIDTH_INPUT1     24
#define COMPARE_COLUMN_WIDTH_INPUT2     24


namespace biomxt::cli {
    /**
     * @brief Compare two .bmxt files.
     *
     * @return 0 if identical, 1 if differences are found, 2 on error.
     */
    int compare_command(cliapp::Command& cmd);
}
