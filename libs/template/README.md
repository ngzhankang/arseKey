# library template

复制该目录来创建新库：

```sh
cp -R libs/template libs/<lib>
```

复制后至少修改：

- `Makefile` 中的 `LIB_NAME`。
- `include/template/` 目录名。
- 公开头文件的 include guard。
- `Template` / `template_` 符号前缀。
- `LIB_DEPS`，只列出该库直接依赖的其他库。

库的 `tests/` 和 `demos/` 是该库的消费者，不属于库实现。

