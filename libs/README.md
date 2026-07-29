# libs

每个子目录是一个可独立构建的实验性 C 库。

`template/` 是新库模板，复制后应改名，并同步修改其中的 `LIB_NAME`、头文件目录和符号前缀。顶层 `Makefile` 默认跳过该目录。

库通过自己的 `Makefile` 声明源码、测试、demo 和直接依赖：

```make
ROOT ?= ../..

LIB_NAME := foo
LIB_SRCS := $(wildcard src/*.c)
LIB_TEST_SRCS := $(wildcard tests/*.c)
LIB_DEMO_SRCS := $(wildcard demos/*.c)
LIB_DEPS :=

include $(ROOT)/mk/lib.mk
```

可选依赖（在 `include $(ROOT)/mk/lib.mk` **之前**设置，二者都是简单展开变量，在
include 时求值）：

- `LIB_CORESTACK_DEPS := wire` — 链接 `third_party/corestack` 中指定的目标（通过
  CMake 按需构建），同时对 `lib`/`demos`/`test` 都生效。见 `draw_protocol` 的用法。
- `LIB_USE_UNITY := 1` — 仅对该库的 `test` 二进制链接
  `third_party/unity`（Unity 测试框架，只用到 `src/unity.c`），构建产物是共享的
  `build/third_party/unity/libunity.a`，不影响 `lib`/`demos`。

常用目标：

```sh
make
make demos
make test
make debug
make debug-demos
make debug-test
make clean
make clean-debug
```
