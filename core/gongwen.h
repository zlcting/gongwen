#ifndef GONGWEN_H
#define GONGWEN_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Buffer input only. All strings are UTF-8. Release results with gw_release.
 * options_json: {"inspect":true,"page":true,"footer":true,"grid":true,
 * "paragraphs":true,"roles":{"0":"title"},"template":{...}}.
 * A null options pointer selects the embedded template. */
typedef struct {
    unsigned char *data;
    size_t size;
    char *report;
} gw_result;
int gw_format(const unsigned char *docx, size_t size, const char *options_json, gw_result *out);
void gw_release(gw_result *out);
const char *gw_default_template(void);
#ifdef __cplusplus
}
#endif
#endif
