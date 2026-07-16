# apps

每个子目录是一个可独立构建的应用或游戏。

`template/` 是新应用模板，复制后应改名，并同步修改其中的 `APP_NAME`。顶层 `Makefile` 默认跳过该目录。

应用通过自己的 `Makefile` 声明源码和依赖库：

```make
ROOT ?= ../..

APP_NAME := game
APP_SRCS := $(wildcard src/*.c)
APP_LIBS := tui input

include $(ROOT)/mk/app.mk
```

`APP_LIBS` 按静态库链接顺序填写：使用者在前，被依赖者在后。

常用目标：

```sh
make
make run
make debug
make debug-run
make clean
make clean-debug
```
