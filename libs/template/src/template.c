#include <template/template.h>

TgResult template_init(TemplateContext *ctx, TgVec2i origin)
{
    if (ctx == NULL) {
        return TG_ERR_INVALID;
    }

    ctx->origin = origin;
    return TG_OK;
}

