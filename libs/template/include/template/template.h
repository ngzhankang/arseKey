#ifndef TEMPLATE_TEMPLATE_H
#define TEMPLATE_TEMPLATE_H

#include <tg/base.h>

typedef struct TemplateContext {
    TgVec2i origin;
} TemplateContext;

TgResult template_init(TemplateContext *ctx, TgVec2i origin);

#endif

