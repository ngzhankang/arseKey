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
