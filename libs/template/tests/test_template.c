#include <assert.h>

#include <template/template.h>

int main(void)
{
    TemplateContext ctx = {0};
    TgResult result = template_init(&ctx, (TgVec2i){3, 4});

    assert(tg_result_ok(result));
    assert(ctx.origin.x == 3);
    assert(ctx.origin.y == 4);
    return 0;
}

