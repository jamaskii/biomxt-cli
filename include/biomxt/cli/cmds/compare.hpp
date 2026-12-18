#pragma once
#include "biomxt/cli/cliapp.hpp"

#define COMPARE_COLUMN_WIDTH_NUM        8
#define COMPARE_COLUMN_WIDTH_ROWID      8
#define COMPARE_COLUMN_WIDTH_ROWNAME    16
#define COMPARE_COLUMN_WIDTH_COLID      8
#define COMPARE_COLUMN_WIDTH_COLNAME    16
#define COMPARE_COLUMN_WIDTH_INPUT1     12
#define COMPARE_COLUMN_WIDTH_INPUT2     12


namespace biomxt::cli {
    bool compare_command(cliapp::Command& cmd);
}