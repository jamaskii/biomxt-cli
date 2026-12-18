# biomxt-cli

Command-line tool for BioMXt (.bmxt): high-performance 2D matrix block-compression for bioinformatics.

BioMXt 的命令行工具，用于将 CSV/TSV 打包为 `.bmxt` 以及读取、查询 `.bmxt` 文件。核心功能由 [libbiomxt](https://github.com/jamaskii/libbiomxt) 提供。

> Note: All indices start from 1. 所有索引均从 1 开始。

## Build 构建

构建时会自动获取依赖：

- 如果本地存在同级目录 `../libbiomxt`，会直接使用它（方便联动开发）；
- 否则从 `https://github.com/jamaskii/libbiomxt.git` 拉取 `main` 分支；
- 也可通过 `-DLIBBIOMXT_SOURCE_DIR=/path/to/libbiomxt` 显式指定。

### Linux and macOS

```bash
chmod +x build.sh && ./build.sh
```

或手动：

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

产物位于 `build/bin/biomxt`。

### Windows

安装 `Microsoft Visual Studio`（2017 或更新版本），并启用 `Desktop development with C++` 工作负载（包含 `CMake`）。

1. 打开 `VS Command Prompt`（`开始菜单` -> `Visual Studio 20xx` -> `Developer Command Prompt for VS 20xx`）。
2. 在仓库根目录执行：

```bat
build.bat
```

产物位于 `build\bin\biomxt.exe`。

## Commands 命令

```
biomxt <command> [arguments] [options]
```

| 命令 | 说明 |
| --- | --- |
| `pack <input>` | 将 CSV/TSV 打包为 `.bmxt`（`-o`, `-w`, `-h`, `-a zstd(default)/gzip/lz4`, `-s`, `-t`, `-f`）；遇到重复的行名/列名会告警，按名称查找时使用首次出现的位置 |
| `dump <input>` | 将 `.bmxt` 导出为 CSV/TSV（`-o`, `-s`, `-f`） |
| `read <input>` | 读取指定行列（`-r`, `-R`, `-c`, `-C`, `-m`, `-hr`, `-tr`, `-hc`, `-tc`, `-ar`, `-ac`, `--unique-rows`, `--unique-cols`）；重复选择默认保留并重复输出，可用 `--unique-rows` / `--unique-cols` 去重 |
| `colnames <input>` | 读取列名（`-n`, `-e`, `-c`；不指定 `-n`/`-e` 时列出全部列名） |
| `rownames <input>` | 读取行名（`-n`, `-e`, `-c`；不指定 `-n`/`-e` 时列出全部行名） |
| `compare <input1> <input2>` | 比较两个 `.bmxt` 文件（`-d`, `-l`） |
| `header <input>` | 读取 `.bmxt` 文件头 |

查看帮助：`biomxt --help`；查看子命令帮助：`biomxt <command> --help`（`pack` 的 `-h` 是 `--block-height` 的简写，请使用 `--help`）。查看版本：`biomxt --version`。

`compare` 退出码：`0` 表示内容一致，`1` 表示发现差异，`2` 表示参数或文件读取错误。

`read`/`dump` 的 CSV/TSV 输出会对包含分隔符、引号或换行的行名/列名按 RFC 4180 规则加引号并转义（数值字段不转义）。`dump` 未指定 `-s` 时按输出文件扩展名选择分隔符（`.tsv` 用制表符，其余用逗号）。

### `read -m binary` 输出格式

二进制模式向 stdout 输出自描述的小端 BMXB 流，格式如下：

| 偏移 | 大小 | 字段 |
| --- | --- | --- |
| 0 | 4 | magic：`BMXB` |
| 4 | 2 | version（当前为 1，uint16 LE） |
| 6 | 1 | dtype（与 `biomxt::DataType` 一致：1=int16, 2=int32, 3=int64, 4=float32, 5=float64） |
| 7 | 1 | reserved（0） |
| 8 | 4 | 选中行数 nrow（uint32 LE） |
| 12 | 4 | 选中列数 ncol（uint32 LE） |
| 16 | 变长 | ncol 个列名：每个为 uint32 LE 长度 + UTF-8 字节 |
| ... | 变长 | nrow 个行名：每个为 uint32 LE 长度 + UTF-8 字节 |
| ... | 变长 | nrow × ncol 个单元格值，行优先、小端、按 dtype 编码 |

行列顺序与选择范围以及 head/tail 裁剪规则一致。

## Test 测试

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

关闭测试：配置时传入 `-DBUILD_TESTING=OFF`。
