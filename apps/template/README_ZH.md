# app template

复制该目录来创建新应用：

```sh
cp -R apps/template apps/<app>
```

复制后至少修改：

- `Makefile` 中的 `APP_NAME`。
- `src/main.c` 中的应用入口逻辑。
- `APP_LIBS`，列出应用需要链接的库。

`APP_LIBS` 按静态库链接顺序填写：使用者在前，被依赖者在后。

