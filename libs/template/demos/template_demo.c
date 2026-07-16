#include <stdio.h>

#include <template/template.h>

int main(void)
{
    TemplateContext ctx = {0};
    TgResult result = template_init(&ctx, (TgVec2i){1, 2});

    if (tg_result_err(result)) {
        return 1;
    }

    printf("template demo: origin=(%d,%d)\n", ctx.origin.x, ctx.origin.y);
    return 0;
}

