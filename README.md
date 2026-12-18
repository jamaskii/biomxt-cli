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
| `read <input>` | 读取指定行列（`-r`, `-R`, `-c`, `-C`, `-m`, `-hr`, `-tr`, `-hc`, `-tc`, `-ar`, `-ac`） |
| `colnames <input>` | 读取列名（`-n`, `-e`, `-c`） |
| `rownames <input>` | 读取行名（`-n`, `-e`, `-c`） |
| `compare <input1> <input2>` | 比较两个 `.bmxt` 文件（`-d`, `-l`） |
| `header <input>` | 读取 `.bmxt` 文件头 |

查看帮助：`biomxt --help`，查看版本：`biomxt --version`。

`compare` 退出码：`0` 表示内容一致，`1` 表示发现差异，`2` 表示参数或文件读取错误。
