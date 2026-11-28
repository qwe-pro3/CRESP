# 可复现的本地构建

依赖放在工作区 `.deps/`，二进制放在 `build/`，不需要系统级安装。

```bash
./scripts/bootstrap.sh
./scripts/build.sh
./build/tackle --help
```

如果默认 `python3` 没有 `venv`，可以指定已有的 Python：

```bash
TACKLE_PYTHON=/absolute/path/to/python3 ./scripts/bootstrap.sh
```

依赖版本由 `scripts/dependencies.lock.env` 固定：CMake 3.31.6、Boost
1.81.0，以及上游仓库内含的 Eigen 3.4.0。Boost 压缩包下载后先验证
SHA256，再编译 `program_options`、`filesystem`、`system` 静态库。
Eigen 默认使用仓库内含版本；只有显式传入
`-DTACKLE_USE_BUNDLED_EIGEN=OFF` 才会寻找系统 Eigen。

编译器使用系统 C++ 编译器（C++14）。首次验证环境为 macOS arm64、
Apple Clang 21.0.0。跨机器实验需另记录操作系统、CPU、编译器版本，
不能仅以源码版本相同认定性能可比。

可选参数：

| 参数 | 用途 |
| --- | --- |
| `TACKLE_JOBS=4` | 依赖与求解器编译并行数，默认 4 |
| `TACKLE_DOWNLOAD_JOBS=16` | HTTP Range 分块下载并行数，默认 16 |
| `TACKLE_CMAKE_DOWNLOAD_URL=...` | macOS CMake wheel 镜像 URL，仍强制校验官方 SHA256 |
| `TACKLE_BOOST_DOWNLOAD_URL=...` | Boost 压缩包镜像 URL，仍强制校验官方 SHA256 |
| `TACKLE_BUILD_TYPE=Debug` | CMake 构建类型，默认 Release |
| `TACKLE_BUILD_DIR=/absolute/path` | 独立构建目录 |
| `TACKLE_SOURCE_DIR=/absolute/path` | 指定另一个 Git worktree 的源码目录 |

例如，可将不同算法版本构建到不同目录而共享相同依赖：

```bash
TACKLE_BUILD_DIR="$PWD/build/debug" TACKLE_BUILD_TYPE=Debug ./scripts/build.sh
```

`build.sh` 后续参数直接传给 CMake 配置阶段。不要将 `.deps/`、`build/`
或下载的 Boost 源码提交到 Git；应提交这些脚本与锁文件。

每次成功构建会写入 `build/build-info.json`，记录构建开始和结束时间、
Git commit 与脏状态、依赖锁 SHA256、编译器版本、二进制 SHA256，以及
`src/`、`inc/`、`CMakeLists.txt` 的综合内容 SHA256。如果源码在构建期间
变化，脚本拒绝生成成功清单，要求重新构建。实验应保存此清单，并确认其
二进制与源码哈希仍匹配；仅记录运行时的 Git commit 不足以识别旧二进制。
