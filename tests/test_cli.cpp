#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

namespace {

int g_failures = 0;
fs::path g_exe;
fs::path g_tmp;

void check_impl(const bool condition, const char* expression, const int line) {
    if (!condition) {
        std::cerr << "CHECK failed (line " << line << "): " << expression << std::endl;
        ++g_failures;
    }
}

void check_contains_impl(const std::string& haystack, const std::string& needle, const int line) {
    if (haystack.find(needle) == std::string::npos) {
        std::cerr << "CHECK_CONTAINS failed (line " << line << "): missing [" << needle << "]" << std::endl;
        ++g_failures;
    }
}

void check_not_contains_impl(const std::string& haystack, const std::string& needle, const int line) {
    if (haystack.find(needle) != std::string::npos) {
        std::cerr << "CHECK_NOT_CONTAINS failed (line " << line << "): unexpected [" << needle << "]" << std::endl;
        ++g_failures;
    }
}

#define CHECK(expr) check_impl((expr), #expr, __LINE__)
#define CHECK_CONTAINS(haystack, needle) check_contains_impl((haystack), (needle), __LINE__)
#define CHECK_NOT_CONTAINS(haystack, needle) check_not_contains_impl((haystack), (needle), __LINE__)

std::string quote_shell(const std::string& text) {
#ifdef _WIN32
    std::string quoted = "\"";
    for (const char c : text) {
        if (c == '"') quoted += "\\\"";
        else quoted += c;
    }
    quoted += "\"";
    return quoted;
#else
    std::string quoted = "'";
    for (const char c : text) {
        if (c == '\'') quoted += "'\\''";
        else quoted += c;
    }
    quoted += "'";
    return quoted;
#endif
}

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

void write_file(const fs::path& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary);
    out << content;
}

struct RunResult {
    int exit_code = -1;
    std::string out;
    std::string err;
};

RunResult run_cli(const std::vector<std::string>& args) {
    static int counter = 0;
    const fs::path out_path = g_tmp / ("stdout_" + std::to_string(counter) + ".tmp");
    const fs::path err_path = g_tmp / ("stderr_" + std::to_string(counter) + ".tmp");
    counter++;

    std::string command = quote_shell(g_exe.string());
    for (const std::string& arg : args) {
        command += " " + quote_shell(arg);
    }
    command += " > " + quote_shell(out_path.string()) + " 2> " + quote_shell(err_path.string());

    const int status = std::system(command.c_str());
    RunResult result;
#ifdef _WIN32
    result.exit_code = status;
#else
    if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result.exit_code = 128 + WTERMSIG(status);
    }
#endif
    result.out = read_file(out_path);
    result.err = read_file(err_path);
    return result;
}

uint16_t read_u16_le(const std::string& data, const size_t offset) {
    return static_cast<uint16_t>(
        static_cast<uint8_t>(data[offset]) |
        (static_cast<uint16_t>(static_cast<uint8_t>(data[offset + 1])) << 8)
    );
}

uint32_t read_u32_le(const std::string& data, const size_t offset) {
    return static_cast<uint32_t>(static_cast<uint8_t>(data[offset])) |
           (static_cast<uint32_t>(static_cast<uint8_t>(data[offset + 1])) << 8) |
           (static_cast<uint32_t>(static_cast<uint8_t>(data[offset + 2])) << 16) |
           (static_cast<uint32_t>(static_cast<uint8_t>(data[offset + 3])) << 24);
}

double read_f64_le(const std::string& data, const size_t offset) {
    uint64_t bits = 0;
    for (size_t i = 0; i < 8; ++i) {
        bits |= static_cast<uint64_t>(static_cast<uint8_t>(data[offset + i])) << (8 * i);
    }
    double value = 0.0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

const char* kCsv =
    "name,c1,c2,c3,c4,c5,c6\n"
    "r1,1234567.89,-9876543.21,0.1,1.2345679,123456789,0.000123456789\n"
    "r2,1,2,3,4,5,6\n"
    "r3,-10.5,20.25,30.125,40.0625,50.03125,60.015625\n"
    "r4,1000000,0.0000001,9999999,-1234567.5,42,43\n"
    "r5,7,8,9,10,11,12\n";

void test_pack_and_dump() {
    write_file(g_tmp / "data.csv", kCsv);
    std::string diff_csv = kCsv;
    {
        const std::string from = "r2,1,2,3,4,5,6";
        const std::string to = "r2,1,2,99.5,4,5,6";
        const size_t pos = diff_csv.find(from);
        CHECK(pos != std::string::npos);
        if (pos != std::string::npos) diff_csv.replace(pos, from.size(), to);
    }
    write_file(g_tmp / "data2.csv", diff_csv);

    auto pack = run_cli({"pack", (g_tmp / "data.csv").string(), "-o", (g_tmp / "data.bmxt").string(), "-t", "float64", "-f"});
    CHECK(pack.exit_code == 0);
    CHECK(fs::exists(g_tmp / "data.bmxt"));

    auto pack2 = run_cli({"pack", (g_tmp / "data2.csv").string(), "-o", (g_tmp / "data2.bmxt").string(), "-t", "float64", "-f"});
    CHECK(pack2.exit_code == 0);

    auto pack_lz4 = run_cli({"pack", (g_tmp / "data.csv").string(), "-o", (g_tmp / "data_lz4.bmxt").string(), "-t", "float64", "-a", "lz4", "-f"});
    CHECK(pack_lz4.exit_code == 0);

    auto dump = run_cli({"dump", (g_tmp / "data.bmxt").string(), "-o", (g_tmp / "dumped.csv").string(), "-f"});
    CHECK(dump.exit_code == 0);
    const std::string dumped = read_file(g_tmp / "dumped.csv");
    CHECK_CONTAINS(dumped, ",c1,c2,c3,c4,c5,c6\n");
    CHECK_CONTAINS(dumped, "r1,1234567.89,-9876543.21");
    CHECK_CONTAINS(dumped, "r5,7,8,9,10,11,12\n");
}

void test_pack_duplicate_warning() {
    write_file(g_tmp / "dup.csv",
        "name,a,a,b\n"
        "r1,1,2,3\n"
        "r1,4,5,6\n");
    auto result = run_cli({"pack", (g_tmp / "dup.csv").string(), "-o", (g_tmp / "dup.bmxt").string(), "-t", "int32", "-f"});
    CHECK(result.exit_code == 0);
    CHECK_CONTAINS(result.err, "Duplicate row name [r1]");
    CHECK_CONTAINS(result.err, "Duplicate column name [a]");
}

void test_read_selection_and_formatting() {
    auto csv_cols = run_cli({"read", (g_tmp / "data.bmxt").string(), "-c", "2,4", "-m", "csv"});
    CHECK(csv_cols.exit_code == 0);
    CHECK_CONTAINS(csv_cols.out, ",c2,c4\n");
    CHECK_CONTAINS(csv_cols.out, "r1,-9876543.21,1.2345679\n");
    CHECK_CONTAINS(csv_cols.out, "r2,2,4\n");
    CHECK_CONTAINS(csv_cols.out, "r3,20.25,40.0625\n");
    CHECK_CONTAINS(csv_cols.out, "r5,8,10\n");
    CHECK_NOT_CONTAINS(csv_cols.out, "123456789");

    auto regex_cols = run_cli({"read", (g_tmp / "data.bmxt").string(), "-C", "c[24]", "-r", "1,2", "-m", "csv"});
    CHECK(regex_cols.exit_code == 0);
    CHECK_CONTAINS(regex_cols.out, ",c2,c4\n");
    CHECK_CONTAINS(regex_cols.out, "r1,-9876543.21,1.2345679\n");
    CHECK_CONTAINS(regex_cols.out, "r2,2,4\n");
    CHECK_NOT_CONTAINS(regex_cols.out, "r3");

    auto table_cols = run_cli({"read", (g_tmp / "data.bmxt").string(), "-C", "c[24]", "-r", "1,2", "-m", "table"});
    CHECK(table_cols.exit_code == 0);
    CHECK_CONTAINS(table_cols.out, "[2]c2");
    CHECK_CONTAINS(table_cols.out, "[4]c4");
    CHECK_CONTAINS(table_cols.out, "-9876543.21");
    CHECK_CONTAINS(table_cols.out, "1.2345679");
    CHECK_NOT_CONTAINS(table_cols.out, "[1]c1");
    CHECK_NOT_CONTAINS(table_cols.out, "123456789");

    auto table_wide = run_cli({"read", (g_tmp / "data.bmxt").string(), "-r", "1", "-m", "table"});
    CHECK(table_wide.exit_code == 0);
    CHECK_CONTAINS(table_wide.out, "1234567.89");
    CHECK_CONTAINS(table_wide.out, "-9876543.21");
    CHECK_CONTAINS(table_wide.out, "0.000123456789");

    // Duplicated selections are kept by default, --unique-cols removes them
    // while preserving first-occurrence order.
    auto dup_cols = run_cli({"read", (g_tmp / "data.bmxt").string(), "-c", "1-2,2-3", "-r", "1", "-m", "csv"});
    CHECK(dup_cols.exit_code == 0);
    CHECK_CONTAINS(dup_cols.out, ",c1,c2,c2,c3\n");
    CHECK_CONTAINS(dup_cols.out, "r1,1234567.89,-9876543.21,-9876543.21,0.1\n");

    auto unique_cols = run_cli({"read", (g_tmp / "data.bmxt").string(), "-c", "1-2,2-3", "-r", "1", "--unique-cols", "-m", "csv"});
    CHECK(unique_cols.exit_code == 0);
    CHECK_CONTAINS(unique_cols.out, ",c1,c2,c3\n");
    CHECK_CONTAINS(unique_cols.out, "r1,1234567.89,-9876543.21,0.1\n");

    auto unique_rows = run_cli({"read", (g_tmp / "data.bmxt").string(), "-r", "1,1,2", "--unique-rows", "-c", "1", "-m", "csv"});
    CHECK(unique_rows.exit_code == 0);
    CHECK_CONTAINS(unique_rows.out, "r1,1234567.89\nr2,1\n");
    CHECK_NOT_CONTAINS(unique_rows.out, "r1,1234567.89\nr1");
}

void test_read_pagination_ellipsis() {
    auto rows = run_cli({"read", (g_tmp / "data.bmxt").string(), "-hr", "1", "-tr", "1", "-m", "table"});
    CHECK(rows.exit_code == 0);
    CHECK_CONTAINS(rows.out, "[1]r1");
    CHECK_CONTAINS(rows.out, "[5]r5");
    CHECK_CONTAINS(rows.out, "...");
    CHECK_NOT_CONTAINS(rows.out, "[2]r2");

    auto cols = run_cli({"read", (g_tmp / "data.bmxt").string(), "-r", "1", "-hc", "1", "-tc", "1", "-m", "table"});
    CHECK(cols.exit_code == 0);
    CHECK_CONTAINS(cols.out, "[1]c1");
    CHECK_CONTAINS(cols.out, "[6]c6");
    CHECK_CONTAINS(cols.out, "...");
    CHECK_NOT_CONTAINS(cols.out, "[2]c2");

    auto all = run_cli({"read", (g_tmp / "data.bmxt").string(), "-ar", "-ac", "-m", "table"});
    CHECK(all.exit_code == 0);
    CHECK_CONTAINS(all.out, "[1]r1");
    CHECK_CONTAINS(all.out, "[5]r5");
    CHECK_CONTAINS(all.out, "[6]c6");
    CHECK_NOT_CONTAINS(all.out, "...");

    // Rows paginated while all columns are shown: the ellipsis row must not
    // include an extra ellipsis column, so every table line has equal width.
    auto rows_only = run_cli({"read", (g_tmp / "data.bmxt").string(), "-hr", "1", "-tr", "1", "-ac", "-m", "table"});
    CHECK(rows_only.exit_code == 0);
    CHECK_CONTAINS(rows_only.out, "[6]c6");
    std::istringstream table_stream(rows_only.out);
    std::string table_line;
    size_t table_width = 0;
    while (std::getline(table_stream, table_line)) {
        if (table_width == 0) table_width = table_line.size();
        CHECK(table_line.size() == table_width);
    }
    CHECK(table_width > 0);
}

void test_read_invalid_inputs() {
    auto bad_head = run_cli({"read", (g_tmp / "data.bmxt").string(), "-hr", "abc"});
    CHECK(bad_head.exit_code == 1);
    CHECK_CONTAINS(bad_head.err, "Invalid --head-rows");

    auto bad_regex = run_cli({"read", (g_tmp / "data.bmxt").string(), "-R", "["});
    CHECK(bad_regex.exit_code == 1);
    CHECK_CONTAINS(bad_regex.err, "Invalid regex");

    auto bad_range = run_cli({"read", (g_tmp / "data.bmxt").string(), "-c", "1-2-3"});
    CHECK(bad_range.exit_code == 1);
    CHECK_CONTAINS(bad_range.err, "No valid or matched columns");
    CHECK_NOT_CONTAINS(bad_range.out, "[1]c1");

    auto out_of_bounds = run_cli({"read", (g_tmp / "data.bmxt").string(), "-c", "99"});
    CHECK(out_of_bounds.exit_code == 1);
    CHECK_CONTAINS(out_of_bounds.err, "No valid or matched columns");

    auto unmatched_regex = run_cli({"read", (g_tmp / "data.bmxt").string(), "-C", "nope"});
    CHECK(unmatched_regex.exit_code == 1);
    CHECK_CONTAINS(unmatched_regex.err, "No valid or matched columns");
}

void test_names_command() {
    auto names = run_cli({"colnames", (g_tmp / "data.bmxt").string(), "-n", "2-3"});
    CHECK(names.exit_code == 0);
    CHECK_CONTAINS(names.out, "[2] c2");
    CHECK_CONTAINS(names.out, "[3] c3");

    auto out_of_bounds = run_cli({"rownames", (g_tmp / "data.bmxt").string(), "-n", "1-99"});
    CHECK(out_of_bounds.exit_code == 0);
    CHECK_CONTAINS(out_of_bounds.out, "In total: 0 items.");
    CHECK_NOT_CONTAINS(out_of_bounds.out, "[1] r1");

    auto regex_count = run_cli({"colnames", (g_tmp / "data.bmxt").string(), "-e", "c[24]", "-c"});
    CHECK(regex_count.exit_code == 0);
    CHECK_CONTAINS(regex_count.out, "2\n");

    // Without -n/-e, list all names.
    auto all_colnames = run_cli({"colnames", (g_tmp / "data.bmxt").string()});
    CHECK(all_colnames.exit_code == 0);
    CHECK_CONTAINS(all_colnames.out, "[1] c1");
    CHECK_CONTAINS(all_colnames.out, "[6] c6");
    CHECK_CONTAINS(all_colnames.out, "In total: 6 items.");

    auto all_rownames = run_cli({"rownames", (g_tmp / "data.bmxt").string(), "-c"});
    CHECK(all_rownames.exit_code == 0);
    CHECK(all_rownames.out == "5\n");
}

void test_compare() {
    auto same = run_cli({"compare", (g_tmp / "data.bmxt").string(), (g_tmp / "data.bmxt").string()});
    CHECK(same.exit_code == 0);
    CHECK_CONTAINS(same.out, "Differences not found.");

    auto diff = run_cli({"compare", (g_tmp / "data.bmxt").string(), (g_tmp / "data2.bmxt").string()});
    CHECK(diff.exit_code == 1);
    CHECK_CONTAINS(diff.out, "Differences found.");

    auto diff_show = run_cli({"compare", (g_tmp / "data.bmxt").string(), (g_tmp / "data2.bmxt").string(), "-d"});
    CHECK(diff_show.exit_code == 1);
    CHECK_CONTAINS(diff_show.out, "99.5");
    CHECK_CONTAINS(diff_show.out, "c3");
    CHECK_NOT_CONTAINS(diff_show.out, "#Row");
    const size_t first_newline = diff_show.out.find('\n');
    if (first_newline != std::string::npos) {
        const size_t header_start = first_newline + 1;
        const size_t header_end = diff_show.out.find('\n', header_start);
        if (header_end != std::string::npos) {
            const std::string header = diff_show.out.substr(header_start, header_end - header_start);
            // Widths are 8 (NUM), 8 (ROWID), 16 (ROWNAME), ...
            CHECK(header.find("Row") == 8);
            CHECK(header.find("Name") == 16);
        } else {
            CHECK(false);
        }
    } else {
        CHECK(false);
    }

    auto diff_algo = run_cli({"compare", (g_tmp / "data.bmxt").string(), (g_tmp / "data_lz4.bmxt").string(), "-d"});
    CHECK(diff_algo.exit_code == 1);
    CHECK_CONTAINS(diff_algo.err, "Difference in algorithm: input1 is zstd, input2 is lz4");
    CHECK(diff_algo.err.find('\0') == std::string::npos);

    auto missing = run_cli({"compare", (g_tmp / "data.bmxt").string(), (g_tmp / "missing.bmxt").string()});
    CHECK(missing.exit_code == 2);
    CHECK_CONTAINS(missing.err, "Failed to open file");

    auto wrong_ext = run_cli({"compare", (g_tmp / "data.bmxt").string(), (g_tmp / "data.csv").string()});
    CHECK(wrong_ext.exit_code == 2);
    CHECK_CONTAINS(wrong_ext.err, "must be the same type");
}

void test_same_path_guard() {
    write_file(g_tmp / "same.csv", kCsv);
    auto pack_same = run_cli({"pack", (g_tmp / "same.csv").string(), "-o", (g_tmp / "same.csv").string(), "-f"});
    CHECK(pack_same.exit_code == 1);
    CHECK_CONTAINS(pack_same.err, "same as input file");
    CHECK(read_file(g_tmp / "same.csv") == kCsv);

    const std::string bmxt_bytes = read_file(g_tmp / "data.bmxt");
    write_file(g_tmp / "same.bmxt", bmxt_bytes);
    const std::string tricky_path = (g_tmp / "." / "same.bmxt").string();
    auto dump_same = run_cli({"dump", (g_tmp / "same.bmxt").string(), "-o", tricky_path, "-f"});
    CHECK(dump_same.exit_code == 1);
    CHECK_CONTAINS(dump_same.err, "same as input file");
    CHECK(read_file(g_tmp / "same.bmxt") == bmxt_bytes);
}

void test_pack_dump_temp_file() {
    // Failed conversion must not leave a temp file or clobber an existing output.
    write_file(g_tmp / "bad.csv", ",a,b\nr1,1\n");
    write_file(g_tmp / "keep_out.bmxt", "sentinel");
    auto bad_pack = run_cli({"pack", (g_tmp / "bad.csv").string(), "-o", (g_tmp / "keep_out.bmxt").string(), "-f"});
    CHECK(bad_pack.exit_code == 1);
    CHECK(read_file(g_tmp / "keep_out.bmxt") == "sentinel");
    CHECK(!fs::exists(g_tmp / "keep_out.bmxt.temp"));

    // Successful pack replaces the existing output and leaves no temp file.
    auto good_pack = run_cli({"pack", (g_tmp / "data.csv").string(), "-o", (g_tmp / "keep_out.bmxt").string(), "-t", "float64", "-f"});
    CHECK(good_pack.exit_code == 0);
    CHECK(!fs::exists(g_tmp / "keep_out.bmxt.temp"));
    CHECK(read_file(g_tmp / "keep_out.bmxt") != "sentinel");
}

void test_csv_escaping() {
    // Column and row names containing separators/quotes are quoted on output.
    write_file(g_tmp / "escape.csv",
        "name,\"a,1\",\"b\"\"q\"\n"
        "\"r,1\",1,2\n"
        "r2,3,4\n");
    auto pack = run_cli({"pack", (g_tmp / "escape.csv").string(), "-o", (g_tmp / "escape.bmxt").string(), "-t", "int32", "-f"});
    CHECK(pack.exit_code == 0);

    auto csv = run_cli({"read", (g_tmp / "escape.bmxt").string(), "-m", "csv"});
    CHECK(csv.exit_code == 0);
    CHECK_CONTAINS(csv.out, ",\"a,1\",\"b\"\"q\"\n");
    CHECK_CONTAINS(csv.out, "\"r,1\",1,2\n");
    CHECK_CONTAINS(csv.out, "r2,3,4\n");

    auto dump = run_cli({"dump", (g_tmp / "escape.bmxt").string(), "-o", (g_tmp / "escape_out.tsv").string(), "-f"});
    CHECK(dump.exit_code == 0);
    const std::string dumped = read_file(g_tmp / "escape_out.tsv");
    // .tsv output defaults to tab separator; the column name with a quote is
    // still quoted, while names containing only commas are left unquoted.
    CHECK_CONTAINS(dumped, "\ta,1\t\"b\"\"q\"\n");
    CHECK_CONTAINS(dumped, "r,1\t1\t2\n");

    // Repacking the dumped TSV round-trips the names and values.
    auto repack = run_cli({"pack", (g_tmp / "escape_out.tsv").string(), "-o", (g_tmp / "escape2.bmxt").string(), "-t", "int32", "-f"});
    CHECK(repack.exit_code == 0);
    auto dump2 = run_cli({"dump", (g_tmp / "escape2.bmxt").string(), "-o", (g_tmp / "escape_out2.tsv").string(), "-f"});
    CHECK(dump2.exit_code == 0);
    CHECK(read_file(g_tmp / "escape_out2.tsv") == dumped);
}

void test_help() {
    auto read_help = run_cli({"read", "--help"});
    CHECK(read_help.exit_code == 0);
    CHECK_CONTAINS(read_help.out, "Usage: biomxt read");
    CHECK_CONTAINS(read_help.out, "--help");

    auto pack_help = run_cli({"pack", "--help"});
    CHECK(pack_help.exit_code == 0);
    CHECK_CONTAINS(pack_help.out, "Usage: biomxt pack");
    CHECK_CONTAINS(pack_help.out, "--block-height");

    // For pack, -h remains the short form of --block-height.
    auto pack_short_h = run_cli({"pack", (g_tmp / "data.csv").string(), "-h"});
    CHECK(pack_short_h.exit_code == 1);
    CHECK_CONTAINS(pack_short_h.err, "requires a value");

    auto app_help = run_cli({"--help"});
    CHECK(app_help.exit_code == 0);
    CHECK_CONTAINS(app_help.out, "Commands:");
}

void test_binary_output() {
    auto result = run_cli({"read", (g_tmp / "data.bmxt").string(), "-m", "binary", "-r", "1,2", "-c", "2,4"});
    CHECK(result.exit_code == 0);
    const std::string& out = result.out;

    // 16-byte header + 4 * (4-byte length + 2-byte name) + 4 * 8-byte values.
    CHECK(out.size() == 72);
    if (out.size() != 72) return;

    CHECK(std::memcmp(out.data(), "BMXB", 4) == 0);
    CHECK(read_u16_le(out, 4) == 1);
    CHECK(static_cast<uint8_t>(out[6]) == 5);  // FLOAT64
    CHECK(static_cast<uint8_t>(out[7]) == 0);  // reserved
    CHECK(read_u32_le(out, 8) == 2);           // nrow
    CHECK(read_u32_le(out, 12) == 2);          // ncol

    size_t offset = 16;
    const std::vector<std::string> expected_names = {"c2", "c4", "r1", "r2"};
    for (const std::string& name : expected_names) {
        CHECK(offset + 4 <= out.size());
        if (offset + 4 > out.size()) return;
        const uint32_t length = read_u32_le(out, offset);
        offset += 4;
        CHECK(length == name.size());
        if (offset + length > out.size()) {
            CHECK(false);
            return;
        }
        CHECK(out.substr(offset, length) == name);
        offset += length;
    }

    const double expected_values[4] = {-9876543.21, 1.2345679, 2.0, 4.0};
    for (int i = 0; i < 4; ++i) {
        if (offset + 8 > out.size()) {
            CHECK(false);
            return;
        }
        const double value = read_f64_le(out, offset);
        offset += 8;
        CHECK(std::fabs(value - expected_values[i]) < 1e-9);
    }
    CHECK(offset == out.size());
}

void test_utf8_table_names() {
    // ASCII prefix + UTF-8 suffix must not trigger mixed-encoding warnings.
    const std::string cols = "name," "\xE6\xA0\xB7\xE6\x9C\xAC" "A," "\xE6\xA0\xB7\xE6\x9C\xAC" "B\n";
    const std::string row1 = "\xE5\xA4\x84\xE7\x90\x86" "1,1.5,2.5\n";
    const std::string row2 = "\xE5\xA4\x84\xE7\x90\x86" "2,3.5,4.5\n";
    write_file(g_tmp / "utf8.csv", cols + row1 + row2);
    auto pack = run_cli({"pack", (g_tmp / "utf8.csv").string(), "-o", (g_tmp / "utf8.bmxt").string(), "-f"});
    CHECK(pack.exit_code == 0);
    auto table = run_cli({"read", (g_tmp / "utf8.bmxt").string(), "-m", "table", "-ar", "-ac"});
    CHECK(table.exit_code == 0);
    CHECK_CONTAINS(table.out, "\xE6\xA0\xB7\xE6\x9C\xAC" "A");
    CHECK_CONTAINS(table.out, "\xE5\xA4\x84\xE7\x90\x86" "1");
    CHECK_NOT_CONTAINS(table.out, "Multi-encoding");
    CHECK_NOT_CONTAINS(table.err, "Multi-encoding");
    auto csv = run_cli({"read", (g_tmp / "utf8.bmxt").string(), "-m", "csv"});
    CHECK(csv.exit_code == 0);
    CHECK_CONTAINS(csv.out, "\xE6\xA0\xB7\xE6\x9C\xAC" "A");
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: test_cli <path-to-biomxt>" << std::endl;
        return 2;
    }
    g_exe = fs::absolute(argv[1]);
    const std::string unique = std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()
    );
    g_tmp = fs::temp_directory_path() / ("biomxt_cli_test_" + unique);
    std::error_code ec;
    fs::create_directories(g_tmp, ec);
    if (ec) {
        std::cerr << "Failed to create temp directory: " << g_tmp << ": " << ec.message() << std::endl;
        return 2;
    }

    test_pack_and_dump();
    test_pack_duplicate_warning();
    test_read_selection_and_formatting();
    test_read_pagination_ellipsis();
    test_read_invalid_inputs();
    test_names_command();
    test_compare();
    test_same_path_guard();
    test_pack_dump_temp_file();
    test_csv_escaping();
    test_utf8_table_names();
    test_help();
    test_binary_output();

    fs::remove_all(g_tmp, ec);

    if (g_failures > 0) {
        std::cerr << g_failures << " check(s) failed." << std::endl;
        return 1;
    }
    std::cout << "All CLI tests passed." << std::endl;
    return 0;
}
