#include <vector>
#include <iostream>
#include "biomxt/cli/cliapp.hpp"
#include "biomxt/cli/cmds/dump.hpp"
#include "biomxt/cli/cmds/pack.hpp"
#include "biomxt/cli/cmds/compare.hpp"
#include "biomxt/cli/cmds/read.hpp"
#include "biomxt/cli/cmds/header.hpp"
#include "biomxt/cli/cmds/names.hpp"

#ifdef _WIN32
#include <windows.h>
#endif


int main(int argc, char *argv[])
{
    // Set console output and input encoding to UTF-8 on Windows
    #ifdef _WIN32
    if (!SetConsoleOutputCP(CP_UTF8)) {
        std::cerr << "Warning: Failed to set console output to UTF-8." << std::endl;
    }
    SetConsoleCP(CP_UTF8);
    #endif

    // Build CLI app
    cliapp::Command pack = cliapp::Command("pack", "Pack CSV/TSV to BioMXt(.bmxt) format");
    pack.add_argument(cliapp::Argument("input", "Input file path"));
    pack.add_option(cliapp::Option::option_with_value("--output", "-o", "Output file path", ""));
    pack.add_option(cliapp::Option::option_with_value("--block-width", "-w", "Block width, default: 512", "512"));
    pack.add_option(cliapp::Option::option_with_value("--block-height", "-h", "Block height, default: 512", "512"));
    pack.add_option(cliapp::Option::option_with_value("--algorithm", "-a", "Compression algorithm: zstd(default), gzip, lz4", "zstd"));
    pack.add_option(cliapp::Option::option_with_value("--separator", "-s", "Separator: ',' or '\\t'. Detect by file extension if not specified, and comma as default if detect failed.", ","));
    pack.add_option(cliapp::Option::option_with_value("--data-type", "-t", "Data type: int16, int32, int64, float32(default), float64", "float32"));
    pack.add_option(cliapp::Option::option_without_value("--overwrite", "-f", "Overwrite output file if exists"));

    cliapp::Command dump = cliapp::Command("dump", "Dump BioMXt(.bmxt) file to CSV/TSV format");
    dump.add_argument(cliapp::Argument("input", "Input file path"));
    dump.add_option(cliapp::Option::option_with_value("--output", "-o", "Output file path", ""));
    dump.add_option(cliapp::Option::option_with_value("--separator", "-s", "Separator: ',' or '\\t'. Default: detect by output extension (.tsv -> tab), comma otherwise", ","));
    dump.add_option(cliapp::Option::option_without_value("--overwrite", "-f", "Overwrite output file if exists"));

    cliapp::Command read = cliapp::Command("read", "Read cells from BioMXt(.bmxt) file.");
    read.add_argument(cliapp::Argument("input", "Input file path"));
    read.add_option(cliapp::Option::option_with_value("--row-numbers", "-r", "Rows match by numbers(start from 1) to be read, e.g. 1,2,3-5.", ""));
    read.add_option(cliapp::Option::option_with_value("--row-names", "-R", "Rows match by name to be read, regex supported.", ""));
    read.add_option(cliapp::Option::option_with_value("--col-numbers", "-c", "Columns match by numbers(start from 1) to be read, e.g. 1,2,3-5.", ""));
    read.add_option(cliapp::Option::option_with_value("--col-names", "-C", "Columns match by name to be read, regex supported.", ""));
    read.add_option(cliapp::Option::option_with_value("--mode", "-m", "Ouput mode: table(default), csv, tsv, binary", "table"));
    read.add_option(cliapp::Option::option_with_value("--head-rows", "-hr", "Show head x matched rows, default: table: 2, csv/tsv/binary: max.", "2"));
    read.add_option(cliapp::Option::option_with_value("--tail-rows", "-tr", "Show tail x matched rows, default: table: 2, csv/tsv/binary: max.", "2"));
    read.add_option(cliapp::Option::option_with_value("--head-cols", "-hc", "Show head x matched columns, default: table: 2, csv/tsv/binary: max.", "2"));
    read.add_option(cliapp::Option::option_with_value("--tail-cols", "-tc", "Show tail x matched columns, default: table: 2, line/binary: max.", "2"));
    read.add_option(cliapp::Option::option_without_value("--all-rows", "-ar", "Show all rows"));
    read.add_option(cliapp::Option::option_without_value("--all-cols", "-ac", "Show all columns"));
    read.add_option(cliapp::Option::option_without_value("--unique-rows", "-ur", "Remove duplicated selected rows (default: keep duplicates)"));
    read.add_option(cliapp::Option::option_without_value("--unique-cols", "-uc", "Remove duplicated selected columns (default: keep duplicates)"));

    cliapp::Command colnames = cliapp::Command("colnames", "Read column names from BioMXt(.bmxt) file");
    colnames.add_argument(cliapp::Argument("input", "Input BioMXt(.bmxt) file path"));
    colnames.add_option(cliapp::Option::option_with_value("--numbers", "-n", "Columns match by numbers(start from 1), e.g. 1,2,3-5.", ""));
    colnames.add_option(cliapp::Option::option_with_value("--regex", "-e", "Match column name by regex.", ""));
    colnames.add_option(cliapp::Option::option_without_value("--count-only", "-c", "Show count of specified/matched colnames only"));

    cliapp::Command rownames = cliapp::Command("rownames", "Read row names from BioMXt(.bmxt) file");
    rownames.add_argument(cliapp::Argument("input", "Input BioMXt(.bmxt) file path"));
    rownames.add_option(cliapp::Option::option_with_value("--numbers", "-n", "Rows match by numbers(start from 1), e.g. 1,2,3-5.", ""));
    rownames.add_option(cliapp::Option::option_with_value("--regex", "-e", "Match row name by regex.", ""));
    rownames.add_option(cliapp::Option::option_without_value("--count-only", "-c", "Show count of specified/matched rownames only"));

    cliapp::Command compare = cliapp::Command("compare", "Compare contents between two BioMXt(.bmxt) files. Index will start from 1");
    compare.add_argument(cliapp::Argument("input1", "Input file path 1"));
    compare.add_argument(cliapp::Argument("input2", "Input file path 2"));
    compare.add_option(cliapp::Option::option_without_value("--show-diff", "-d", "Show differences"));
    compare.add_option(cliapp::Option::option_without_value("--lazy", "-l", "Lazy compare: will stop at first difference occurrence."));

    cliapp::Command header = cliapp::Command("header", "Read header from BioMXt(.bmxt) file");
    header.add_argument(cliapp::Argument("input", "Input file path"));

    cliapp::App app = cliapp::App("biomxt", "0.1.0", "CLI tool of BioMXt. \nNote: All indices start from 1.");
    app.add_option(cliapp::Option::option_without_value("--version", "-v", "Print version"));
    app.add_option(cliapp::Option::option_without_value("--help", "-h", "Print help message"));
    app.add_command(&pack);
    app.add_command(&dump);
    app.add_command(&colnames);
    app.add_command(&rownames);
    app.add_command(&read);
    app.add_command(&compare);
    app.add_command(&header);

    // Check if CLI usage is valid
    if(!app.parse(argc, argv)) return 1;

    // Subcommand help was printed by the parser
    if (app.help_printed()) return 0;

    // Match every command
    if (header.provided()) return biomxt::cli::header_command(header) ? 0 : 1;
    else if (pack.provided()) return biomxt::cli::pack_command(pack) ? 0 : 1;
    else if (dump.provided()) return biomxt::cli::dump_command(dump) ? 0 : 1;
    else if (compare.provided()) return biomxt::cli::compare_command(compare);
    else if (rownames.provided()) return biomxt::cli::rownames_command(rownames) ? 0 : 1;
    else if (colnames.provided()) return biomxt::cli::colnames_command(colnames) ? 0 : 1;
    else if (read.provided()) return biomxt::cli::read_command(read) ? 0 : 1;
    
    // No command provided, check if option provided
    else {
        const cliapp::Option* help_opt = app.get_option("--help");
        const cliapp::Option* version_opt = app.get_option("--version");
        if (help_opt && help_opt->provided()) app.print_help();
        else if (version_opt && version_opt->provided()) std::cout << app.version << std::endl;
        else app.print_help();
        return 0;
    }
}